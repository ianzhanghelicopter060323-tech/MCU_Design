#ifndef TELEGRAPH_PROTOCOL_H
#define TELEGRAPH_PROTOCOL_H

#define TELEGRAPH_STX               0x02U
#define TELEGRAPH_ETX               0x03U
#define TELEGRAPH_ACK               0x06U
#define TELEGRAPH_CLEAR             0x0CU
#define TELEGRAPH_NAK               0x15U

#define TELEGRAPH_MAX_LINKS         5U
#define TELEGRAPH_MAX_BODY          256U
#define TELEGRAPH_FRAME_TIMEOUT_MS  5000U

typedef struct {
    void (*on_realtime_byte)(unsigned char byte);
    int (*on_telegram)(const unsigned char *body, unsigned int length);
    void (*on_telegram_beep)(void);
    void (*on_clear_display)(void);
} TelegraphProtocolOps;

void TelegraphProtocol_Init(const TelegraphProtocolOps *ops);
void TelegraphProtocol_ResetAll(void);
void TelegraphProtocol_OnDisconnect(unsigned int link_id);
void TelegraphProtocol_Tick(unsigned int now_ms);

/*
 * Process one TCP payload chunk for link_id.
 * Copies raw bytes into reply_buf for transport echo and appends ACK (0x06)
 * or NAK (0x15) immediately after each telegram frame ETX (0x03).
 * Returns total bytes written to reply_buf.
 */
unsigned int TelegraphProtocol_Process(unsigned int link_id,
                                       const unsigned char *data,
                                       unsigned int length,
                                       unsigned int now_ms,
                                       unsigned char *reply_buf,
                                       unsigned int reply_capacity);

#endif
