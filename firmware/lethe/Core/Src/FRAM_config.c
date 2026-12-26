#include "FRAM_config.h"
#include "Debug.h"
#include "stm32f4xx_hal.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

/*
 * UART4 is reserved for STM32 <-> ESP32 protocol traffic.
 * FRAM diagnostic output is routed to USART2 so verbose SPI logging cannot
 * interfere with the PC application's communication through the ESP32.
 */
extern SPI_HandleTypeDef hspi1;
extern UART_HandleTypeDef huart2;

#define FRAM_CMD_WREN       0x06U
#define FRAM_CMD_RDSR       0x05U
#define FRAM_CMD_READ       0x03U
#define FRAM_CMD_WRITE      0x02U

#define FRAM_STATUS_WEL     0x02U
#define FRAM_IO_TIMEOUT     100U
#define FRAM_UART_TIMEOUT   1000U

#define FRAM_RECORD_TYPE_DEFAULT  0x44454654UL
#define FRAM_RECORD_TYPE_USER     0x55534552UL

typedef struct
{
    uint32_t magic;
    uint32_t version;
    uint32_t record_type;

    FlashConfigData_t config;

    char message[FRAM_MESSAGE_SIZE];

    uint32_t crc;
} FRAM_ConfigRecord_t;

static FlashConfigData_t g_user_config;
static FlashConfigData_t g_default_config;

static char g_user_message[FRAM_MESSAGE_SIZE];
static char g_default_message[FRAM_MESSAGE_SIZE];

static uint8_t g_initialized = 0U;


/* -------------------------------------------------------------------------- */
/* Debug output                                                               */
/* -------------------------------------------------------------------------- */

static void FRAM_Debug(const char *format, ...)
{
    char line[192];
    va_list args;

    if (format == NULL)
    {
        return;
    }

    va_start(args, format);
    int length = vsnprintf(line, sizeof(line), format, args);
    va_end(args);

    if (length <= 0)
    {
        return;
    }

    if ((size_t)length >= sizeof(line))
    {
        length = (int)sizeof(line) - 1;
    }

    /*
     * USART2 is the dedicated diagnostic UART.
     * Never send verbose FRAM diagnostics through UART4, because UART4 is
     * used by ESP32_Init() for the live PC-app protocol.
     */
    if (huart2.Instance != NULL)
    {
        (void)HAL_UART_Transmit(
            &huart2,
            (uint8_t *)line,
            (uint16_t)length,
            FRAM_UART_TIMEOUT);

        static const uint8_t newline[] = "\r\n";

        (void)HAL_UART_Transmit(
            &huart2,
            (uint8_t *)newline,
            sizeof(newline) - 1U,
            FRAM_UART_TIMEOUT);
    }
}


/* -------------------------------------------------------------------------- */
/* Chip select                                                                */
/* -------------------------------------------------------------------------- */

static void CS_Low(void)
{
    HAL_GPIO_WritePin(
        FRAM_CS_GPIO_Port,
        FRAM_CS_Pin,
        GPIO_PIN_RESET);
}

static void CS_High(void)
{
    HAL_GPIO_WritePin(
        FRAM_CS_GPIO_Port,
        FRAM_CS_Pin,
        GPIO_PIN_SET);
}


/* -------------------------------------------------------------------------- */
/* CRC32                                                                      */
/* -------------------------------------------------------------------------- */

static uint32_t CRC32(const uint8_t *data, uint32_t length)
{
    uint32_t crc = 0xFFFFFFFFUL;

    if (data == NULL)
    {
        return 0U;
    }

    for (uint32_t i = 0U; i < length; i++)
    {
        crc ^= data[i];

        for (uint8_t bit = 0U; bit < 8U; bit++)
        {
            if ((crc & 1U) != 0U)
            {
                crc = (crc >> 1U) ^ 0xEDB88320UL;
            }
            else
            {
                crc >>= 1U;
            }
        }
    }

    return ~crc;
}


/* -------------------------------------------------------------------------- */
/* Write enable                                                               */
/* -------------------------------------------------------------------------- */

