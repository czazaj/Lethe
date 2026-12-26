/* Lethe FreeRTOS application tasks. Keep CubeMX-generated code outside USER CODE
   sections intact; merge this task code into the project's freertos.c if needed. */
#include "FreeRTOS.h"
#include "FreeRTOSConfig.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"
#include "f3rtos.h"
#include "esp32.h"
#include "Voltage_controller.h"
#include "LED_controller.h"
#include "Temperature_controller.h"
#include "Water_controller.h"
#include "Interface.h"
#include "Debug.h"
#include "Scheduler.h"
#include "Demo.h"

/*
 * Stack sizes are in BYTES (CMSIS-RTOS2). They were 512..1024, which is too
 * small for tasks that call Debug_Printf (256-byte line buffer + vsnprintf),
 * sscanf, snprintf or the math library. Check configTOTAL_HEAP_SIZE and
 * the free-heap value printed at start-up after changing these.
 */
static const osThreadAttr_t esp32Task_attributes = {
    .name = "ESP32Task",
    .stack_size = 3072U,
    .priority = osPriorityNormal
};

static const osThreadAttr_t voltageTask_attributes = {
    .name = "VoltageTask",
    .stack_size = 1536U,
    .priority = osPriorityNormal
};

static const osThreadAttr_t interfaceTask_attributes = {
    .name = "InterfaceTask",
    .stack_size = 1024U,
    .priority = osPriorityNormal
};

static const osThreadAttr_t ledTask_attributes = {
    .name = "LEDTask",
    .stack_size = 2048U,   /* Demo_Update() runs here and calls Debug_Printf */
    .priority = osPriorityNormal
};

static const osThreadAttr_t temperatureTask_attributes = {
    .name = "TemperatureTask",
    .stack_size = 2048U,
    .priority = osPriorityNormal
};

static const osThreadAttr_t waterTask_attributes = {
    .name = "WaterTask",
    .stack_size = 1024U,
    .priority = osPriorityNormal
};
static const osThreadAttr_t schedulerTask_attributes = {
    .name = "SchedulerTask",
    .stack_size = 2048U,
    .priority = osPriorityNormal
};

static void StartESP32Task(void *argument)
{
    (void)argument;
    Debug_Printf("[RTOS] ESP32 task started\r\n");
    for (;;) { ESP32_Update(); osDelay(5U); }
}
static void StartVoltageTask(void *argument)
{
    (void)argument;
    Debug_Printf("[RTOS] voltage task started\r\n");
    for (;;) { Voltage_Controller_Update(); osDelay(10U); }
}
static void StartInterfaceTask(void *argument)
{
    (void)argument;
    Debug_Printf("[RTOS] interface task started\r\n");
    for (;;) { Interface_Update(); osDelay(10U); }
}
static void StartLEDTask(void *argument)
{
    (void)argument;
    Debug_Printf("[RTOS] LED task started\r\n");
    Demo_Init();
    for (;;) { Demo_Update(); LED_Update(); osDelay(10U); }
}
static void StartTemperatureTask(void *argument)
{
    (void)argument;

    Debug_Printf("[RTOS] Temperature task started\r\n");

    for (;;)
    {
        Temperature_Controller_Update();
        osDelay(1000U);
    }
}
static void StartWaterTask(void *argument)
{
    (void)argument;
    Debug_Printf("[RTOS] water task started\r\n");
    for (;;) { Water_Controller_Update(); osDelay(500U); }
}

static void StartSchedulerTask(void *argument)
{
    (void)argument;
    Debug_Printf("[RTOS] scheduler task started\r\n");
    Scheduler_Init();
    for (;;) { Scheduler_Update(); osDelay(1000U); }
}

static void RTOS_PrintHeapInfo(const char *label)
{
    Debug_Printf(
        "[RTOS] %s: free=%lu bytes, minimum-ever=%lu bytes\r\n",
        label,
        (unsigned long)xPortGetFreeHeapSize(),
        (unsigned long)xPortGetMinimumEverFreeHeapSize()
    );
}

void Lethe_FreeRTOS_Init(void)
{
    /* Creates the debug UART mutex (it was never created before). */
    Debug_Init();

    Debug_Printf("[RTOS] Creating ESP32 task...\r\n");
    if (osThreadNew(StartESP32Task, NULL, &esp32Task_attributes) == NULL)
    {
        Debug_Printf("[RTOS][ERROR] ESP32 task creation failed\r\n");
        Error_Handler();
    }
    Debug_Printf("[RTOS] ESP32 task created\r\n");

    Debug_Printf("[RTOS] Creating voltage task...\r\n");
    if (osThreadNew(StartVoltageTask, NULL, &voltageTask_attributes) == NULL)
    {
        Debug_Printf("[RTOS][ERROR] Voltage task creation failed\r\n");
        Error_Handler();
    }
    Debug_Printf("[RTOS] Voltage task created\r\n");

    Debug_Printf("[RTOS] Creating interface task...\r\n");
    if (osThreadNew(StartInterfaceTask, NULL, &interfaceTask_attributes) == NULL)
    {
        Debug_Printf("[RTOS][ERROR] Interface task creation failed\r\n");
        Error_Handler();
    }
    Debug_Printf("[RTOS] Interface task created\r\n");

    Debug_Printf("[RTOS] Creating LED task...\r\n");
    if (osThreadNew(StartLEDTask, NULL, &ledTask_attributes) == NULL)
    {
        Debug_Printf("[RTOS][ERROR] LED task creation failed\r\n");
        Error_Handler();
    }
    Debug_Printf("[RTOS] LED task created\r\n");

    if (osThreadNew(StartTemperatureTask,
                    NULL,
                    &temperatureTask_attributes) == NULL)
    {
        Error_Handler();
    }

    Debug_Printf("[RTOS] Creating water task...\r\n");
    if (osThreadNew(StartWaterTask, NULL, &waterTask_attributes) == NULL)
    {
        Debug_Printf("[RTOS][ERROR] Water task creation failed\r\n");
        Error_Handler();
    }
    Debug_Printf("[RTOS] Water task created\r\n");

    Debug_Printf("[RTOS] Creating scheduler task...\r\n");
    if (osThreadNew(StartSchedulerTask, NULL, &schedulerTask_attributes) == NULL)
    {
        Debug_Printf("[RTOS][ERROR] Scheduler task creation failed\r\n");
        Error_Handler();
    }
    Debug_Printf("[RTOS] Scheduler task created\r\n");

    Debug_Printf("[RTOS] All application tasks created\r\n");
    RTOS_PrintHeapInfo("after task creation");
}

