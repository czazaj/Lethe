#include "SH1106.h"


extern I2C_HandleTypeDef hi2c2;


/*
 * Most SH1106 128x64 I2C modules use address 0x3C.
 *
 * STM32 HAL expects the 7-bit address shifted left by 1.
 */
#define SH1106_I2C_ADDR    (0x3C << 1)


u8g2_t sh1106;


/* ============================================================
 * U8g2 I2C callback
 * ============================================================ */

static uint8_t SH1106_I2C_Callback(u8x8_t *u8x8,
                                    uint8_t msg,
                                    uint8_t arg_int,
                                    void *arg_ptr)
{
    (void)u8x8;

    static uint8_t buffer[256];
    static uint8_t buf_idx;

    switch (msg)
    {
        case U8X8_MSG_BYTE_INIT:
            /*
             * I2C1 is initialized by STM32CubeMX.
             */
            break;


        case U8X8_MSG_BYTE_START_TRANSFER:
            buf_idx = 0;
            break;


        case U8X8_MSG_BYTE_SEND:
        {
            uint8_t *data = (uint8_t *)arg_ptr;
            while (arg_int--)
            {
                buffer[buf_idx++] = *data++;
            }
            break;
        }

        case U8X8_MSG_BYTE_END_TRANSFER:

            if (HAL_I2C_Master_Transmit(&hi2c2,
                                        u8x8_GetI2CAddress(u8x8),
                                        buffer,
                                        buf_idx,
                                        100U) != HAL_OK)
            {
                return 0;
            }

            break;

        default:
            break;
    }

    return 1;
}


/* ============================================================
 * U8g2 GPIO / delay callback
 * ============================================================ */

static uint8_t SH1106_GPIO_Callback(u8x8_t *u8x8,
                                     uint8_t msg,
                                     uint8_t arg_int,
                                     void *arg_ptr)
{
    (void)u8x8;
    (void)arg_ptr;

    switch (msg)
    {
        case U8X8_MSG_GPIO_AND_DELAY_INIT:
            break;


        case U8X8_MSG_DELAY_MILLI:
            HAL_Delay(arg_int);
            break;


        case U8X8_MSG_GPIO_RESET:
            /*
             * No external OLED reset pin is being used.
             */
            break;


        default:
            break;
    }

    return 1;
}


/* ============================================================
 * Initialization
 * ============================================================ */

HAL_StatusTypeDef SH1106_Init(void)
{
    u8g2_Setup_sh1106_i2c_128x64_noname_f(
        &sh1106,
        U8G2_R0,
        SH1106_I2C_Callback,
        SH1106_GPIO_Callback
    );

    u8g2_SetI2CAddress(&sh1106, SH1106_I2C_ADDR);
    u8g2_InitDisplay(&sh1106);

    u8g2_SetPowerSave(&sh1106, 0);

    u8g2_ClearBuffer(&sh1106);

    u8g2_SendBuffer(&sh1106);

    return HAL_OK;
}


/* ============================================================
 * Drawing helpers
 * ============================================================ */

void SH1106_Clear(void)
{
    u8g2_ClearBuffer(&sh1106);
}


void SH1106_SendBuffer(void)
{
    u8g2_SendBuffer(&sh1106);
}


void SH1106_SetFont(const uint8_t *font)
{
    u8g2_SetFont(&sh1106, font);
}


void SH1106_DrawString(uint8_t x,
                       uint8_t y,
                       const char *text)
{
    u8g2_DrawStr(&sh1106, x, y, text);
}


void SH1106_DrawLine(uint8_t x1,
                     uint8_t y1,
                     uint8_t x2,
                     uint8_t y2)
{
    u8g2_DrawLine(&sh1106, x1, y1, x2, y2);
}


void SH1106_DrawFrame(uint8_t x,
                      uint8_t y,
                      uint8_t width,
                      uint8_t height)
{
    u8g2_DrawFrame(&sh1106, x, y, width, height);
}


void SH1106_DrawBox(uint8_t x,
                    uint8_t y,
                    uint8_t width,
                    uint8_t height)
{
    u8g2_DrawBox(&sh1106, x, y, width, height);
}