static HAL_StatusTypeDef FRAM_WriteEnable(void)
{
    uint8_t command = FRAM_CMD_WREN;
    uint8_t status_command = FRAM_CMD_RDSR;
    uint8_t status = 0U;

    HAL_StatusTypeDef result;

    FRAM_Debug("[FRAM] Sending WREN");

    CS_Low();

    result = HAL_SPI_Transmit(
        &hspi1,
        &command,
        1U,
        FRAM_IO_TIMEOUT);

    CS_High();

    if (result != HAL_OK)
    {
        FRAM_Debug(
            "[FRAM] WREN failed: status=%d error=0x%08lX",
            (int)result,
            (unsigned long)HAL_SPI_GetError(&hspi1));

        return result;
    }

    CS_Low();

    result = HAL_SPI_Transmit(
        &hspi1,
        &status_command,
        1U,
        FRAM_IO_TIMEOUT);

    if (result == HAL_OK)
    {
        result = HAL_SPI_Receive(
            &hspi1,
            &status,
            1U,
            FRAM_IO_TIMEOUT);
    }

    CS_High();

    if (result != HAL_OK)
    {
        FRAM_Debug(
            "[FRAM] Status read failed: status=%d error=0x%08lX",
            (int)result,
            (unsigned long)HAL_SPI_GetError(&hspi1));

        return result;
    }

    FRAM_Debug("[FRAM] Status register=0x%02X", (unsigned)status);

    if ((status & FRAM_STATUS_WEL) == 0U)
    {
        FRAM_Debug("[FRAM] ERROR: WEL bit not set");
        return HAL_ERROR;
    }

    return HAL_OK;
}


/* -------------------------------------------------------------------------- */
/* Low-level read                                                             */
/* -------------------------------------------------------------------------- */

HAL_StatusTypeDef FRAM_Read(
    uint16_t address,
    uint8_t *data,
    uint16_t length)
{
    uint8_t header[3];
    HAL_StatusTypeDef result;

    if ((data == NULL) ||
        ((uint32_t)address + (uint32_t)length > FRAM_SIZE_BYTES))
    {
        FRAM_Debug(
            "[FRAM] Invalid READ address=0x%04X length=%u",
            (unsigned)address,
            (unsigned)length);

        return HAL_ERROR;
    }

    if (length == 0U)
    {
        return HAL_OK;
    }

    header[0] = FRAM_CMD_READ;
    header[1] = (uint8_t)(address >> 8U);
    header[2] = (uint8_t)address;

    FRAM_Debug(
        "[FRAM] READ address=0x%04X length=%u",
        (unsigned)address,
        (unsigned)length);

    CS_Low();

    result = HAL_SPI_Transmit(
        &hspi1,
        header,
        sizeof(header),
        FRAM_IO_TIMEOUT);

    if (result == HAL_OK)
    {
        result = HAL_SPI_Receive(
            &hspi1,
            data,
            length,
            FRAM_IO_TIMEOUT);
    }

    CS_High();

    if (result != HAL_OK)
    {
        FRAM_Debug(
            "[FRAM] READ failed: status=%d error=0x%08lX",
            (int)result,
            (unsigned long)HAL_SPI_GetError(&hspi1));

        return result;
    }

    FRAM_Debug("[FRAM] READ successful");

    return HAL_OK;
}


/* -------------------------------------------------------------------------- */
/* Low-level write                                                            */
/* -------------------------------------------------------------------------- */

HAL_StatusTypeDef FRAM_Write(
    uint16_t address,
    const uint8_t *data,
    uint16_t length)
{
    uint8_t header[3];
    HAL_StatusTypeDef result;

    if ((data == NULL) ||
        ((uint32_t)address + (uint32_t)length > FRAM_SIZE_BYTES))
    {
        FRAM_Debug(
            "[FRAM] Invalid WRITE address=0x%04X length=%u",
            (unsigned)address,
            (unsigned)length);

        return HAL_ERROR;
    }

    if (length == 0U)
    {
        return HAL_OK;
    }

    FRAM_Debug(
        "[FRAM] WRITE address=0x%04X length=%u",
        (unsigned)address,
        (unsigned)length);

    result = FRAM_WriteEnable();

    if (result != HAL_OK)
    {
        FRAM_Debug("[FRAM] WRITE aborted: WREN failed");
        return result;
    }

    header[0] = FRAM_CMD_WRITE;
    header[1] = (uint8_t)(address >> 8U);
    header[2] = (uint8_t)address;

    CS_Low();

    result = HAL_SPI_Transmit(
        &hspi1,
        header,
        sizeof(header),
        FRAM_IO_TIMEOUT);

    if (result == HAL_OK)
    {
        result = HAL_SPI_Transmit(
            &hspi1,
            (uint8_t *)data,
            length,
            FRAM_IO_TIMEOUT);
    }

    CS_High();

    if (result != HAL_OK)
    {
        FRAM_Debug(
            "[FRAM] WRITE failed: status=%d error=0x%08lX",
            (int)result,
            (unsigned long)HAL_SPI_GetError(&hspi1));

        return result;
    }

    FRAM_Debug("[FRAM] WRITE successful");

    return HAL_OK;
}


/* -------------------------------------------------------------------------- */
/* Default configuration                                                      */
/* -------------------------------------------------------------------------- */

