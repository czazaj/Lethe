#ifndef FLASH_CONFIG_H
#define FLASH_CONFIG_H

#include "main.h"
#include <stdint.h>

/*
 * STM32F413VG:
 * Sector 11: 0x080E0000 - 0x080FFFFF
 */
#define FLASH_CONFIG_ADDRESS    0x080E0000UL
#define FLASH_CONFIG_SIGNATURE  0x4C455448UL    /* "LETH" */

/* Default PWM values */
#define FLASH_DEFAULT_PWM_WHITE  50U
#define FLASH_DEFAULT_PWM_RED    50U
#define FLASH_DEFAULT_PWM_GREEN  50U
#define FLASH_DEFAULT_PWM_BLUE   50U


typedef struct
{
    uint32_t signature;

    uint8_t pwm_white;
    uint8_t pwm_red;
    uint8_t pwm_green;
    uint8_t pwm_blue;

    uint32_t crc;

} FlashConfig_t;


/*
 * Load configuration from internal Flash.
 *
 * If the Flash does not contain a valid configuration,
 * default values are loaded into config.
 *
 * This function is synchronous.
 */
void Flash_Config_Load(FlashConfig_t *config);


/*
 * Save configuration to internal Flash.
 *
 * The entire Sector 11 is erased before writing.
 *
 * This function is synchronous and should only be called
 * occasionally, for example when the user confirms new
 * PWM settings.
 */
HAL_StatusTypeDef Flash_Config_Save(const FlashConfig_t *config);

#endif /* FLASH_CONFIG_H */
