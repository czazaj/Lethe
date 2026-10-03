#include "FRAM_config.h"
#include "stm32f4xx_hal.h"
#include <string.h>
#include <stddef.h>
/* ========================================================================= */
/* SPI                                                                       */
/* ========================================================================= */

static SPI_HandleTypeDef hspi1;

/* ========================================================================= */
/* Runtime configuration state                                               */
/* ========================================================================= */

static uint8_t  config_initialized = 0U;
static uint8_t  active_slot = 0U;
static uint32_t active_sequence = 0U;

/*
 * Runtime configuration.
 *
 * This is the configuration used by the rest of the application.
 * Flash_Config_GetData() returns a pointer to this structure.
 */
static FlashConfigData_t g_config;

/* ========================================================================= */
/* MB85RS64 commands                                                         */
/* ========================================================================= */

#define FRAM_CMD_WREN       0x06U
#define FRAM_CMD_WRDI       0x04U
#define FRAM_CMD_RDSR       0x05U
#define FRAM_CMD_WRSR       0x01U
#define FRAM_CMD_READ       0x03U
#define FRAM_CMD_WRITE      0x02U

#define FRAM_STATUS_WEL     0x02U

/* ========================================================================= */
/* GPIO initialization                                                       */
/* ========================================================================= */

static void FRAM_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* Enable GPIO clocks */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();

    /* --------------------------------------------------------------------- */
    /* FRAM CS - PE2                                                        */
    /* --------------------------------------------------------------------- */

    GPIO_InitStruct.Pin = FRAM_CS_Pin;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;

    HAL_GPIO_Init(
        FRAM_CS_GPIO_Port,
        &GPIO_InitStruct
    );

    HAL_GPIO_WritePin(
        FRAM_CS_GPIO_Port,
        FRAM_CS_Pin,
        GPIO_PIN_SET
    );

    /* --------------------------------------------------------------------- */
    /* FRAM power - PD2                                                     */
    /* --------------------------------------------------------------------- */

    GPIO_InitStruct.Pin = FRAM_POWER_Pin;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

    HAL_GPIO_Init(
        FRAM_POWER_GPIO_Port,
        &GPIO_InitStruct
    );

    HAL_GPIO_WritePin(
        FRAM_POWER_GPIO_Port,
        FRAM_POWER_Pin,
        GPIO_PIN_SET
    );

    /* --------------------------------------------------------------------- */
    /* SPI1 pins                                                             */
    /*                                                                       */
    /* PA5 = SPI1_SCK                                                        */
    /* PB5 = SPI1_MOSI                                                       */
    /* PB4 = SPI1_MISO                                                       */
    /* --------------------------------------------------------------------- */

    GPIO_InitStruct.Pin = GPIO_PIN_5;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF5_SPI1;

    HAL_GPIO_Init(
        GPIOA,
        &GPIO_InitStruct
    );

    GPIO_InitStruct.Pin = GPIO_PIN_4 | GPIO_PIN_5;

    HAL_GPIO_Init(
        GPIOB,
        &GPIO_InitStruct
    );
}

/* ========================================================================= */
/* SPI1 initialization                                                       */
/* ========================================================================= */

static void FRAM_SPI1_Init(void)
{
    __HAL_RCC_SPI1_CLK_ENABLE();

    hspi1.Instance = SPI1;

    /*
     * MB85RS64:
     *
     * SPI mode 0
     * CPOL = 0
     * CPHA = 0
     */

    hspi1.Init.Mode = SPI_MODE_MASTER;
    hspi1.Init.Direction = SPI_DIRECTION_2LINES;
    hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
    hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
    hspi1.Init.NSS = SPI_NSS_SOFT;

    /*
     * Conservative SPI clock.
     */
    hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;

    hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
    hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
    hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    hspi1.Init.CRCPolynomial = 7U;

    if (HAL_SPI_Init(&hspi1) != HAL_OK)
    {
        config_initialized = 0U;
        return;
    }

    config_initialized = 1U;
}

/* ========================================================================= */
/* CS control                                                                */
/* ========================================================================= */

static void FRAM_CS_Low(void)
{
    HAL_GPIO_WritePin(
        FRAM_CS_GPIO_Port,
        FRAM_CS_Pin,
        GPIO_PIN_RESET
    );
}

static void FRAM_CS_High(void)
{
    HAL_GPIO_WritePin(
        FRAM_CS_GPIO_Port,
        FRAM_CS_Pin,
        GPIO_PIN_SET
    );
}

