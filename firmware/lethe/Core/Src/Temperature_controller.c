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
extern RTC_HandleTypeDef hrtc;

/* NTC: 10k at 25 C, beta 3950 K, with 10k pull-up to 3V3. */
#define TEMPERATURE_NTC_R25_OHM              10000.0
#define TEMPERATURE_NTC_BETA                 3950.0
#define TEMPERATURE_NTC_T0_K                 298.15
#define TEMPERATURE_ADC_VREF_MV              3320.0
#define TEMPERATURE_ADC_MAX_VALUE            4095U
#define TEMPERATURE_NTC_PULLUP_OHM           10000.0

/* Existing fan PWM mappings. */
#define FAN_PCB_TIMER                        (&htim2)
#define FAN_PCB_CHANNEL                      TIM_CHANNEL_2
#define FAN_LAMP1_TIMER                      (&htim2)
#define FAN_LAMP1_CHANNEL                    TIM_CHANNEL_1
#define FAN_LAMP2_TIMER                      (&htim2)
#define FAN_LAMP2_CHANNEL                    TIM_CHANNEL_3
#define FAN_TERRARIUM_TIMER                  (&htim2)
#define FAN_TERRARIUM_CHANNEL                TIM_CHANNEL_4
#define FAN_DEFAULT_PWM_PERCENT              50U
#define FAN_TERRARIUM_MIN_PERCENT            20U

/* Linear cooling ranges: 0% at start temperature, 100% 20 C above it. */
#define PCB_FAN_START_C10                    400
#define PCB_FAN_FULL_C10                     600
#define LAMP_FAN_START_C10                   400
#define LAMP_FAN_FULL_DELTA_C10              200

/* Terrarium day/night schedule uses the RTC local time. */
#define TERRARIUM_DAY_START_HOUR             8U
#define TERRARIUM_NIGHT_START_HOUR           20U
#define TERRARIUM_DAY_TARGET_C10             200
#define TERRARIUM_NIGHT_TARGET_C10           180
#define TERRARIUM_HYSTERESIS_C10             10  /* 1.0 C total band */
#define TERRARIUM_FAN_FULL_DELTA_C10         50  /* 100% at target + 5 C */

/* Ambient compensation: 10% additional fan capability per C above ambient. */
#define AMBIENT_FAN_CAP_PER_C_PERCENT         10U
#define TERRARIUM_FAN_CAP_PER_C_PERCENT       8U

/* Servo pins: Servo1 PC9/TIM8_CH4, Servo2 PC8/TIM8_CH3. */
#define SERVO_PWM_PERIOD_US                  20000U
#define SERVO_MIN_PULSE_US                   500U
#define SERVO_MAX_PULSE_US                   2500U
#define SERVO_CLOSED_ANGLE_DEG               0U
#define SERVO_OPEN_ANGLE_DEG                 90U

/* SHT41 7-bit address 0x44; HAL address is shifted left by one. */
#define SHT41_I2C_ADDRESS                    (0x44U << 1)
#define SHT41_MEASURE_HIGH_PRECISION         0xFDU
#define SHT41_MEASUREMENT_DELAY_MS           10U
#define SHT41_RETRY_INTERVAL_MS               5000U
#define TEMPERATURE_TELEMETRY_INTERVAL_MS    1000U

static uint8_t fan_pwm[FAN_COUNT] = {
    FAN_DEFAULT_PWM_PERCENT, FAN_DEFAULT_PWM_PERCENT,
    FAN_DEFAULT_PWM_PERCENT, FAN_TERRARIUM_MIN_PERCENT
};
static int16_t temperature_x10[TEMPERATURE_SENSOR_COUNT] = { 0, 0, 0, 0 };
static int16_t terrarium_temperature_x10 = 0;
static uint16_t terrarium_humidity_x10 = 0U;
static uint8_t sht41_ready = 0U;
static uint8_t sht41_sample_valid = 0U;
static uint8_t servo_angle[TEMPERATURE_SERVO_COUNT] = { 0U, 0U };
static uint8_t terrarium_heat_request = 0U;
static uint8_t humidity_purge_override = 0U;
static uint8_t day_mode = 1U;
static uint32_t sht41_retry_tick = 0U;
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
    uint8_t i, bit;
    for (i = 0U; i < length; i++)
    {
        crc ^= data[i];
        for (bit = 0U; bit < 8U; bit++)
            crc = (crc & 0x80U) ? (uint8_t)((crc << 1U) ^ 0x31U)
                                : (uint8_t)(crc << 1U);
    }
    return crc;
}

