#include "ADC.h"
#include "UART.h"
#include <stdio.h>
#include "delay.h"
#include "stm32f10x.h"

enum
{
    BATTERY_ADC_REFERENCE_MV = 3300,
    BATTERY_DIVIDER_GAIN = 2, // R3 和 R4 均为 47 kΩ。
    BATTERY_ADC_FULL_SCALE = 4095,
    BATTERY_ADC_SAMPLES = 16
};

void ADC_BatteryInit(void)
{
    GPIO_InitTypeDef gpio;
    ADC_InitTypeDef adc;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_ADC1, ENABLE);
    RCC_ADCCLKConfig(RCC_PCLK2_Div6); // PCLK2 为 72 MHz 时，ADC 时钟为 12 MHz。

    GPIO_StructInit(&gpio);
    gpio.GPIO_Pin = GPIO_Pin_1;
    gpio.GPIO_Mode = GPIO_Mode_AIN;
    GPIO_Init(GPIOA, &gpio);

    ADC_StructInit(&adc);
    adc.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None;
    ADC_Init(ADC1, &adc);
    ADC_RegularChannelConfig(ADC1, ADC_Channel_1, 1U, ADC_SampleTime_239Cycles5);
    ADC_Cmd(ADC1, ENABLE);
    delay_us(10U);
    ADC_ResetCalibration(ADC1);
    while (ADC_GetResetCalibrationStatus(ADC1) == SET)
    {
    }
    ADC_StartCalibration(ADC1);
    while (ADC_GetCalibrationStatus(ADC1) == SET)
    {
    }
}

uint16_t ADC_BatteryReadRaw(void)
{
    ADC_SoftwareStartConvCmd(ADC1, ENABLE);
    while (ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC) == RESET)
    {
    }
    return ADC_GetConversionValue(ADC1);
}

uint16_t ADC_BatteryReadMillivolts(void)
{
    const uint32_t denominator = BATTERY_ADC_FULL_SCALE * BATTERY_ADC_SAMPLES;
    uint32_t sum = 0U;

    for (uint16_t i = 0U; i < BATTERY_ADC_SAMPLES; ++i)
    {
        sum += ADC_BatteryReadRaw();
    }

    return (uint16_t)((sum * BATTERY_ADC_REFERENCE_MV * BATTERY_DIVIDER_GAIN +
                       denominator / 2U) / denominator);
}

void ADC_TestVoltage(void)
{
    char line[32];
    (void)snprintf(line, sizeof(line), "Battery: %u mV\r\n",
                   (unsigned int)ADC_BatteryReadMillivolts());
    UART_H1_SendString(line);
}
