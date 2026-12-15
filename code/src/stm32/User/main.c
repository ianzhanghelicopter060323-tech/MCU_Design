#include "ADC.h"
#include "Beep.h"
#include "Flash.h"
#include "LCD.h"
#include "RAM.h"
#include "SPI.h"
#include "Telegraph.h"
#include "UART.h"
#include "delay.h"

static void InitPeripherals(void)
{
    UART_H1_Init(115200U);
    UART_H1_TestOutput();
    UART_STM2ESP_Init();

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
    InitPeripherals();
    LCD_ShowBackground();
    LCD_ShowBatteryVoltage(ADC_BatteryReadMillivolts());

    while (1)
    {
        UART_TestEcho();
        UART_TestESP32();
        if (Telegraph_TryTakeRefreshTick())
        {
            LCD_ShowBatteryVoltage(ADC_BatteryReadMillivolts());
        }
    }
}
