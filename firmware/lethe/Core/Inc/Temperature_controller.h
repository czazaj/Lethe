#ifndef TEMPERATURE_CONTROLLER_H
#define TEMPERATURE_CONTROLLER_H

#include "main.h"
#include <stdint.h>

/* Temperatures are stored as degrees Celsius multiplied by 10. */
typedef enum
{
    TEMPERATURE_SENSOR_LAMP1 = 0,
    TEMPERATURE_SENSOR_LAMP2,
    TEMPERATURE_SENSOR_PCB,
    TEMPERATURE_SENSOR_COUNT
} Temperature_Sensor_t;

typedef enum
{
    FAN_PCB = 0,
    FAN_LAMP1,
    FAN_LAMP2,
    FAN_TERRARIUM,
    FAN_COUNT
} Fan_Channel_t;

typedef enum
{
    TEMPERATURE_SERVO_LAMP1 = 0,
    TEMPERATURE_SERVO_LAMP2,
    TEMPERATURE_SERVO_COUNT
} Temperature_Servo_t;

typedef struct
{
    int16_t temperature_x10[TEMPERATURE_SENSOR_COUNT];
    int16_t terrarium_temperature_x10;
    uint16_t terrarium_humidity_x10;
    uint8_t fan_pwm[FAN_COUNT];
    uint8_t servo_angle_deg[TEMPERATURE_SERVO_COUNT];
    uint8_t sht41_ok;
} Temperature_Controller_Status_t;

void Temperature_Controller_Init(void);
void Temperature_Controller_Update(void);

int16_t Temperature_Controller_GetTemperature(Temperature_Sensor_t sensor);
int16_t Temperature_Controller_GetLamp1Temperature(void);
int16_t Temperature_Controller_GetLamp2Temperature(void);
int16_t Temperature_Controller_GetPCBTemperature(void);
int16_t Temperature_Controller_GetTerrariumTemperature(void);
uint16_t Temperature_Controller_GetTerrariumHumidity(void);
uint8_t Temperature_Controller_IsSHT41Ready(void);

void Temperature_Controller_GetStatus(Temperature_Controller_Status_t *status);

void Temperature_Controller_SetFanPWM(Fan_Channel_t fan, uint8_t pwm_percent);
uint8_t Temperature_Controller_GetFanPWM(Fan_Channel_t fan);
void Temperature_Controller_FanOff(Fan_Channel_t fan);
void Temperature_Controller_SetDefaultFanPWM(void);

/* Servo angle is 0..180 degrees. TIM8 must be configured for 50 Hz PWM. */
void Temperature_Controller_SetServoAngle(Temperature_Servo_t servo,
                                          uint8_t angle_deg);
uint8_t Temperature_Controller_GetServoAngle(Temperature_Servo_t servo);

HAL_StatusTypeDef Temperature_Controller_SHT41_Init(void);
HAL_StatusTypeDef Temperature_Controller_SHT41_Read(int16_t *temperature_x10,
                                                     uint16_t *humidity_x10);

#endif /* TEMPERATURE_CONTROLLER_H */

