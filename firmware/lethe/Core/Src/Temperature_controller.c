
#include "Temperature_controller.h"
#include "FRAM_config.h"
#include "Debug.h"
#include "ADC.h"

#include <stdlib.h>
#include <stddef.h>
#include <stdint.h>
#include <math.h>

/* ========================================================================= */
/* External peripherals                                                       */
/* ========================================================================= */

extern TIM_HandleTypeDef htim2;
extern I2C_HandleTypeDef hi2c1;

/* ========================================================================= */
/* NTC configuration                                                         */
/* ========================================================================= */

#define TEMPERATURE_NTC_R25_OHM       10000UL
#define TEMPERATURE_NTC_BETA          3950UL
#define TEMPERATURE_NTC_T0_K_X100     29815L
#define TEMPERATURE_ADC_VREF_MV       3320UL
#define TEMPERATURE_ADC_MAX_VALUE     4095UL
#define TEMPERATURE_NTC_PULLUP_OHM    10000UL

/* ========================================================================= */
/* Fan configuration                                                         */
/* ========================================================================= */

#define FAN_PCB_TIMER                 (&htim2)
#define FAN_PCB_CHANNEL               TIM_CHANNEL_2

#define FAN_LAMP1_TIMER               (&htim2)
#define FAN_LAMP1_CHANNEL             TIM_CHANNEL_1

#define FAN_LAMP2_TIMER               (&htim2)
#define FAN_LAMP2_CHANNEL             TIM_CHANNEL_3

#define FAN_TERRARIUM_TIMER           (&htim2)
#define FAN_TERRARIUM_CHANNEL         TIM_CHANNEL_4

#define FAN_DEFAULT_PWM_PERCENT       50U

/* ========================================================================= */
/* SHT41A                                                                    */
/* ========================================================================= */

#define SHT41_I2C_ADDRESS             (0x44U << 1)

/* ========================================================================= */
/* Internal state                                                            */
/* ========================================================================= */

static uint8_t fan_pwm[FAN_COUNT] =
{
    FAN_DEFAULT_PWM_PERCENT,
    FAN_DEFAULT_PWM_PERCENT,
    FAN_DEFAULT_PWM_PERCENT,
    FAN_DEFAULT_PWM_PERCENT
};

static int16_t temperature_x10[TEMPERATURE_SENSOR_COUNT] = { 0, 0, 0 };

static int16_t terrarium_temperature_x10 = 0;
static uint16_t terrarium_humidity_x10 = 0U;

static const char * const fan_names[FAN_COUNT] =
{
    "PCB", "Lamp1", "Lamp2", "Terrarium"
};

/* ========================================================================= */
/* Private fan mapping                                                       */
/* ========================================================================= */

static void Temperature_Controller_GetFanTimerChannel(
    Fan_Channel_t fan,
    TIM_HandleTypeDef **htim,
    uint32_t *channel)
{
    if ((htim == NULL) || (channel == NULL))
    {
        return;
    }

    switch (fan)
    {
        case FAN_PCB:
            *htim = FAN_PCB_TIMER;
            *channel = FAN_PCB_CHANNEL;
            break;

        case FAN_LAMP1:
            *htim = FAN_LAMP1_TIMER;
            *channel = FAN_LAMP1_CHANNEL;
            break;

        case FAN_LAMP2:
            *htim = FAN_LAMP2_TIMER;
            *channel = FAN_LAMP2_CHANNEL;
            break;

        case FAN_TERRARIUM:
            *htim = FAN_TERRARIUM_TIMER;
            *channel = FAN_TERRARIUM_CHANNEL;
            break;

        default:
            *htim = NULL;
            *channel = 0U;
            break;
    }
}

/* ========================================================================= */
/* Fan PWM                                                                   */
/* ========================================================================= */

void Temperature_Controller_SetFanPWM(
    Fan_Channel_t fan,
    uint8_t pwm_percent)
{
    TIM_HandleTypeDef *htim;
    uint32_t channel;
    uint32_t arr;
    uint32_t compare;

    if (fan >= FAN_COUNT)
    {
        Debug_Printf("[Temperature] ERROR: invalid fan index %u\r\n",
                     (unsigned int)fan);
        return;
    }

    if (pwm_percent > 100U)
    {
        pwm_percent = 100U;
    }

    Temperature_Controller_GetFanTimerChannel(
        fan, &htim, &channel);

    if (htim == NULL)
    {
        Debug_Printf("[Temperature] ERROR: no timer for fan %u\r\n",
                     (unsigned int)fan);
        return;
    }

    arr = __HAL_TIM_GET_AUTORELOAD(htim);

    if (pwm_percent == 100U)
    {
        compare = arr;
    }
    else
    {
        compare = ((uint32_t)pwm_percent * arr + 50U) / 100U;
    }

    if (compare > arr)
    {
        compare = arr;
    }

    fan_pwm[fan] = pwm_percent;

    __HAL_TIM_SET_COMPARE(htim, channel, compare);

    Debug_Printf(
        "[Temperature] Fan %s set to %u%%\r\n",
        fan_names[fan],
        (unsigned int)pwm_percent);
}