void Flash_Config_SetDefaults(FlashConfigData_t *config)
{
    if (config == NULL)
    {
        return;
    }

    memset(config, 0, sizeof(*config));

    config->system.config_version = FRAM_CONFIG_VERSION;

    config->led.channel[LETHE_LED_WHITE].enabled = 1U;
    config->led.channel[LETHE_LED_WHITE].target_percent = 50U;

    config->led.channel[LETHE_LED_RED].enabled = 1U;
    config->led.channel[LETHE_LED_RED].target_percent = 15U;

    config->led.channel[LETHE_LED_GREEN].enabled = 1U;
    config->led.channel[LETHE_LED_GREEN].target_percent = 15U;

    config->led.channel[LETHE_LED_BLUE].enabled = 1U;
    config->led.channel[LETHE_LED_BLUE].target_percent = 15U;

    for (uint8_t i = 0U; i < LETHE_LED_CHANNELS; i++)
    {
        config->led.channel[i].rise_start_minute = 8U * 60U;
        config->led.channel[i].rise_duration_minutes = 30U;
        config->led.channel[i].fall_start_minute = 20U * 60U;
        config->led.channel[i].fall_duration_minutes = 30U;
    }

    config->water.waterfall.event[0].enabled = 1U;
    config->water.waterfall.event[0].start_minute = 8U * 60U;
    config->water.waterfall.event[0].duration_minutes = 1U;

    config->water.waterfall.event[1].enabled = 1U;
    config->water.waterfall.event[1].start_minute = 14U * 60U;
    config->water.waterfall.event[1].duration_minutes = 1U;

    config->water.waterfall.event[2].enabled = 1U;
    config->water.waterfall.event[2].start_minute = 20U * 60U;
    config->water.waterfall.event[2].duration_minutes = 1U;

    config->water.sprinklers.event[0].enabled = 1U;
    config->water.sprinklers.event[0].start_minute = 8U * 60U + 10U;
    config->water.sprinklers.event[0].duration_minutes = 2U;

    config->water.sprinklers.event[1].enabled = 1U;
    config->water.sprinklers.event[1].start_minute = 20U * 60U + 10U;
    config->water.sprinklers.event[1].duration_minutes = 2U;

    config->water.mist.event[0].enabled = 1U;
    config->water.mist.event[0].start_minute = 8U * 60U;
    config->water.mist.event[0].duration_minutes = 5U;

    config->fan.lamp1_percent = 75U;
    config->fan.lamp2_percent = 75U;
    config->fan.pcb_percent = 75U;
    config->fan.terrarium_percent = 50U;

    config->temperature.lamp1_target_c10 = 350;
    config->temperature.lamp2_target_c10 = 350;

    config->temperature.day_start_minute = 8U * 60U;
    config->temperature.night_start_minute = 20U * 60U;
    config->temperature.terrarium_day_target_c10 = 250;
    config->temperature.terrarium_night_target_c10 = 220;

    FRAM_Debug("[FRAM] Default configuration generated");
}


/* -------------------------------------------------------------------------- */
/* Configuration validation                                                   */
/* -------------------------------------------------------------------------- */

uint8_t Flash_Config_IsValid(const FlashConfigData_t *config)
{
    if (config == NULL)
    {
        return 0U;
    }

    if (config->system.config_version != FRAM_CONFIG_VERSION)
    {
        return 0U;
    }

    for (uint8_t i = 0U; i < LETHE_LED_CHANNELS; i++)
    {
        const FlashConfig_LED_Channel_t *led =
            &config->led.channel[i];

        if (led->enabled > 1U ||
            led->target_percent > 100U ||
            led->rise_start_minute >= 1440U ||
            led->fall_start_minute >= 1440U ||
            led->rise_duration_minutes > 1440U ||
            led->fall_duration_minutes > 1440U)
        {
            return 0U;
        }
    }

    const FlashConfig_WaterSchedule_t *schedules[LETHE_WATER_CHANNELS] =
    {
        &config->water.sprinklers,
        &config->water.waterfall,
        &config->water.mist
    };

    for (uint8_t s = 0U; s < LETHE_WATER_CHANNELS; s++)
    {
        for (uint8_t e = 0U; e < LETHE_MAX_WATER_EVENTS; e++)
        {
            const FlashConfig_WaterEvent_t *event =
                &schedules[s]->event[e];

            if (event->enabled > 1U ||
                event->start_minute >= 1440U ||
                event->duration_minutes > 1440U)
            {
                return 0U;
            }

            if (event->enabled != 0U &&
                event->duration_minutes == 0U)
            {
                return 0U;
            }
        }
    }

    if (config->fan.lamp1_percent > 100U ||
        config->fan.lamp2_percent > 100U ||
        config->fan.pcb_percent > 100U ||
        config->fan.terrarium_percent > 100U)
    {
        return 0U;
    }

    if (config->temperature.lamp1_target_c10 < -400 ||
        config->temperature.lamp1_target_c10 > 1000 ||
        config->temperature.lamp2_target_c10 < -400 ||
        config->temperature.lamp2_target_c10 > 1000 ||
        config->temperature.pcb_target_c10 < -400 ||
        config->temperature.pcb_target_c10 > 1000 ||
        config->temperature.terrarium_target_c10 < -400 ||
        config->temperature.terrarium_target_c10 > 1000 ||
        config->temperature.day_start_minute >= 1440U ||
        config->temperature.night_start_minute >= 1440U ||
        config->temperature.day_start_minute ==
            config->temperature.night_start_minute ||
        config->temperature.terrarium_day_target_c10 < -400 ||
        config->temperature.terrarium_day_target_c10 > 1000 ||
        config->temperature.terrarium_night_target_c10 < -400 ||
        config->temperature.terrarium_night_target_c10 > 1000)
    {
        return 0U;
    }

    return 1U;
}


