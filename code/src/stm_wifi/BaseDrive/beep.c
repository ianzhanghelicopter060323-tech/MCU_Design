#include "beep.h"

static uint32_t counter_clock;
static volatile uint16_t remaining_ms;
static volatile uint8_t output_high;
static volatile uint8_t initialized;

static void BEEP_Idle(void)
{
    output_high = BEEP_IDLE_HIGH;
    if (output_high)
        GPIO_SetBits(GPIOC, GPIO_Pin_13);
    else
        GPIO_ResetBits(GPIOC, GPIO_Pin_13);
}

static void BEEP_SetTone(uint32_t frequency_cHz)
{
    uint32_t half_period;

    NVIC_DisableIRQ(TIM7_IRQn);
    TIM_Cmd(TIM7, DISABLE);
    TIM_ITConfig(TIM7, TIM_IT_Update, DISABLE);
    BEEP_Idle();

    if (frequency_cHz != 0U)
    {
        /* f = counter_clock / (2 * (ARR + 1)); round to nearest tick. */
        half_period = (counter_clock * 50UL + frequency_cHz / 2U)
                    / frequency_cHz;
        if (half_period < 1U) half_period = 1U;
        if (half_period > 65536UL) half_period = 65536UL;
        TIM_SetAutoreload(TIM7, (uint16_t)(half_period - 1U));
        TIM_GenerateEvent(TIM7, TIM_EventSource_Update);
        TIM_SetCounter(TIM7, 0U);
    }

    TIM_ClearITPendingBit(TIM7, TIM_IT_Update);
    NVIC_ClearPendingIRQ(TIM7_IRQn);
    NVIC_EnableIRQ(TIM7_IRQn);
    if (frequency_cHz != 0U)
    {
        TIM_ITConfig(TIM7, TIM_IT_Update, ENABLE);
        TIM_Cmd(TIM7, ENABLE);
    }
}

void BEEP_Init(void)
{
    GPIO_InitTypeDef gpio;
    TIM_TimeBaseInitTypeDef time_base;
    RCC_ClocksTypeDef clocks;
    uint32_t timer_clock;
    uint32_t divider;

    initialized = 0U;
    remaining_ms = 0U;

    RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOC, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM7, ENABLE);
    NVIC_DisableIRQ(TIM7_IRQn);
    TIM_DeInit(TIM7);

    BEEP_Idle();
    GPIO_StructInit(&gpio);
    gpio.GPIO_Pin = GPIO_Pin_13;
    gpio.GPIO_Mode = GPIO_Mode_OUT;
    gpio.GPIO_OType = GPIO_OType_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_PuPd = GPIO_PuPd_NOPULL;
    GPIO_Init(GPIOC, &gpio);

    RCC_GetClocksFreq(&clocks);
    timer_clock = clocks.PCLK1_Frequency;
    if ((RCC->CFGR & RCC_CFGR_PPRE1) != RCC_CFGR_PPRE1_DIV1)
        timer_clock *= 2U;
    divider = timer_clock / 1000000UL;
    if (divider == 0U) divider = 1U;
    counter_clock = timer_clock / divider;

    TIM_TimeBaseStructInit(&time_base);
    time_base.TIM_Prescaler = (uint16_t)(divider - 1U);
    time_base.TIM_Period = 999U;
    TIM_TimeBaseInit(TIM7, &time_base);
    TIM_ARRPreloadConfig(TIM7, ENABLE);
    NVIC_SetPriority(TIM7_IRQn, 1U);

    BEEP_SetTone(0U);
    initialized = 1U;
}

void BEEP_Stop(void)
{
    if (!initialized) return;
    __disable_irq();
    remaining_ms = 0U;
    BEEP_SetTone(0U);
    __enable_irq();
}

static void BEEP_TriggerMs(uint16_t duration_ms)
{
    if (!initialized || duration_ms == 0U) return;
    __disable_irq();
    remaining_ms = duration_ms;
    BEEP_SetTone(BEEP_PROMPT_FREQ_CHZ);
    __enable_irq();
}

void BEEP_TriggerShort(void)
{
    BEEP_TriggerMs(BEEP_SHORT_TIME_MS);
}

void BEEP_TriggerLong(void)
{
    BEEP_TriggerMs(BEEP_LONG_TIME_MS);
}

void BEEP_Tick1ms(void)
{
    if (!initialized || remaining_ms == 0U) return;
    --remaining_ms;
    if (remaining_ms == 0U)
    {
        BEEP_SetTone(0U);
    }
}

void TIM7_IRQHandler(void)
{
    if (TIM_GetITStatus(TIM7, TIM_IT_Update) != RESET)
    {
        TIM_ClearITPendingBit(TIM7, TIM_IT_Update);
        output_high ^= 1U;
        if (output_high)
            GPIO_SetBits(GPIOC, GPIO_Pin_13);
        else
            GPIO_ResetBits(GPIOC, GPIO_Pin_13);
    }
}
