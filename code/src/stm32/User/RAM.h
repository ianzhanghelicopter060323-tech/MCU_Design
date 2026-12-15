#ifndef RAM_H
#define RAM_H

#include "stm32f10x.h"

#define RAM_CAPACITY_BYTES (128U * 1024U)

// 在 SPI2_Init() 之后调用，设置 SRAM 为连续读写模式。
void RAM_Init(void);

ErrorStatus RAM_Read(uint32_t address, uint8_t *data, uint32_t length);
ErrorStatus RAM_Write(uint32_t address, const uint8_t *data, uint32_t length);

// 初始化 SRAM、SPI2 和 H1 后调用。从 SRAM 末尾向前 36 字节处写入测试文本。
void RAM_TestText(void);

// 初始化 SRAM、SPI2、LCD 和 H1 后调用。覆盖 SRAM 的 0x0C000–0x15FFF。
void RAM_TestImage(void);

#endif
