#include "Flash.h"
#include "SPI.h"
#include "delay.h"
#include <stddef.h>

#define FLASH_CS_PIN             GPIO_Pin_8
#define FLASH_CMD_READ           0x03U
#define FLASH_CMD_WRITE_DISABLE  0x04U
#define FLASH_CMD_READ_STATUS    0x05U
#define FLASH_CMD_WRITE_ENABLE   0x06U
#define FLASH_CMD_PAGE_PROGRAM   0x02U
#define FLASH_CMD_SECTOR_ERASE   0x20U
#define FLASH_CMD_JEDEC_ID       0x9FU
#define FLASH_PAGE_SIZE          256U
#define FLASH_PROGRAM_TIMEOUT_MS 10U
#define FLASH_ERASE_TIMEOUT_MS    500U

void Flash_Init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    // W25Q32 的片选接 PB8，先置高再配置输出。
    GPIO_SetBits(GPIOB, FLASH_CS_PIN);
    gpio.GPIO_Pin = FLASH_CS_PIN;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOB, &gpio);
}

static void Flash_BeginAddressedCommand(uint8_t command, uint32_t address)
{
    GPIO_ResetBits(GPIOB, FLASH_CS_PIN);
    SPI2_SendByte(command);
    SPI2_SendByte((uint8_t)(address >> 16));
    SPI2_SendByte((uint8_t)(address >> 8));
    SPI2_SendByte((uint8_t)address);
}

void Flash_ReadJedecId(uint8_t id[3])
{
    GPIO_ResetBits(GPIOB, FLASH_CS_PIN);
    SPI2_SendByte(FLASH_CMD_JEDEC_ID);
    for (uint32_t i = 0U; i < 3U; ++i)
    {
        id[i] = SPI2_ReceiveByte();
    }
    GPIO_SetBits(GPIOB, FLASH_CS_PIN);
}

uint8_t Flash_ReadStatus(void)
{
    uint8_t status;

    GPIO_ResetBits(GPIOB, FLASH_CS_PIN);
    SPI2_SendByte(FLASH_CMD_READ_STATUS);
    status = SPI2_ReceiveByte();
    GPIO_SetBits(GPIOB, FLASH_CS_PIN);

    return status;
}

static ErrorStatus Flash_WaitReady(uint32_t timeout_ms)
{
    while ((Flash_ReadStatus() & FLASH_STATUS_BUSY) != 0U)
    {
        if (timeout_ms == 0U)
        {
            return ERROR;
        }

        --timeout_ms;
        delay_ms(1U);
    }

    return SUCCESS;
}

static void Flash_SendCommand(uint8_t command)
{
    GPIO_ResetBits(GPIOB, FLASH_CS_PIN);
    SPI2_SendByte(command);
    GPIO_SetBits(GPIOB, FLASH_CS_PIN);
}

static ErrorStatus Flash_EnableWrite(void)
{
    // 每次页编程和扇区擦除前，单独发送一次写使能。
    Flash_SendCommand(FLASH_CMD_WRITE_ENABLE);

    return (Flash_ReadStatus() & FLASH_STATUS_WEL) != 0U ? SUCCESS : ERROR;
}

uint8_t Flash_ProbeWriteEnable(void)
{
    uint8_t status;

    Flash_SendCommand(FLASH_CMD_WRITE_ENABLE);
    status = Flash_ReadStatus();
    Flash_SendCommand(FLASH_CMD_WRITE_DISABLE);

    return status;
}

ErrorStatus Flash_Read(uint32_t address, uint8_t *data, uint32_t length)
{
    if (address > FLASH_CAPACITY_BYTES ||
        length > FLASH_CAPACITY_BYTES - address ||
        (length != 0U && data == NULL))
    {
        return ERROR;
    }

    if (length == 0U)
    {
        return SUCCESS;
    }

    if (Flash_WaitReady(FLASH_ERASE_TIMEOUT_MS) != SUCCESS)
    {
        return ERROR;
    }

    Flash_BeginAddressedCommand(FLASH_CMD_READ, address);
    for (uint32_t i = 0U; i < length; ++i)
    {
        data[i] = SPI2_ReceiveByte();
    }
    GPIO_SetBits(GPIOB, FLASH_CS_PIN);

    return SUCCESS;
}

ErrorStatus Flash_Write(uint32_t address, const uint8_t *data, uint32_t length)
{
    if (address > FLASH_CAPACITY_BYTES ||
        length > FLASH_CAPACITY_BYTES - address ||
        (length != 0U && data == NULL))
    {
        return ERROR;
    }

    if (length == 0U)
    {
        return SUCCESS;
    }

    if (Flash_WaitReady(FLASH_ERASE_TIMEOUT_MS) != SUCCESS)
    {
        return ERROR;
    }

    while (length != 0U)
    {
        // 页编程跨过页尾会回绕到本页首地址，因此每页分别发送。
        uint32_t chunk = FLASH_PAGE_SIZE - address % FLASH_PAGE_SIZE;
        if (chunk > length)
        {
            chunk = length;
        }

        if (Flash_EnableWrite() != SUCCESS)
        {
            return ERROR;
        }

        Flash_BeginAddressedCommand(FLASH_CMD_PAGE_PROGRAM, address);
        for (uint32_t i = 0U; i < chunk; ++i)
        {
            SPI2_SendByte(data[i]);
        }
        GPIO_SetBits(GPIOB, FLASH_CS_PIN);

        if (Flash_WaitReady(FLASH_PROGRAM_TIMEOUT_MS) != SUCCESS ||
            (Flash_ReadStatus() & FLASH_STATUS_WEL) != 0U)
        {
            return ERROR;
        }

        address += chunk;
        data += chunk;
        length -= chunk;
    }

    return SUCCESS;
}

ErrorStatus Flash_EraseSector(uint32_t address)
{
    if (address >= FLASH_CAPACITY_BYTES ||
        address % FLASH_SECTOR_SIZE_BYTES != 0U ||
        Flash_WaitReady(FLASH_ERASE_TIMEOUT_MS) != SUCCESS ||
        Flash_EnableWrite() != SUCCESS)
    {
        return ERROR;
    }

    Flash_BeginAddressedCommand(FLASH_CMD_SECTOR_ERASE, address);
    GPIO_SetBits(GPIOB, FLASH_CS_PIN);

    if (Flash_WaitReady(FLASH_ERASE_TIMEOUT_MS) != SUCCESS ||
        (Flash_ReadStatus() & FLASH_STATUS_WEL) != 0U)
    {
        return ERROR;
    }

    return SUCCESS;
}
