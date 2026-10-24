#include "Temperature_controller.h"

#include "ADC.h"
#include "Debug.h"
#include "FRAM_config.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

extern TIM_HandleTypeDef htim2;
extern TIM_HandleTypeDef htim8;
extern I2C_HandleTypeDef hi2c1;

/* NTC model: 10k at 25 C, beta 3950 K, 10k pull-up to 3V3. */
#define TEMPERATURE_NTC_R25_OHM       10000.0
#define TEMPERATURE_NTC_BETA          3950.0
#define TEMPERATURE_NTC_T0_K          298.15
#define TEMPERATURE_ADC_VREF_MV       3320.0
#define TEMPERATURE_ADC_MAX_VALUE     4095U
#define TEMPERATURE_NTC_PULLUP_OHM    10000.0

/* Fan PWM mappings already used by this project. */
#define FAN_PCB_TIMER                 (&htim2)
#define FAN_PCB_CHANNEL               TIM_CHANNEL_2
#define FAN_LAMP1_TIMER               (&htim2)
#define FAN_LAMP1_CHANNEL             TIM_CHANNEL_1
#define FAN_LAMP2_TIMER               (&htim2)
#define FAN_LAMP2_CHANNEL             TIM_CHANNEL_3
#define FAN_TERRARIUM_TIMER           (&htim2)
#define FAN_TERRARIUM_CHANNEL         TIM_CHANNEL_4
#define FAN_DEFAULT_PWM_PERCENT       50U
#define FAN_TERRARIUM_MIN_PERCENT     20U

/* SHT41 7-bit address is 0x44; STM32 HAL expects it shifted left by one. */
#define SHT41_I2C_ADDRESS             (0x44U << 1)
#define SHT41_MEASURE_HIGH_PRECISION  0xFDU
#define SHT41_MEASUREMENT_DELAY_MS    10U

/* CubeMX TIM8 setup: PSC=99, ARR=19999 => 1 MHz counter, 50 Hz PWM. */
#define SERVO_PWM_PERIOD_US           20000U
#define SERVO_MIN_PULSE_US            500U
#define SERVO_MAX_PULSE_US            2500U
#define SERVO_TEST_MODE               1U
#define SERVO_TEST_INTERVAL_MS        2000U

static uint8_t fan_pwm[FAN_COUNT] = {
    FAN_DEFAULT_PWM_PERCENT, FAN_DEFAULT_PWM_PERCENT,
    FAN_DEFAULT_PWM_PERCENT, FAN_DEFAULT_PWM_PERCENT
};

static int16_t temperature_x10[TEMPERATURE_SENSOR_COUNT] = { 0, 0, 0 };
static int16_t terrarium_temperature_x10 = 0;
static uint16_t terrarium_humidity_x10 = 0U;
static uint8_t sht41_ready = 0U;
static uint8_t servo_angle[TEMPERATURE_SERVO_COUNT] = { 0U, 0U };
static uint8_t servo2_test_open = 0U;
static uint32_t servo_test_last_tick = 0U;
static uint32_t telemetry_last_tick = 0U;
static const char * const fan_names[FAN_COUNT] = {
    "PCB", "Lamp1", "Lamp2", "Terrarium"
};

static void Temperature_Controller_GetFanTimerChannel(Fan_Channel_t fan,
                                                       TIM_HandleTypeDef **timer,
                                                       uint32_t *channel)
{
    if ((timer == NULL) || (channel == NULL)) return;

    switch (fan)
    {
        case FAN_PCB:       *timer = FAN_PCB_TIMER;       *channel = FAN_PCB_CHANNEL;       break;
        case FAN_LAMP1:     *timer = FAN_LAMP1_TIMER;     *channel = FAN_LAMP1_CHANNEL;     break;
        case FAN_LAMP2:     *timer = FAN_LAMP2_TIMER;     *channel = FAN_LAMP2_CHANNEL;     break;
        case FAN_TERRARIUM: *timer = FAN_TERRARIUM_TIMER; *channel = FAN_TERRARIUM_CHANNEL; break;
        default:            *timer = NULL;                *channel = 0U;                     break;
    }
}

