#include "UART.h"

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
    UART_InitPort(USART2, GPIO_Pin_2, GPIO_Pin_3, 115200U);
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
    return UART_TryReceiveByte(USART2, data);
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