/* -------------------------------------------------------------------------- */
/* Record read/write                                                          */
/* -------------------------------------------------------------------------- */

static HAL_StatusTypeDef ReadRecord(
    uint16_t address,
    uint32_t expected_type,
    FRAM_ConfigRecord_t *record)
{
    HAL_StatusTypeDef result;

    if (record == NULL)
    {
        return HAL_ERROR;
    }

    FRAM_Debug(
        "[FRAM] Reading record address=0x%04X type=0x%08lX",
        (unsigned)address,
        (unsigned long)expected_type);

    memset(record, 0, sizeof(*record));

    result = FRAM_Read(
        address,
        (uint8_t *)record,
        (uint16_t)sizeof(*record));

    if (result != HAL_OK)
    {
        FRAM_Debug("[FRAM] Record read failed");
        return result;
    }

    FRAM_Debug(
        "[FRAM] magic=0x%08lX version=%lu type=0x%08lX",
        (unsigned long)record->magic,
        (unsigned long)record->version,
        (unsigned long)record->record_type);

    if (record->magic != FRAM_CONFIG_MAGIC)
    {
        FRAM_Debug("[FRAM] Invalid record magic");
        return HAL_ERROR;
    }

    if (record->version != FRAM_CONFIG_VERSION)
    {
        FRAM_Debug("[FRAM] Invalid record version");
        return HAL_ERROR;
    }

    if (record->record_type != expected_type)
    {
        FRAM_Debug("[FRAM] Unexpected record type");
        return HAL_ERROR;
    }

    uint32_t calculated_crc = CRC32(
        (const uint8_t *)record,
        (uint32_t)offsetof(FRAM_ConfigRecord_t, crc));

    if (record->crc != calculated_crc)
    {
        FRAM_Debug(
            "[FRAM] CRC mismatch stored=0x%08lX calculated=0x%08lX",
            (unsigned long)record->crc,
            (unsigned long)calculated_crc);

        return HAL_ERROR;
    }

    if (!Flash_Config_IsValid(&record->config))
    {
        FRAM_Debug("[FRAM] Invalid configuration data");
        return HAL_ERROR;
    }

    record->message[FRAM_MESSAGE_SIZE - 1U] = '\0';

    FRAM_Debug("[FRAM] Record valid");

    return HAL_OK;
}

/*
 * At cold boot the switched FRAM supply may not be up yet. Retry before the
 * caller treats a record as missing and overwrites it with defaults.
 */
static HAL_StatusTypeDef ReadRecordRetry(
    uint16_t address,
    uint32_t expected_type,
    FRAM_ConfigRecord_t *record)
{
    HAL_StatusTypeDef result = HAL_ERROR;

    for (uint8_t attempt = 0U; attempt < 10U; attempt++)
    {
        result = ReadRecord(address, expected_type, record);

        if (result == HAL_OK)
        {
            break;
        }

        HAL_Delay(20U);
    }

    return result;
}