static uint8_t SHT41_CRC8(const uint8_t *data, uint8_t length)
{
    uint8_t crc = 0xFFU;
    uint8_t i;
    uint8_t bit;

    for (i = 0U; i < length; i++)
    {
        crc ^= data[i];
        for (bit = 0U; bit < 8U; bit++)
        {
            crc = (crc & 0x80U) ? (uint8_t)((crc << 1U) ^ 0x31U)
                                : (uint8_t)(crc << 1U);
        }
    }
    return crc;
}

static int16_t Temperature_Controller_NTCToTemperature(uint16_t adc_raw)
{
    double voltage_mv;
    double resistance;
    double temperature_k;
    double temperature_c;

    if (adc_raw == 0U) return 1250;
    if (adc_raw >= TEMPERATURE_ADC_MAX_VALUE) return -400;

    voltage_mv = ((double)adc_raw * TEMPERATURE_ADC_VREF_MV) /
                 (double)TEMPERATURE_ADC_MAX_VALUE;
    resistance = (TEMPERATURE_NTC_PULLUP_OHM * voltage_mv) /
                 (TEMPERATURE_ADC_VREF_MV - voltage_mv);
    if (resistance <= 0.0) return -400;

    temperature_k = 1.0 / ((1.0 / TEMPERATURE_NTC_T0_K) +
                   (log(resistance / TEMPERATURE_NTC_R25_OHM) /
                    TEMPERATURE_NTC_BETA));
    temperature_c = temperature_k - 273.15;

    if (temperature_c > 125.0) temperature_c = 125.0;
    if (temperature_c < -40.0) temperature_c = -40.0;

    return (int16_t)lround(temperature_c * 10.0);
}

void Temperature_Controller_SetFanPWM(Fan_Channel_t fan, uint8_t pwm_percent)
{
    TIM_HandleTypeDef *timer;
    uint32_t channel;
    uint32_t arr;
    uint32_t compare;

    if (fan >= FAN_COUNT) return;
    if (pwm_percent > 100U) pwm_percent = 100U;

    /* Keep the terrarium extraction fan running at least at 20%. */
    if ((fan == FAN_TERRARIUM) && (pwm_percent < FAN_TERRARIUM_MIN_PERCENT))
        pwm_percent = FAN_TERRARIUM_MIN_PERCENT;

    Temperature_Controller_GetFanTimerChannel(fan, &timer, &channel);
    if (timer == NULL) return;

    arr = __HAL_TIM_GET_AUTORELOAD(timer);
    compare = ((uint32_t)pwm_percent * arr + 50U) / 100U;
    if (compare > arr) compare = arr;

    fan_pwm[fan] = pwm_percent;
    __HAL_TIM_SET_COMPARE(timer, channel, compare);

    Debug_Printf("[Temperature] Fan %s=%u%%\r\n",
                 fan_names[fan], (unsigned int)pwm_percent);
}

uint8_t Temperature_Controller_GetFanPWM(Fan_Channel_t fan)
{
    return (fan < FAN_COUNT) ? fan_pwm[fan] : 0U;
}

void Temperature_Controller_FanOff(Fan_Channel_t fan)
{
    /* The terrarium fan is intentionally not allowed to turn fully off. */
    if (fan == FAN_TERRARIUM)
        Temperature_Controller_SetFanPWM(fan, FAN_TERRARIUM_MIN_PERCENT);
    else
        Temperature_Controller_SetFanPWM(fan, 0U);
}

void Temperature_Controller_SetDefaultFanPWM(void)
{
    Temperature_Controller_SetFanPWM(FAN_PCB, FAN_DEFAULT_PWM_PERCENT);
    Temperature_Controller_SetFanPWM(FAN_LAMP1, FAN_DEFAULT_PWM_PERCENT);
    Temperature_Controller_SetFanPWM(FAN_LAMP2, FAN_DEFAULT_PWM_PERCENT);
    Temperature_Controller_SetFanPWM(FAN_TERRARIUM, FAN_DEFAULT_PWM_PERCENT);
}

