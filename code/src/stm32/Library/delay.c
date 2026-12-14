#include "delay.h"

static uint8_t fac_us = 0;  // 1微秒对应的SysTick计数数
static uint32_t fac_ms = 0; // 72 MHz 下每毫秒需要 72000 个 SysTick 计数

// 初始化 SysTick
void Delay_Init(void)
{
    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk; // 关闭 SysTick
    fac_us = SystemCoreClock / 1000000;        // 计算1us需要的计数
    fac_ms = fac_us * 1000;                    // 计算1ms需要的计数
}

// 微秒延时
void delay_us(uint32_t us)
{
    uint32_t temp;
    SysTick->LOAD = us * fac_us;               // 装载计数值
    SysTick->VAL = 0x00;                       // 清空计数器
    SysTick->CTRL = SysTick_CTRL_ENABLE_Msk | SysTick_CTRL_CLKSOURCE_Msk; // 开启，使用内核时钟

    do
    {
        temp = SysTick->CTRL;
    } while ((temp & SysTick_CTRL_COUNTFLAG_Msk) == 0); // 等待计数到0

    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk; // 关闭 SysTick
    SysTick->VAL = 0x00;                       // 清空计数器
}

// 毫秒延时
void delay_ms(uint32_t ms)
{
    uint32_t temp;
    SysTick->LOAD = ms * fac_ms;               // 装载计数值
    SysTick->VAL = 0x00;                       // 清空计数器
    SysTick->CTRL = SysTick_CTRL_ENABLE_Msk | SysTick_CTRL_CLKSOURCE_Msk; // 开启，使用内核时钟

    do
    {
        temp = SysTick->CTRL;
    } while ((temp & SysTick_CTRL_COUNTFLAG_Msk) == 0); // 等待计数到0

    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk; // 关闭 SysTick
    SysTick->VAL = 0x00;                       // 清空计数器
}
