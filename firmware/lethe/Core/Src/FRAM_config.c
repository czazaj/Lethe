#include "FRAM_config.h"
#include "stm32f4xx_hal.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

extern SPI_HandleTypeDef hspi1; /* Use CubeMX's handle; do not shadow it. */

#define FRAM_CMD_WREN  0x06U
#define FRAM_CMD_RDSR  0x05U
#define FRAM_CMD_READ  0x03U
#define FRAM_CMD_WRITE 0x02U
#define FRAM_STATUS_WEL 0x02U
#define FRAM_IO_TIMEOUT 100U
#define FRAM_STORED_MESSAGE_SIZE 48U

static FlashConfigData_t g_config;
static char g_stored_message[FRAM_STORED_MESSAGE_SIZE];
static uint8_t g_initialized;

typedef struct {
    uint32_t magic;
    uint32_t version;
    FlashConfigData_t config;
    char message[FRAM_STORED_MESSAGE_SIZE];
    uint32_t crc;
} FRAM_ConfigRecord_t;

static void CS_Low(void)  { HAL_GPIO_WritePin(FRAM_CS_GPIO_Port, FRAM_CS_Pin, GPIO_PIN_RESET); }
static void CS_High(void) { HAL_GPIO_WritePin(FRAM_CS_GPIO_Port, FRAM_CS_Pin, GPIO_PIN_SET); }

static uint32_t CRC32(const uint8_t *data, uint32_t length)
{
    uint32_t crc = 0xFFFFFFFFUL;
    for (uint32_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8U; ++bit)
            crc = (crc & 1U) ? ((crc >> 1U) ^ 0xEDB88320UL) : (crc >> 1U);
    }
    return ~crc;
}

static HAL_StatusTypeDef FRAM_WriteEnable(void)
{
    uint8_t command = FRAM_CMD_WREN;
    uint8_t status_command = FRAM_CMD_RDSR;
    uint8_t status = 0U;

    CS_Low();
    HAL_StatusTypeDef result = HAL_SPI_Transmit(&hspi1, &command, 1U, FRAM_IO_TIMEOUT);
    CS_High();
    if (result != HAL_OK) return result;

    CS_Low();
    result = HAL_SPI_Transmit(&hspi1, &status_command, 1U, FRAM_IO_TIMEOUT);
    if (result == HAL_OK)
        result = HAL_SPI_Receive(&hspi1, &status, 1U, FRAM_IO_TIMEOUT);
    CS_High();
    if (result != HAL_OK) return result;
    return ((status & FRAM_STATUS_WEL) != 0U) ? HAL_OK : HAL_ERROR;
}

HAL_StatusTypeDef FRAM_Read(uint16_t address, uint8_t *data, uint16_t length)
{
    uint8_t header[3];
    if ((data == NULL) || ((uint32_t)address + length > FRAM_SIZE_BYTES)) return HAL_ERROR;
    if (length == 0U) return HAL_OK;

    header[0] = FRAM_CMD_READ;
    header[1] = (uint8_t)(address >> 8U);
    header[2] = (uint8_t)address;

    CS_Low();
    HAL_StatusTypeDef result = HAL_SPI_Transmit(&hspi1, header, sizeof(header), FRAM_IO_TIMEOUT);
    if (result == HAL_OK)
        result = HAL_SPI_Receive(&hspi1, data, length, FRAM_IO_TIMEOUT);
    CS_High();
    return result;
}

HAL_StatusTypeDef FRAM_Write(uint16_t address, const uint8_t *data, uint16_t length)
{
    uint8_t header[3];
    if ((data == NULL) || ((uint32_t)address + length > FRAM_SIZE_BYTES)) return HAL_ERROR;
    if (length == 0U) return HAL_OK;
    if (FRAM_WriteEnable() != HAL_OK) return HAL_ERROR;

    header[0] = FRAM_CMD_WRITE;
    header[1] = (uint8_t)(address >> 8U);
    header[2] = (uint8_t)address;

    CS_Low();
    HAL_StatusTypeDef result = HAL_SPI_Transmit(&hspi1, header, sizeof(header), FRAM_IO_TIMEOUT);
    if (result == HAL_OK)
        result = HAL_SPI_Transmit(&hspi1, (uint8_t *)data, length, FRAM_IO_TIMEOUT);
    CS_High();
    return result;
}

