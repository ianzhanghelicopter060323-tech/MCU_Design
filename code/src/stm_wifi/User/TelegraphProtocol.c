#include "TelegraphProtocol.h"
#include <string.h>

typedef struct {
    unsigned char in_frame;
    unsigned char invalid;
    unsigned char has_visible;
    unsigned int length;
    unsigned int last_rx_ms;
    unsigned char body[TELEGRAPH_MAX_BODY];
} TelegramLinkState;

static TelegramLinkState link_states[TELEGRAPH_MAX_LINKS];
static TelegraphProtocolOps protocol_ops;

static void reset_link(unsigned int link_id)
{
    if (link_id < TELEGRAPH_MAX_LINKS) {
        memset(&link_states[link_id], 0, sizeof(link_states[link_id]));
    }
}

static void append_reply(unsigned char *reply_buf,
                         unsigned int reply_capacity,
                         unsigned int *reply_used,
                         unsigned char byte)
{
    if (reply_buf != 0 && *reply_used < reply_capacity) {
        reply_buf[*reply_used] = byte;
        ++(*reply_used);
    }
}

void TelegraphProtocol_Init(const TelegraphProtocolOps *ops)
{
    if (ops != 0) {
        protocol_ops = *ops;
    } else {
        memset(&protocol_ops, 0, sizeof(protocol_ops));
    }
    TelegraphProtocol_ResetAll();
}

void TelegraphProtocol_ResetAll(void)
{
    memset(link_states, 0, sizeof(link_states));
}

void TelegraphProtocol_OnDisconnect(unsigned int link_id)
{
    reset_link(link_id);
}

void TelegraphProtocol_Tick(unsigned int now_ms)
{
    unsigned int id;

    for (id = 0; id < TELEGRAPH_MAX_LINKS; ++id) {
        if (link_states[id].in_frame &&
            (unsigned int)(now_ms - link_states[id].last_rx_ms) >= TELEGRAPH_FRAME_TIMEOUT_MS) {
            reset_link(id);
        }
    }
}

unsigned int TelegraphProtocol_Process(unsigned int link_id,
                                       const unsigned char *data,
                                       unsigned int length,
                                       unsigned int now_ms,
                                       unsigned char *reply_buf,
                                       unsigned int reply_capacity)
{
    unsigned int i;
    unsigned int reply_used = 0;
    TelegramLinkState *st;

    if (data == 0 || length == 0U) {
        return 0U;
    }

    if (link_id >= TELEGRAPH_MAX_LINKS) {
        for (i = 0; i < length; ++i) {
            append_reply(reply_buf, reply_capacity, &reply_used, data[i]);
        }
        return reply_used;
    }

    st = &link_states[link_id];

    for (i = 0; i < length; ++i) {
        unsigned char byte = data[i];

        /* Always echo raw byte for transport-level verification. */
        append_reply(reply_buf, reply_capacity, &reply_used, byte);

        if (!st->in_frame) {
            if (byte == TELEGRAPH_STX) {
                st->in_frame = 1U;
                st->invalid = 0U;
                st->has_visible = 0U;
                st->length = 0U;
                st->last_rx_ms = now_ms;
            } else if (byte == TELEGRAPH_ETX) {
                /* Stray ETX without STX: reject without LCD update or beep. */
                append_reply(reply_buf, reply_capacity, &reply_used, TELEGRAPH_NAK);
            } else if (byte == TELEGRAPH_CLEAR) {
                /* Remote clear-display command (FF 0x0C): clear text area only, silent. */
                if (protocol_ops.on_clear_display != 0) {
                    protocol_ops.on_clear_display();
                }
                append_reply(reply_buf, reply_capacity, &reply_used, TELEGRAPH_ACK);
            } else if (protocol_ops.on_realtime_byte != 0) {
                protocol_ops.on_realtime_byte(byte);
            }
        } else {
            st->last_rx_ms = now_ms;

            if (byte == TELEGRAPH_STX) {
                /* Frame restarted before ETX: discard previous partial frame. */
                st->invalid = 0U;
                st->has_visible = 0U;
                st->length = 0U;
            } else if (byte == TELEGRAPH_ETX) {
                int accepted = 0;

                if (!st->invalid && st->has_visible && st->length > 0U &&
                    protocol_ops.on_telegram != 0) {
                    accepted = protocol_ops.on_telegram(st->body, st->length);
                    if (accepted && protocol_ops.on_telegram_beep != 0) {
                        protocol_ops.on_telegram_beep();
                    }
                }
                reset_link(link_id);
                append_reply(reply_buf, reply_capacity, &reply_used,
                             accepted ? TELEGRAPH_ACK : TELEGRAPH_NAK);
            } else {
                if ((byte >= ' ' && byte <= '~') || byte == '\n' || byte == '\r') {
                    if (!st->invalid) {
                        if (st->length < TELEGRAPH_MAX_BODY) {
                            st->body[st->length++] = byte;
                            if (byte > ' ' && byte <= '~') {
                                st->has_visible = 1U;
                            }
                        } else {
                            st->invalid = 1U;
                        }
                    }
                } else {
                    st->invalid = 1U;
                }
            }
        }
    }

    return reply_used;
}