static int16_t Temperature_Controller_NTCToTemperature(uint16_t adc_raw)
{
    double voltage_mv, resistance, temperature_k, temperature_c;

    /* For this divider, ADC near 0 means NTC short/hot; full-scale means open/cold. */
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

static uint8_t Temperature_Controller_ClampPercent(int32_t value)
{
    if (value < 0) return 0U;
    if (value > 100) return 100U;
    return (uint8_t)value;
}

/* Linear absolute-temperature control, then limit it by cooling potential. */
static uint8_t Temperature_Controller_LinearCooling(int16_t measured_c10,
                                                     int16_t start_c10,
                                                     int16_t full_c10,
                                                     int16_t ambient_c10)
{
    int32_t raw_percent;
    int32_t delta_c10;
    int32_t ambient_cap;

    if (measured_c10 <= start_c10) return 0U;
    if (measured_c10 >= full_c10) raw_percent = 100;
    else raw_percent = ((int32_t)(measured_c10 - start_c10) * 100) /
                       (int32_t)(full_c10 - start_c10);

    /* If ambient is as hot as the component, forced airflow cannot cool it. */
    delta_c10 = (int32_t)measured_c10 - (int32_t)ambient_c10;
    if (delta_c10 <= 0) return 0U;
    ambient_cap = (delta_c10 * (int32_t)AMBIENT_FAN_CAP_PER_C_PERCENT) / 10;
    if (ambient_cap > 100) ambient_cap = 100;
    if (raw_percent > ambient_cap) raw_percent = ambient_cap;
    return Temperature_Controller_ClampPercent(raw_percent);
}

static uint8_t Temperature_Controller_GetDayMode(void)
{
    RTC_TimeTypeDef time;
    RTC_DateTypeDef date;
    if (HAL_RTC_GetTime(&hrtc, &time, RTC_FORMAT_BIN) != HAL_OK) return day_mode;
    /* Required by STM32 RTC shadow-register sequence after reading time. */
    if (HAL_RTC_GetDate(&hrtc, &date, RTC_FORMAT_BIN) != HAL_OK) return day_mode;
    (void)date;
    return ((time.Hours >= TERRARIUM_DAY_START_HOUR) &&
            (time.Hours < TERRARIUM_NIGHT_START_HOUR)) ? 1U : 0U;
}

static int16_t Temperature_Controller_GetTerrariumTargetC10(void)
{
    return (day_mode != 0U) ? TERRARIUM_DAY_TARGET_C10 : TERRARIUM_NIGHT_TARGET_C10;
}

void Temperature_Controller_SetFanPWM(Fan_Channel_t fan, uint8_t pwm_percent)
{
    TIM_HandleTypeDef *timer;
    uint32_t channel, arr, compare;
    uint8_t old_percent;

    if (fan >= FAN_COUNT) return;
    if (pwm_percent > 100U) pwm_percent = 100U;
    if ((fan == FAN_TERRARIUM) && (pwm_percent < FAN_TERRARIUM_MIN_PERCENT))
        pwm_percent = FAN_TERRARIUM_MIN_PERCENT;

    Temperature_Controller_GetFanTimerChannel(fan, &timer, &channel);
    if (timer == NULL) return;
    arr = __HAL_TIM_GET_AUTORELOAD(timer);
    compare = ((uint32_t)pwm_percent * (arr + 1U)) / 100U;
    if (compare > arr) compare = arr;

    old_percent = fan_pwm[fan];
    fan_pwm[fan] = pwm_percent;
    __HAL_TIM_SET_COMPARE(timer, channel, compare);
    if (old_percent != pwm_percent)
        Debug_Printf("[Temperature] Fan %s=%u%%\r\n", fan_names[fan], (unsigned int)pwm_percent);
}

uint8_t Temperature_Controller_GetFanPWM(Fan_Channel_t fan)
{
    return (fan < FAN_COUNT) ? fan_pwm[fan] : 0U;
}

void Temperature_Controller_FanOff(Fan_Channel_t fan)
{
    Temperature_Controller_SetFanPWM(fan, (fan == FAN_TERRARIUM) ? FAN_TERRARIUM_MIN_PERCENT : 0U);
}

void Temperature_Controller_SetDefaultFanPWM(void)
{
    Temperature_Controller_SetFanPWM(FAN_PCB, FAN_DEFAULT_PWM_PERCENT);
    Temperature_Controller_SetFanPWM(FAN_LAMP1, FAN_DEFAULT_PWM_PERCENT);
    Temperature_Controller_SetFanPWM(FAN_LAMP2, FAN_DEFAULT_PWM_PERCENT);
    Temperature_Controller_SetFanPWM(FAN_TERRARIUM, FAN_TERRARIUM_MIN_PERCENT);
}

void Temperature_Controller_SetServoAngle(Temperature_Servo_t servo, uint8_t angle_deg)
{
    uint32_t channel, arr, pulse_us, compare;
    if (servo >= TEMPERATURE_SERVO_COUNT) return;
    if (angle_deg > 180U) angle_deg = 180U;

    channel = (servo == TEMPERATURE_SERVO_LAMP1) ? TIM_CHANNEL_4 : TIM_CHANNEL_3;
    pulse_us = SERVO_MIN_PULSE_US +
        (((uint32_t)angle_deg * (SERVO_MAX_PULSE_US - SERVO_MIN_PULSE_US)) / 180U);
    arr = __HAL_TIM_GET_AUTORELOAD(&htim8);
    compare = (pulse_us * (arr + 1U)) / SERVO_PWM_PERIOD_US;
    if (compare > arr) compare = arr;
    __HAL_TIM_SET_COMPARE(&htim8, channel, compare);
    if (servo_angle[servo] != angle_deg)
        Debug_Printf("[Temperature] Servo%u angle=%u deg\r\n",
                     (unsigned int)(servo + 1U), (unsigned int)angle_deg);
    servo_angle[servo] = angle_deg;
}

uint8_t Temperature_Controller_GetServoAngle(Temperature_Servo_t servo)
{
    return (servo < TEMPERATURE_SERVO_COUNT) ? servo_angle[servo] : 0U;
}

void Temperature_Controller_SetHumidityPurgeOverride(uint8_t active)
{
    uint8_t new_state = (active != 0U) ? 1U : 0U;
    if (new_state != humidity_purge_override)
    {
        humidity_purge_override = new_state;
        Debug_Printf("[Temperature] Humidity purge override=%u\r\n", (unsigned int)humidity_purge_override);
    }
}

uint8_t Temperature_Controller_IsHumidityPurgeOverrideActive(void)
{
    return humidity_purge_override;
}

HAL_StatusTypeDef Temperature_Controller_SHT41_Init(void)
{
    HAL_StatusTypeDef result = HAL_I2C_IsDeviceReady(&hi2c1, SHT41_I2C_ADDRESS, 3U, 100U);
    sht41_ready = (result == HAL_OK) ? 1U : 0U;
    if (sht41_ready) Debug_Printf("[Temperature] SHT41 found at 0x44 on I2C1\r\n");
    else Debug_Printf("[Temperature] SHT41 not responding on I2C1 (0x44)\r\n");
    return result;
}

HAL_StatusTypeDef Temperature_Controller_SHT41_Read(int16_t *temperature_out,
                                                     uint16_t *humidity_out)
{
    uint8_t command = SHT41_MEASURE_HIGH_PRECISION;
    uint8_t data[6];
    uint16_t raw_temperature, raw_humidity;
    double temperature_c, humidity_percent;
    HAL_StatusTypeDef result;

    if ((temperature_out == NULL) || (humidity_out == NULL)) return HAL_ERROR;
    result = HAL_I2C_Master_Transmit(&hi2c1, SHT41_I2C_ADDRESS, &command, 1U, 100U);
    if (result != HAL_OK) return result;
    HAL_Delay(SHT41_MEASUREMENT_DELAY_MS);
    result = HAL_I2C_Master_Receive(&hi2c1, SHT41_I2C_ADDRESS, data, sizeof(data), 100U);
    if (result != HAL_OK) return result;
    if ((SHT41_CRC8(&data[0], 2U) != data[2]) || (SHT41_CRC8(&data[3], 2U) != data[5]))
    {
        Debug_Printf("[Temperature] SHT41 CRC check failed\r\n");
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

static void Temperature_Controller_ApplyAutomaticControl(void)
{
    int16_t ambient = temperature_x10[TEMPERATURE_SENSOR_AMBIENT];
    int16_t lamp1 = temperature_x10[TEMPERATURE_SENSOR_LAMP1];
    int16_t lamp2 = temperature_x10[TEMPERATURE_SENSOR_LAMP2];
    int16_t pcb = temperature_x10[TEMPERATURE_SENSOR_PCB];
    int16_t terrarium_target;
    uint8_t pwm;

    /* Fixed initial tuning: 0% at 40 C and 100% at 60 C. */
    pwm = Temperature_Controller_LinearCooling(pcb, PCB_FAN_START_C10, PCB_FAN_FULL_C10, ambient);
    Temperature_Controller_SetFanPWM(FAN_PCB, pwm);
    pwm = Temperature_Controller_LinearCooling(lamp1, LAMP_FAN_START_C10,
                                               (int16_t)(LAMP_FAN_START_C10 + LAMP_FAN_FULL_DELTA_C10), ambient);
    Temperature_Controller_SetFanPWM(FAN_LAMP1, pwm);
    pwm = Temperature_Controller_LinearCooling(lamp2, LAMP_FAN_START_C10,
                                               (int16_t)(LAMP_FAN_START_C10 + LAMP_FAN_FULL_DELTA_C10), ambient);
    Temperature_Controller_SetFanPWM(FAN_LAMP2, pwm);

    /* Servo1 stays closed: the two lamp ventilation paths are in series. */
    Temperature_Controller_SetServoAngle(TEMPERATURE_SERVO_LAMP1, SERVO_CLOSED_ANGLE_DEG);

    if (sht41_sample_valid == 0U)
    {
        /* No valid terrarium reading: fail safe by stopping heat input. */
        terrarium_heat_request = 0U;
        Temperature_Controller_SetServoAngle(TEMPERATURE_SERVO_LAMP2, SERVO_CLOSED_ANGLE_DEG);
        Temperature_Controller_SetFanPWM(FAN_TERRARIUM, FAN_TERRARIUM_MIN_PERCENT);
        return;
    }

    terrarium_target = Temperature_Controller_GetTerrariumTargetC10();
    /* 1 C total hysteresis band around the selected target. */
    if (terrarium_temperature_x10 <= (int16_t)(terrarium_target - TERRARIUM_HYSTERESIS_C10 / 2))
        terrarium_heat_request = 1U;
    else if (terrarium_temperature_x10 >= (int16_t)(terrarium_target + TERRARIUM_HYSTERESIS_C10 / 2))
        terrarium_heat_request = 0U;

    if (humidity_purge_override != 0U)
    {
        /* Purge mode takes priority: stop adding lamp heat and exhaust at 100%. */
        terrarium_heat_request = 0U;
        Temperature_Controller_SetServoAngle(TEMPERATURE_SERVO_LAMP2, SERVO_CLOSED_ANGLE_DEG);
        Temperature_Controller_SetFanPWM(FAN_TERRARIUM, 100U);
        return;
    }

    Temperature_Controller_SetServoAngle(TEMPERATURE_SERVO_LAMP2,
        (terrarium_heat_request != 0U) ? SERVO_OPEN_ANGLE_DEG : SERVO_CLOSED_ANGLE_DEG);

    {
        int32_t excess_c10 = (int32_t)terrarium_temperature_x10 - (int32_t)terrarium_target;
        int32_t raw_percent;
        int32_t ambient_delta_c10 = (int32_t)terrarium_temperature_x10 - (int32_t)ambient;
        int32_t ambient_cap;

        if (excess_c10 <= 0) raw_percent = FAN_TERRARIUM_MIN_PERCENT;
        else if (excess_c10 >= TERRARIUM_FAN_FULL_DELTA_C10) raw_percent = 100;
        else raw_percent = FAN_TERRARIUM_MIN_PERCENT +
            (excess_c10 * (100 - FAN_TERRARIUM_MIN_PERCENT)) / TERRARIUM_FAN_FULL_DELTA_C10;

        /* Keep minimum ventilation, but don't aggressively exhaust when ambient is hotter. */
        if (ambient_delta_c10 <= 0) ambient_cap = FAN_TERRARIUM_MIN_PERCENT;
        else
        {
            ambient_cap = FAN_TERRARIUM_MIN_PERCENT +
                (ambient_delta_c10 * TERRARIUM_FAN_CAP_PER_C_PERCENT) / 10;
            if (ambient_cap > 100) ambient_cap = 100;
        }
        if (raw_percent > ambient_cap) raw_percent = ambient_cap;
        if (raw_percent < FAN_TERRARIUM_MIN_PERCENT) raw_percent = FAN_TERRARIUM_MIN_PERCENT;
        Temperature_Controller_SetFanPWM(FAN_TERRARIUM, Temperature_Controller_ClampPercent(raw_percent));
    }
}

void Temperature_Controller_Init(void)
{
    FlashConfigData_t *config = Flash_Config_GetData();
    Debug_Printf("[Temperature] Initialization started\r\n");

    if (HAL_TIM_PWM_Start(FAN_PCB_TIMER, FAN_PCB_CHANNEL) != HAL_OK) Debug_Printf("[Temperature] ERROR starting PCB fan PWM\r\n");
    if (HAL_TIM_PWM_Start(FAN_LAMP1_TIMER, FAN_LAMP1_CHANNEL) != HAL_OK) Debug_Printf("[Temperature] ERROR starting Lamp1 fan PWM\r\n");
    if (HAL_TIM_PWM_Start(FAN_LAMP2_TIMER, FAN_LAMP2_CHANNEL) != HAL_OK) Debug_Printf("[Temperature] ERROR starting Lamp2 fan PWM\r\n");
    if (HAL_TIM_PWM_Start(FAN_TERRARIUM_TIMER, FAN_TERRARIUM_CHANNEL) != HAL_OK) Debug_Printf("[Temperature] ERROR starting terrarium fan PWM\r\n");
    if (HAL_TIM_PWM_Start(&htim8, TIM_CHANNEL_4) != HAL_OK) Debug_Printf("[Temperature] ERROR starting Servo1 TIM8 CH4 / PC9\r\n");
    if (HAL_TIM_PWM_Start(&htim8, TIM_CHANNEL_3) != HAL_OK) Debug_Printf("[Temperature] ERROR starting Servo2 TIM8 CH3 / PC8\r\n");

    if (config != NULL)
    {
        Temperature_Controller_SetFanPWM(FAN_PCB, config->fan.pcb_percent);
        Temperature_Controller_SetFanPWM(FAN_LAMP1, config->fan.lamp1_percent);
        Temperature_Controller_SetFanPWM(FAN_LAMP2, config->fan.lamp2_percent);
        Temperature_Controller_SetFanPWM(FAN_TERRARIUM, config->fan.terrarium_percent);
    }
    else Temperature_Controller_SetDefaultFanPWM();

    Temperature_Controller_SetServoAngle(TEMPERATURE_SERVO_LAMP1, SERVO_CLOSED_ANGLE_DEG);
    Temperature_Controller_SetServoAngle(TEMPERATURE_SERVO_LAMP2, SERVO_CLOSED_ANGLE_DEG);
    day_mode = Temperature_Controller_GetDayMode();
    terrarium_heat_request = 0U;
    humidity_purge_override = 0U;
    sht41_sample_valid = 0U;
    sht41_retry_tick = HAL_GetTick();
    telemetry_last_tick = HAL_GetTick();
    (void)Temperature_Controller_SHT41_Init();
    Debug_Printf("[Temperature] Automatic control enabled; day=%u, day target=20.0 C, night target=18.0 C\r\n", (unsigned int)day_mode);
}

void Temperature_Controller_Update(void)
{
    HAL_StatusTypeDef result;
    int16_t sht_temperature;
    uint16_t sht_humidity;
    uint32_t now = HAL_GetTick();

    temperature_x10[TEMPERATURE_SENSOR_LAMP1] = Temperature_Controller_NTCToTemperature(ADC_Controller_GetValue(ADC_CH_LAMP1_NTC));
    temperature_x10[TEMPERATURE_SENSOR_LAMP2] = Temperature_Controller_NTCToTemperature(ADC_Controller_GetValue(ADC_CH_LAMP2_NTC));
    temperature_x10[TEMPERATURE_SENSOR_PCB] = Temperature_Controller_NTCToTemperature(ADC_Controller_GetValue(ADC_CH_PCB_NTC));
    {
        uint16_t ambient_raw = ADC_Controller_GetValue(ADC_CH_SPARE);
        /* Treat a disconnected/shorted spare input as unknown and use 25 C fallback. */
        if ((ambient_raw <= 5U) || (ambient_raw >= 4090U))
            temperature_x10[TEMPERATURE_SENSOR_AMBIENT] = 250;
        else
            temperature_x10[TEMPERATURE_SENSOR_AMBIENT] = Temperature_Controller_NTCToTemperature(ambient_raw);
    }

    if (sht41_ready != 0U)
    {
        result = Temperature_Controller_SHT41_Read(&sht_temperature, &sht_humidity);
        if (result == HAL_OK)
        {
            terrarium_temperature_x10 = sht_temperature;
            terrarium_humidity_x10 = sht_humidity;
            sht41_sample_valid = 1U;
        }
        else
        {
            sht41_ready = 0U;
            sht41_sample_valid = 0U;
            sht41_retry_tick = now;
            Debug_Printf("[Temperature] SHT41 read failed; closing heat path until readings recover\r\n");
        }
    }
    else if ((uint32_t)(now - sht41_retry_tick) >= SHT41_RETRY_INTERVAL_MS)
    {
        sht41_retry_tick = now;
        (void)Temperature_Controller_SHT41_Init();
    }

    day_mode = Temperature_Controller_GetDayMode();
    Temperature_Controller_ApplyAutomaticControl();

    if ((uint32_t)(now - telemetry_last_tick) >= TEMPERATURE_TELEMETRY_INTERVAL_MS)
    {
        int16_t l1 = temperature_x10[TEMPERATURE_SENSOR_LAMP1];
        int16_t l2 = temperature_x10[TEMPERATURE_SENSOR_LAMP2];
        int16_t pcb = temperature_x10[TEMPERATURE_SENSOR_PCB];
        int16_t ambient = temperature_x10[TEMPERATURE_SENSOR_AMBIENT];
        int16_t terr = terrarium_temperature_x10;
        telemetry_last_tick = now;
        {
            int16_t target = Temperature_Controller_GetTerrariumTargetC10();
            Debug_Printf("[TEMP_DATA] LAMP1=%d.%d,LAMP2=%d.%d,PCB=%d.%d,AMBIENT=%d.%d,TERRARIUM=%d.%d,HUMIDITY=%u.%u,SHT41=%u,FPCB=%u,FL1=%u,FL2=%u,FT=%u,SV1=%u,SV2=%u,DAY=%u,TT=%d.%d,HEAT=%u,HOVR=%u\r\n",
                (int)(l1 / 10), abs((int)(l1 % 10)),
                (int)(l2 / 10), abs((int)(l2 % 10)),
                (int)(pcb / 10), abs((int)(pcb % 10)),
                (int)(ambient / 10), abs((int)(ambient % 10)),
                (int)(terr / 10), abs((int)(terr % 10)),
                (unsigned int)(terrarium_humidity_x10 / 10U),
                (unsigned int)(terrarium_humidity_x10 % 10U),
                (unsigned int)(sht41_sample_valid != 0U),
                (unsigned int)fan_pwm[FAN_PCB], (unsigned int)fan_pwm[FAN_LAMP1],
                (unsigned int)fan_pwm[FAN_LAMP2], (unsigned int)fan_pwm[FAN_TERRARIUM],
                (unsigned int)servo_angle[TEMPERATURE_SERVO_LAMP1],
                (unsigned int)servo_angle[TEMPERATURE_SERVO_LAMP2],
                (unsigned int)day_mode, (int)(target / 10), abs((int)(target % 10)),
                (unsigned int)terrarium_heat_request, (unsigned int)humidity_purge_override);
        }
    }
}

int16_t Temperature_Controller_GetTemperature(Temperature_Sensor_t sensor)
{
    return (sensor < TEMPERATURE_SENSOR_COUNT) ? temperature_x10[sensor] : 0;
}
int16_t Temperature_Controller_GetLamp1Temperature(void) { return Temperature_Controller_GetTemperature(TEMPERATURE_SENSOR_LAMP1); }
int16_t Temperature_Controller_GetLamp2Temperature(void) { return Temperature_Controller_GetTemperature(TEMPERATURE_SENSOR_LAMP2); }
int16_t Temperature_Controller_GetPCBTemperature(void) { return Temperature_Controller_GetTemperature(TEMPERATURE_SENSOR_PCB); }
int16_t Temperature_Controller_GetAmbientTemperature(void) { return Temperature_Controller_GetTemperature(TEMPERATURE_SENSOR_AMBIENT); }
int16_t Temperature_Controller_GetTerrariumTemperature(void) { return terrarium_temperature_x10; }
uint16_t Temperature_Controller_GetTerrariumHumidity(void) { return terrarium_humidity_x10; }
uint8_t Temperature_Controller_IsSHT41Ready(void) { return (sht41_ready && sht41_sample_valid) ? 1U : 0U; }

void Temperature_Controller_GetStatus(Temperature_Controller_Status_t *status)
{
    uint8_t i;
    if (status == NULL) return;
    for (i = 0U; i < TEMPERATURE_SENSOR_COUNT; i++) status->temperature_x10[i] = temperature_x10[i];
    status->terrarium_temperature_x10 = terrarium_temperature_x10;
    status->terrarium_humidity_x10 = terrarium_humidity_x10;
    status->sht41_ok = (sht41_ready && sht41_sample_valid) ? 1U : 0U;
    status->day_mode = day_mode;
    status->humidity_purge_override = humidity_purge_override;
    for (i = 0U; i < FAN_COUNT; i++) status->fan_pwm[i] = fan_pwm[i];
    for (i = 0U; i < TEMPERATURE_SERVO_COUNT; i++) status->servo_angle_deg[i] = servo_angle[i];
}