void Temperature_Controller_SetServoAngle(Temperature_Servo_t servo,
                                          uint8_t angle_deg)
{
    uint32_t channel;
    uint32_t arr;
    uint32_t pulse_us;
    uint32_t compare;

    if (servo >= TEMPERATURE_SERVO_COUNT) return;
    if (angle_deg > 180U) angle_deg = 180U;

    /* Servo1 is TIM8 CH4 / PC9; Servo2 is TIM8 CH3 / PC8. */
    channel = (servo == TEMPERATURE_SERVO_LAMP1) ? TIM_CHANNEL_4 : TIM_CHANNEL_3;
    pulse_us = SERVO_MIN_PULSE_US +
        (((uint32_t)angle_deg * (SERVO_MAX_PULSE_US - SERVO_MIN_PULSE_US)) / 180U);

    /* Convert pulse width to timer compare based on a 20 ms PWM period. */
    arr = __HAL_TIM_GET_AUTORELOAD(&htim8);
    compare = (pulse_us * (arr + 1U)) / SERVO_PWM_PERIOD_US;
    if (compare > arr) compare = arr;

    __HAL_TIM_SET_COMPARE(&htim8, channel, compare);
    servo_angle[servo] = angle_deg;

    Debug_Printf("[Temperature] Servo%u angle=%u deg, pulse=%lu us\r\n",
                 (unsigned int)(servo + 1U), (unsigned int)angle_deg,
                 (unsigned long)pulse_us);
}

uint8_t Temperature_Controller_GetServoAngle(Temperature_Servo_t servo)
{
    return (servo < TEMPERATURE_SERVO_COUNT) ? servo_angle[servo] : 0U;
}

HAL_StatusTypeDef Temperature_Controller_SHT41_Init(void)
{
    HAL_StatusTypeDef result = HAL_I2C_IsDeviceReady(&hi2c1,
                                                      SHT41_I2C_ADDRESS,
                                                      3U, 100U);
    sht41_ready = (result == HAL_OK) ? 1U : 0U;
    if (sht41_ready)
        Debug_Printf("[Temperature] SHT41 found at 0x44 on I2C1\r\n");
    else
        Debug_Printf("[Temperature] ERROR: SHT41 not responding on I2C1 (0x44)\r\n");
    return result;
}

HAL_StatusTypeDef Temperature_Controller_SHT41_Read(int16_t *temperature_out,
                                                     uint16_t *humidity_out)
{
    uint8_t command = SHT41_MEASURE_HIGH_PRECISION;
    uint8_t data[6];
    uint16_t raw_temperature;
    uint16_t raw_humidity;
    double temperature_c;
    double humidity_percent;
    HAL_StatusTypeDef result;

    if ((temperature_out == NULL) || (humidity_out == NULL)) return HAL_ERROR;

    result = HAL_I2C_Master_Transmit(&hi2c1, SHT41_I2C_ADDRESS,
                                     &command, 1U, 100U);
    if (result != HAL_OK) return result;

    HAL_Delay(SHT41_MEASUREMENT_DELAY_MS);

    result = HAL_I2C_Master_Receive(&hi2c1, SHT41_I2C_ADDRESS,
                                    data, sizeof(data), 100U);
    if (result != HAL_OK) return result;

    if ((SHT41_CRC8(&data[0], 2U) != data[2]) ||
        (SHT41_CRC8(&data[3], 2U) != data[5]))
    {
        Debug_Printf("[Temperature] ERROR: SHT41 CRC check failed\r\n");
        return HAL_ERROR;
    }

    raw_temperature = ((uint16_t)data[0] << 8U) | data[1];
    raw_humidity = ((uint16_t)data[3] << 8U) | data[4];

    temperature_c = -45.0 + (175.0 * (double)raw_temperature / 65535.0);
    humidity_percent = -6.0 + (125.0 * (double)raw_humidity / 65535.0);
    if (humidity_percent < 0.0) humidity_percent = 0.0;
    if (humidity_percent > 100.0) humidity_percent = 100.0;

    *temperature_out = (int16_t)lround(temperature_c * 10.0);
    *humidity_out = (uint16_t)lround(humidity_percent * 10.0);
    return HAL_OK;
}

