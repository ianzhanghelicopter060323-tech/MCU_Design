#ifndef WIFI_H
#define WIFI_H

extern volatile unsigned int wifi_millis;
void WIFI_OnUartByte(unsigned char byte, unsigned int uart_error);
int WIFI_Configuration(void);
int WIFI_Poll(void (*on_receive)(const unsigned char *, unsigned int));

#endif