uint8_t Temperature_Controller_GetFanPWM(Fan_Channel_t fan)
{
    if (fan >= FAN_COUNT)
    {
        return 0U;
    }

    return fan_pwm[fan];
}

void Temperature_Controller_FanOff(Fan_Channel_t fan)
{
    Temperature_Controller_SetFanPWM(fan, 0U);
}

void Temperature_Controller_SetDefaultFanPWM(void)
{
    Temperature_Controller_SetFanPWM(FAN_PCB, FAN_DEFAULT_PWM_PERCENT);
    Temperature_Controller_SetFanPWM(FAN_LAMP1, FAN_DEFAULT_PWM_PERCENT);
    Temperature_Controller_SetFanPWM(FAN_LAMP2, FAN_DEFAULT_PWM_PERCENT);
    Temperature_Controller_SetFanPWM(FAN_TERRARIUM, FAN_DEFAULT_PWM_PERCENT);
}

/* ========================================================================= */
/* NTC conversion                                                            */
/* ========================================================================= */

/*
 * Returns temperature in degrees Celsius multiplied by 10.
 * The circuit assumes a 10k pull-up to 3.3 V and an NTC to GND.
 */
int16_t Temperature_Controller_NTCToTemperature(uint16_t adc_raw)
{
    double adc_voltage;
    double ntc_resistance;
    double temperature_kelvin;
    double temperature_celsius;

    if (adc_raw == 0U)
    {
        return 1250;
    }

    if (adc_raw >= TEMPERATURE_ADC_MAX_VALUE)
    {
        return -400;
    }

    adc_voltage =
        ((double)adc_raw * (double)TEMPERATURE_ADC_VREF_MV) /
        (double)TEMPERATURE_ADC_MAX_VALUE;

    ntc_resistance =
        ((double)TEMPERATURE_NTC_PULLUP_OHM * adc_voltage) /
        ((double)TEMPERATURE_ADC_VREF_MV - adc_voltage);

    if (ntc_resistance <= 0.0)
    {
        return -400;
    }

    temperature_kelvin =
        1.0 /
        (
            (1.0 / ((double)TEMPERATURE_NTC_T0_K_X100 / 100.0)) +
            (
                log(ntc_resistance / (double)TEMPERATURE_NTC_R25_OHM) /
                (double)TEMPERATURE_NTC_BETA
            )
        );

    temperature_celsius = temperature_kelvin - 273.15;

    if (temperature_celsius > 125.0)
    {
        temperature_celsius = 125.0;
    }
    else if (temperature_celsius < -40.0)
    {
        temperature_celsius = -40.0;
    }

    return (int16_t)lround(temperature_celsius * 10.0);
}

/* ========================================================================= */
/* Temperature update                                                        */
/* ========================================================================= */

void Temperature_Controller_Update(void)
{
    temperature_x10[TEMPERATURE_SENSOR_LAMP1] =
        Temperature_Controller_NTCToTemperature(
            ADC_Controller_GetValue(ADC_CH_LAMP1_NTC));

    temperature_x10[TEMPERATURE_SENSOR_LAMP2] =
        Temperature_Controller_NTCToTemperature(
            ADC_Controller_GetValue(ADC_CH_LAMP2_NTC));

    temperature_x10[TEMPERATURE_SENSOR_PCB] =
        Temperature_Controller_NTCToTemperature(
            ADC_Controller_GetValue(ADC_CH_PCB_NTC));

    /* SHT41A is intentionally not accessed yet. */
}

/* ========================================================================= */
/* Generic temperature getter                                                */
/* ========================================================================= */

int16_t Temperature_Controller_GetTemperature(Temperature_Sensor_t sensor)
{
    if (sensor >= TEMPERATURE_SENSOR_COUNT)
    {
        return 0;
    }

    return temperature_x10[sensor];
}

int16_t Temperature_Controller_GetLamp1Temperature(void)
{
    return Temperature_Controller_GetTemperature(TEMPERATURE_SENSOR_LAMP1);
}

int16_t Temperature_Controller_GetLamp2Temperature(void)
{
    return Temperature_Controller_GetTemperature(TEMPERATURE_SENSOR_LAMP2);
}

int16_t Temperature_Controller_GetPCBTemperature(void)
{
    return Temperature_Controller_GetTemperature(TEMPERATURE_SENSOR_PCB);
}

int16_t Temperature_Controller_GetTerrariumTemperature(void)
{
    return terrarium_temperature_x10;
}

