/* Host test for rails E (disconnected) and F (normal 24 V rail). */
#include <assert.h>
#include <stdio.h>
#include "Voltage_controller.h"
#include "ADC.h"

uint8_t LETHE_DEBUG_MODE = 0U;
static uint32_t tick;
static uint16_t adc[ADC_CHANNEL_COUNT];
static int f_pin, f_offs;

void Debug_Printf(const char *f, ...) { (void)f; }
uint32_t HAL_GetTick(void) { return tick; }
uint16_t ADC_Controller_GetValue(ADC_Channel_t c) { return adc[c]; }
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s)
{
    if ((p == GPIOD) && (pin == GPIO_PIN_9)) { f_pin = s; f_offs += (s == GPIO_PIN_RESET); }
}
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p, uint16_t pin)
{
    (void)p; (void)pin; return GPIO_PIN_RESET;
}

static void run(void) { for (int i = 0; i < 3; i++) { tick += 600U; Voltage_Controller_Update(); } }

int main(void)
{
    adc[ADC_CH_3V3] = 2048; adc[ADC_CH_5V] = 3100;
    for (int c = ADC_CH_24V_A; c <= ADC_CH_24V_F; c++) adc[c] = 2708; /* 24 V */
    adc[ADC_CH_24V_E] = 1234; /* floating */

    Voltage_Controller_Init();
    tick = 5000U; run();
    assert(f_pin == 1 && !Voltage_Controller_HasFault());
    assert(Voltage_Controller_GetVoltage(VOLTAGE_RAIL_24V_E) == 0U);
    uint16_t mv = Voltage_Controller_GetVoltage(VOLTAGE_RAIL_24V_F);
    assert(mv > 23900U && mv < 24100U);

    assert(Voltage_Controller_SetRail(VOLTAGE_RAIL_24V_F, 0U) == HAL_OK && f_pin == 0);
    assert(Voltage_Controller_SetRail(VOLTAGE_RAIL_24V_F, 1U) == HAL_OK && f_pin == 1);
    f_offs = 0;
    assert(Voltage_Controller_SetRail(VOLTAGE_RAIL_24V_E, 1U) == HAL_ERROR);

    adc[ADC_CH_24V_F] = 0; run();
    assert(Voltage_Controller_GetRailFault(VOLTAGE_RAIL_24V_F));
    assert(f_pin == 0 && f_offs == 1); /* switched off like 24V_B */

    puts("RAIL TESTS PASSED");
    return 0;
}
