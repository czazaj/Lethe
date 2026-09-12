#include "Flash_config.h"

#include <string.h>


/* ---------------------------------------------------------
 * Internal helper: calculate simple CRC/checksum
 * --------------------------------------------------------- */

static uint32_t Flash_Config_CalculateCRC(const FlashConfig_t *config)
{
    uint32_t crc = 0;

    crc ^= config->signature;
    crc ^= config->pwm_white;
    crc ^= ((uint32_t)config->pwm_red   << 8);
    crc ^= ((uint32_t)config->pwm_green << 16);
    crc ^= ((uint32_t)config->pwm_blue  << 24);

    return crc;
}


/* ---------------------------------------------------------
 * Load configuration
 * --------------------------------------------------------- */

void Flash_Config_Load(FlashConfig_t *config)
{
    const FlashConfig_t *flash_config;

    if (config == NULL)
    {
        return;
    }

    flash_config = (const FlashConfig_t *)FLASH_CONFIG_ADDRESS;


    /*
     * Check signature first.
     */

    if (flash_config->signature != FLASH_CONFIG_SIGNATURE)
    {
        config->signature = FLASH_CONFIG_SIGNATURE;

        config->pwm_white = FLASH_DEFAULT_PWM_WHITE;
        config->pwm_red   = FLASH_DEFAULT_PWM_RED;
        config->pwm_green = FLASH_DEFAULT_PWM_GREEN;
        config->pwm_blue  = FLASH_DEFAULT_PWM_BLUE;

        config->crc = Flash_Config_CalculateCRC(config);

        return;
    }


    /*
     * Check CRC.
     */

    if (flash_config->crc != Flash_Config_CalculateCRC(flash_config))
    {
        config->signature = FLASH_CONFIG_SIGNATURE;

        config->pwm_white = FLASH_DEFAULT_PWM_WHITE;
        config->pwm_red   = FLASH_DEFAULT_PWM_RED;
        config->pwm_green = FLASH_DEFAULT_PWM_GREEN;
        config->pwm_blue  = FLASH_DEFAULT_PWM_BLUE;

        config->crc = Flash_Config_CalculateCRC(config);

        return;
    }


    /*
     * Configuration is valid.
     */

    memcpy(config, flash_config, sizeof(FlashConfig_t));
}


/* ---------------------------------------------------------
 * Save configuration
 * --------------------------------------------------------- */

HAL_StatusTypeDef Flash_Config_Save(const FlashConfig_t *config)
{
    FLASH_EraseInitTypeDef erase_init;

    uint32_t sector_error = 0;
    uint32_t address;
    uint32_t data;
    uint32_t i;

    FlashConfig_t temp_config;


    if (config == NULL)
    {
        return HAL_ERROR;
    }


    /*
     * Copy configuration locally so we can modify it
     * without changing the caller's configuration.
     */

    memcpy(&temp_config, config, sizeof(FlashConfig_t));


    /*
     * Always use the correct signature.
     */

    temp_config.signature = FLASH_CONFIG_SIGNATURE;


    /*
     * Make sure PWM values cannot exceed 100%.
     */

    if (temp_config.pwm_white > 100U)
        temp_config.pwm_white = 100U;

    if (temp_config.pwm_red > 100U)
        temp_config.pwm_red = 100U;

    if (temp_config.pwm_green > 100U)
        temp_config.pwm_green = 100U;

    if (temp_config.pwm_blue > 100U)
        temp_config.pwm_blue = 100U;


    /*
     * Calculate CRC after all values have been finalized.
     */

    temp_config.crc = Flash_Config_CalculateCRC(&temp_config);


    /* -----------------------------------------------------
     * Unlock Flash
     * ----------------------------------------------------- */

    HAL_FLASH_Unlock();


    /* -----------------------------------------------------
     * Erase Sector 11
     * ----------------------------------------------------- */

    erase_init.TypeErase    = FLASH_TYPEERASE_SECTORS;
    erase_init.Sector       = FLASH_SECTOR_11;
    erase_init.NbSectors    = 1;
    erase_init.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    if (HAL_FLASHEx_Erase(&erase_init, &sector_error) != HAL_OK)
    {
        HAL_FLASH_Lock();

        return HAL_ERROR;
    }


    /* -----------------------------------------------------
     * Program configuration
     *
     * STM32F413 uses 32-bit Flash programming here.
     * Write the structure word-by-word.
     * ----------------------------------------------------- */

    address = FLASH_CONFIG_ADDRESS;

    for (i = 0; i < sizeof(FlashConfig_t); i += 4U)
    {
        memcpy(
            &data,
            ((uint8_t *)&temp_config) + i,
            sizeof(uint32_t)
        );

        if (HAL_FLASH_Program(
                FLASH_TYPEPROGRAM_WORD,
                address,
                data) != HAL_OK)
        {
            HAL_FLASH_Lock();

            return HAL_ERROR;
        }

        address += 4U;
    }


    /* -----------------------------------------------------
     * Lock Flash again
     * ----------------------------------------------------- */

    HAL_FLASH_Lock();

    return HAL_OK;
}