/* ========================================================================= */
/* SPI transfer                                                              */
/* ========================================================================= */

static uint8_t FRAM_SPI_Transfer(uint8_t data)
{
    uint8_t rx = 0U;

    if (HAL_SPI_TransmitReceive(
            &hspi1,
            &data,
            &rx,
            1U,
            HAL_MAX_DELAY) != HAL_OK)
    {
        return 0U;
    }

    return rx;
}

/* ========================================================================= */
/* Status register                                                           */
/* ========================================================================= */

static uint8_t FRAM_ReadStatus(void)
{
    uint8_t status;

    FRAM_CS_Low();

    FRAM_SPI_Transfer(FRAM_CMD_RDSR);

    status = FRAM_SPI_Transfer(0xFFU);

    FRAM_CS_High();

    return status;
}

/* ========================================================================= */
/* Write enable                                                              */
/* ========================================================================= */

static HAL_StatusTypeDef FRAM_WriteEnable(void)
{
    FRAM_CS_Low();

    FRAM_SPI_Transfer(FRAM_CMD_WREN);

    FRAM_CS_High();

    if ((FRAM_ReadStatus() & FRAM_STATUS_WEL) == 0U)
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}

/* ========================================================================= */
/* Read                                                                      */
/* ========================================================================= */

HAL_StatusTypeDef FRAM_Read(
    uint16_t address,
    uint8_t *data,
    uint16_t length)
{
    uint8_t command;
    uint8_t address_bytes[2];

    if (data == NULL)
    {
        return HAL_ERROR;
    }

    if (length == 0U)
    {
        return HAL_OK;
    }

    /*
     * Check the complete address range.
     *
     * Do NOT cast address to a pointer.
     *
     * address + length must remain inside the 8192-byte FRAM.
     */
    if (((uint32_t)address + (uint32_t)length) > FRAM_SIZE_BYTES)
    {
        return HAL_ERROR;
    }

    command = FRAM_CMD_READ;

    FRAM_CS_Low();

    /* READ command */
    if (HAL_SPI_Transmit(
            &hspi1,
            &command,
            1U,
            HAL_MAX_DELAY) != HAL_OK)
    {
        FRAM_CS_High();
        return HAL_ERROR;
    }

    /* 16-bit address */
    address_bytes[0] = (uint8_t)(address >> 8U);
    address_bytes[1] = (uint8_t)(address & 0xFFU);

    if (HAL_SPI_Transmit(
            &hspi1,
            address_bytes,
            2U,
            HAL_MAX_DELAY) != HAL_OK)
    {
        FRAM_CS_High();
        return HAL_ERROR;
    }

    /* Read data */
    if (HAL_SPI_Receive(
            &hspi1,
            data,
            length,
            HAL_MAX_DELAY) != HAL_OK)
    {
        FRAM_CS_High();
        return HAL_ERROR;
    }

    FRAM_CS_High();

    return HAL_OK;
}

/* ========================================================================= */
/* Write                                                                     */
/* ========================================================================= */

HAL_StatusTypeDef FRAM_Write(
    uint16_t address,
    const uint8_t *data,
    uint16_t length)
{
    uint8_t command;
    uint8_t address_bytes[2];

    if (data == NULL)
    {
        return HAL_ERROR;
    }

    if (length == 0U)
    {
        return HAL_OK;
    }

    /*
     * Check the complete address range.
     */
    if (((uint32_t)address + (uint32_t)length) > FRAM_SIZE_BYTES)
    {
        return HAL_ERROR;
    }

    /* Set WEL */
    if (FRAM_WriteEnable() != HAL_OK)
    {
        return HAL_ERROR;
    }

    command = FRAM_CMD_WRITE;

    address_bytes[0] = (uint8_t)(address >> 8U);
    address_bytes[1] = (uint8_t)(address & 0xFFU);

    FRAM_CS_Low();

    /* WRITE command */
    if (HAL_SPI_Transmit(
            &hspi1,
            &command,
            1U,
            HAL_MAX_DELAY) != HAL_OK)
    {
        FRAM_CS_High();
        return HAL_ERROR;
    }

    /* Address */
    if (HAL_SPI_Transmit(
            &hspi1,
            address_bytes,
            2U,
            HAL_MAX_DELAY) != HAL_OK)
    {
        FRAM_CS_High();
        return HAL_ERROR;
    }

    /* Data */
    if (HAL_SPI_Transmit(
            &hspi1,
            (uint8_t *)data,
            length,
            HAL_MAX_DELAY) != HAL_OK)
    {
        FRAM_CS_High();
        return HAL_ERROR;
    }

    FRAM_CS_High();

    /*
     * FRAM does not require an EEPROM-style write-cycle delay.
     */

    return HAL_OK;
}

