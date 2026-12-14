#ifndef SPI_H
#define SPI_H

#include <stdint.h>

void SPI2_Init(void);

// 调用方控制片选，两个函数均在 8 位收发完成且总线空闲后返回。
void SPI2_SendByte(uint8_t tx_data);

// 发送 0xFF 作为占位字节，返回从机同时送回的数据。
uint8_t SPI2_ReceiveByte(void);

#endif
