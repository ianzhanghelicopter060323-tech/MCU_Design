#include "USART3.h"
#include "WIFI.h"
#include "delay.h"
#include "TelegraphDisplay.h"
#include <stdio.h>

int main(void)
{
    SysTick_Init();
    UART3_Configuration();
    TelegraphDisplay_Init();
    UART5_Configuration(115200U);
    delay_ms(1000);

    for (;;) {
        if (WIFI_Configuration()) {
            printf("TCP ready: ESP8226 192.168.4.1:5000\r\n");
            while (WIFI_Poll(TelegraphDisplay_Write)) {
            }
        }
        printf("Retrying ESP8266 initialization\r\n");
        delay_ms(2000);
    }
}
