#include "USART3.h"
#include "WIFI.h"
#include "delay.h"
#include <stdio.h>

int main(void)
{
    SysTick_Init();
    UART3_Configuration();
    UART5_Configuration(115200U);
    delay_ms(1000);

    for (;;) {
        if (WIFI_Configuration()) {
            printf("TCP ready: ESP8226 192.168.4.1:5000\r\n");
            while (WIFI_Poll()) {
            }
        }
        printf("Retrying ESP8266 initialization\r\n");
        delay_ms(2000);
    }
}
