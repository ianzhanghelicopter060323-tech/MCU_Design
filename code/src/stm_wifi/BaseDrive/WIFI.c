#include "WIFI.h"
#include "USART3.h"
#include "delay.h"
#include "stm32f4xx.h"
#include <stdio.h>
#include <string.h>

#define RX_CAPACITY 4096U
#define ECHO_CAPACITY 2048U
#define REPLY_CAPACITY (ECHO_CAPACITY + 64U)
#define ECHO_QUEUE_SIZE 4U

static unsigned char rx[RX_CAPACITY];
static volatile unsigned int rx_head, rx_tail, rx_error;
struct EchoFrame {
    unsigned int id;
    unsigned int length;
    unsigned char data[ECHO_CAPACITY];
};

static struct EchoFrame echo_queue[ECHO_QUEUE_SIZE];
static unsigned int echo_read, echo_write, echo_count;
static unsigned int payload_left, payload_used;
static char line[96];
static unsigned int line_used;
static int discard_line, capture_payload;
static unsigned int link_reset_mask;
static unsigned char reply_buf[REPLY_CAPACITY];

enum Reply { NONE, OK, PROMPT, SENT, REPLY_ERROR };
static enum Reply reply;

void WIFI_OnUartByte(unsigned char byte, unsigned int uart_error)
{
    unsigned int next = (rx_head + 1U) % RX_CAPACITY;

    if (uart_error || next == rx_tail) {
        rx_error = 1;
        return;
    }
    rx[rx_head] = byte;
    rx_head = next;
}

static int read_byte(unsigned char *byte)
{
    if (rx_tail == rx_head) {
        return 0;
    }
    *byte = rx[rx_tail];
    rx_tail = (rx_tail + 1U) % RX_CAPACITY;
    return 1;
}

static void parse_line(void)
{
    if (line_used >= 8U && line[0] >= '0' && line[0] <= '4' &&
        (strcmp(line + 1, ",CLOSED") == 0 || strcmp(line + 1, ",CONNECT") == 0)) {
        link_reset_mask |= (1U << (unsigned int)(line[0] - '0'));
        return;
    }
    if (strcmp(line, "OK") == 0) {
        reply = OK;
    } else if (strcmp(line, "SEND OK") == 0) {
        reply = SENT;
    } else if (strcmp(line, "ERROR") == 0 || strcmp(line, "FAIL") == 0 ||
               strcmp(line, "SEND FAIL") == 0 || strncmp(line, "busy", 4) == 0) {
        reply = REPLY_ERROR;
    }
}

/* ESP8266 AT multi-connection header: +IPD,<id>,<length>: */
static void parse_header(void)
{
    unsigned int length = 0;
    unsigned int pos;

    if (line_used < 8 || strncmp(line, "+IPD,", 5) != 0 ||
        line[5] < '0' || line[5] > '4' || line[6] != ',') {
        return;
    }
    for (pos = 7; pos < line_used; ++pos) {
        if (line[pos] < '0' || line[pos] > '9' || length > 6553U) {
            rx_error = 1;
            return;
        }
        length = length * 10U + (unsigned int)(line[pos] - '0');
    }

    payload_left = length;
    payload_used = 0;
    capture_payload = length != 0 && length <= ECHO_CAPACITY && echo_count < ECHO_QUEUE_SIZE;
    if (capture_payload) {
        echo_queue[echo_write].id = (unsigned int)(line[5] - '0');
    }
}

static void parse_byte(unsigned char byte)
{
    if (payload_left) {
        if (capture_payload) {
            echo_queue[echo_write].data[payload_used++] = byte;
        }
        if (--payload_left == 0 && capture_payload) {
            echo_queue[echo_write].length = payload_used;
            echo_write = (echo_write + 1U) % ECHO_QUEUE_SIZE;
            ++echo_count;
        }
        return;
    }
    if (byte == '\n') {
        if (!discard_line) {
            line[line_used] = '\0';
            parse_line();
        }
        line_used = 0;
        discard_line = 0;
    } else if (byte == '>' && !discard_line && line_used == 0) {
        reply = PROMPT;
    } else if (byte == ':' && !discard_line && line_used >= 5 &&
               strncmp(line, "+IPD,", 5) == 0) {
        parse_header();
        line_used = 0;
    } else if (byte != '\r' && !(line_used == 0 && byte == ' ') && !discard_line) {
        if (line_used < sizeof(line) - 1) {
            line[line_used++] = (char)byte;
        } else {
            discard_line = 1;
        }
    }
}

