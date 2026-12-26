/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f4xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

void HAL_TIM_MspPostInit(TIM_HandleTypeDef *htim);

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define CS_Pin GPIO_PIN_2
#define CS_GPIO_Port GPIOE
#define NTC1_Pin GPIO_PIN_0
#define NTC1_GPIO_Port GPIOC
#define NTC2_Pin GPIO_PIN_1
#define NTC2_GPIO_Port GPIOC
#define NTC3_Pin GPIO_PIN_2
#define NTC3_GPIO_Port GPIOC
#define MONITOR_3V3_Pin GPIO_PIN_3
#define MONITOR_3V3_GPIO_Port GPIOC
#define MONITOR_5V_Pin GPIO_PIN_0
#define MONITOR_5V_GPIO_Port GPIOA
#define MONITOR__24V_Pin GPIO_PIN_1
#define MONITOR__24V_GPIO_Port GPIOA
#define FAN3_Pin GPIO_PIN_2
#define FAN3_GPIO_Port GPIOA
#define FAN4_Pin GPIO_PIN_3
#define FAN4_GPIO_Port GPIOA
#define MONITOR_24V_B_Pin GPIO_PIN_4
#define MONITOR_24V_B_GPIO_Port GPIOA
#define MONITOR_24V_C_Pin GPIO_PIN_6
#define MONITOR_24V_C_GPIO_Port GPIOA
#define MONITOR_24V_D_Pin GPIO_PIN_7
#define MONITOR_24V_D_GPIO_Port GPIOA
#define MONITOR_24V_E_Pin GPIO_PIN_4
#define MONITOR_24V_E_GPIO_Port GPIOC
#define MONITOR_24V_F_Pin GPIO_PIN_5
#define MONITOR_24V_F_GPIO_Port GPIOC
#define MONITOR_SPARE_Pin GPIO_PIN_0
#define MONITOR_SPARE_GPIO_Port GPIOB
#define EN_sprinklers_Pin GPIO_PIN_1
#define EN_sprinklers_GPIO_Port GPIOB
#define EN_MIST_Pin GPIO_PIN_2
#define EN_MIST_GPIO_Port GPIOB
#define BUTTON1_Pin GPIO_PIN_7
#define BUTTON1_GPIO_Port GPIOE
#define BUTTON2_Pin GPIO_PIN_8
#define BUTTON2_GPIO_Port GPIOE
#define BUTTON3_Pin GPIO_PIN_9
#define BUTTON3_GPIO_Port GPIOE
#define BUTTON4_Pin GPIO_PIN_10
#define BUTTON4_GPIO_Port GPIOE
#define BUTTON5_Pin GPIO_PIN_11
#define BUTTON5_GPIO_Port GPIOE
#define BUTTON6_Pin GPIO_PIN_12
#define BUTTON6_GPIO_Port GPIOE
#define BUTTON7_Pin GPIO_PIN_13
#define BUTTON7_GPIO_Port GPIOE
#define ENCODER_B_Pin GPIO_PIN_14
#define ENCODER_B_GPIO_Port GPIOE
#define ENCODER_A_Pin GPIO_PIN_15
#define ENCODER_A_GPIO_Port GPIOE
#define OLED_SCL_Pin GPIO_PIN_10
#define OLED_SCL_GPIO_Port GPIOB
#define EN_24V_A_Pin GPIO_PIN_12
#define EN_24V_A_GPIO_Port GPIOB
#define EN_24V_B_Pin GPIO_PIN_13
#define EN_24V_B_GPIO_Port GPIOB
#define EN_24V_C_Pin GPIO_PIN_14
#define EN_24V_C_GPIO_Port GPIOB
#define EN_24V_D_Pin GPIO_PIN_15
#define EN_24V_D_GPIO_Port GPIOB
#define EN_24V_E_Pin GPIO_PIN_8
#define EN_24V_E_GPIO_Port GPIOD
#define EN_12V_F_Pin GPIO_PIN_9
#define EN_12V_F_GPIO_Port GPIOD
#define LED_spare2_Pin GPIO_PIN_12
#define LED_spare2_GPIO_Port GPIOD
#define LED_spare1_Pin GPIO_PIN_13
#define LED_spare1_GPIO_Port GPIOD
#define LED_blue_Pin GPIO_PIN_14
#define LED_blue_GPIO_Port GPIOD
#define LED_green_Pin GPIO_PIN_15
#define LED_green_GPIO_Port GPIOD
#define LED_red_Pin GPIO_PIN_6
#define LED_red_GPIO_Port GPIOC
#define LED_white_Pin GPIO_PIN_7
#define LED_white_GPIO_Port GPIOC
#define SERVO2_Pin GPIO_PIN_8
#define SERVO2_GPIO_Port GPIOC
#define SERVO1_Pin GPIO_PIN_9
#define SERVO1_GPIO_Port GPIOC
#define B_Pin GPIO_PIN_8
#define B_GPIO_Port GPIOA
#define G_Pin GPIO_PIN_9
#define G_GPIO_Port GPIOA
#define R_Pin GPIO_PIN_10
#define R_GPIO_Port GPIOA
#define EN_24V_CON_A_Pin GPIO_PIN_12
#define EN_24V_CON_A_GPIO_Port GPIOA
#define SWDIO_Pin GPIO_PIN_13
#define SWDIO_GPIO_Port GPIOA
#define FAN1_Pin GPIO_PIN_15
#define FAN1_GPIO_Port GPIOA
#define EN_230V_Pin GPIO_PIN_10
#define EN_230V_GPIO_Port GPIOC
#define EN_5V_Pin GPIO_PIN_11
#define EN_5V_GPIO_Port GPIOC
#define EN_3V3_Pin GPIO_PIN_12
#define EN_3V3_GPIO_Port GPIOC
#define EN_waterfall_Pin GPIO_PIN_0
#define EN_waterfall_GPIO_Port GPIOD
#define EN_3V3_CON_A_Pin GPIO_PIN_1
#define EN_3V3_CON_A_GPIO_Port GPIOD
#define EN_3V3_CON_B_Pin GPIO_PIN_2
#define EN_3V3_CON_B_GPIO_Port GPIOD
#define EN_5V_CON_A_Pin GPIO_PIN_3
#define EN_5V_CON_A_GPIO_Port GPIOD
#define EN_5V_CON_B_Pin GPIO_PIN_4
#define EN_5V_CON_B_GPIO_Port GPIOD
#define FAN2_Pin GPIO_PIN_3
#define FAN2_GPIO_Port GPIOB
#define EN_24V_CON_B_Pin GPIO_PIN_6
#define EN_24V_CON_B_GPIO_Port GPIOB
#define SHT41_TERR_SDA_Pin GPIO_PIN_7
#define SHT41_TERR_SDA_GPIO_Port GPIOB
#define SHT41_TERR_SCL_Pin GPIO_PIN_8
#define SHT41_TERR_SCL_GPIO_Port GPIOB
#define OLED_SDA_Pin GPIO_PIN_9
#define OLED_SDA_GPIO_Port GPIOB
#define WATER_SENS1_Pin GPIO_PIN_0
#define WATER_SENS1_GPIO_Port GPIOE
#define WATER_SENS2_Pin GPIO_PIN_1
#define WATER_SENS2_GPIO_Port GPIOE

/* USER CODE BEGIN Private defines */
extern uint8_t LETHE_DEBUG_MODE; /* defined in main.c */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
