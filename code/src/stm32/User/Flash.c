#include "Flash.h"
#include "SPI.h"
#include "UART.h"
#include "delay.h"
#include <stddef.h>
#include <string.h>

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

static const uint32_t flash_text_address = FLASH_CAPACITY_BYTES - FLASH_SECTOR_SIZE_BYTES + 252U;
static const uint8_t flash_test_text[] = "Hello Flash";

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

void Flash_TestPage(void)
{
    // 最后一个扇区内的独立测试地址，4 个字节都在同一页中。
    const uint32_t address = FLASH_CAPACITY_BYTES - FLASH_SECTOR_SIZE_BYTES + 0x80U;
    static const uint8_t expected_id[] = {0xEFU, 0x40U, 0x16U};
    static const uint8_t pattern[] = {'H', 'i', 0x55U, 0xAAU};
    uint8_t id[sizeof(expected_id)];
    uint8_t readback[sizeof(pattern)];
    uint8_t status;
    ErrorStatus write_result;

    UART_H1_SendString("Flash test @ 0x3FF080\r\n");
    Flash_ReadJedecId(id);
    UART_H1_PrintHexLine("JEDEC:", id, sizeof(id));
    if (memcmp(id, expected_id, sizeof(id)) != 0)
    {
        UART_H1_SendString("FAIL: unexpected JEDEC ID\r\n");
        return;
    }

    status = Flash_ReadStatus();
    UART_H1_PrintHexLine("SR1 before:", &status, 1U);
    if (Flash_Read(address, readback, sizeof(readback)) != SUCCESS)
    {
        UART_H1_SendString("FAIL: Flash not ready for read\r\n");
        return;
    }
    UART_H1_PrintHexLine("Before:", readback, sizeof(readback));

    if (memcmp(readback, pattern, sizeof(pattern)) == 0)
    {
        UART_H1_SendString("PASS: existing data matches\r\n");
        return;
    }

    // 只编程全为 FF 的测试字节，已有数据的区域保留原样。
    for (uint32_t i = 0U; i < sizeof(readback); ++i)
    {
        if (readback[i] != 0xFFU)
        {
            UART_H1_SendString("SKIP: test bytes are not blank\r\n");
            return;
        }
    }

    status = Flash_ProbeWriteEnable();
    UART_H1_PrintHexLine("SR1 after WREN:", &status, 1U);
    if ((status & (FLASH_STATUS_BUSY | FLASH_STATUS_WEL)) != FLASH_STATUS_WEL)
    {
        UART_H1_SendString("FAIL: write enable\r\n");
        return;
    }

    UART_H1_PrintHexLine("Write:", pattern, sizeof(pattern));
    write_result = Flash_Write(address, pattern, sizeof(pattern));
    status = Flash_ReadStatus();
    UART_H1_PrintHexLine("SR1 after program:", &status, 1U);
    if (write_result != SUCCESS)
    {
        UART_H1_SendString("FAIL: page program\r\n");
    }

    if (Flash_Read(address, readback, sizeof(readback)) != SUCCESS)
    {
        UART_H1_SendString("FAIL: Flash not ready for readback\r\n");
        return;
    }
    UART_H1_PrintHexLine("Readback:", readback, sizeof(readback));

    if (memcmp(readback, pattern, sizeof(pattern)) != 0)
    {
        UART_H1_SendString("FAIL: readback mismatch\r\n");
    }
    else if (write_result == SUCCESS)
    {
        UART_H1_SendString("PASS: page program and readback\r\n");
    }
}

void Flash_TestText(void)
{
    // 使用最后一个扇区内的测试地址，文本从页末开始，覆盖跨页写入。
    uint8_t readback[sizeof(flash_test_text)];

    if (Flash_Read(flash_text_address, readback, sizeof(readback)) != SUCCESS)
    {
        UART_H1_SendString("Flash: read failed\r\n");
        return;
    }

    // 已经写入相同文本时直接回读，避免反复编程。
    if (memcmp(readback, flash_test_text, sizeof(flash_test_text)) != 0)
    {
        for (uint32_t i = 0U; i < sizeof(readback); ++i)
        {
            if (readback[i] != 0xFFU)
            {
                UART_H1_SendString("Flash: test area in use\r\n");
                return;
            }
        }

        UART_H1_SendString("Flash write: ");
        UART_H1_SendString((const char *)flash_test_text);
        UART_H1_SendString("\r\n");

        if (Flash_Write(flash_text_address, flash_test_text, sizeof(flash_test_text)) != SUCCESS)
        {
            UART_H1_SendString("Flash: program failed\r\n");
            return;
        }

        if (Flash_Read(flash_text_address, readback, sizeof(readback)) != SUCCESS)
        {
            UART_H1_SendString("Flash: readback failed\r\n");
            return;
        }

        if (memcmp(readback, flash_test_text, sizeof(flash_test_text)) != 0)
        {
            UART_H1_PrintHexLine("Flash readback mismatch:", readback, sizeof(readback));
            return;
        }
    }
    else
    {
        UART_H1_SendString("Flash: text already present\r\n");
    }

    UART_H1_SendString("Flash read: ");
    UART_H1_SendString((const char *)readback);
    UART_H1_SendString("\r\n");
}

void Flash_TestSendStoredText(void)
{
    uint8_t readback[sizeof(flash_test_text)];
    if (Flash_Read(flash_text_address, readback, sizeof(readback)) != SUCCESS)
    {
        UART_H1_SendString("Flash: read failed\r\n");
        return;
    }

    const uint8_t *end = (const uint8_t *)memchr(readback, '\0', sizeof(readback));
    if (end == NULL || end == readback)
    {
        UART_H1_SendString("Flash: no stored text\r\n");
        return;
    }
    for (const uint8_t *byte = readback; byte < end; ++byte)
    {
        if (!((*byte >= 'A' && *byte <= 'Z') ||
              (*byte >= 'a' && *byte <= 'z') || *byte == ' '))
        {
            UART_H1_SendString("Flash: unsupported keyboard character\r\n");
            return;
        }
    }

    UART_H1_SendString("Sending stored Flash text to ESP32 in two seconds\r\n");
    // SysTick 是 24 位计数器，72 MHz 下每次只等待 100 ms。
    for (uint32_t i = 0U; i < 20U; ++i)
    {
        delay_ms(100U);
    }
    UART_STM2ESP_Send(readback, (uint32_t)(end - readback));
    UART_H1_SendString("Flash text sent to ESP32\r\n");
}
