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

/*
 * Linear cooling range: 0% at the fan start temperature, 100% 20 C above it.
 * The start temperatures come from the configuration (lamp1/lamp2/pcb
 * targets); this value is used when the configuration is unavailable.
 */
#define FAN_START_DEFAULT_C10                400
#define FAN_FULL_DELTA_C10                   200

/*
 * Terrarium day/night: the target temperature and the times at which day
 * and night begin come from the configuration and are applied by the
 * scheduler through Temperature_Controller_SetTerrariumSchedule().
 */
#define TERRARIUM_DEFAULT_TARGET_C10         200
#define TERRARIUM_HYSTERESIS_C10             10  /* 1.0 C total band */

/* Manual fan override (see Temperature_Controller_SetFanOverride). */
#define FAN_OVERRIDE_TIMEOUT_MS              (10UL * 60UL * 1000UL)
#define FAN_OVERRIDE_GUARD_PERCENT           70U

/* NTC input range that is considered a working sensor. */
#define NTC_ADC_SHORT_MAX                    5U
#define NTC_ADC_OPEN_MIN                     4090U
#define TEMPERATURE_FAULT_OPEN_C10           (-400)
#define TEMPERATURE_FAULT_SHORT_C10          1250
#define AMBIENT_FALLBACK_C10                 250  /* control only, not reported */
#define TERRARIUM_FAN_FULL_DELTA_C10         50  /* 100% at target + 5 C */

/* Ambient compensation: 10% additional fan capability per C above ambient. */
#define AMBIENT_FAN_CAP_PER_C_PERCENT         10U
#define TERRARIUM_FAN_CAP_PER_C_PERCENT       8U

/* Servo pins: Servo1 PC9/TIM8_CH4, Servo2 PC8/TIM8_CH3. */
#define SERVO_PWM_PERIOD_US                  20000U
/*
 * Pulse range verified with the servo test sketch (50 Hz, 550..2450 us for
 * 0..180 degrees). Wider values risk driving the servos against their stops.
 */
#define SERVO_MIN_PULSE_US                   550U
#define SERVO_MAX_PULSE_US                   2450U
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
static int16_t terrarium_target_c10 = TERRARIUM_DEFAULT_TARGET_C10;
static uint8_t sensor_fault_mask = 0U;
static volatile uint8_t servo_external_control = 0U;   /* set by the demo */
static uint8_t fan_auto_pwm[FAN_COUNT];
static uint8_t fan_override_active[FAN_COUNT];
static uint8_t fan_override_pwm[FAN_COUNT];
static uint32_t fan_override_tick[FAN_COUNT];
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

    voltage_mv = ((double)adc_raw * TEMPERATURE_ADC_VREF_MV) /
                 (double)TEMPERATURE_ADC_MAX_VALUE;
    resistance = (TEMPERATURE_NTC_PULLUP_OHM * voltage_mv) /
                 (TEMPERATURE_ADC_VREF_MV - voltage_mv);
    if (resistance <= 0.0) return TEMPERATURE_FAULT_OPEN_C10;

    temperature_k = 1.0 / ((1.0 / TEMPERATURE_NTC_T0_K) +
                   (log(resistance / TEMPERATURE_NTC_R25_OHM) /
                    TEMPERATURE_NTC_BETA));
    temperature_c = temperature_k - 273.15;
    if (temperature_c > 125.0) temperature_c = 125.0;
    if (temperature_c < -40.0) temperature_c = -40.0;
    return (int16_t)lround(temperature_c * 10.0);
}

/*
 * Convert one NTC reading. Returns 1 for a working sensor. For a shorted
 * input (ADC near 0) or an open input (ADC near full scale) it returns 0 and
 * stores a saturated value (+125.0 C / -40.0 C) in *out; the caller must
 * treat that as a sensor FAULT, not as a real temperature.
 */
