#include "Telegraph.h"
#include "stm32f10x.h"

static volatile uint8_t press_history;
static volatile bool history_ready;
static volatile bool pressed_in_period;

void Telegraph_Init(void)
{
    GPIO_InitTypeDef gpio;
    EXTI_InitTypeDef exti;
    RCC_ClocksTypeDef clocks;
    TIM_TimeBaseInitTypeDef timer;
    uint32_t timer_clock;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_AFIO, ENABLE);

    // PA0 接 TELE_IN，松开为高电平，按下接地为低电平。
    gpio.GPIO_Pin = GPIO_Pin_0;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOA, &gpio);

    GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource0);
    EXTI_ClearITPendingBit(EXTI_Line0);
    exti.EXTI_Line = EXTI_Line0;
    exti.EXTI_Mode = EXTI_Mode_Interrupt;
    exti.EXTI_Trigger = EXTI_Trigger_Falling;
    exti.EXTI_LineCmd = ENABLE;
    EXTI_Init(&exti);

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);
    RCC_GetClocksFreq(&clocks);
    timer_clock = clocks.PCLK1_Frequency;
    if (clocks.PCLK1_Frequency != clocks.HCLK_Frequency)
    {
        timer_clock *= 2U;
    }

    TIM_TimeBaseStructInit(&timer);
    timer.TIM_Prescaler = (uint16_t)(timer_clock / 10000U - 1U);
    timer.TIM_Period = 5000U - 1U;
    TIM_TimeBaseInit(TIM2, &timer);
    TIM_ClearITPendingBit(TIM2, TIM_IT_Update);
    TIM_ITConfig(TIM2, TIM_IT_Update, ENABLE);

    pressed_in_period = GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_0) == Bit_RESET;
    // 两个中断同优先级，更新按键记录时不会互相抢占。
    NVIC_SetPriority(EXTI0_IRQn, 1U);
    NVIC_SetPriority(TIM2_IRQn, 1U);
    NVIC_EnableIRQ(EXTI0_IRQn);
    NVIC_EnableIRQ(TIM2_IRQn);
    TIM_Cmd(TIM2, ENABLE);
}

bool Telegraph_TryReadHistory(uint8_t *history)
{
    uint32_t interrupt_mask = __get_PRIMASK();
    __disable_irq();
    bool ready = history_ready;
    *history = press_history;
    history_ready = false;
    __set_PRIMASK(interrupt_mask);
    return ready;
}

void EXTI0_IRQHandler(void)
{
    if (EXTI_GetITStatus(EXTI_Line0) != RESET)
    {
        EXTI_ClearITPendingBit(EXTI_Line0);
        pressed_in_period = true;
    }
}

void TIM2_IRQHandler(void)
{
    if (TIM_GetITStatus(TIM2, TIM_IT_Update) != RESET)
    {
        TIM_ClearITPendingBit(TIM2, TIM_IT_Update);
        bool held = GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_0) == Bit_RESET;
        press_history = (uint8_t)(((press_history << 1) | (pressed_in_period || held)) & 0x07U);
        pressed_in_period = held;
        history_ready = true;
    }
}