static HAL_StatusTypeDef WriteRecord(
    uint16_t address,
    uint32_t record_type,
    const FlashConfigData_t *config,
    const char *message,
    FRAM_ConfigRecord_t *verified)
{
    FRAM_ConfigRecord_t record;
    FRAM_ConfigRecord_t readback;

    if (!g_initialized)
    {
        FRAM_Debug("[FRAM] WRITE RECORD rejected: not initialized");
        return HAL_ERROR;
    }

    if (!Flash_Config_IsValid(config))
    {
        FRAM_Debug("[FRAM] WRITE RECORD rejected: invalid configuration");
        return HAL_ERROR;
    }

    if (sizeof(record) > FRAM_CONFIG_SLOT_SIZE)
    {
        FRAM_Debug("[FRAM] ERROR: record exceeds slot size");
        return HAL_ERROR;
    }

    if ((uint32_t)address + sizeof(record) > FRAM_SIZE_BYTES)
    {
        FRAM_Debug("[FRAM] ERROR: record exceeds FRAM capacity");
        return HAL_ERROR;
    }

    memset(&record, 0, sizeof(record));

    record.magic = FRAM_CONFIG_MAGIC;
    record.version = FRAM_CONFIG_VERSION;
    record.record_type = record_type;

    memcpy(&record.config, config, sizeof(record.config));

    if (message != NULL)
    {
        strncpy(
            record.message,
            message,
            sizeof(record.message) - 1U);
    }

    record.message[sizeof(record.message) - 1U] = '\0';

    record.crc = CRC32(
        (const uint8_t *)&record,
        (uint32_t)offsetof(FRAM_ConfigRecord_t, crc));

    FRAM_Debug(
        "[FRAM] Writing record at 0x%04X, size=%u, type=0x%08lX",
        (unsigned)address,
        (unsigned)sizeof(record),
        (unsigned long)record_type);

    HAL_StatusTypeDef result = FRAM_Write(
        address,
        (const uint8_t *)&record,
        (uint16_t)sizeof(record));

    if (result != HAL_OK)
    {
        FRAM_Debug("[FRAM] Record write failed");
        return result;
    }

    memset(&readback, 0, sizeof(readback));

    result = FRAM_Read(
        address,
        (uint8_t *)&readback,
        (uint16_t)sizeof(readback));

    if (result != HAL_OK)
    {
        FRAM_Debug("[FRAM] Readback failed");
        return result;
    }

    if (memcmp(&record, &readback, sizeof(record)) != 0)
    {
        FRAM_Debug("[FRAM] Readback differs from written data");
        return HAL_ERROR;
    }

    if (readback.crc != CRC32(
            (const uint8_t *)&readback,
            (uint32_t)offsetof(FRAM_ConfigRecord_t, crc)))
    {
        FRAM_Debug("[FRAM] Readback CRC failed");
        return HAL_ERROR;
    }

    if (!Flash_Config_IsValid(&readback.config))
    {
        FRAM_Debug("[FRAM] Readback configuration invalid");
        return HAL_ERROR;
    }

    readback.message[FRAM_MESSAGE_SIZE - 1U] = '\0';

    if (verified != NULL)
    {
        memcpy(verified, &readback, sizeof(*verified));
    }

    FRAM_Debug("[FRAM] Record write and verification successful");

    return HAL_OK;
}


/* -------------------------------------------------------------------------- */
/* Factory defaults record                                                    */
/* -------------------------------------------------------------------------- */

static HAL_StatusTypeDef EnsureDefaultRecord(void)
{
    FRAM_ConfigRecord_t record;

    FRAM_Debug("[FRAM] Checking factory defaults record");

    if (ReadRecordRetry(
            FRAM_DEFAULT_CONFIG_ADDRESS,
            FRAM_RECORD_TYPE_DEFAULT,
            &record) == HAL_OK)
    {
        memcpy(
            &g_default_config,
            &record.config,
            sizeof(g_default_config));

        strncpy(
            g_default_message,
            record.message,
            sizeof(g_default_message) - 1U);

        g_default_message[sizeof(g_default_message) - 1U] = '\0';

        FRAM_Debug("[FRAM] Factory defaults already valid");

        return HAL_OK;
    }

    FRAM_Debug("[FRAM] Factory record missing/invalid; creating defaults");

    Flash_Config_SetDefaults(&g_default_config);

    if (WriteRecord(
            FRAM_DEFAULT_CONFIG_ADDRESS,
            FRAM_RECORD_TYPE_DEFAULT,
            &g_default_config,
            "Factory defaults initialized",
            &record) != HAL_OK)
    {
        FRAM_Debug("[FRAM] ERROR: failed to write factory defaults");
        return HAL_ERROR;
    }

    memcpy(
        &g_default_config,
        &record.config,
        sizeof(g_default_config));

    strncpy(
        g_default_message,
        record.message,
        sizeof(g_default_message) - 1U);

    g_default_message[sizeof(g_default_message) - 1U] = '\0';

    FRAM_Debug("[FRAM] Factory defaults initialized successfully");

    return HAL_OK;
}


/* -------------------------------------------------------------------------- */
/* Initialization                                                             */
/* -------------------------------------------------------------------------- */


static uint8_t g_load_source = 0U;