/* ========================================================================= */
/* CRC32                                                                      */
/* ========================================================================= */

uint32_t Flash_Config_CRC32(
    const uint8_t *data,
    uint32_t length)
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
            if (crc & 1U)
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

/* ========================================================================= */
/* Slot CRC                                                                  */
/* ========================================================================= */

/*
 * CRC covers:
 *
 *     magic
 *     version
 *     sequence
 *     data
 *
 * It intentionally excludes:
 *
 *     valid
 *     reserved
 *     crc
 */

static uint32_t Flash_Config_SlotCRC(
    const FlashConfigSlot_t *slot)
{
    if (slot == NULL)
    {
        return 0U;
    }

    return Flash_Config_CRC32(
        (const uint8_t *)slot,
        offsetof(FlashConfigSlot_t, valid)
    );
}

/* ========================================================================= */
/* Defaults                                                                  */
/* ========================================================================= */

void Flash_Config_SetDefaults(
    FlashConfigData_t *config)
{
    if (config == NULL)
    {
        return;
    }

    memset(
        config,
        0,
        sizeof(FlashConfigData_t)
    );

    /* --------------------------------------------------------------------- */
    /* SYSTEM                                                                */
    /* --------------------------------------------------------------------- */

    config->system.config_version =
        FRAM_CONFIG_VERSION;

    /* --------------------------------------------------------------------- */
    /* LED                                                                   */
    /* --------------------------------------------------------------------- */

    for (uint8_t i = 0U;
         i < LETHE_MAX_LED_CHANNELS;
         i++)
    {
        config->led.channel[i].enabled = 0U;
        config->led.channel[i].target_percent = 0U;

        config->led.channel[i].rise_start_minute = 0U;
        config->led.channel[i].rise_duration_minutes = 30U;

        config->led.channel[i].fall_start_minute = 0U;
        config->led.channel[i].fall_duration_minutes = 30U;
    }

    /* --------------------------------------------------------------------- */
    /* WATER                                                                 */
    /* --------------------------------------------------------------------- */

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

    /* --------------------------------------------------------------------- */
    /* TEMPERATURE                                                            */
    /* --------------------------------------------------------------------- */

    config->temperature.lamp1_target_c10 = 250;
    config->temperature.lamp2_target_c10 = 250;
    config->temperature.pcb_target_c10 = 350;
    config->temperature.terrarium_target_c10 = 240;

    /* --------------------------------------------------------------------- */
    /* VOLTAGE                                                               */
    /* --------------------------------------------------------------------- */

    memset(
        &config->voltage,
        0,
        sizeof(config->voltage)
    );
}

/* ========================================================================= */
/* Configuration validation                                                  */
/* ========================================================================= */

uint8_t Flash_Config_IsValid(
    const FlashConfigData_t *config)
{
    if (config == NULL)
    {
        return 0U;
    }

    /* --------------------------------------------------------------------- */
    /* System                                                                 */
    /* --------------------------------------------------------------------- */

    if (config->system.config_version != FRAM_CONFIG_VERSION)
    {
        return 0U;
    }

    /* --------------------------------------------------------------------- */
    /* LED                                                                     */
    /* --------------------------------------------------------------------- */

    for (uint8_t i = 0U;
         i < LETHE_MAX_LED_CHANNELS;
         i++)
    {
        const FlashConfig_LED_Channel_t *led =
            &config->led.channel[i];

        if (led->target_percent > 100U)
        {
            return 0U;
        }

        if (led->rise_start_minute >= 1440U)
        {
            return 0U;
        }

        if (led->fall_start_minute >= 1440U)
        {
            return 0U;
        }

        if (led->rise_duration_minutes > 1440U)
        {
            return 0U;
        }

        if (led->fall_duration_minutes > 1440U)
        {
            return 0U;
        }
    }

    /* --------------------------------------------------------------------- */
    /* Sprinkler PWM                                                          */
    /* --------------------------------------------------------------------- */

    if (config->water.sprinklers_pwm > 100U)
    {
        return 0U;
    }

    /* --------------------------------------------------------------------- */
    /* Water schedules                                                        */
    /* --------------------------------------------------------------------- */

    if (config->water.sprinklers.start_minute >= 1440U)
    {
        return 0U;
    }

    if (config->water.sprinklers.stop_minute >= 1440U)
    {
        return 0U;
    }

    if (config->water.waterfall.start_minute >= 1440U)
    {
        return 0U;
    }

    if (config->water.waterfall.stop_minute >= 1440U)
    {
        return 0U;
    }

    if (config->water.mist.start_minute >= 1440U)
    {
        return 0U;
    }

    if (config->water.mist.stop_minute >= 1440U)
    {
        return 0U;
    }

    /* --------------------------------------------------------------------- */
    /* Temperature                                                            */
    /* --------------------------------------------------------------------- */

    if (config->temperature.lamp1_target_c10 < -400 ||
        config->temperature.lamp1_target_c10 > 1000)
    {
        return 0U;
    }

    if (config->temperature.lamp2_target_c10 < -400 ||
        config->temperature.lamp2_target_c10 > 1000)
    {
        return 0U;
    }

    if (config->temperature.pcb_target_c10 < -400 ||
        config->temperature.pcb_target_c10 > 1000)
    {
        return 0U;
    }

    if (config->temperature.terrarium_target_c10 < -400 ||
        config->temperature.terrarium_target_c10 > 1000)
    {
        return 0U;
    }

    return 1U;
}

