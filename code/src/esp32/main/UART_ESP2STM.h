#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"

/* ESP32 UART1 与 STM32 USART2 相连，115200 baud、8N1。 */
esp_err_t UART_ESP2STM_Init(void);

/* 返回实际收发的字节数，驱动出错时返回 -1。 */
int UART_ESP2STM_Send(const uint8_t *data, size_t length);
int UART_ESP2STM_Receive(uint8_t *data, size_t capacity, TickType_t timeout);
