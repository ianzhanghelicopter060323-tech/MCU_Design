#include "RAM.h"
#include "SPI.h"
#include <stddef.h>

#define RAM_CS_PIN         GPIO_Pin_9
#define RAM_CMD_WRITE_MODE 0x01U
#define RAM_CMD_WRITE      0x02U
#define RAM_CMD_READ       0x03U
#define RAM_MODE_SEQUENTIAL 0x40U

void RAM_Init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    // 23LC1024 的片选接 PB9，先置高再配置输出。
    GPIO_SetBits(GPIOB, RAM_CS_PIN);
    gpio.GPIO_Pin = RAM_CS_PIN;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOB, &gpio);

    // 连续模式的地址会自动递增，可以跨越 32 字节页边界。
    GPIO_ResetBits(GPIOB, RAM_CS_PIN);
    SPI2_SendByte(RAM_CMD_WRITE_MODE);
    SPI2_SendByte(RAM_MODE_SEQUENTIAL);
    GPIO_SetBits(GPIOB, RAM_CS_PIN);
}

static void RAM_BeginAddressedCommand(uint8_t command, uint32_t address)
{
    GPIO_ResetBits(GPIOB, RAM_CS_PIN);
    SPI2_SendByte(command);
    SPI2_SendByte((uint8_t)(address >> 16));
    SPI2_SendByte((uint8_t)(address >> 8));
    SPI2_SendByte((uint8_t)address);
}

ErrorStatus RAM_Read(uint32_t address, uint8_t *data, uint32_t length)
{
    if (address > RAM_CAPACITY_BYTES ||
        length > RAM_CAPACITY_BYTES - address ||
        (length != 0U && data == NULL))
    {
        return ERROR;
    }

    if (length != 0U)
    {
        RAM_BeginAddressedCommand(RAM_CMD_READ, address);
        for (uint32_t i = 0U; i < length; ++i)
        {
            data[i] = SPI2_ReceiveByte();
        }
        GPIO_SetBits(GPIOB, RAM_CS_PIN);
    }

    return SUCCESS;
}

ErrorStatus RAM_Write(uint32_t address, const uint8_t *data, uint32_t length)
{
    if (address > RAM_CAPACITY_BYTES ||
        length > RAM_CAPACITY_BYTES - address ||
        (length != 0U && data == NULL))
    {
        return ERROR;
    }

    if (length != 0U)
    {
        RAM_BeginAddressedCommand(RAM_CMD_WRITE, address);
        for (uint32_t i = 0U; i < length; ++i)
        {
            SPI2_SendByte(data[i]);
        }
        GPIO_SetBits(GPIOB, RAM_CS_PIN);
    }

    return SUCCESS;
}