HAL_StatusTypeDef Flash_Config_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    Debug_Printf("[FRAM] Initialization started\r\n");

    g_initialized = 0U;

    /* Enable GPIO clock for FRAM chip select. */
    __HAL_RCC_GPIOE_CLK_ENABLE();

    /* Set CS inactive before configuring it as an output. */
    HAL_GPIO_WritePin(
        FRAM_CS_GPIO_Port,
        FRAM_CS_Pin,
        GPIO_PIN_SET);

    gpio.Pin = FRAM_CS_Pin;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;

    HAL_GPIO_Init(FRAM_CS_GPIO_Port, &gpio);

    CS_High();

    /* Confirm that SPI1 has already been initialized by CubeMX. */
    if (hspi1.Instance != SPI1)
    {
        Debug_Printf("[FRAM] ERROR: SPI1 handle is invalid\r\n");
        return HAL_ERROR;
    }

    if (HAL_SPI_GetState(&hspi1) != HAL_SPI_STATE_READY)
    {
        Debug_Printf(
            "[FRAM] ERROR: SPI1 not ready; state=%d, error=0x%08lX\r\n",
            (int)HAL_SPI_GetState(&hspi1),
            (unsigned long)HAL_SPI_GetError(&hspi1));

        return HAL_ERROR;
    }

    g_initialized = 1U;

    Debug_Printf("[FRAM] Initialization successful\r\n");

    return HAL_OK;
}



/* -------------------------------------------------------------------------- */
/* Load configuration                                                         */
/* -------------------------------------------------------------------------- */

HAL_StatusTypeDef Flash_Config_Load(FlashConfigData_t *config)
{
    FRAM_ConfigRecord_t user_record;
    uint8_t restored = 0U;

    g_load_source = 0U;

    if (!g_initialized)
    {
        FRAM_Debug("[FRAM] LOAD failed: initialization not completed");
        return HAL_ERROR;
    }

    if (config == NULL)
    {
        FRAM_Debug("[FRAM] LOAD failed: NULL output pointer");
        return HAL_ERROR;
    }

    FRAM_Debug("[FRAM] Loading configuration");

    if (EnsureDefaultRecord() != HAL_OK)
    {
        FRAM_Debug("[FRAM] LOAD failed: factory defaults unavailable");
        return HAL_ERROR;
    }


    FRAM_Debug("[FRAM] Checking user configuration record");

    if (ReadRecordRetry(
            FRAM_USER_CONFIG_ADDRESS,
            FRAM_RECORD_TYPE_USER,
            &user_record) == HAL_OK)
    {
        memcpy(
            &g_user_config,
            &user_record.config,
            sizeof(g_user_config));

        strncpy(
            g_user_message,
            user_record.message,
            sizeof(g_user_message) - 1U);

        g_user_message[sizeof(g_user_message) - 1U] = '\0';

        FRAM_Debug("[FRAM] Existing user configuration loaded");
    }
    else
    {
        FRAM_Debug(
            "[FRAM] User record invalid/missing; restoring factory defaults");

        memcpy(
            &g_user_config,
            &g_default_config,
            sizeof(g_user_config));

        if (WriteRecord(
                FRAM_USER_CONFIG_ADDRESS,
                FRAM_RECORD_TYPE_USER,
                &g_user_config,
                "User config initialized from factory defaults",
                &user_record) != HAL_OK)
        {
            FRAM_Debug("[FRAM] ERROR: failed to initialize user record");
            return HAL_ERROR;
        }

        memcpy(
            &g_user_config,
            &user_record.config,
            sizeof(g_user_config));

        strncpy(
            g_user_message,
            user_record.message,
            sizeof(g_user_message) - 1U);

        restored = 1U;

        g_user_message[sizeof(g_user_message) - 1U] = '\0';
    }

    memcpy(config, &g_user_config, sizeof(*config));
    g_load_source = (restored != 0U) ? 2U : 1U;

    FRAM_Debug("[FRAM] Configuration loaded successfully");

    return HAL_OK;
}


/* -------------------------------------------------------------------------- */
/* Save user configuration                                                    */
/* -------------------------------------------------------------------------- */

HAL_StatusTypeDef Flash_Config_Save(const FlashConfigData_t *config)
{
    FRAM_ConfigRecord_t verified;

    if (!g_initialized)
    {
        FRAM_Debug("[FRAM] SAVE failed: not initialized");
        return HAL_ERROR;
    }

    if (config == NULL)
    {
        FRAM_Debug("[FRAM] SAVE failed: NULL configuration");
        return HAL_ERROR;
    }

    if (!Flash_Config_IsValid(config))
    {
        FRAM_Debug("[FRAM] SAVE failed: configuration invalid");
        return HAL_ERROR;
    }

    FRAM_Debug("[FRAM] Saving user configuration");

    /*
     * Only the USER record is modified here.
     * The factory-default record remains unchanged.
     */
    if (WriteRecord(
            FRAM_USER_CONFIG_ADDRESS,
            FRAM_RECORD_TYPE_USER,
            config,
            "User config saved",
            &verified) != HAL_OK)
    {
        FRAM_Debug("[FRAM] ERROR: user configuration save failed");
        return HAL_ERROR;
    }

    memcpy(
        &g_user_config,
        &verified.config,
        sizeof(g_user_config));

    strncpy(
        g_user_message,
        verified.message,
        sizeof(g_user_message) - 1U);

    g_user_message[sizeof(g_user_message) - 1U] = '\0';

    FRAM_Debug("[FRAM] User configuration saved successfully");

    return HAL_OK;
}


