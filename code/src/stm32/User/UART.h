#ifndef UART_H
#define UART_H

#include "stm32f10x.h"

// ESP32 业务串口使用 USART2，固定为 115200 baud、8N1。
void UART_STM2ESP_Init(void);
void UART_STM2ESP_Send(const uint8_t *data, uint32_t length);
ErrorStatus UART_STM2ESP_TryReceiveByte(uint8_t *data);

// H1 排针使用 USART1，波特率由调用方指定，帧格式为 8N1。
void UART_H1_Init(uint32_t baud_rate);

void UART_H1_SendByte(uint8_t data);

// 发送以 '\0' 结尾的字符串，结束符不发送。
void UART_H1_SendString(const char *text);

// 初始化 H1 后调用，发送一行固定文本以检查发送链路。
void UART_H1_TestOutput(void);

// 轮询接收。收到有效字节时返回 SUCCESS，其余情况保持 data 不变。
ErrorStatus UART_H1_TryReceiveByte(uint8_t *data);

#endif
