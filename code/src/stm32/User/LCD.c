#include "LCD.h"
#include "SPI.h"
#include "delay.h"
#include "stm32f10x.h"
#include "../Static/lcd_test_photo_rgb565.h"

enum
{
    // ST7735 模组的可视区起点随面板版本而异。
    LCD_X_OFFSET = 0,
    LCD_Y_OFFSET = 0,
    LCD_CS = GPIO_Pin_12,
    LCD_DC = GPIO_Pin_10,
    LCD_RST = GPIO_Pin_11
};

// 先发送命令，再在同一次片选内发送参数或像素。
static void LCD_BeginWrite(uint8_t command)
{
    GPIO_ResetBits(GPIOB, LCD_DC);
    GPIO_ResetBits(GPIOB, LCD_CS);
    SPI2_SendByte(command);
    GPIO_SetBits(GPIOB, LCD_DC);
}

static void LCD_Command(uint8_t command, const uint8_t *data, uint16_t length)
{
    LCD_BeginWrite(command);
    for (uint16_t i = 0U; i < length; ++i)
    {
        SPI2_SendByte(data[i]);
    }
    GPIO_SetBits(GPIOB, LCD_CS);
}

static void LCD_SetAddressRange(uint8_t command, uint16_t start, uint16_t end)
{
    const uint8_t data[] = {
        (uint8_t)(start >> 8), (uint8_t)start,
        (uint8_t)(end >> 8), (uint8_t)end
    };
    LCD_Command(command, data, sizeof(data));
}

static void LCD_BeginPixels(uint16_t x, uint16_t y, uint16_t width, uint16_t height)
{
    x += LCD_X_OFFSET;
    y += LCD_Y_OFFSET;
    LCD_SetAddressRange(0x2AU, x, x + width - 1U);
    LCD_SetAddressRange(0x2BU, y, y + height - 1U);
    LCD_BeginWrite(0x2CU);
}

void LCD_Init(void)
{
    GPIO_InitTypeDef gpio;
    // 1.8 英寸 128×160 ST7735R/S 面板的帧率、电源和像素格式。
    static const struct
    {
        uint8_t command;
        uint8_t length;
        uint8_t data[6];
    } panel_init[] = {
        {0xB1U, 3U, {0x01U, 0x2CU, 0x2DU}}, // 正常模式帧率
        {0xB2U, 3U, {0x01U, 0x2CU, 0x2DU}}, // 空闲模式帧率
        {0xB3U, 6U, {0x01U, 0x2CU, 0x2DU, 0x01U, 0x2CU, 0x2DU}}, // 部分显示帧率
        {0xB4U, 1U, {0x07U}},               // 反转方式
        {0xC0U, 3U, {0xA2U, 0x02U, 0x84U}}, // 电源控制 1
        {0xC1U, 1U, {0xC5U}},               // 电源控制 2
        {0xC2U, 2U, {0x0AU, 0x00U}},         // 电源控制 3
        {0xC3U, 2U, {0x8AU, 0x2AU}},         // 电源控制 4
        {0xC4U, 2U, {0x8AU, 0xEEU}},         // 电源控制 5
        {0xC5U, 1U, {0x0EU}},               // 公共电极电压
        {0x20U, 0U, {0U}},                 // 关闭显示反相
        {0x36U, 1U, {0x68U}},               // MX | MV | BGR，相对原竖屏逆时针旋转 90°
        {0x3AU, 1U, {0x05U}}                // RGB565，每像素发送 2 字节
    };

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    // PB12 为低有效片选，PB10 为数据/命令选择，PB11 为低有效复位。
    GPIO_SetBits(GPIOB, LCD_CS);
    GPIO_ResetBits(GPIOB, LCD_DC | LCD_RST);
    gpio.GPIO_Pin = LCD_DC | LCD_RST | LCD_CS;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOB, &gpio);

    // 保持片选无效，完成硬件复位并等待屏幕稳定。
    delay_ms(10);
    GPIO_SetBits(GPIOB, LCD_RST);
    delay_ms(120);

    LCD_Command(0x11U, 0, 0U); // 退出睡眠
    delay_ms(120);
    for (uint16_t i = 0U; i < sizeof(panel_init) / sizeof(panel_init[0]); ++i)
    {
        LCD_Command(panel_init[i].command, panel_init[i].data, panel_init[i].length);
    }
    LCD_Command(0x13U, 0, 0U); // 正常显示模式
    delay_ms(10);
}

