#include "LCD.h"
#include "delay.h"
#include "stm32f10x.h"

void LCD_Init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    // PB12 为低有效片选，PB10 为数据/命令选择，PB11 为低有效复位。
    GPIO_SetBits(GPIOB, GPIO_Pin_12);
    GPIO_ResetBits(GPIOB, GPIO_Pin_10 | GPIO_Pin_11);
    gpio.GPIO_Pin = GPIO_Pin_10 | GPIO_Pin_11 | GPIO_Pin_12;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOB, &gpio);

    // 保持片选无效，完成硬件复位并等待屏幕稳定。
    delay_ms(10);
    GPIO_SetBits(GPIOB, GPIO_Pin_11);
    delay_ms(120);
}
