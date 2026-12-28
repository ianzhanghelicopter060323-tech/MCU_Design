#include "UART.h"
#include <string.h>

enum { RX_CAPACITY = 128, RX_GAP = 0x100 };
static volatile uint16_t rx_queue[RX_CAPACITY];
static volatile uint8_t rx_head, rx_tail;
static uint16_t pending_gap;
static BleStatus ble_status;
static char line[6]; // BLE:1 和可选的 CR
static uint8_t line_length;

void USART2_IRQHandler(void)
{
    uint16_t status = USART2->SR;
    uint8_t next = (rx_head + 1U) % RX_CAPACITY;
    if (status & (USART_FLAG_ORE | USART_FLAG_NE | USART_FLAG_FE | USART_FLAG_PE))
    {
        (void)USART_ReceiveData(USART2);
        pending_gap = RX_GAP;
    }
    else if (status & USART_FLAG_RXNE)
    {
        uint8_t byte = (uint8_t)USART_ReceiveData(USART2);
        if (next == rx_tail)
        {
            pending_gap = RX_GAP;
            return;
        }
        // 断点跟随丢失后的首字节，不影响队列中更早的完整帧。
        rx_queue[rx_head] = pending_gap | byte;
        pending_gap = 0;
        rx_head = next;
    }
}

static void ParseStatus(uint16_t entry)
{
    uint8_t byte = (uint8_t)entry;
    if (entry & RX_GAP)
    {
        line_length = sizeof(line) + 1U;
    }
    if (byte == '\n')
    {
        if ((line_length == 5U || (line_length == 6U && line[5] == '\r')) &&
            memcmp(line, "BLE:", 4U) == 0 && (line[4] == '0' || line[4] == '1'))
        {
            ble_status = line[4] == '1' ? BLE_CONNECTED : BLE_DISCONNECTED;
        }
        line_length = 0;
    }
    else if (line_length < sizeof(line))
    {
        line[line_length++] = (char)byte;
    }
    else
    {
        line_length = sizeof(line) + 1U; // 过长或损坏，丢弃至 LF
    }
}

BleStatus UART_GetBleStatus(void)
{
    return ble_status;
}

static void UART_InitPort(USART_TypeDef *usart, uint16_t tx_pin,
                          uint16_t rx_pin, uint32_t baud_rate)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef uart;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    gpio.GPIO_Pin = tx_pin;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &gpio);

    // RX 上拉，排针空接时保持 UART 空闲电平。
    gpio.GPIO_Pin = rx_pin;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOA, &gpio);

    USART_StructInit(&uart);
    uart.USART_BaudRate = baud_rate;
    USART_Init(usart, &uart);
    USART_Cmd(usart, ENABLE);
}

void UART_STM2ESP_Init(void)
{
    // USART2：PA2 发往 ESP32 RX，PA3 接收 ESP32 TX。
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2, ENABLE);
    rx_head = rx_tail = 0;
    line_length = 0;
    pending_gap = 0;
    ble_status = BLE_UNKNOWN;
    UART_InitPort(USART2, GPIO_Pin_2, GPIO_Pin_3, 115200U);
    NVIC_SetPriority(USART2_IRQn, 2U);
    NVIC_EnableIRQ(USART2_IRQn);
    USART_ITConfig(USART2, USART_IT_RXNE, ENABLE);
}

void UART_H1_Init(uint32_t baud_rate)
{
    // USART1：H1.6 为 PA9 / TX，H1.7 为 PA10 / RX。
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);
    UART_InitPort(USART1, GPIO_Pin_9, GPIO_Pin_10, baud_rate);
}

static void UART_SendByte(USART_TypeDef *usart, uint8_t data)
{
    while (USART_GetFlagStatus(usart, USART_FLAG_TXE) == RESET)
    {
    }
    USART_SendData(usart, data);
}

void UART_STM2ESP_Send(const uint8_t *data, uint32_t length)
{
    for (uint32_t i = 0U; i < length; ++i)
    {
        UART_SendByte(USART2, data[i]);
    }
}

void UART_H1_SendByte(uint8_t data)
{
    UART_SendByte(USART1, data);
}

void UART_H1_SendString(const char *text)
{
    while (*text != '\0')
    {
        UART_H1_SendByte((uint8_t)*text);
        ++text;
    }
}

static ErrorStatus UART_TryReceiveByte(USART_TypeDef *usart, uint8_t *data)
{
    const uint16_t error_flags = USART_FLAG_ORE | USART_FLAG_NE |
                                 USART_FLAG_FE | USART_FLAG_PE;
    uint16_t status = usart->SR;

    // 先读 SR，再读 DR，清除接收错误并丢弃本次数据。
    if ((status & error_flags) != 0U)
    {
        (void)USART_ReceiveData(usart);
        return ERROR;
    }

    if ((status & USART_FLAG_RXNE) == 0U)
    {
        return ERROR;
    }

    *data = (uint8_t)USART_ReceiveData(usart);
    return SUCCESS;
}

ErrorStatus UART_STM2ESP_TryReceiveByte(uint8_t *data)
{
    uint16_t entry;
    if (rx_tail == rx_head)
    {
        return ERROR;
    }
    entry = rx_queue[rx_tail];
    rx_tail = (rx_tail + 1U) % RX_CAPACITY;
    ParseStatus(entry);
    *data = (uint8_t)entry;
    return SUCCESS;
}

ErrorStatus UART_H1_TryReceiveByte(uint8_t *data)
{
    return UART_TryReceiveByte(USART1, data);
}

void UART_H1_TestOutput(void)
{
    UART_H1_SendString("USART1 H1 TX test\r\n");
}

void UART_H1_PrintHexLine(const char *label, const uint8_t *data, uint32_t length)
{
    static const char digits[] = "0123456789ABCDEF";

    UART_H1_SendString(label);
    for (uint32_t i = 0U; i < length; ++i)
    {
        UART_H1_SendByte(' ');
        UART_H1_SendByte((uint8_t)digits[data[i] >> 4]);
        UART_H1_SendByte((uint8_t)digits[data[i] & 0x0FU]);
    }
    UART_H1_SendString("\r\n");
}

void UART_TestEcho(void)
{
    uint8_t data;
    if (UART_H1_TryReceiveByte(&data) == SUCCESS)
    {
        UART_H1_SendByte(data);
    }
}

void UART_TestESP32(void)
{
    uint8_t data;
    if (UART_STM2ESP_TryReceiveByte(&data) == SUCCESS)
    {
        UART_H1_SendByte(data);
    }
}