void LCD_Send(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
              const uint8_t *pixels, uint32_t length)
{
    if (pixels == 0 || width == 0U || height == 0U ||
        (uint32_t)x + width > LCD_WIDTH || (uint32_t)y + height > LCD_HEIGHT ||
        length != 2UL * width * height)
    {
        return;
    }

    LCD_BeginPixels(x, y, width, height);
    for (uint32_t i = 0U; i < length; ++i)
    {
        SPI2_SendByte(pixels[i]);
    }
    GPIO_SetBits(GPIOB, LCD_CS);
    LCD_Command(0x29U, 0, 0U);
}

static const uint8_t digits[][7] = {
        {0x0EU, 0x11U, 0x13U, 0x15U, 0x19U, 0x11U, 0x0EU}, // 0
        {0x04U, 0x0CU, 0x04U, 0x04U, 0x04U, 0x04U, 0x0EU}, // 1
        {0x0EU, 0x11U, 0x01U, 0x02U, 0x04U, 0x08U, 0x1FU}, // 2
        {0x1EU, 0x01U, 0x01U, 0x0EU, 0x01U, 0x01U, 0x1EU}, // 3
        {0x02U, 0x06U, 0x0AU, 0x12U, 0x1FU, 0x02U, 0x02U}, // 4
        {0x1FU, 0x10U, 0x10U, 0x1EU, 0x01U, 0x01U, 0x1EU}, // 5
        {0x0EU, 0x10U, 0x10U, 0x1EU, 0x11U, 0x11U, 0x0EU}, // 6
        {0x1FU, 0x01U, 0x02U, 0x04U, 0x08U, 0x08U, 0x08U}, // 7
        {0x0EU, 0x11U, 0x11U, 0x0EU, 0x11U, 0x11U, 0x0EU}, // 8
        {0x0EU, 0x11U, 0x11U, 0x0FU, 0x01U, 0x01U, 0x0EU}  // 9
};
static const uint8_t blank[7] = {0U};

static const uint8_t question[7] = {0x0E, 0x11, 1, 2, 4, 0, 4};
enum { BLE_WIDTH = 52, STATUS_TOP = LCD_HEIGHT - 28 };

static void LCD_DrawGlyphs(uint16_t left, uint16_t top, uint16_t width,
                           uint16_t errors, const uint8_t *const *glyphs, uint16_t count)
{
    enum
    {
        SCALE = 2,
        CELL_WIDTH = 6,
        GLYPH_HEIGHT = sizeof(blank),
        PADDING = 4
    };
    const uint16_t text_width = count * CELL_WIDTH * SCALE;
    const uint16_t margin = (width - text_width) / 2U;

    LCD_BeginPixels(left, top, width, GLYPH_HEIGHT * SCALE + 2U * PADDING);
    for (uint16_t y = 0U; y < GLYPH_HEIGHT * SCALE + 2U * PADDING; ++y)
    {
        for (uint16_t x = 0U; x < width; ++x)
        {
            uint16_t pixel = 0U;
            if (x >= margin && x < margin + text_width &&
                y >= PADDING && y < PADDING + GLYPH_HEIGHT * SCALE)
            {
                uint16_t column = (x - margin) / SCALE;
                uint8_t bits = glyphs[column / CELL_WIDTH][(y - PADDING) / SCALE];
                if (bits & (0x10U >> (column % CELL_WIDTH)))
                {
                    pixel = (errors & (1U << (column / CELL_WIDTH))) ? 0xF800U : 0xFFFFU;
                }
            }
            SPI2_SendByte((uint8_t)(pixel >> 8));
            SPI2_SendByte((uint8_t)pixel);
        }
    }
    GPIO_SetBits(GPIOB, LCD_CS);
    LCD_Command(0x29U, 0, 0U);
}

void LCD_ShowBatteryVoltage(uint16_t millivolts)
{
    static const uint8_t point[] = {0U, 0U, 0U, 0U, 0U, 0x0CU, 0x0CU};
    static const uint8_t unit_v[] = {0x11U, 0x11U, 0x11U, 0x11U, 0x11U, 0x0AU, 0x04U};
    const uint16_t centivolts = (millivolts + 5U) / 10U;
    const uint8_t *const glyphs[] = {
        centivolts >= 1000U ? digits[centivolts / 1000U] : blank,
        digits[centivolts / 100U % 10U], point,
        digits[centivolts / 10U % 10U], digits[centivolts % 10U], unit_v
    };
    LCD_DrawGlyphs(BLE_WIDTH, STATUS_TOP, LCD_WIDTH - BLE_WIDTH, 0U,
                   glyphs, sizeof(glyphs) / sizeof(glyphs[0]));
}