static int wait_reply(enum Reply expected, unsigned int timeout)
{
    unsigned int start = wifi_millis;
    unsigned char byte;

    while (!rx_error && wifi_millis - start < timeout) {
        if (read_byte(&byte)) {
            parse_byte(byte);
            if (reply == expected) {
                return 1;
            }
            if (reply == REPLY_ERROR) {
                break;
            }
        }
    }
    return 0;
}

static int command(const char *text, enum Reply expected, unsigned int timeout)
{
    reply = NONE;
    UART5_Senddata((unsigned char *)text, strlen(text));
    if (wait_reply(expected, timeout)) {
        return 1;
    }
    printf("ESP8266 command failed: %s", text);
    return 0;
}

int WIFI_Configuration(void)
{
    unsigned char reset_command[] = "AT+RST\r\n";

    /* The boot ROM can emit UART bytes at a different baud rate. */
    UART5_Senddata(reset_command, sizeof(reset_command) - 1U);
    delay_ms(2000);
    __disable_irq();
    rx_tail = rx_head;
    rx_error = 0;
    __enable_irq();
    echo_read = echo_write = echo_count = payload_left = line_used = 0;
    discard_line = 0;
    link_reset_mask = 0;

    return command("AT\r\n", OK, 1500U) &&
           command("ATE0\r\n", OK, 1500U) &&
           command("AT+CWMODE=2\r\n", OK, 2000U) &&
           command("AT+CWSAP=\"ESP8226\",\"0123456789\",11,3\r\n", OK, 3000U) &&
           command("AT+CIPAP=\"192.168.4.1\"\r\n", OK, 2000U) &&
           command("AT+CIPMUX=1\r\n", OK, 1500U) &&
           command("AT+CIPSERVER=1,5000\r\n", OK, 2000U);
}

int WIFI_Poll(const WIFI_Handlers *handlers)
{
    unsigned char byte;
    char send_command[32];
    struct EchoFrame *frame;
    unsigned int reply_len;
    unsigned int link_id;

    while (!rx_error && !echo_count && !link_reset_mask && read_byte(&byte)) {
        parse_byte(byte);
    }
    if (rx_error) {
        printf("ESP8266 UART receive error\r\n");
        return 0;
    }
    if (link_reset_mask != 0U) {
        for (link_id = 0U; link_id < 5U; ++link_id) {
            if (link_reset_mask & (1U << link_id)) {
                link_reset_mask &= ~(1U << link_id);
                if (handlers != 0 && handlers->on_disconnect != 0) {
                    handlers->on_disconnect(link_id);
                }
            }
        }
    }
    if (handlers != 0 && handlers->on_tick != 0) {
        handlers->on_tick(wifi_millis);
    }
    if (echo_count != 0) {
        frame = &echo_queue[echo_read];
        if (handlers != 0 && handlers->on_receive != 0) {
            reply_len = handlers->on_receive(frame->id, frame->data, frame->length,
                                             wifi_millis, reply_buf, sizeof(reply_buf));
        } else {
            memcpy(reply_buf, frame->data, frame->length);
            reply_len = frame->length;
        }
        if (reply_len > 0U) {
            sprintf(send_command, "AT+CIPSEND=%u,%u\r\n", frame->id, reply_len);
            printf("TCP RX id=%u len=%u tx=%u\r\n", frame->id, frame->length, reply_len);
            if (command(send_command, PROMPT, 2500U)) {
                reply = NONE;
                UART5_Senddata(reply_buf, reply_len);
                if (!wait_reply(SENT, 5000U)) {
                    printf("TCP echo failed\r\n");
                }
            }
        }
        echo_read = (echo_read + 1U) % ECHO_QUEUE_SIZE;
        --echo_count;
    }
    return !rx_error;
}
