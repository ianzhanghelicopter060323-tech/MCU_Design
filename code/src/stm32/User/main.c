#include "ADC.h"
#include "Beep.h"
#include "Flash.h"
#include "LCD.h"
#include "Morse.h"
#include "RAM.h"
#include "SPI.h"
#include "Telegraph.h"
#include "UART.h"
#include "delay.h"
#include <string.h>

static Morse morse;
static char recent_text[LCD_MORSE_TEXT_WIDTH];
static uint8_t text_length;

static void AppendText(char letter)
{
    if (text_length == sizeof(recent_text))
    {
        memmove(recent_text, recent_text + 1, sizeof(recent_text) - 1U);
        --text_length;
    }
    recent_text[text_length++] = letter;
}

static void DrainMorseSymbols(void)
{
    MorseSymbol symbol;
    while (Morse_PopSymbol(&morse, &symbol))
    {
        // 结算会清空点划。仅非空字符结算失败时显示问号。
        bool settling = symbol == MORSE_CHAR_END && morse.mark_count != 0U;
        char output = Morse_DecodeSymbol(&morse, symbol);
        if (output != '\0')
        {
            const uint8_t byte = (uint8_t)output;
            if (output == '\r')
            {
                memset(recent_text, 0, sizeof(recent_text));
                text_length = 0;
            }
            else if (output == '\b')
            {
                if (text_length > 0U)
                {
                    // 问号只存在于 LCD，退格清掉它时不能误删电脑上的字符。
                    bool local_only = recent_text[--text_length] == '?';
                    recent_text[text_length] = '\0';
                    if (local_only)
                    {
                        continue;
                    }
                }
            }
            else
            {
                AppendText(output);
            }
            UART_STM2ESP_Send(&byte, 1U);
        }
        else if (settling)
        {
            AppendText('?');
        }
    }
}

static void ProcessMorse(void)
{
    TelegraphEdge edge;
    char old_marks[sizeof(morse.marks)];
    char old_text[sizeof(recent_text)];
    TelegraphReadResult result;

    strcpy(old_marks, morse.marks);
    memcpy(old_text, recent_text, sizeof(old_text));
    do
    {
        result = Telegraph_ReadTiming(&edge);
        if (result == TELEGRAPH_OVERRUN)
        {
            Morse_ResetAfterLoss(&morse, edge.pressed, edge.time_ms);
            UART_H1_SendString("Morse: key queue overrun\r\n");
        }
        else if (result == TELEGRAPH_EDGE)
        {
            // 每次处理后排空符号队列，单个边沿最多产生两个符号。
            Morse_PushEdge(&morse, edge.pressed, edge.time_ms);
        }
        else
        {
            Morse_Advance(&morse, edge.time_ms);
        }
        DrainMorseSymbols();
    } while (result != TELEGRAPH_IDLE);

    if (strcmp(old_marks, morse.marks) != 0)
    {
        LCD_ShowMarks(morse.marks);
    }
    if (memcmp(old_text, recent_text, sizeof(old_text)) != 0)
    {
        LCD_ShowText(recent_text);
    }
}

static void ProcessBle(void)
{
    static BleStatus shown = BLE_UNKNOWN;
    BleStatus status;
    UART_TestESP32();
    status = UART_GetBleStatus();
    if (shown != status)
    {
        shown = status;
        LCD_ShowBle(status);
    }
}

static void InitPeripherals(void)
{
    // 先开启 ESP32 接收，避免 H1 启动输出和 LCD 初始化期间漏收状态帧。
    UART_STM2ESP_Init();
    UART_H1_Init(115200U);
    UART_H1_TestOutput();

    Delay_Init();
    ADC_BatteryInit();
    Beep_Init();
    Telegraph_Init();

    // Flash 先释放片选，屏幕和 SRAM 的片选由板上电阻保持高电平。
    Flash_Init();
    SPI2_Init();
    RAM_Init();
    LCD_Init();
}

int main(void)
{
    Morse_Init(&morse);
    InitPeripherals();
    LCD_ShowBackground();
    LCD_ShowMarks(morse.marks);
    LCD_ShowText(recent_text);
    LCD_ShowBle(BLE_UNKNOWN);
    LCD_ShowBatteryVoltage(ADC_BatteryReadMillivolts());

    while (1)
    {
        ProcessMorse();
        UART_TestEcho();
        ProcessBle();
        if (Telegraph_TryTakeRefreshTick())
        {
            LCD_ShowBatteryVoltage(ADC_BatteryReadMillivolts());
        }
    }
}