/* ========================================================================= */
/* Slot validation                                                           */
/* ========================================================================= */

static uint8_t Flash_Config_ReadSlot(
    uint16_t address,
    FlashConfigSlot_t *slot)
{
    uint32_t calculated_crc;

    if (slot == NULL)
    {
        return 0U;
    }

    if (FRAM_Read(
            address,
            (uint8_t *)slot,
            sizeof(FlashConfigSlot_t)) != HAL_OK)
    {
        return 0U;
    }

    /* Valid marker */
    if (slot->valid != FRAM_CONFIG_VALID_MARKER)
    {
        return 0U;
    }

    /* Magic */
    if (slot->magic != FRAM_CONFIG_MAGIC)
    {
        return 0U;
    }

    /* Version */
    if (slot->version != FRAM_CONFIG_VERSION)
    {
        return 0U;
    }

    /* Configuration contents */
    if (!Flash_Config_IsValid(&slot->data))
    {
        return 0U;
    }

    /* CRC */
    calculated_crc = Flash_Config_SlotCRC(slot);

    if (calculated_crc != slot->crc)
    {
        return 0U;
    }

    return 1U;
}

/* ========================================================================= */
/* Write slot                                                                */
/* ========================================================================= */

static HAL_StatusTypeDef Flash_Config_WriteSlot(
    uint16_t address,
    const FlashConfigData_t *config,
    uint32_t sequence)
{
    FlashConfigSlot_t slot;
    FlashConfigSlot_t verify;

    if (config == NULL)
    {
        return HAL_ERROR;
    }

    memset(
        &slot,
        0,
        sizeof(slot)
    );

    slot.magic = FRAM_CONFIG_MAGIC;
    slot.version = FRAM_CONFIG_VERSION;
    slot.sequence = sequence;

    memcpy(
        &slot.data,
        config,
        sizeof(FlashConfigData_t)
    );

    /*
     * Keep the slot invalid until the complete write and verification
     * have succeeded.
     */
    slot.valid = 0U;

    memset(
        slot.reserved,
        0,
        sizeof(slot.reserved)
    );

    /*
     * CRC covers everything before 'valid'.
     */
    slot.crc = Flash_Config_SlotCRC(&slot);

    /* --------------------------------------------------------------------- */
    /* Write complete invalid slot                                            */
    /* --------------------------------------------------------------------- */

    if (FRAM_Write(
            address,
            (const uint8_t *)&slot,
            sizeof(FlashConfigSlot_t)) != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* --------------------------------------------------------------------- */
    /* Read back                                                               */
    /* --------------------------------------------------------------------- */

    memset(
        &verify,
        0,
        sizeof(verify)
    );

    if (FRAM_Read(
            address,
            (uint8_t *)&verify,
            sizeof(FlashConfigSlot_t)) != HAL_OK)
    {
        return HAL_ERROR;
    }

    /*
     * At this stage both valid bytes should be zero.
     */
    if (memcmp(
            &slot,
            &verify,
            sizeof(FlashConfigSlot_t)) != 0)
    {
        return HAL_ERROR;
    }

    /* --------------------------------------------------------------------- */
    /* Mark slot valid                                                        */
    /* --------------------------------------------------------------------- */

    {
        uint8_t valid = FRAM_CONFIG_VALID_MARKER;

        if (FRAM_Write(
                address + offsetof(FlashConfigSlot_t, valid),
                &valid,
                1U) != HAL_OK)
        {
            return HAL_ERROR;
        }
    }

    /* --------------------------------------------------------------------- */
    /* Final verification                                                     */
    /* --------------------------------------------------------------------- */

    memset(
        &verify,
        0,
        sizeof(verify)
    );

    if (!Flash_Config_ReadSlot(
            address,
            &verify))
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}

/* ========================================================================= */
/* Initialization                                                            */
/* ========================================================================= */

HAL_StatusTypeDef Flash_Config_Init(void)
{
    FRAM_GPIO_Init();

    /*
     * FRAM power is enabled by FRAM_GPIO_Init().
     */
    HAL_Delay(2U);

    FRAM_SPI1_Init();

    if (config_initialized == 0U)
    {
        return HAL_ERROR;
    }

    /*
     * Load the persistent configuration into RAM.
     *
     * If neither FRAM slot is valid, Flash_Config_Load() creates
     * a default configuration and saves it.
     */
    if (Flash_Config_Load(&g_config) != HAL_OK)
    {
        config_initialized = 0U;
        return HAL_ERROR;
    }

    return HAL_OK;
}

/* ========================================================================= */
/* Get current configuration                                                 */
/* ========================================================================= */

FlashConfigData_t *Flash_Config_GetData(void)
{
    return &g_config;
}

/* ========================================================================= */
/* Load configuration                                                        */
/* ========================================================================= */

HAL_StatusTypeDef Flash_Config_Load(
    FlashConfigData_t *config)
{
    FlashConfigSlot_t slot_a;
    FlashConfigSlot_t slot_b;

    uint8_t valid_a;
    uint8_t valid_b;

    if (config == NULL)
    {
        return HAL_ERROR;
    }

    /*
     * Start with defaults.
     *
     * This also makes sure the structure is deterministic if both
     * FRAM slots are invalid.
     */
    Flash_Config_SetDefaults(config);

    if (!config_initialized)
    {
        return HAL_ERROR;
    }

    memset(
        &slot_a,
        0,
        sizeof(slot_a)
    );

    memset(
        &slot_b,
        0,
        sizeof(slot_b)
    );

    valid_a = Flash_Config_ReadSlot(
        FRAM_CONFIG_SLOT_A,
        &slot_a
    );

    valid_b = Flash_Config_ReadSlot(
        FRAM_CONFIG_SLOT_B,
        &slot_b
    );

    /* --------------------------------------------------------------------- */
    /* Neither slot valid                                                     */
    /* --------------------------------------------------------------------- */

    if (!valid_a && !valid_b)
    {
        /*
         * Pretend slot B is active so Save() writes to slot A.
         */
        active_slot = 1U;
        active_sequence = 0U;

        if (Flash_Config_Save(config) != HAL_OK)
        {
            return HAL_ERROR;
        }

        return HAL_OK;
    }

    /* --------------------------------------------------------------------- */
    /* Only A valid                                                           */
    /* --------------------------------------------------------------------- */

    if (valid_a && !valid_b)
    {
        memcpy(
            config,
            &slot_a.data,
            sizeof(FlashConfigData_t)
        );

        active_slot = 0U;
        active_sequence = slot_a.sequence;

        return HAL_OK;
    }

    /* --------------------------------------------------------------------- */
    /* Only B valid                                                           */
    /* --------------------------------------------------------------------- */

    if (!valid_a && valid_b)
    {
        memcpy(
            config,
            &slot_b.data,
            sizeof(FlashConfigData_t)
        );

        active_slot = 1U;
        active_sequence = slot_b.sequence;

        return HAL_OK;
    }

    /* --------------------------------------------------------------------- */
    /* Both valid                                                             */
    /* --------------------------------------------------------------------- */

    if (slot_a.sequence > slot_b.sequence)
    {
        memcpy(
            config,
            &slot_a.data,
            sizeof(FlashConfigData_t)
        );

        active_slot = 0U;
        active_sequence = slot_a.sequence;
    }
    else
    {
        memcpy(
            config,
            &slot_b.data,
            sizeof(FlashConfigData_t)
        );

        active_slot = 1U;
        active_sequence = slot_b.sequence;
    }

    return HAL_OK;
}

/* ========================================================================= */
/* Save configuration                                                        */
/* ========================================================================= */

HAL_StatusTypeDef Flash_Config_Save(
    const FlashConfigData_t *config)
{
    FlashConfigData_t copy;

    uint16_t destination;
    uint32_t new_sequence;

    if (!config_initialized)
    {
        return HAL_ERROR;
    }

    if (config == NULL)
    {
        return HAL_ERROR;
    }

    if (!Flash_Config_IsValid(config))
    {
        return HAL_ERROR;
    }

    /*
     * Make a local copy so the source cannot be modified during
     * the save operation.
     */
    memcpy(
        &copy,
        config,
        sizeof(copy)
    );

    /* --------------------------------------------------------------------- */
    /* Select inactive slot                                                   */
    /* --------------------------------------------------------------------- */

    if (active_slot == 0U)
    {
        destination = FRAM_CONFIG_SLOT_B;
    }
    else
    {
        destination = FRAM_CONFIG_SLOT_A;
    }

    /* --------------------------------------------------------------------- */
    /* Generate sequence number                                               */
    /* --------------------------------------------------------------------- */

    new_sequence = active_sequence + 1U;

    if (new_sequence == 0U)
    {
        new_sequence = 1U;
    }

    /* --------------------------------------------------------------------- */
    /* Write and verify                                                       */
    /* --------------------------------------------------------------------- */

    if (Flash_Config_WriteSlot(
            destination,
            &copy,
            new_sequence) != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* --------------------------------------------------------------------- */
    /* Update RAM state only after successful save                            */
    /* --------------------------------------------------------------------- */

    if (destination == FRAM_CONFIG_SLOT_A)
    {
        active_slot = 0U;
    }
    else
    {
        active_slot = 1U;
    }

    active_sequence = new_sequence;

    return HAL_OK;
}

/* ========================================================================= */
/* Persistent voltage information                                             */
/* ========================================================================= */

void Flash_Config_UpdateVoltage(
    FlashConfigData_t *config,
    Voltage_Rail_t rail,
    uint16_t voltage_mv)
{
    if (config == NULL)
    {
        return;
    }

    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        return;
    }

    config->voltage.last_voltage_mv[rail] =
        voltage_mv;

    config->voltage.fault[rail].last_voltage_mv =
        voltage_mv;
}

/* ========================================================================= */
/* Record voltage fault                                                       */
/* ========================================================================= */

void Flash_Config_RecordVoltageFault(
    FlashConfigData_t *config,
    Voltage_Rail_t rail,
    uint8_t fault_code,
    uint16_t voltage_mv)
{
    FlashConfig_VoltageFault_t *fault;

    if (config == NULL)
    {
        return;
    }

    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        return;
    }

    fault = &config->voltage.fault[rail];

    fault->fault_active = 1U;
    fault->fault_code = fault_code;
    fault->last_voltage_mv = voltage_mv;
    fault->fault_count++;

    config->voltage.last_voltage_mv[rail] =
        voltage_mv;
}

