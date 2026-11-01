#ifndef ADC_H
#define ADC_H

#include "main.h"

#define ADC_CHANNEL_COUNT    12U
#define ADC_INDEX_ENVIRONMENT_NTC 11U
/*
 * ADC buffer indexes.
 * These correspond to the ADC ranks configured in CubeMX.
 */
typedef enum
{
    ADC_CH_LAMP1_NTC = 0,
    ADC_CH_LAMP2_NTC,
    ADC_CH_PCB_NTC,
    ADC_CH_3V3,
    ADC_CH_5V,
    ADC_CH_24V_A,
    ADC_CH_24V_B,
    ADC_CH_24V_C,
    ADC_CH_24V_D,
    ADC_CH_24V_E,
    ADC_CH_12V_F,
    ADC_CH_SPARE

} ADC_Channel_t;


void ADC_Controller_Init(void);

uint16_t ADC_Controller_GetValue(ADC_Channel_t channel);

#endif /* ADC_H */
