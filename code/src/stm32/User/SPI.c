#include "SPI.h"
#include "stm32f10x.h"

void SPI2_Init(void)
{
    GPIO_InitTypeDef gpio;
    SPI_InitTypeDef spi;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_SPI2, ENABLE);

    // PB13 为 SCK，PB15 为 MOSI，PB14 为 MISO。
    gpio.GPIO_Pin = GPIO_Pin_13 | GPIO_Pin_15;
    gpio.GPIO_Speed = GPIO_Speed_10MHz;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOB, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_14;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOB, &gpio);

    // SPI 模式 0，最高位先发。APB1 为 36 MHz 时，SCK 为 2.25 MHz。
    SPI_StructInit(&spi);
    spi.SPI_Mode = SPI_Mode_Master;
    spi.SPI_NSS = SPI_NSS_Soft;
    spi.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_16;
    SPI_Init(SPI2, &spi);
    SPI_NSSInternalSoftwareConfig(SPI2, SPI_NSSInternalSoft_Set);
    SPI_Cmd(SPI2, ENABLE);
}

static uint8_t SPI2_TransferByte(uint8_t tx_data)
{
    uint8_t rx_data;

    while (SPI_I2S_GetFlagStatus(SPI2, SPI_I2S_FLAG_TXE) == RESET)
    {
    }
    SPI_I2S_SendData(SPI2, tx_data);

    while (SPI_I2S_GetFlagStatus(SPI2, SPI_I2S_FLAG_RXNE) == RESET)
    {
    }
    rx_data = (uint8_t)SPI_I2S_ReceiveData(SPI2);

    // 最后一个时钟完成后，调用方即可释放片选。
    while (SPI_I2S_GetFlagStatus(SPI2, SPI_I2S_FLAG_BSY) != RESET)
    {
    }

    return rx_data;
}

void SPI2_SendByte(uint8_t tx_data)
{
    // SPI 发送时也会收到一个字节，读出并丢弃，避免接收溢出。
    (void)SPI2_TransferByte(tx_data);
}

uint8_t SPI2_ReceiveByte(void)
{
    // 主机发送占位字节产生 8 个时钟，同时读取从机返回的数据。
    return SPI2_TransferByte(0xFFU);
}
