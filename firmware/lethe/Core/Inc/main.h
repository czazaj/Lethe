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
#define DEMO_button_Pin GPIO_PIN_2
#define DEMO_button_GPIO_Port GPIOE
#define EN_5V_Pin GPIO_PIN_3
#define EN_5V_GPIO_Port GPIOE
#define EN_24V_Pin GPIO_PIN_4
#define EN_24V_GPIO_Port GPIOE
#define ADC_spare2_Pin GPIO_PIN_0
#define ADC_spare2_GPIO_Port GPIOC
#define ADC_spare3_Pin GPIO_PIN_1
#define ADC_spare3_GPIO_Port GPIOC
#define ADC_spare4_Pin GPIO_PIN_2
#define ADC_spare4_GPIO_Port GPIOC
#define ADC_spare5_Pin GPIO_PIN_3
#define ADC_spare5_GPIO_Port GPIOC
#define LED_spare1_Pin GPIO_PIN_0
#define LED_spare1_GPIO_Port GPIOA
#define LED_NTC1_Pin GPIO_PIN_1
#define LED_NTC1_GPIO_Port GPIOA
#define LED_NTC2_Pin GPIO_PIN_2
#define LED_NTC2_GPIO_Port GPIOA
#define PCB_NTC_Pin GPIO_PIN_3
#define PCB_NTC_GPIO_Port GPIOA
#define USER_POT_Pin GPIO_PIN_4
#define USER_POT_GPIO_Port GPIOA
#define monitor_3V3_Pin GPIO_PIN_5
#define monitor_3V3_GPIO_Port GPIOA
#define monitor_5V_Pin GPIO_PIN_7
#define monitor_5V_GPIO_Port GPIOA
#define ADC_spare6_Pin GPIO_PIN_4
#define ADC_spare6_GPIO_Port GPIOC
#define monitor_24V_Pin GPIO_PIN_0
#define monitor_24V_GPIO_Port GPIOB
#define ADC_spare1_Pin GPIO_PIN_1
#define ADC_spare1_GPIO_Port GPIOB
#define LED_white_Pin GPIO_PIN_9
#define LED_white_GPIO_Port GPIOE
#define SHT41_PCB_SCL_Pin GPIO_PIN_10
#define SHT41_PCB_SCL_GPIO_Port GPIOB
#define BUTTON_back_Pin GPIO_PIN_14
#define BUTTON_back_GPIO_Port GPIOB
#define BUTTON_confirm_Pin GPIO_PIN_15
#define BUTTON_confirm_GPIO_Port GPIOB
#define BUTTON_left_Pin GPIO_PIN_8
#define BUTTON_left_GPIO_Port GPIOD
#define BUTTON_up_Pin GPIO_PIN_9
#define BUTTON_up_GPIO_Port GPIOD
#define BUTTON_right_Pin GPIO_PIN_10
#define BUTTON_right_GPIO_Port GPIOD
#define BUTTON_down_Pin GPIO_PIN_11
#define BUTTON_down_GPIO_Port GPIOD
#define LED_blue_Pin GPIO_PIN_12
#define LED_blue_GPIO_Port GPIOD
#define LED_spare2_Pin GPIO_PIN_6
#define LED_spare2_GPIO_Port GPIOC
#define OLED_SDA_Pin GPIO_PIN_9
#define OLED_SDA_GPIO_Port GPIOC
#define OLED_SCL_Pin GPIO_PIN_8
#define OLED_SCL_GPIO_Port GPIOA
#define LED_red_Pin GPIO_PIN_15
#define LED_red_GPIO_Port GPIOA
#define LED_green_Pin GPIO_PIN_4
#define LED_green_GPIO_Port GPIOB
#define SHT41_TERR_SCL_Pin GPIO_PIN_6
#define SHT41_TERR_SCL_GPIO_Port GPIOB
#define SHT41_TERR_SDA_Pin GPIO_PIN_7
#define SHT41_TERR_SDA_GPIO_Port GPIOB
#define SHT41_PCB_SDA_Pin GPIO_PIN_9
#define SHT41_PCB_SDA_GPIO_Port GPIOB

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
