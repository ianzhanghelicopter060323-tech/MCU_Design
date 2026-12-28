#include "Beep.h"
#include "delay.h"
#include "stm32f10x.h"

void Beep_Init(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    // PA6 经 Q2 驱动有源蜂鸣器，先置低再切换为输出，避免上电误鸣。
    GPIO_ResetBits(GPIOA, GPIO_Pin_6);
    gpio.GPIO_Pin = GPIO_Pin_6;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOA, &gpio);
}

void Beep_Start(void)
{
    GPIO_SetBits(GPIOA, GPIO_Pin_6);
}

void Beep_Stop(void)
{
    GPIO_ResetBits(GPIOA, GPIO_Pin_6);
}

void Beep_Short(void)
{
    Beep_Start();
    delay_ms(200U);
    Beep_Stop();
}

void Beep_Test(void)
{
    Beep_Short();
}