void Flash_Config_SetDefaults(FlashConfigData_t *config)
{
    if (config == NULL) return;
    memset(config, 0, sizeof(*config));
    config->system.config_version = FRAM_CONFIG_VERSION;

    for (uint8_t i = 0; i < LETHE_LED_CHANNELS; ++i) {
        config->led.channel[i].enabled = 0U;
        config->led.channel[i].target_percent = 0U;
        config->led.channel[i].rise_start_minute = 0U;
        config->led.channel[i].rise_duration_minutes = 30U;
        config->led.channel[i].fall_start_minute = 0U;
        config->led.channel[i].fall_duration_minutes = 30U;
    }

    config->water.sprinklers.enabled = 0U;
    config->water.sprinklers.start_minute = 0U;
    config->water.sprinklers.stop_minute = 0U;
    config->water.waterfall.enabled = 0U;
    config->water.waterfall.start_minute = 0U;
    config->water.waterfall.stop_minute = 0U;
    config->water.mist.enabled = 0U;
    config->water.mist.start_minute = 0U;
    config->water.mist.stop_minute = 0U;
    config->water.sprinklers_pwm = 100U;
    config->water.waterfall_interval_minutes = 60U;
    config->water.waterfall_run_minutes = 3U;
    config->water.mist_interval_minutes = 60U;
    config->water.mist_run_minutes = 1U;

    config->temperature.lamp1_target_c10 = 250;
    config->temperature.lamp2_target_c10 = 250;
    config->temperature.pcb_target_c10 = 350;
    config->temperature.terrarium_target_c10 = 240;
}

uint8_t Flash_Config_IsValid(const FlashConfigData_t *config)
{
    if ((config == NULL) || (config->system.config_version != FRAM_CONFIG_VERSION)) return 0U;
    for (uint8_t i = 0; i < LETHE_LED_CHANNELS; ++i) {
        const FlashConfig_LED_Channel_t *led = &config->led.channel[i];
        if ((led->target_percent > 100U) || (led->rise_start_minute >= 1440U) ||
            (led->fall_start_minute >= 1440U) || (led->rise_duration_minutes > 1440U) ||
            (led->fall_duration_minutes > 1440U)) return 0U;
    }
    if (config->water.sprinklers_pwm > 100U) return 0U;
    if ((config->temperature.lamp1_target_c10 < -400) || (config->temperature.lamp1_target_c10 > 1000) ||
        (config->temperature.lamp2_target_c10 < -400) || (config->temperature.lamp2_target_c10 > 1000) ||
        (config->temperature.pcb_target_c10 < -400) || (config->temperature.pcb_target_c10 > 1000) ||
        (config->temperature.terrarium_target_c10 < -400) || (config->temperature.terrarium_target_c10 > 1000)) return 0U;
    return 1U;
}