void Temperature_Controller_Init(void)
{
    FlashConfigData_t *config = Flash_Config_GetData();
    HAL_StatusTypeDef status;

    Debug_Printf("[Temperature] Initialization started\r\n");

    if (HAL_TIM_PWM_Start(FAN_PCB_TIMER, FAN_PCB_CHANNEL) != HAL_OK)
        Debug_Printf("[Temperature] ERROR starting PCB fan PWM\r\n");
    if (HAL_TIM_PWM_Start(FAN_LAMP1_TIMER, FAN_LAMP1_CHANNEL) != HAL_OK)
        Debug_Printf("[Temperature] ERROR starting Lamp1 fan PWM\r\n");
    if (HAL_TIM_PWM_Start(FAN_LAMP2_TIMER, FAN_LAMP2_CHANNEL) != HAL_OK)
        Debug_Printf("[Temperature] ERROR starting Lamp2 fan PWM\r\n");
    if (HAL_TIM_PWM_Start(FAN_TERRARIUM_TIMER, FAN_TERRARIUM_CHANNEL) != HAL_OK)
        Debug_Printf("[Temperature] ERROR starting terrarium fan PWM\r\n");

    if (HAL_TIM_PWM_Start(&htim8, TIM_CHANNEL_4) != HAL_OK)
        Debug_Printf("[Temperature] ERROR starting Servo1 TIM8 CH4 / PC9\r\n");
    if (HAL_TIM_PWM_Start(&htim8, TIM_CHANNEL_3) != HAL_OK)
        Debug_Printf("[Temperature] ERROR starting Servo2 TIM8 CH3 / PC8\r\n");

    if (config != NULL)
    {
        Temperature_Controller_SetFanPWM(FAN_PCB, config->fan.pcb_percent);
        Temperature_Controller_SetFanPWM(FAN_LAMP1, config->fan.lamp1_percent);
        Temperature_Controller_SetFanPWM(FAN_LAMP2, config->fan.lamp2_percent);
        Temperature_Controller_SetFanPWM(FAN_TERRARIUM, config->fan.terrarium_percent);
        Debug_Printf("[Temperature] Restored fan PWM settings from FRAM\r\n");
    }
    else
    {
        Temperature_Controller_SetDefaultFanPWM();
    }

    /* Initial test position: lamp1 closed; lamp2 starts closed then moves. */
    Temperature_Controller_SetServoAngle(TEMPERATURE_SERVO_LAMP1, 0U);
    Temperature_Controller_SetServoAngle(TEMPERATURE_SERVO_LAMP2, 0U);

    status = Temperature_Controller_SHT41_Init();
    if (status != HAL_OK)
        Debug_Printf("[Temperature] SHT41 readings will remain unavailable until I2C works\r\n");

    servo2_test_open = 0U;
    servo_test_last_tick = HAL_GetTick();
    telemetry_last_tick = 0U;

    Debug_Printf("[Temperature] Init complete; servo test=%u\r\n",
                 (unsigned int)SERVO_TEST_MODE);
}

