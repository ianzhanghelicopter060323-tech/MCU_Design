#ifndef RAM_H
#define RAM_H

#include "stm32f10x.h"

#define RAM_CAPACITY_BYTES (128U * 1024U)

// 在 SPI2_Init() 之后调用，设置 SRAM 为连续读写模式。
void RAM_Init(void);

ErrorStatus RAM_Read(uint32_t address, uint8_t *data, uint32_t length);
ErrorStatus RAM_Write(uint32_t address, const uint8_t *data, uint32_t length);

#endif