HAL_StatusTypeDef Flash_Config_Init(void)
{
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOE_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    /* Set output levels before switching pins to output mode. */
    HAL_GPIO_WritePin(FRAM_CS_GPIO_Port, FRAM_CS_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(FRAM_POWER_GPIO_Port, FRAM_POWER_Pin, GPIO_PIN_SET);

    gpio.Pin = FRAM_CS_Pin;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(FRAM_CS_GPIO_Port, &gpio);

    gpio.Pin = FRAM_POWER_Pin;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(FRAM_POWER_GPIO_Port, &gpio);

    CS_High();
    HAL_GPIO_WritePin(FRAM_POWER_GPIO_Port, FRAM_POWER_Pin, GPIO_PIN_SET);
    HAL_Delay(10U);

    /* SPI1 must already have been initialized by MX_SPI1_Init(). */
    if ((hspi1.Instance != SPI1) || (HAL_SPI_GetState(&hspi1) != HAL_SPI_STATE_READY)) {
        g_initialized = 0U;
        return HAL_ERROR;
    }
    g_initialized = 1U;
    return HAL_OK;
}

HAL_StatusTypeDef Flash_Config_Save(const FlashConfigData_t *config)
{
    FRAM_ConfigRecord_t record;
    FRAM_ConfigRecord_t verify;
    if (!g_initialized || !Flash_Config_IsValid(config)) return HAL_ERROR;

    memset(&record, 0, sizeof(record));
    record.magic = FRAM_CONFIG_MAGIC;
    record.version = FRAM_CONFIG_VERSION;
    memcpy(&record.config, config, sizeof(record.config));
    if (g_stored_message[0] != '\0') {
        strncpy(record.message, g_stored_message, sizeof(record.message) - 1U);
    } else {
        strncpy(record.message, "LETHE factory defaults stored in FRAM", sizeof(record.message) - 1U);
    }
    record.crc = CRC32((const uint8_t *)&record, offsetof(FRAM_ConfigRecord_t, crc));

    if (sizeof(record) > 512U) return HAL_ERROR;
    if (FRAM_Write(FRAM_CONFIG_ADDRESS, (const uint8_t *)&record, sizeof(record)) != HAL_OK) return HAL_ERROR;
    memset(&verify, 0, sizeof(verify));
    if (FRAM_Read(FRAM_CONFIG_ADDRESS, (uint8_t *)&verify, sizeof(verify)) != HAL_OK) return HAL_ERROR;
    if (memcmp(&record, &verify, sizeof(record)) != 0) return HAL_ERROR;
    if ((verify.magic != FRAM_CONFIG_MAGIC) ||
        (verify.crc != CRC32((const uint8_t *)&verify, offsetof(FRAM_ConfigRecord_t, crc)))) return HAL_ERROR;

    memcpy(&g_config, &verify.config, sizeof(g_config));
    strncpy(g_stored_message, verify.message, sizeof(g_stored_message) - 1U);
    g_stored_message[sizeof(g_stored_message) - 1U] = '\0';
    return HAL_OK;
}

HAL_StatusTypeDef Flash_Config_Load(FlashConfigData_t *config)
{
    FRAM_ConfigRecord_t record;
    if (!g_initialized || (config == NULL)) return HAL_ERROR;

    memset(&record, 0, sizeof(record));
    if (FRAM_Read(FRAM_CONFIG_ADDRESS, (uint8_t *)&record, sizeof(record)) == HAL_OK &&
        record.magic == FRAM_CONFIG_MAGIC && record.version == FRAM_CONFIG_VERSION &&
        record.crc == CRC32((const uint8_t *)&record, offsetof(FRAM_ConfigRecord_t, crc)) &&
        Flash_Config_IsValid(&record.config)) {
        memcpy(config, &record.config, sizeof(*config));
        memcpy(&g_config, &record.config, sizeof(g_config));
        strncpy(g_stored_message, record.message, sizeof(g_stored_message) - 1U);
        g_stored_message[sizeof(g_stored_message) - 1U] = '\0';
        return HAL_OK;
    }

    Flash_Config_SetDefaults(config);
    memcpy(&g_config, config, sizeof(g_config));
    strncpy(g_stored_message, "LETHE factory defaults stored in FRAM", sizeof(g_stored_message) - 1U);
    return Flash_Config_Save(config);
}

FlashConfigData_t *Flash_Config_GetData(void) { return &g_config; }
const char *Flash_Config_GetStoredMessage(void) { return g_stored_message; }

static void UART_Print(UART_HandleTypeDef *uart, const char *text)
{
    if ((uart != NULL) && (text != NULL))
        (void)HAL_UART_Transmit(uart, (uint8_t *)text, (uint16_t)strlen(text), 1000U);
}

HAL_StatusTypeDef Flash_Config_TestAndReport(UART_HandleTypeDef *uart)
{
    FlashConfigData_t loaded;
    char line[128];
    UART_Print(uart, "\r\n[STM32] FRAM diagnostic starting\r\n");

    if (Flash_Config_Init() != HAL_OK) {
        UART_Print(uart, "[STM32] ERROR: SPI1 not ready or FRAM GPIO init failed\r\n");
        return HAL_ERROR;
    }
    UART_Print(uart, "[STM32] FRAM power enabled; SPI1 ready\r\n");

    if (Flash_Config_Load(&loaded) != HAL_OK) {
        UART_Print(uart, "[STM32] ERROR: FRAM write/read/CRC verification failed\r\n");
        return HAL_ERROR;
    }

    /* Re-read explicitly, so the report comes from the stored FRAM record. */
    memset(&loaded, 0, sizeof(loaded));
    if (Flash_Config_Load(&loaded) != HAL_OK || !Flash_Config_IsValid(&loaded)) {
        UART_Print(uart, "[STM32] ERROR: FRAM read-back validation failed\r\n");
        return HAL_ERROR;
    }

    UART_Print(uart, "[STM32] FRAM READ-BACK OK\r\n");
    (void)snprintf(line, sizeof(line), "[FRAM message] %s\r\n", Flash_Config_GetStoredMessage());
    UART_Print(uart, line);
    (void)snprintf(line, sizeof(line),
        "[FRAM config] version=%lu, LEDs=%u x 0%%, sprinkler PWM=%u%%\r\n",
        (unsigned long)loaded.system.config_version, (unsigned)LETHE_LED_CHANNELS,
        (unsigned)loaded.water.sprinklers_pwm);
    UART_Print(uart, line);
    (void)snprintf(line, sizeof(line),
        "[FRAM temp targets] lamp1=%d.%d C, lamp2=%d.%d C, PCB=%d.%d C, terrarium=%d.%d C\r\n",
        loaded.temperature.lamp1_target_c10 / 10, (loaded.temperature.lamp1_target_c10 < 0 ? -loaded.temperature.lamp1_target_c10 : loaded.temperature.lamp1_target_c10) % 10,
        loaded.temperature.lamp2_target_c10 / 10, (loaded.temperature.lamp2_target_c10 < 0 ? -loaded.temperature.lamp2_target_c10 : loaded.temperature.lamp2_target_c10) % 10,
        loaded.temperature.pcb_target_c10 / 10, (loaded.temperature.pcb_target_c10 < 0 ? -loaded.temperature.pcb_target_c10 : loaded.temperature.pcb_target_c10) % 10,
        loaded.temperature.terrarium_target_c10 / 10, (loaded.temperature.terrarium_target_c10 < 0 ? -loaded.temperature.terrarium_target_c10 : loaded.temperature.terrarium_target_c10) % 10);
    UART_Print(uart, line);
    return HAL_OK;
}

void Flash_Config_UpdateVoltage(FlashConfigData_t *config, uint32_t rail, uint16_t voltage_mv)
{
    if (config == NULL || rail >= LETHE_RAILS) return;
    config->voltage.last_voltage_mv[rail] = voltage_mv;
    config->voltage.fault[rail].last_voltage_mv = voltage_mv;
}

void Flash_Config_RecordVoltageFault(FlashConfigData_t *config, uint32_t rail,
                                     uint8_t fault_code, uint16_t voltage_mv)
{
    if (config == NULL || rail >= LETHE_RAILS) return;
    config->voltage.fault[rail].fault_active = 1U;
    config->voltage.fault[rail].fault_code = fault_code;
    config->voltage.fault[rail].last_voltage_mv = voltage_mv;
    config->voltage.fault[rail].fault_count++;
    config->voltage.last_voltage_mv[rail] = voltage_mv;
}

void Flash_Config_ClearVoltageFault(FlashConfigData_t *config, uint32_t rail)
{
    if (config == NULL || rail >= LETHE_RAILS) return;
    config->voltage.fault[rail].fault_active = 0U;
    config->voltage.fault[rail].fault_code = 0U;
}
