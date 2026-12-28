#ifndef LCD_H
#define LCD_H

#include <stdint.h>
#include "BleStatus.h"

enum { LCD_WIDTH = 128, LCD_HEIGHT = 160 };
enum { LCD_MORSE_TEXT_WIDTH = 10 };

// 初始化控制引脚和 ST7735，调用前先执行 Delay_Init() 和 SPI2_Init()。
void LCD_Init(void);

// LCD_Init() 完成后，通过 SPI2 显示测试文字。
void LCD_Show(void);

// 在屏幕底部显示电池电压，参数单位为 mV。
void LCD_ShowBatteryVoltage(uint16_t millivolts);

// 在屏幕顶部从旧到新显示最近三个按键周期。
void LCD_ShowButtonHistory(uint8_t history);

// 顶部显示本字母的点划，下一行显示最近译出的字符。
void LCD_ShowMarks(const char *marks);
void LCD_ShowText(const char text[LCD_MORSE_TEXT_WIDTH]);
void LCD_ShowBle(BleStatus status);

// LCD_Init() 后写入矩形像素。RGB565 按行排列，高字节在前。
// 窗口越界或数据长度与窗口不匹配时直接返回。
void LCD_Send(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
              const uint8_t *pixels, uint32_t length);

// 返回片内 Flash 中的 LCD_WIDTH × LCD_HEIGHT 个 RGB565 像素，高字节在前。
const uint8_t *LCD_GetBackgroundPixels(void);

// 初始化 LCD 后调用，分别绘制整屏背景和 SPI TEST 测试文字。
void LCD_ShowBackground(void);
void LCD_TestText(void);

#endif