/* -------------------------------------------------------------------------- */
/* Accessors                                                                  */
/* -------------------------------------------------------------------------- */

FlashConfigData_t *Flash_Config_GetData(void)
{
    return &g_user_config;
}

uint8_t Flash_Config_GetLoadSource(void)
{
    return g_load_source;
}

const FlashConfigData_t *Flash_Config_GetDefaultData(void)
{
    return &g_default_config;
}

const char *Flash_Config_GetStoredMessage(void)
{
    return g_user_message;
}

const char *Flash_Config_GetDefaultStoredMessage(void)
{
    return g_default_message;
}


/* -------------------------------------------------------------------------- */
/* UART reporting                                                             */
/* -------------------------------------------------------------------------- */

static void UART_Print(UART_HandleTypeDef *uart, const char *text)
{
    if (uart != NULL && text != NULL)
    {
        (void)HAL_UART_Transmit(
            uart,
            (uint8_t *)text,
            (uint16_t)strlen(text),
            FRAM_UART_TIMEOUT);
    }
}

static void UART_Printf(
    UART_HandleTypeDef *uart,
    const char *format,
    ...)
{
    char line[192];
    va_list args;

    if (uart == NULL || format == NULL)
    {
        return;
    }

    va_start(args, format);
    int length = vsnprintf(line, sizeof(line), format, args);
    va_end(args);

    if (length <= 0)
    {
        return;
    }

    if ((size_t)length >= sizeof(line))
    {
        length = (int)sizeof(line) - 1;
    }

    (void)HAL_UART_Transmit(
        uart,
        (uint8_t *)line,
        (uint16_t)length,
        FRAM_UART_TIMEOUT);
}

static void PrintTime(UART_HandleTypeDef *uart, uint16_t minute)
{
    UART_Printf(
        uart,
        "%02u:%02u",
        (unsigned)(minute / 60U),
        (unsigned)(minute % 60U));
}

static void PrintWaterSchedule(
    UART_HandleTypeDef *uart,
    const char *name,
    const FlashConfig_WaterSchedule_t *schedule)
{
    UART_Printf(uart, "%s:\r\n", name);

    for (uint8_t i = 0U; i < LETHE_MAX_WATER_EVENTS; i++)
    {
        const FlashConfig_WaterEvent_t *event =
            &schedule->event[i];

        UART_Printf(uart, "  Event %u: ", (unsigned)(i + 1U));

        if (event->enabled == 0U)
        {
            UART_Print(uart, "disabled\r\n");
        }
        else
        {
            PrintTime(uart, event->start_minute);

            UART_Printf(
                uart,
                " for %u min\r\n",
                (unsigned)event->duration_minutes);
        }
    }
}

static void PrintTemperature(
    UART_HandleTypeDef *uart,
    const char *name,
    int16_t value)
{
    int32_t signed_value = value;
    uint32_t magnitude;

    if (signed_value < 0)
    {
        magnitude = (uint32_t)(-signed_value);

        UART_Printf(
            uart,
            "%s=-%lu.%lu C\r\n",
            name,
            (unsigned long)(magnitude / 10U),
            (unsigned long)(magnitude % 10U));
    }
    else
    {
        magnitude = (uint32_t)signed_value;

        UART_Printf(
            uart,
            "%s=%lu.%lu C\r\n",
            name,
            (unsigned long)(magnitude / 10U),
            (unsigned long)(magnitude % 10U));
    }
}

static void PrintConfig(
    UART_HandleTypeDef *uart,
    const char *title,
    const FlashConfigData_t *config)
{
    UART_Printf(uart, "\r\n--- %s ---\r\n", title);

    UART_Printf(
        uart,
        "Config version: %lu\r\n",
        (unsigned long)config->system.config_version);

    UART_Printf(
        uart,
        "LED white=%u%% R=%u%% G=%u%% B=%u%% extra1=%u%% extra2=%u%%\r\n",
        (unsigned)config->led.channel[LETHE_LED_WHITE].target_percent,
        (unsigned)config->led.channel[LETHE_LED_RED].target_percent,
        (unsigned)config->led.channel[LETHE_LED_GREEN].target_percent,
        (unsigned)config->led.channel[LETHE_LED_BLUE].target_percent,
        (unsigned)config->led.channel[LETHE_LED_EXTRA_1].target_percent,
        (unsigned)config->led.channel[LETHE_LED_EXTRA_2].target_percent);

    UART_Printf(
        uart,
        "Fans: lamp1=%u%% lamp2=%u%% PCB=%u%% terrarium=%u%%\r\n",
        (unsigned)config->fan.lamp1_percent,
        (unsigned)config->fan.lamp2_percent,
        (unsigned)config->fan.pcb_percent,
        (unsigned)config->fan.terrarium_percent);

    PrintTemperature(
        uart, "Lamp 1 target",
        config->temperature.lamp1_target_c10);

    PrintTemperature(
        uart, "Lamp 2 target",
        config->temperature.lamp2_target_c10);

    PrintTemperature(
        uart, "PCB target",
        config->temperature.pcb_target_c10);

    PrintTemperature(
        uart, "Terrarium target",
        config->temperature.terrarium_target_c10);

    PrintWaterSchedule(
        uart, "Waterfall", &config->water.waterfall);

    PrintWaterSchedule(
        uart, "Sprinklers", &config->water.sprinklers);

    PrintWaterSchedule(
        uart, "Mist", &config->water.mist);
}