void LCD_ShowButtonHistory(uint8_t history)
{
    static const uint8_t letter_k[] = {0x11U, 0x12U, 0x14U, 0x18U, 0x14U, 0x12U, 0x11U};
    static const uint8_t letter_e[] = {0x1FU, 0x10U, 0x10U, 0x1EU, 0x10U, 0x10U, 0x1FU};
    static const uint8_t letter_y[] = {0x11U, 0x11U, 0x0AU, 0x04U, 0x04U, 0x04U, 0x04U};
    const uint8_t *const glyphs[] = {
        letter_k, letter_e, letter_y, blank,
        digits[(history >> 2) & 1U], digits[(history >> 1) & 1U], digits[history & 1U]
    };
    LCD_DrawGlyphs(18U, 6U, 92U, 0U, glyphs, sizeof(glyphs) / sizeof(glyphs[0]));
}

void LCD_ShowMarks(const char *marks)
{
    static const uint8_t dot[7] = {0, 0, 0, 0x0CU, 0x0CU, 0, 0};
    static const uint8_t dash[7] = {0, 0, 0, 0x1FU, 0x1FU, 0, 0};
    const uint8_t *glyphs[LCD_WIDTH / 12];
    uint16_t count = 0;
    while (count < LCD_WIDTH / 12 && marks[count] != '\0')
    {
        glyphs[count] = marks[count] == '.' ? dot : dash;
        ++count;
    }
    LCD_DrawGlyphs(0U, 6U, LCD_WIDTH, 0U, glyphs, count);
}

static const uint8_t letters[26][7] = {
    {0x0EU, 0x11U, 0x11U, 0x1FU, 0x11U, 0x11U, 0x11U}, // A
    {0x1EU, 0x11U, 0x11U, 0x1EU, 0x11U, 0x11U, 0x1EU}, // B
    {0x0EU, 0x11U, 0x10U, 0x10U, 0x10U, 0x11U, 0x0EU}, // C
    {0x1EU, 0x11U, 0x11U, 0x11U, 0x11U, 0x11U, 0x1EU}, // D
    {0x1FU, 0x10U, 0x10U, 0x1EU, 0x10U, 0x10U, 0x1FU}, // E
    {0x1FU, 0x10U, 0x10U, 0x1EU, 0x10U, 0x10U, 0x10U}, // F
    {0x0EU, 0x11U, 0x10U, 0x17U, 0x11U, 0x11U, 0x0FU}, // G
    {0x11U, 0x11U, 0x11U, 0x1FU, 0x11U, 0x11U, 0x11U}, // H
    {0x0EU, 0x04U, 0x04U, 0x04U, 0x04U, 0x04U, 0x0EU}, // I
    {0x07U, 0x02U, 0x02U, 0x02U, 0x12U, 0x12U, 0x0CU}, // J
    {0x11U, 0x12U, 0x14U, 0x18U, 0x14U, 0x12U, 0x11U}, // K
    {0x10U, 0x10U, 0x10U, 0x10U, 0x10U, 0x10U, 0x1FU}, // L
    {0x11U, 0x1BU, 0x15U, 0x15U, 0x11U, 0x11U, 0x11U}, // M
    {0x11U, 0x19U, 0x15U, 0x13U, 0x11U, 0x11U, 0x11U}, // N
    {0x0EU, 0x11U, 0x11U, 0x11U, 0x11U, 0x11U, 0x0EU}, // O
    {0x1EU, 0x11U, 0x11U, 0x1EU, 0x10U, 0x10U, 0x10U}, // P
    {0x0EU, 0x11U, 0x11U, 0x11U, 0x15U, 0x12U, 0x0DU}, // Q
    {0x1EU, 0x11U, 0x11U, 0x1EU, 0x14U, 0x12U, 0x11U}, // R
    {0x0FU, 0x10U, 0x10U, 0x0EU, 0x01U, 0x01U, 0x1EU}, // S
    {0x1FU, 0x04U, 0x04U, 0x04U, 0x04U, 0x04U, 0x04U}, // T
    {0x11U, 0x11U, 0x11U, 0x11U, 0x11U, 0x11U, 0x0EU}, // U
    {0x11U, 0x11U, 0x11U, 0x11U, 0x11U, 0x0AU, 0x04U}, // V
    {0x11U, 0x11U, 0x11U, 0x15U, 0x15U, 0x15U, 0x0AU}, // W
    {0x11U, 0x11U, 0x0AU, 0x04U, 0x0AU, 0x11U, 0x11U}, // X
    {0x11U, 0x11U, 0x0AU, 0x04U, 0x04U, 0x04U, 0x04U}, // Y
    {0x1FU, 0x01U, 0x02U, 0x04U, 0x08U, 0x10U, 0x1FU}, // Z
};

void LCD_ShowBle(BleStatus status)
{
    const uint8_t *const glyphs[] = {
        letters['B' - 'A'], letters['L' - 'A'], letters['E' - 'A'],
        status == BLE_UNKNOWN ? question : digits[status == BLE_CONNECTED]
    };
    LCD_DrawGlyphs(0U, STATUS_TOP, BLE_WIDTH, 0U, glyphs, 4U);
}