/* ========================================================================= */
/* Clear voltage fault                                                        */
/* ========================================================================= */

void Flash_Config_ClearVoltageFault(
    FlashConfigData_t *config,
    Voltage_Rail_t rail)
{
    if (config == NULL)
    {
        return;
    }

    if (rail >= VOLTAGE_RAIL_COUNT)
    {
        return;
    }

    /*
     * Clear only the current fault.
     *
     * Historical fault count remains.
     */
    config->voltage.fault[rail].fault_active = 0U;
    config->voltage.fault[rail].fault_code = 0U;
}

/* ========================================================================= */
/* Diagnostic FRAM test                                                      */
/* ========================================================================= */

HAL_StatusTypeDef FRAM_Test(void)
{
    uint8_t write_data[16];
    uint8_t read_data[16];

    /*
     * Configuration slots:
     *
     * Slot A: 0x0000 - 0x01FF
     * Slot B: 0x0200 - 0x03FF
     *
     * 0x0400 is therefore outside both configuration slots.
     */
    const uint16_t test_address = 0x0400U;

    for (uint8_t i = 0U;
         i < sizeof(write_data);
         i++)
    {
        write_data[i] =
            (uint8_t)(0xA0U + i);
    }

    /* Write */
    if (FRAM_Write(
            test_address,
            write_data,
            sizeof(write_data)) != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* Read */
    memset(
        read_data,
        0,
        sizeof(read_data)
    );

    if (FRAM_Read(
            test_address,
            read_data,
            sizeof(read_data)) != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* Compare */
    if (memcmp(
            write_data,
            read_data,
            sizeof(write_data)) != 0)
    {
        return HAL_ERROR;
    }

    return HAL_OK;
}
