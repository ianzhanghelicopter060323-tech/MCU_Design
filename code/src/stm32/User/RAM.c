#include "RAM.h"
#include "LCD.h"
#include "SPI.h"
#include "UART.h"
#include <stddef.h>
#include <string.h>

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

void RAM_TestText(void)
{
    // 在 SRAM 尾部跨过 32 字节页边界，验证连续读写。
    const uint32_t address = RAM_CAPACITY_BYTES - 36U;
    static const uint8_t text[] = "Hello RAM";
    uint8_t readback[sizeof(text)];

    UART_H1_SendString("RAM write: ");
    UART_H1_SendString((const char *)text);
    UART_H1_SendString("\r\n");

    if (RAM_Write(address, text, sizeof(text)) != SUCCESS)
    {
        UART_H1_SendString("RAM: write failed\r\n");
        return;
    }

    if (RAM_Read(address, readback, sizeof(readback)) != SUCCESS)
    {
        UART_H1_SendString("RAM: readback failed\r\n");
        return;
    }

    // 先校验完整文本和结束符，再按字符串输出。
    if (memcmp(readback, text, sizeof(text)) != 0)
    {
        UART_H1_PrintHexLine("RAM readback mismatch:", readback, sizeof(readback));
        return;
    }

    UART_H1_SendString("RAM read: ");
    UART_H1_SendString((const char *)readback);
    UART_H1_SendString("\r\n");
}

void RAM_TestImage(void)
{
    // 从 0x0C000 开始写入，测试跨越 64 KiB 地址边界的连续读写。
    const uint32_t address = 0x0C000U;
    const uint8_t *background = LCD_GetBackgroundPixels();
    uint8_t row_pixels[2U * LCD_WIDTH];

    if (RAM_Write(address, background, LCD_HEIGHT * sizeof(row_pixels)) != SUCCESS)
    {
        UART_H1_SendString("RAM image: write failed\r\n");
        return;
    }

    for (uint16_t row = 0U; row < LCD_HEIGHT; ++row)
    {
        uint32_t offset = (uint32_t)row * sizeof(row_pixels);
        if (RAM_Read(address + offset, row_pixels, sizeof(row_pixels)) != SUCCESS)
        {
            UART_H1_SendString("RAM image: read failed\r\n");
            return;
        }
        if (memcmp(row_pixels, background + offset, sizeof(row_pixels)) != 0)
        {
            UART_H1_SendString("RAM image: readback mismatch\r\n");
            return;
        }

        // RAM_Read 返回时已释放 SRAM 片选，再用同一条 SPI2 总线发送这一行。
        LCD_Send(0U, row, LCD_WIDTH, 1U, row_pixels, sizeof(row_pixels));
    }

    UART_H1_SendString("RAM image: readback OK\r\n");
}
