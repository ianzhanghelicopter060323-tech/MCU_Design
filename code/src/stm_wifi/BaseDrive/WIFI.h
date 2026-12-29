#ifndef WIFI_H
#define WIFI_H

typedef struct {
    unsigned int (*on_receive)(unsigned int link_id,
                               const unsigned char *data,
                               unsigned int length,
                               unsigned int now_ms,
                               unsigned char *reply_buf,
                               unsigned int reply_capacity);
    void (*on_disconnect)(unsigned int link_id);
    void (*on_tick)(unsigned int now_ms);
} WIFI_Handlers;

extern volatile unsigned int wifi_millis;
void WIFI_OnUartByte(unsigned char byte, unsigned int uart_error);
int WIFI_Configuration(void);
int WIFI_Poll(const WIFI_Handlers *handlers);

#endif
