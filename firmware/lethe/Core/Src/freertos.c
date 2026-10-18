/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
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

/* Includes ------------------------------------------------------------------*/
#include <FreeRTOS.h>
#include "task.h"
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

#include "cmsis_os.h"
#include "f3rtos.h"
#include "esp32.h"
#include "FRAM_config.h"
#include "Voltage_controller.h"
#include "LED_controller.h"
#include "Temperature_controller.h"
#include "Water_controller.h"
#include "Interface.h"
#include "Debug.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
extern UART_HandleTypeDef huart4;

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */

/* USER CODE END Variables */

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* USER CODE END FunctionPrototypes */

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/*
 * Task functions are private to this file.
 * Task attributes and task creation are also managed here.
 */

/* --------------------------------------------------------------------------
 * Task attributes
 * -------------------------------------------------------------------------- */

static const osThreadAttr_t esp32Task_attributes = {
    .name       = "ESP32Task",
    .stack_size = 1024U * 4U,
    .priority   = osPriorityNormal
};

static const osThreadAttr_t voltageTask_attributes = {
    .name       = "VoltageTask",
    .stack_size = 1024U * 4U,
    .priority   = osPriorityNormal
};

static const osThreadAttr_t interfaceTask_attributes = {
    .name       = "InterfaceTask",
    .stack_size = 1024U * 2U,
    .priority   = osPriorityNormal
};

static const osThreadAttr_t framReportTask_attributes = {
    .name       = "FRAMReport",
    .stack_size = 1024U * 2U,
    .priority   = osPriorityLow
};

/*
 * These tasks are available for later use when their controllers
 * are initialized and ready.
 */
static const osThreadAttr_t ledTask_attributes = {
    .name       = "LEDTask",
    .stack_size = 1024U * 4U,
    .priority   = osPriorityNormal
};

static const osThreadAttr_t temperatureTask_attributes = {
    .name       = "TemperatureTask",
    .stack_size = 1024U * 4U,
    .priority   = osPriorityNormal
};

static const osThreadAttr_t waterTask_attributes = {
    .name       = "WaterTask",
    .stack_size = 1024U * 4U,
    .priority   = osPriorityNormal
};

/* --------------------------------------------------------------------------
 * Task function prototypes
 * -------------------------------------------------------------------------- */

static void StartESP32Task(void *argument);
static void StartVoltageTask(void *argument);
static void StartInterfaceTask(void *argument);
static void StartFRAMReportTask(void *argument);

/* Available when the corresponding controllers are enabled. */
static void StartLEDTask(void *argument);
static void StartTemperatureTask(void *argument);
static void StartWaterTask(void *argument);

/* --------------------------------------------------------------------------
 * Task implementations
 * -------------------------------------------------------------------------- */

static void StartESP32Task(void *argument)
{
    (void)argument;
	Debug_Printf("[RTOS] ESP32 task started\r\n");
    for (;;)
    {
        ESP32_Update();

        /* Process received UART data regularly. */
        osDelay(10U);
    }
}

static void StartVoltageTask(void *argument)
{
    (void)argument;
    Debug_Printf("[RTOS] Voltage task started\r\n");
    for (;;)
    {
        Voltage_Controller_Update();

        osDelay(10U);
    }
}

static void StartInterfaceTask(void *argument)
{
    (void)argument;
    Debug_Printf("[RTOS] Interface task started\r\n");
    for (;;)
    {
        Interface_Update();

        osDelay(10U);
    }
}

static void StartFRAMReportTask(void *argument)
{
    (void)argument;
    Debug_Printf("[RTOS] LED task started\r\n");
    for (;;)
    {
        /*
         * Report the current FRAM configuration.
         * FRAM_Config_Init() and Flash_Config_Load() must have
         * completed before this task starts.
         */
        (void)Flash_Config_Report(&huart4);

        osDelay(10000U);
    }
}

/* --------------------------------------------------------------------------
 * Optional controller tasks
 * -------------------------------------------------------------------------- */

static void StartLEDTask(void *argument)
{
    (void)argument;
    Debug_Printf("[RTOS] Temperature task started\r\n");
    for (;;)
    {
        LED_Update();
        osDelay(10U);
    }
}

static void StartTemperatureTask(void *argument)
{
    (void)argument;
    Debug_Printf("[RTOS] Water task started\r\n");
    for (;;)
    {
        Temperature_Controller_Update();
        osDelay(1000U);
    }
}

static void StartWaterTask(void *argument)
{
    (void)argument;

    for (;;)
    {
        Water_Controller_Update();
        osDelay(500U);
    }
}

/* --------------------------------------------------------------------------
 * Application task creation
 * -------------------------------------------------------------------------- */

void Lethe_FreeRTOS_Init(void)
{
    if (osThreadNew(StartESP32Task,
                    NULL,
                    &esp32Task_attributes) == NULL)
    {
        Error_Handler();
    }

    if (osThreadNew(StartVoltageTask,
                    NULL,
                    &voltageTask_attributes) == NULL)
    {
        Error_Handler();
    }

    if (osThreadNew(StartInterfaceTask,
                    NULL,
                    &interfaceTask_attributes) == NULL)
    {
        Error_Handler();
    }

    /*
     * Enable this task if you want the complete FRAM report
     * printed every 10 seconds.
     *
     * WARNING: It shares UART4 with ESP32 communication.
     * Its transmissions may overlap with ESP32 acknowledgements.
     */
    if (osThreadNew(StartFRAMReportTask,
                    NULL,
                    &framReportTask_attributes) == NULL)
    {
        Error_Handler();
    }

    /*
     * Do not create the LED, temperature or water tasks yet:
     * their controller initialization is currently disabled in main.c.
     *
     * When ready, initialize each controller in main.c before
     * creating its corresponding task here.
     */
}

/* USER CODE END Application */