uint16_t Temperature_Controller_GetTerrariumHumidity(void)
{
    return terrarium_humidity_x10;
}

/* ========================================================================= */
/* SHT41A                                                                    */
/* ========================================================================= */

HAL_StatusTypeDef Temperature_Controller_SHT41_Init(void)
{
    /* SHT41A hardware is not currently being used. */
    return HAL_OK;
}

HAL_StatusTypeDef Temperature_Controller_SHT41_Read(
    int16_t *temperature_x10_out,
    uint16_t *humidity_x10_out)
{
    if (temperature_x10_out != NULL)
    {
        *temperature_x10_out = terrarium_temperature_x10;
    }

    if (humidity_x10_out != NULL)
    {
        *humidity_x10_out = terrarium_humidity_x10;
    }

    return HAL_OK;
}

/* ========================================================================= */
/* Initialization                                                            */
/* ========================================================================= */

void Temperature_Controller_Init(void)
{
    FlashConfigData_t *config = Flash_Config_GetData();
    HAL_StatusTypeDef status;
    uint8_t i;

    Debug_Printf("[Temperature] Initialization started\r\n");

    status = HAL_TIM_PWM_Start(FAN_PCB_TIMER, FAN_PCB_CHANNEL);
    if (status != HAL_OK)
    {
        Debug_Printf("[Temperature] ERROR: PCB fan PWM start failed\r\n");
    }

    status = HAL_TIM_PWM_Start(FAN_LAMP1_TIMER, FAN_LAMP1_CHANNEL);
    if (status != HAL_OK)
    {
        Debug_Printf("[Temperature] ERROR: Lamp1 fan PWM start failed\r\n");
    }

    status = HAL_TIM_PWM_Start(FAN_LAMP2_TIMER, FAN_LAMP2_CHANNEL);
    if (status != HAL_OK)
    {
        Debug_Printf("[Temperature] ERROR: Lamp2 fan PWM start failed\r\n");
    }

    status = HAL_TIM_PWM_Start(FAN_TERRARIUM_TIMER, FAN_TERRARIUM_CHANNEL);
    if (status != HAL_OK)
    {
        Debug_Printf("[Temperature] ERROR: Terrarium fan PWM start failed\r\n");
    }

    if (config != NULL)
    {
        /*
         * The FRAM structure's field order differs from FAN_COUNT order,
         * so map each named field explicitly.
         */
        Temperature_Controller_SetFanPWM(FAN_PCB, config->fan.pcb_percent);
        Temperature_Controller_SetFanPWM(FAN_LAMP1, config->fan.lamp1_percent);
        Temperature_Controller_SetFanPWM(FAN_LAMP2, config->fan.lamp2_percent);
        Temperature_Controller_SetFanPWM(
            FAN_TERRARIUM, config->fan.terrarium_percent);

        Debug_Printf(
            "[Temperature] Saved targets: Lamp1=%d.%d C, Lamp2=%d.%d C, PCB=%d.%d C, Terrarium=%d.%d C\r\n",
            (int)(config->temperature.lamp1_target_c10 / 10),
            (int)abs(config->temperature.lamp1_target_c10 % 10),
            (int)(config->temperature.lamp2_target_c10 / 10),
            (int)abs(config->temperature.lamp2_target_c10 % 10),
            (int)(config->temperature.pcb_target_c10 / 10),
            (int)abs(config->temperature.pcb_target_c10 % 10),
            (int)(config->temperature.terrarium_target_c10 / 10),
            (int)abs(config->temperature.terrarium_target_c10 % 10));
    }
    else
    {
        Debug_Printf(
            "[Temperature] WARNING: FRAM configuration pointer is NULL; using fallback fan speeds\r\n");

        Temperature_Controller_SetDefaultFanPWM();
    }

    for (i = 0U; i < FAN_COUNT; i++)
    {
        Debug_Printf(
            "[Temperature] Fan %s startup value: %u%%\r\n",
            fan_names[i],
            (unsigned int)fan_pwm[i]);
    }

    Debug_Printf("[Temperature] Initialization complete\r\n");
}

/* ========================================================================= */
/* Status                                                                    */
/* ========================================================================= */

void Temperature_Controller_GetStatus(
    Temperature_Controller_Status_t *status)
{
    uint8_t i;

    if (status == NULL)
    {
        return;
    }

    for (i = 0U; i < TEMPERATURE_SENSOR_COUNT; i++)
    {
        status->temperature_x10[i] = temperature_x10[i];
    }

    status->terrarium_temperature_x10 = terrarium_temperature_x10;
    status->terrarium_humidity_x10 = terrarium_humidity_x10;

    for (i = 0U; i < FAN_COUNT; i++)
    {
        status->fan_pwm[i] = fan_pwm[i];
    }
}
