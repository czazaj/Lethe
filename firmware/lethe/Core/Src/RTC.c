#include "RTC.h"
#include "Debug.h"

extern RTC_HandleTypeDef hrtc;

HAL_StatusTypeDef RTC_Lethe_Init(void)
{
    RTC_TimeTypeDef t;
    RTC_DateTypeDef d;

    HAL_RTC_GetTime(&hrtc,&t,RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&hrtc,&d,RTC_FORMAT_BIN);

    Debug_Printf(
        "[RTC] %02u:%02u:%02u %02u/%02u/20%02u\r\n",
        t.Hours,
        t.Minutes,
        t.Seconds,
        d.Date,
        d.Month,
        d.Year);

    return HAL_OK;
}

HAL_StatusTypeDef RTC_Lethe_SetTime(
    uint8_t h,
    uint8_t m,
    uint8_t s)
{
    RTC_TimeTypeDef t={0};

    t.Hours=h;
    t.Minutes=m;
    t.Seconds=s;

    return HAL_RTC_SetTime(
        &hrtc,
        &t,
        RTC_FORMAT_BIN);
}

HAL_StatusTypeDef RTC_Lethe_SetDate(
    uint8_t w,
    uint8_t d,
    uint8_t mo,
    uint8_t y)
{
    RTC_DateTypeDef date={0};

    date.WeekDay=w;
    date.Date=d;
    date.Month=mo;
    date.Year=y;

    return HAL_RTC_SetDate(
        &hrtc,
        &date,
        RTC_FORMAT_BIN);
}

HAL_StatusTypeDef RTC_Lethe_GetTime(
    RTC_TimeTypeDef *t,
    RTC_DateTypeDef *d)
{
    HAL_RTC_GetTime(&hrtc,t,RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&hrtc,d,RTC_FORMAT_BIN);
    return HAL_OK;
}

uint16_t RTC_Lethe_MinutesOfDay(void)
{
    RTC_TimeTypeDef t;
    RTC_DateTypeDef d;

    RTC_Lethe_GetTime(&t,&d);

    return (uint16_t)(t.Hours*60+t.Minutes);
}

uint32_t RTC_Lethe_GetUnixLikeSeconds(void)
{
    RTC_TimeTypeDef t;
    RTC_DateTypeDef d;

    RTC_Lethe_GetTime(&t,&d);

    return
        (((uint32_t)d.Date)*86400UL)+
        (((uint32_t)t.Hours)*3600UL)+
        (((uint32_t)t.Minutes)*60UL)+
        t.Seconds;
}

uint32_t RTC_Lethe_SecondsOfDay(void)
{
    RTC_TimeTypeDef t;
    RTC_DateTypeDef d;

    RTC_Lethe_GetTime(&t,&d);

    return (uint32_t)t.Hours*3600UL+(uint32_t)t.Minutes*60UL+t.Seconds;
}

/* The RTC starts in year 00; a real date means it was set over the link. */
uint8_t RTC_Lethe_IsTimeValid(void)
{
    RTC_TimeTypeDef t;
    RTC_DateTypeDef d;

    RTC_Lethe_GetTime(&t,&d);

    return (d.Year >= 24U) ? 1U : 0U;
}
