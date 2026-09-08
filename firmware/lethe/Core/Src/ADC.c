#include "ADC.h"


extern ADC_HandleTypeDef hadc1;


/*
 * DMA buffer
 *
 * This buffer is continuously updated by DMA.
 *
 * ADC rank:
 *
 * [0]  Lamp1_NTC
 * [1]  Lamp2_NTC
 * [2]  PCB_NTC
 * [3]  monitor_3V3
 * [4]  monitor_5V
 * [5]  monitor_+24V
 * [6]  monitor_24V_B
 * [7]  monitor_24V_C
 * [8]  monitor_24V_D
 * [9]  monitor_24V_E
 * [10] monitor_24V_F
 * [11] spare_monitor
 */
static volatile uint16_t adc_dma_buffer[ADC_CHANNEL_COUNT];


/**
 * @brief Start ADC + DMA acquisition.
 *
 * ADC is triggered by TIM3 TRGO.
 * TIM3 generates one update event every 1 ms.
 *
 * DMA operates in circular mode, so the buffer is
 * continuously overwritten with the newest measurements.
 */
void ADC_Controller_Init(void)
{
    HAL_ADC_Start_DMA(
        &hadc1,
        (uint32_t *)adc_dma_buffer,
        ADC_CHANNEL_COUNT
    );
}


/**
 * @brief ADC application update.
 *
 * Nothing needs to be done here.
 *
 * ADC + DMA are running completely in hardware.
 */
void ADC_Controller_Update(void)
{
    /* Nothing to do */
}


/**
 * @brief Get the latest ADC value.
 *
 * @param channel ADC channel/rank from ADC_Channel_t.
 *
 * @return Raw 12-bit ADC value (0...4095).
 */
uint16_t ADC_Controller_GetValue(ADC_Channel_t channel)
{
    if (channel >= ADC_CHANNEL_COUNT)
    {
        return 0;
    }

    return adc_dma_buffer[channel];
}
