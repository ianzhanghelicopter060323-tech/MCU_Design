#include "ADC.h"
#include "Beep.h"
#include "Flash.h"
#include "LCD.h"
#include "RAM.h"
#include "SPI.h"
#include "Telegraph.h"
#include "UART.h"
#include "delay.h"
#include "../Static/lcd_test_photo_rgb565.h"
#include <string.h>

static const uint32_t flash_text_address = FLASH_CAPACITY_BYTES - FLASH_SECTOR_SIZE_BYTES + 252U;
static const uint8_t flash_test_text[] = "Hello Flash";

static void PrintHexLine(const char *label, const uint8_t *data, uint32_t length)
{
    static const char digits[] = "0123456789ABCDEF";

    UART_H1_SendString(label);
    for (uint32_t i = 0U; i < length; ++i)
    {
        UART_H1_SendByte(' ');
        UART_H1_SendByte((uint8_t)digits[data[i] >> 4]);
        UART_H1_SendByte((uint8_t)digits[data[i] & 0x0FU]);
    }
    UART_H1_SendString("\r\n");
}

static void TestFlashPage(void)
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
    PrintHexLine("JEDEC:", id, sizeof(id));
    if (memcmp(id, expected_id, sizeof(id)) != 0)
    {
        UART_H1_SendString("FAIL: unexpected JEDEC ID\r\n");
        return;
    }

    status = Flash_ReadStatus();
    PrintHexLine("SR1 before:", &status, 1U);
    if (Flash_Read(address, readback, sizeof(readback)) != SUCCESS)
    {
        UART_H1_SendString("FAIL: Flash not ready for read\r\n");
        return;
    }
    PrintHexLine("Before:", readback, sizeof(readback));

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
    PrintHexLine("SR1 after WREN:", &status, 1U);
    if ((status & (FLASH_STATUS_BUSY | FLASH_STATUS_WEL)) != FLASH_STATUS_WEL)
    {
        UART_H1_SendString("FAIL: write enable\r\n");
        return;
    }

    PrintHexLine("Write:", pattern, sizeof(pattern));
    write_result = Flash_Write(address, pattern, sizeof(pattern));
    status = Flash_ReadStatus();
    PrintHexLine("SR1 after program:", &status, 1U);
    if (write_result != SUCCESS)
    {
        UART_H1_SendString("FAIL: page program\r\n");
    }

    if (Flash_Read(address, readback, sizeof(readback)) != SUCCESS)
    {
        UART_H1_SendString("FAIL: Flash not ready for readback\r\n");
        return;
    }
    PrintHexLine("Readback:", readback, sizeof(readback));

    if (memcmp(readback, pattern, sizeof(pattern)) != 0)
    {
        UART_H1_SendString("FAIL: readback mismatch\r\n");
    }
    else if (write_result == SUCCESS)
    {
        UART_H1_SendString("PASS: page program and readback\r\n");
    }
}

static void TestFlashText(void)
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
            PrintHexLine("Flash readback mismatch:", readback, sizeof(readback));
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

static void SendStoredFlashText(void)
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

static void TestRamText(void)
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
        PrintHexLine("RAM readback mismatch:", readback, sizeof(readback));
        return;
    }

    UART_H1_SendString("RAM read: ");
    UART_H1_SendString((const char *)readback);
    UART_H1_SendString("\r\n");
}

static void TestRamImage(void)
{
    // 从 0x0C000 开始写入，测试跨越 64 KiB 地址边界的连续读写。
    const uint32_t address = 0x0C000U;
    uint8_t row_pixels[2U * LCD_TEST_PHOTO_WIDTH];

    if (RAM_Write(address, lcd_test_photo_rgb565, sizeof(lcd_test_photo_rgb565)) != SUCCESS)
    {
        UART_H1_SendString("RAM image: write failed\r\n");
        return;
    }

    for (uint16_t row = 0U; row < LCD_TEST_PHOTO_HEIGHT; ++row)
    {
        uint32_t offset = (uint32_t)row * sizeof(row_pixels);
        if (RAM_Read(address + offset, row_pixels, sizeof(row_pixels)) != SUCCESS)
        {
            UART_H1_SendString("RAM image: read failed\r\n");
            return;
        }
        if (memcmp(row_pixels, lcd_test_photo_rgb565 + offset, sizeof(row_pixels)) != 0)
        {
            UART_H1_SendString("RAM image: readback mismatch\r\n");
            return;
        }

        // RAM_Read 返回时已释放 SRAM 片选，再用同一条 SPI2 总线发送这一行。
        LCD_Send(0U, row, LCD_TEST_PHOTO_WIDTH, 1U, row_pixels, sizeof(row_pixels));
    }

    UART_H1_SendString("RAM image: readback OK\r\n");
}

static void StartBatteryRefreshTimer(void)
{
    RCC_ClocksTypeDef clocks;
    TIM_TimeBaseInitTypeDef timer;
    uint32_t timer_clock;

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);
    RCC_GetClocksFreq(&clocks);
    timer_clock = clocks.PCLK1_Frequency;
    if (clocks.PCLK1_Frequency != clocks.HCLK_Frequency)
    {
        timer_clock *= 2U;
    }

    // TIM2 每 500 ms 置位更新标志，主循环查询时仍可处理串口。
    TIM_TimeBaseStructInit(&timer);
    timer.TIM_Prescaler = (uint16_t)(timer_clock / 10000U - 1U);
    timer.TIM_Period = 5000U - 1U;
    TIM_TimeBaseInit(TIM2, &timer);
    TIM_ClearFlag(TIM2, TIM_FLAG_Update);
    TIM_Cmd(TIM2, ENABLE);
}

int main(void)
{
    uint8_t rx_data;

    // 先输出测试文本，便于单独排查 H1 的发送链路。
    UART_H1_Init(115200U);
    UART_H1_TestOutput();

    Delay_Init();
    ADC_BatteryInit();
    Beep_Init();
    Telegraph_Init();

    // SPI2 启动时，屏幕和 SRAM 的片选由板上电阻保持高电平。
    Flash_Init();
    SPI2_Init();
    RAM_Init();
    LCD_Init();
    TestRamImage();
    LCD_ShowBatteryVoltage(ADC_BatteryReadMillivolts());
    StartBatteryRefreshTimer();

    UART_STM2ESP_Init();
    UART_H1_SendString("Send F for Flash diagnostics, T for Flash text, R for RAM text, E for ESP32 keyboard.\r\n");

    while (1)
    {
        if (TIM_GetFlagStatus(TIM2, TIM_FLAG_Update) != RESET)
        {
            TIM_ClearFlag(TIM2, TIM_FLAG_Update);
            LCD_ShowBatteryVoltage(ADC_BatteryReadMillivolts());
        }

        while (UART_STM2ESP_TryReceiveByte(&rx_data) == SUCCESS)
        {
            UART_H1_SendByte(rx_data);
        }

        if (UART_H1_TryReceiveByte(&rx_data) != SUCCESS)
        {
            continue;
        }

        if (rx_data == 'F')
        {
            TestFlashPage();
        }
        else if (rx_data == 'T')
        {
            TestFlashText();
        }
        else if (rx_data == 'R')
        {
            TestRamText();
        }
        else if (rx_data == 'E')
        {
            SendStoredFlashText();
        }
#ifdef ENABLE_MEMORY_TEST
        else
        {
            UART_H1_SendByte(rx_data);
        }
#endif
    }
}
