/* Host test for LED/WATER RESET. Run: tests/firmware/run.sh */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "FRAM_config.h"
#include "Gateway_Handle.h"
#include "Scheduler.h"

static char last[256];
static FlashConfigData_t cfg, factory;
static unsigned led_reapplied, water_reapplied;

/* Mocks */
void ESP32_SendText(const char *t) { snprintf(last, sizeof(last), "%s", t); }
void Debug_Printf(const char *f, ...) { (void)f; }
UART_HandleTypeDef huart2; /* Instance NULL keeps FRAM diagnostics off */
FlashConfigData_t *Flash_Config_GetData(void) { return &cfg; }
const FlashConfigData_t *Flash_Config_GetDefaultData(void) { return &factory; }
void Scheduler_ReapplyLed(uint8_t c) { led_reapplied |= 1U << c; }
void Scheduler_ReapplyWater(uint8_t a) { water_reapplied |= 1U << a; }

static void expect(const char *cmd, const char *reply)
{
    Gateway_HandleCommand(cmd);
    if (strstr(last, reply) != last) { printf("%s -> %s", cmd, last); assert(0); }
}

static void modify(void)
{
    memset(&cfg, 0, sizeof(cfg));
    cfg.system.config_version = FRAM_CONFIG_VERSION;
    cfg.temperature.night_start_minute = 1U;
}

int main(void)
{
    FlashConfigData_t before, def;
    char cmd[32];

    Flash_Config_SetDefaults(&def);
    assert(Flash_Config_IsValid(&def));
    assert(def.led.channel[0].rise_start_minute == 480U);
    assert(def.led.channel[0].fall_duration_minutes == 30U);

    /* factory left zeroed: the unreadable-FRAM fallback; then a real record */
    for (int pass = 0; pass < 2; pass++)
    {
        for (unsigned ch = 0; ch < 4U; ch++)
        {
            modify(); before = cfg; led_reapplied = 0U;
            snprintf(cmd, sizeof(cmd), "LED RESET %u", ch);
            expect(cmd, "ACK,LED_RESET_USE_CONFIG_SAVE");
            before.led.channel[ch] = def.led.channel[ch];
            assert(memcmp(&cfg, &before, sizeof(cfg)) == 0);
            assert(led_reapplied == (1U << ch) && Flash_Config_IsValid(&cfg));
        }

        for (unsigned a = 0; a < 3U; a++)
        {
            modify(); before = cfg; water_reapplied = 0U;
            snprintf(cmd, sizeof(cmd), "WATER RESET %u", a);
            expect(cmd, "ACK,WATER_RESET_USE_CONFIG_SAVE");
            if (a == 0U) before.water.sprinklers = def.water.sprinklers;
            if (a == 1U) before.water.waterfall = def.water.waterfall;
            if (a == 2U) before.water.mist = def.water.mist;
            assert(memcmp(&cfg, &before, sizeof(cfg)) == 0);
            assert(water_reapplied == (1U << a) && Flash_Config_IsValid(&cfg));
        }

        factory = def;
    }

    before = cfg;
    expect("LED RESET 6", "ERR,LED_RANGE");
    expect("WATER RESET 3", "ERR,WATER_RANGE");
    expect("LED RESET", "ERR,LED_FORMAT");
    expect("WATER RESET 1 x", "ERR,WATER_FORMAT");
    assert(memcmp(&cfg, &before, sizeof(cfg)) == 0);

    puts("RESET TESTS PASSED");
    return 0;
}
