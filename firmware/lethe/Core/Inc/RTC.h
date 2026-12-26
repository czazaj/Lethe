#ifndef RTC_H
#define RTC_H

#include "main.h"
#include <stdint.h>

HAL_StatusTypeDef RTC_Lethe_Init(void);

HAL_StatusTypeDef RTC_Lethe_SetTime(
    uint8_t hour,
    uint8_t minute,
    uint8_t second);

HAL_StatusTypeDef RTC_Lethe_SetDate(
    uint8_t weekday,
    uint8_t day,
    uint8_t month,
    uint8_t year);

HAL_StatusTypeDef RTC_Lethe_GetTime(
    RTC_TimeTypeDef *time,
    RTC_DateTypeDef *date);

uint32_t RTC_Lethe_GetUnixLikeSeconds(void);

uint16_t RTC_Lethe_MinutesOfDay(void);
uint32_t RTC_Lethe_SecondsOfDay(void);
uint8_t RTC_Lethe_IsTimeValid(void);

#endif