void LCD_ShowText(const char text[LCD_MORSE_TEXT_WIDTH])
{
    const uint8_t *glyphs[LCD_MORSE_TEXT_WIDTH];
    uint16_t errors = 0U;
    for (uint16_t i = 0; i < LCD_MORSE_TEXT_WIDTH; ++i)
    {
        char letter = text[i];
        if (letter == '?')
        {
            glyphs[i] = question;
            errors |= 1U << i;
        }
        else if (letter >= '0' && letter <= '9')
        {
            glyphs[i] = digits[letter - '0'];
        }
        else
        {
            glyphs[i] = letter >= 'A' && letter <= 'Z' ? letters[letter - 'A'] : blank;
        }
    }
    LCD_DrawGlyphs(0U, 30U, LCD_WIDTH, errors, glyphs, LCD_MORSE_TEXT_WIDTH);
}

const uint8_t *LCD_GetBackgroundPixels(void)
{
    return lcd_test_photo_rgb565;
}

void LCD_ShowBackground(void)
{
    LCD_Send(0U, 0U, LCD_WIDTH, LCD_HEIGHT, lcd_test_photo_rgb565,
             sizeof(lcd_test_photo_rgb565));
}

void LCD_TestText(void)
{
    // “SPI TEST”的 5×7 点阵，按字符、从上到下排列。
    static const uint8_t glyphs[][7] = {
        {0x0FU, 0x10U, 0x10U, 0x0EU, 0x01U, 0x01U, 0x1EU}, // S
        {0x1EU, 0x11U, 0x11U, 0x1EU, 0x10U, 0x10U, 0x10U}, // P
        {0x0EU, 0x04U, 0x04U, 0x04U, 0x04U, 0x04U, 0x0EU}, // I
        {0U},                                                // 空格
        {0x1FU, 0x04U, 0x04U, 0x04U, 0x04U, 0x04U, 0x04U}, // T
        {0x1FU, 0x10U, 0x10U, 0x1EU, 0x10U, 0x10U, 0x1FU}, // E
        {0x0FU, 0x10U, 0x10U, 0x0EU, 0x01U, 0x01U, 0x1EU}, // S
        {0x1FU, 0x04U, 0x04U, 0x04U, 0x04U, 0x04U, 0x04U}  // T
    };
    enum
    {
        GLYPH_COUNT = sizeof(glyphs) / sizeof(glyphs[0]),
        GLYPH_WIDTH = 5,
        GLYPH_HEIGHT = sizeof(glyphs[0]),
        CELL_WIDTH = GLYPH_WIDTH + 1,
        SCALE = 2,
        TEXT_WIDTH = GLYPH_COUNT * CELL_WIDTH * SCALE,
        TEXT_HEIGHT = GLYPH_HEIGHT * SCALE
    };
    uint8_t row_pixels[TEXT_WIDTH];

    LCD_BeginPixels(0U, 0U, LCD_WIDTH, LCD_HEIGHT);
    for (uint32_t i = 0U; i < 2UL * LCD_WIDTH * LCD_HEIGHT; ++i)
    {
        SPI2_SendByte(0x00U);
    }
    GPIO_SetBits(GPIOB, LCD_CS);

    LCD_BeginPixels((LCD_WIDTH - TEXT_WIDTH) / 2U, (LCD_HEIGHT - TEXT_HEIGHT) / 2U,
                    TEXT_WIDTH, TEXT_HEIGHT);
    for (uint16_t row = 0U; row < GLYPH_HEIGHT; ++row)
    {
        for (uint16_t x = 0U; x < TEXT_WIDTH; ++x)
        {
            uint16_t col = (x / SCALE) % CELL_WIDTH;
            uint16_t glyph = x / (SCALE * CELL_WIDTH);
            uint8_t mask = (uint8_t)(0x10U >> col);
            row_pixels[x] = (glyphs[glyph][row] & mask) ? 0xFFU : 0x00U;
        }
        for (uint16_t repeat = 0U; repeat < SCALE; ++repeat)
        {
            for (uint16_t x = 0U; x < TEXT_WIDTH; ++x)
            {
                // 白色和黑色的 RGB565 高低字节相同。
                SPI2_SendByte(row_pixels[x]);
                SPI2_SendByte(row_pixels[x]);
            }
        }
    }
    GPIO_SetBits(GPIOB, LCD_CS);
    LCD_Command(0x29U, 0, 0U); // 显存写完后点亮显示
}

void LCD_Show(void)
{
    LCD_TestText();
}