HAL_StatusTypeDef Flash_Config_Report(UART_HandleTypeDef *uart)
{
    if (uart == NULL)
    {
        return HAL_ERROR;
    }

    if (!g_initialized ||
        !Flash_Config_IsValid(&g_default_config) ||
        !Flash_Config_IsValid(&g_user_config))
    {
        UART_Print(uart, "[FRAM] ERROR: no valid loaded configuration\r\n");
        return HAL_ERROR;
    }

    UART_Print(uart, "\r\n========== LETHE FRAM REPORT ==========\r\n");

    UART_Printf(
        uart,
        "Factory record: %s\r\n",
        g_default_message);

    PrintConfig(
        uart,
        "FACTORY DEFAULT CONFIG",
        &g_default_config);

    UART_Printf(
        uart,
        "\r\nUser record: %s\r\n",
        g_user_message);

    PrintConfig(
        uart,
        "CURRENT USER CONFIG",
        &g_user_config);

    UART_Print(uart, "\r\n========== END FRAM REPORT ==========\r\n");

    return HAL_OK;
}


/* -------------------------------------------------------------------------- */
/* Diagnostic test                                                            */
/* -------------------------------------------------------------------------- */

HAL_StatusTypeDef Flash_Config_TestAndReport(UART_HandleTypeDef *uart)
{
    FlashConfigData_t loaded;

    if (uart != NULL)
    {
        UART_Print(
            uart,
            "\r\n[STM32] FRAM diagnostic starting\r\n");
    }

    FRAM_Debug("[FRAM] Diagnostic test started");

    if (Flash_Config_Init() != HAL_OK)
    {
        if (uart != NULL)
        {
            UART_Print(
                uart,
                "[STM32] ERROR: FRAM initialization failed\r\n");
        }

        FRAM_Debug("[FRAM] Diagnostic failed during initialization");

        return HAL_ERROR;
    }

    if (Flash_Config_Load(&loaded) != HAL_OK)
    {
        if (uart != NULL)
        {
            UART_Print(
                uart,
                "[STM32] ERROR: configuration load failed\r\n");
        }

        FRAM_Debug("[FRAM] Diagnostic failed during load");

        return HAL_ERROR;
    }

    if (uart != NULL)
    {
        if (Flash_Config_Report(uart) != HAL_OK)
        {
            UART_Print(
                uart,
                "[STM32] ERROR: report generation failed\r\n");

            return HAL_ERROR;
        }
    }

    FRAM_Debug("[FRAM] Diagnostic completed successfully");

    return HAL_OK;
}


/* -------------------------------------------------------------------------- */
/* Voltage diagnostic helpers                                                 */
/* -------------------------------------------------------------------------- */

void Flash_Config_UpdateVoltage(
    FlashConfigData_t *config,
    uint32_t rail,
    uint16_t voltage_mv)
{
    if (config == NULL || rail >= LETHE_RAILS)
    {
        return;
    }

    config->voltage.last_voltage_mv[rail] = voltage_mv;
    config->voltage.fault[rail].last_voltage_mv = voltage_mv;
}

void Flash_Config_RecordVoltageFault(
    FlashConfigData_t *config,
    uint32_t rail,
    uint8_t fault_code,
    uint16_t voltage_mv)
{
    if (config == NULL || rail >= LETHE_RAILS)
    {
        return;
    }

    config->voltage.fault[rail].fault_active = 1U;
    config->voltage.fault[rail].fault_code = fault_code;
    config->voltage.fault[rail].last_voltage_mv = voltage_mv;
    config->voltage.fault[rail].fault_count++;

    config->voltage.last_voltage_mv[rail] = voltage_mv;
}

void Flash_Config_ClearVoltageFault(
    FlashConfigData_t *config,
    uint32_t rail)
{
    if (config == NULL || rail >= LETHE_RAILS)
    {
        return;
    }

    config->voltage.fault[rail].fault_active = 0U;
    config->voltage.fault[rail].fault_code = 0U;
}