static uint8_t Temperature_Controller_ReadNTC(uint16_t adc_raw, int16_t *out)
{
    if (adc_raw <= NTC_ADC_SHORT_MAX)
    {
        *out = TEMPERATURE_FAULT_SHORT_C10;
        return 0U;
    }

    if (adc_raw >= NTC_ADC_OPEN_MIN)
    {
        *out = TEMPERATURE_FAULT_OPEN_C10;
        return 0U;
    }

    *out = Temperature_Controller_NTCToTemperature(adc_raw);
    return 1U;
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

/*
 * Servo command issued by the AUTOMATIC control. It is ignored while an
 * external owner (the demo) has taken over the servos; direct callers of
 * Temperature_Controller_SetServoAngle() are not affected.
 */
static void Temperature_Controller_AutoServo(Temperature_Servo_t servo, uint8_t angle_deg)
{
    if (servo_external_control != 0U)
    {
        return;
    }

    Temperature_Controller_SetServoAngle(servo, angle_deg);
}

/*
 * Combine the automatic demand with a manual override and write the fan.
 * Thermal protection: when the automatic control wants
 * FAN_OVERRIDE_GUARD_PERCENT or more, it always wins.
 */
static void Temperature_Controller_ApplyFanResolved(Fan_Channel_t fan)
{
    uint8_t pwm = fan_auto_pwm[fan];

    if (fan_override_active[fan] != 0U)
    {
        if ((uint32_t)(HAL_GetTick() - fan_override_tick[fan]) >= FAN_OVERRIDE_TIMEOUT_MS)
        {
            fan_override_active[fan] = 0U;
            Debug_Printf("[Temperature] Fan %s override expired\r\n", fan_names[fan]);
        }
        else if (fan_auto_pwm[fan] < FAN_OVERRIDE_GUARD_PERCENT)
        {
            pwm = fan_override_pwm[fan];
        }
    }

    Temperature_Controller_SetFanPWM(fan, pwm);
}

void Temperature_Controller_SetFanOverride(Fan_Channel_t fan, uint8_t pwm_percent)
{
    if (fan >= FAN_COUNT) return;
    if (pwm_percent > 100U) pwm_percent = 100U;

    fan_override_pwm[fan] = pwm_percent;
    fan_override_tick[fan] = HAL_GetTick();
    fan_override_active[fan] = 1U;

    Temperature_Controller_ApplyFanResolved(fan);
}

void Temperature_Controller_ClearFanOverride(Fan_Channel_t fan)
{
    if (fan >= FAN_COUNT) return;

    fan_override_active[fan] = 0U;
    Temperature_Controller_ApplyFanResolved(fan);
}

uint8_t Temperature_Controller_IsFanOverrideActive(Fan_Channel_t fan)
{
    return (fan < FAN_COUNT) ? fan_override_active[fan] : 0U;
}

void Temperature_Controller_SetTerrariumSchedule(uint8_t day, int16_t target_c10)
{
    uint8_t new_day = (day != 0U) ? 1U : 0U;

    if (target_c10 < -400) target_c10 = -400;
    if (target_c10 > 1000) target_c10 = 1000;

    if ((new_day != day_mode) || (target_c10 != terrarium_target_c10))
    {
        day_mode = new_day;
        terrarium_target_c10 = target_c10;

        Debug_Printf("[Temperature] Terrarium %s period, target=%d.%d C\r\n",
                     (day_mode != 0U) ? "DAY" : "NIGHT",
                     (int)(target_c10 / 10), abs((int)(target_c10 % 10)));
    }
}

int16_t Temperature_Controller_GetTerrariumTarget(void)
{
    return terrarium_target_c10;
}

uint8_t Temperature_Controller_GetSensorFaultMask(void)
{
    return sensor_fault_mask;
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

void Temperature_Controller_SetServoOverride(uint8_t active)
{
    servo_external_control = (active != 0U) ? 1U : 0U;
}

uint8_t Temperature_Controller_IsServoOverrideActive(void)
{
    return servo_external_control;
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
    const FlashConfigData_t *cfg = Flash_Config_GetData();
    int16_t ambient = ((sensor_fault_mask & (1U << TEMPERATURE_SENSOR_AMBIENT)) != 0U)
                          ? (int16_t)AMBIENT_FALLBACK_C10
                          : temperature_x10[TEMPERATURE_SENSOR_AMBIENT];
    int16_t lamp1 = temperature_x10[TEMPERATURE_SENSOR_LAMP1];
    int16_t lamp2 = temperature_x10[TEMPERATURE_SENSOR_LAMP2];
    int16_t pcb = temperature_x10[TEMPERATURE_SENSOR_PCB];
    int16_t pcb_start  = (cfg != NULL) ? cfg->temperature.pcb_target_c10   : FAN_START_DEFAULT_C10;
    int16_t lamp1_start = (cfg != NULL) ? cfg->temperature.lamp1_target_c10 : FAN_START_DEFAULT_C10;
    int16_t lamp2_start = (cfg != NULL) ? cfg->temperature.lamp2_target_c10 : FAN_START_DEFAULT_C10;
    uint8_t i;

    /*
     * Fan demand per component. A failed NTC gives no usable temperature, so
     * fail safe with full cooling instead of treating it as "cold".
     */
    fan_auto_pwm[FAN_PCB] =
        ((sensor_fault_mask & (1U << TEMPERATURE_SENSOR_PCB)) != 0U) ? 100U :
        Temperature_Controller_LinearCooling(pcb, pcb_start,
            (int16_t)(pcb_start + FAN_FULL_DELTA_C10), ambient);

    fan_auto_pwm[FAN_LAMP1] =
        ((sensor_fault_mask & (1U << TEMPERATURE_SENSOR_LAMP1)) != 0U) ? 100U :
        Temperature_Controller_LinearCooling(lamp1, lamp1_start,
            (int16_t)(lamp1_start + FAN_FULL_DELTA_C10), ambient);

    fan_auto_pwm[FAN_LAMP2] =
        ((sensor_fault_mask & (1U << TEMPERATURE_SENSOR_LAMP2)) != 0U) ? 100U :
        Temperature_Controller_LinearCooling(lamp2, lamp2_start,
            (int16_t)(lamp2_start + FAN_FULL_DELTA_C10), ambient);

    /* Servo1 stays closed: the two lamp ventilation paths are in series. */
    Temperature_Controller_AutoServo(TEMPERATURE_SERVO_LAMP1, SERVO_CLOSED_ANGLE_DEG);

    if (sht41_sample_valid == 0U)
    {
        /* No valid terrarium reading: fail safe by stopping heat input. */
        terrarium_heat_request = 0U;
        Temperature_Controller_AutoServo(TEMPERATURE_SERVO_LAMP2, SERVO_CLOSED_ANGLE_DEG);
        fan_auto_pwm[FAN_TERRARIUM] = FAN_TERRARIUM_MIN_PERCENT;
    }
    else
    {
        /* Target for the current day/night period (set by the scheduler). */
        int16_t terrarium_target = terrarium_target_c10;

        /* 1 C total hysteresis band around the selected target. */
        if (terrarium_temperature_x10 <= (int16_t)(terrarium_target - TERRARIUM_HYSTERESIS_C10 / 2))
            terrarium_heat_request = 1U;
        else if (terrarium_temperature_x10 >= (int16_t)(terrarium_target + TERRARIUM_HYSTERESIS_C10 / 2))
            terrarium_heat_request = 0U;

        if (humidity_purge_override != 0U)
        {
            /* Purge mode takes priority: stop adding lamp heat and exhaust at 100%. */
            terrarium_heat_request = 0U;
            Temperature_Controller_AutoServo(TEMPERATURE_SERVO_LAMP2, SERVO_CLOSED_ANGLE_DEG);
            fan_auto_pwm[FAN_TERRARIUM] = 100U;
        }
        else
        {
            int32_t excess_c10 = (int32_t)terrarium_temperature_x10 - (int32_t)terrarium_target;
            int32_t raw_percent;
            int32_t ambient_delta_c10 = (int32_t)terrarium_temperature_x10 - (int32_t)ambient;
            int32_t ambient_cap;

            Temperature_Controller_AutoServo(TEMPERATURE_SERVO_LAMP2,
                (terrarium_heat_request != 0U) ? SERVO_OPEN_ANGLE_DEG : SERVO_CLOSED_ANGLE_DEG);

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
            fan_auto_pwm[FAN_TERRARIUM] = Temperature_Controller_ClampPercent(raw_percent);
        }
    }

    for (i = 0U; i < FAN_COUNT; i++)
    {
        Temperature_Controller_ApplyFanResolved((Fan_Channel_t)i);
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
    /* Start in the day period; the scheduler applies the real period as soon
       as the RTC holds a valid time. */
    day_mode = 1U;
    terrarium_target_c10 = (config != NULL)
        ? config->temperature.terrarium_day_target_c10
        : (int16_t)TERRARIUM_DEFAULT_TARGET_C10;
    sensor_fault_mask = 0U;
    terrarium_heat_request = 0U;
    humidity_purge_override = 0U;
    sht41_sample_valid = 0U;
    sht41_retry_tick = HAL_GetTick();
    telemetry_last_tick = HAL_GetTick();
    (void)Temperature_Controller_SHT41_Init();
    Debug_Printf("[Temperature] Automatic control enabled; terrarium target=%d.%d C until the scheduler sets the day/night period\r\n",
                 (int)(terrarium_target_c10 / 10), abs((int)(terrarium_target_c10 % 10)));
}

void Temperature_Controller_Update(void)
{
    HAL_StatusTypeDef result;
    int16_t sht_temperature;
    uint16_t sht_humidity;
    uint32_t now = HAL_GetTick();

    {
        uint8_t new_mask = 0U;

        if (Temperature_Controller_ReadNTC(ADC_Controller_GetValue(ADC_CH_LAMP1_NTC),
                &temperature_x10[TEMPERATURE_SENSOR_LAMP1]) == 0U)
            new_mask |= (1U << TEMPERATURE_SENSOR_LAMP1);

        if (Temperature_Controller_ReadNTC(ADC_Controller_GetValue(ADC_CH_LAMP2_NTC),
                &temperature_x10[TEMPERATURE_SENSOR_LAMP2]) == 0U)
            new_mask |= (1U << TEMPERATURE_SENSOR_LAMP2);

        if (Temperature_Controller_ReadNTC(ADC_Controller_GetValue(ADC_CH_PCB_NTC),
                &temperature_x10[TEMPERATURE_SENSOR_PCB]) == 0U)
            new_mask |= (1U << TEMPERATURE_SENSOR_PCB);

        /*
         * Ambient: a missing sensor is reported as -40.0 C (clearly invalid)
         * instead of a made-up 25.0 C. The control logic substitutes 25 C
         * internally (AMBIENT_FALLBACK_C10) so cooling decisions stay sane.
         */
        if (Temperature_Controller_ReadNTC(ADC_Controller_GetValue(ADC_CH_SPARE),
                &temperature_x10[TEMPERATURE_SENSOR_AMBIENT]) == 0U)
            new_mask |= (1U << TEMPERATURE_SENSOR_AMBIENT);

        if (new_mask != sensor_fault_mask)
        {
            sensor_fault_mask = new_mask;
            Debug_Printf("[Temperature] NTC fault mask=0x%02X (bit0=Lamp1 bit1=Lamp2 bit2=PCB bit3=Ambient)\r\n",
                         (unsigned int)sensor_fault_mask);
        }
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
            int16_t target = terrarium_target_c10;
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
    status->sensor_fault_mask = sensor_fault_mask;
    for (i = 0U; i < FAN_COUNT; i++) status->fan_pwm[i] = fan_pwm[i];
    for (i = 0U; i < TEMPERATURE_SERVO_COUNT; i++) status->servo_angle_deg[i] = servo_angle[i];
}