void Temperature_Controller_Update(void)
{
    HAL_StatusTypeDef result;
    int16_t sht_temperature;
    uint16_t sht_humidity;
    uint32_t now = HAL_GetTick();

    temperature_x10[TEMPERATURE_SENSOR_LAMP1] =
        Temperature_Controller_NTCToTemperature(ADC_Controller_GetValue(ADC_CH_LAMP1_NTC));
    temperature_x10[TEMPERATURE_SENSOR_LAMP2] =
        Temperature_Controller_NTCToTemperature(ADC_Controller_GetValue(ADC_CH_LAMP2_NTC));
    temperature_x10[TEMPERATURE_SENSOR_PCB] =
        Temperature_Controller_NTCToTemperature(ADC_Controller_GetValue(ADC_CH_PCB_NTC));

    if (sht41_ready != 0U)
    {
        result = Temperature_Controller_SHT41_Read(&sht_temperature, &sht_humidity);
        if (result == HAL_OK)
        {
            terrarium_temperature_x10 = sht_temperature;
            terrarium_humidity_x10 = sht_humidity;
        }
        else
        {
            /* Preserve the last valid sample; don't replace it with zero. */
            sht41_ready = 0U;
            Debug_Printf("[Temperature] SHT41 read failed; will retry detection\r\n");
        }
    }
    else if ((now % 5000U) < 1000U)
    {
        /* Re-probe periodically if the module was disconnected during startup. */
        (void)Temperature_Controller_SHT41_Init();
    }

#if SERVO_TEST_MODE
    /* Keep Servo1 closed. Toggle Servo2 between 0 and 90 degrees every 2 s. */
    if ((uint32_t)(now - servo_test_last_tick) >= SERVO_TEST_INTERVAL_MS)
    {
        servo_test_last_tick = now;
        servo2_test_open = (servo2_test_open == 0U) ? 1U : 0U;
        Temperature_Controller_SetServoAngle(TEMPERATURE_SERVO_LAMP1, 0U);
        Temperature_Controller_SetServoAngle(TEMPERATURE_SERVO_LAMP2,
                                              (servo2_test_open != 0U) ? 90U : 0U);
    }
#endif

    /* Emit a machine-readable telemetry line once per second for the PC log/parser. */
    if ((uint32_t)(now - telemetry_last_tick) >= 1000U)
    {
        int16_t l1 = temperature_x10[TEMPERATURE_SENSOR_LAMP1];
        int16_t l2 = temperature_x10[TEMPERATURE_SENSOR_LAMP2];
        int16_t pcb = temperature_x10[TEMPERATURE_SENSOR_PCB];
        int16_t terr = terrarium_temperature_x10;

        telemetry_last_tick = now;
        Debug_Printf("[TEMP_DATA] LAMP1=%d.%d,LAMP2=%d.%d,PCB=%d.%d,TERRARIUM=%d.%d,HUMIDITY=%u.%u,SHT41=%u\r\n",
            (int)(l1 / 10), abs((int)(l1 % 10)),
            (int)(l2 / 10), abs((int)(l2 % 10)),
            (int)(pcb / 10), abs((int)(pcb % 10)),
            (int)(terr / 10), abs((int)(terr % 10)),
            (unsigned int)(terrarium_humidity_x10 / 10U),
            (unsigned int)(terrarium_humidity_x10 % 10U),
            (unsigned int)sht41_ready);
    }
}

int16_t Temperature_Controller_GetTemperature(Temperature_Sensor_t sensor)
{
    return (sensor < TEMPERATURE_SENSOR_COUNT) ? temperature_x10[sensor] : 0;
}
int16_t Temperature_Controller_GetLamp1Temperature(void) { return Temperature_Controller_GetTemperature(TEMPERATURE_SENSOR_LAMP1); }
int16_t Temperature_Controller_GetLamp2Temperature(void) { return Temperature_Controller_GetTemperature(TEMPERATURE_SENSOR_LAMP2); }
int16_t Temperature_Controller_GetPCBTemperature(void) { return Temperature_Controller_GetTemperature(TEMPERATURE_SENSOR_PCB); }
int16_t Temperature_Controller_GetTerrariumTemperature(void) { return terrarium_temperature_x10; }
uint16_t Temperature_Controller_GetTerrariumHumidity(void) { return terrarium_humidity_x10; }
uint8_t Temperature_Controller_IsSHT41Ready(void) { return sht41_ready; }

void Temperature_Controller_GetStatus(Temperature_Controller_Status_t *status)
{
    uint8_t i;
    if (status == NULL) return;
    for (i = 0U; i < TEMPERATURE_SENSOR_COUNT; i++) status->temperature_x10[i] = temperature_x10[i];
    status->terrarium_temperature_x10 = terrarium_temperature_x10;
    status->terrarium_humidity_x10 = terrarium_humidity_x10;
    status->sht41_ok = sht41_ready;
    for (i = 0U; i < FAN_COUNT; i++) status->fan_pwm[i] = fan_pwm[i];
    for (i = 0U; i < TEMPERATURE_SERVO_COUNT; i++) status->servo_angle_deg[i] = servo_angle[i];
}
