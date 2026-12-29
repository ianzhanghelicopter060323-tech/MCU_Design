#include "USART3.h"
#include "WIFI.h"
#include "beep.h"
#include "delay.h"
#include "TelegraphDisplay.h"
#include "TelegraphProtocol.h"
#include <stdio.h>

static void on_realtime_byte(unsigned char byte)
{
    TelegraphDisplay_Write(&byte, 1U);
}

static void on_clear_display(void)
{
    TelegraphDisplay_ClearText();
    BEEP_TriggerLong();
}

int main(void)
{
    static const TelegraphProtocolOps protocol_ops = {
        on_realtime_byte,
        TelegraphDisplay_ShowTelegram,
        BEEP_TriggerShort,
        on_clear_display
    };
    static const WIFI_Handlers wifi_handlers = {
        TelegraphProtocol_Process,
        TelegraphProtocol_OnDisconnect,
        TelegraphProtocol_Tick
    };

    BEEP_Init();
    SysTick_Init();
    UART3_Configuration();
    TelegraphDisplay_Init();
    TelegraphProtocol_Init(&protocol_ops);
    UART5_Configuration(115200U);
    delay_ms(1000);

    for (;;) {
        if (WIFI_Configuration()) {
            TelegraphProtocol_ResetAll();
            printf("TCP ready: ESP8226 192.168.4.1:5000 (LCD %ux%u)\r\n",
                   TelegraphDisplay_GetColumns(), TelegraphDisplay_GetRows());
            while (WIFI_Poll(&wifi_handlers)) {
            }
            TelegraphProtocol_ResetAll();
        }
        printf("Retrying ESP8266 initialization\r\n");
        delay_ms(2000);
    }
}
