#ifndef FLASH_H
#define FLASH_H

#include "stm32f10x.h"

#define FLASH_CAPACITY_BYTES    (4U * 1024U * 1024U)
#define FLASH_SECTOR_SIZE_BYTES 4096U
#define FLASH_STATUS_BUSY       0x01U
#define FLASH_STATUS_WEL        0x02U

void Flash_Init(void);

// 读取厂商、存储器类型和容量三个字节，以及状态寄存器 1。
void Flash_ReadJedecId(uint8_t id[3]);
uint8_t Flash_ReadStatus(void);

// 芯片空闲时测试写使能，返回写使能后的状态，并在返回前解除写使能。
uint8_t Flash_ProbeWriteEnable(void);

// 读写前先初始化 SPI2 和延时库。返回 ERROR 表示参数无效或芯片未就绪。
ErrorStatus Flash_Read(uint32_t address, uint8_t *data, uint32_t length);

// 写入已擦除的地址，自动按页拆分。遇到错误时，前面已完成的页仍会保留。
ErrorStatus Flash_Write(uint32_t address, const uint8_t *data, uint32_t length);

// 擦除一个 4 KiB 扇区，address 必须是扇区首地址。
ErrorStatus Flash_EraseSector(uint32_t address);

// 初始化 Flash、SPI2、延时和 H1 后调用。只检查或写入 0x3FF080 处的四个测试字节。
void Flash_TestPage(void);

// 初始化同上。使用从 0x3FF0FC 开始的跨页区域，已有其它数据时跳过。
void Flash_TestText(void);

// 初始化 Flash、SPI2、延时与双串口后调用。读取测试文本，等待两秒并发送给 ESP32。
void Flash_TestSendStoredText(void);

#endif
