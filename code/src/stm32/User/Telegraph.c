#include "Telegraph.h"
#include "Beep.h"
#include "LCD.h"
#include "UART.h"
#include "stm32f10x.h"

enum
{
    TELEGRAPH_TICK_MS = 10,
    TELEGRAPH_DEBOUNCE_TICKS = 3,
    TELEGRAPH_HISTORY_TICKS = 500 / TELEGRAPH_TICK_MS,
    TELEGRAPH_QUEUE_SIZE = 65 // 保留一个空位，实际容量为 64。
};

static volatile uint8_t press_history;
static volatile bool history_ready;
static volatile bool refresh_ready;
static volatile uint8_t debounce_ticks;
static uint8_t history_ticks;
static volatile bool stable_pressed;
static bool pressed_in_period;
static volatile uint32_t button_changes;
static uint32_t reported_changes;
static volatile TelegraphEdge edge_queue[TELEGRAPH_QUEUE_SIZE];
static volatile uint8_t edge_read;
static volatile uint8_t edge_write;
static volatile bool edge_overrun;
static volatile uint32_t clock_ms;
static volatile uint32_t stable_since_ms;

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
    exti.EXTI_Trigger = EXTI_Trigger_Rising_Falling;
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
    timer.TIM_Period = 10U * TELEGRAPH_TICK_MS - 1U;
    TIM_TimeBaseInit(TIM2, &timer);
    TIM_ClearITPendingBit(TIM2, TIM_IT_Update);
    TIM_ITConfig(TIM2, TIM_IT_Update, ENABLE);

    // 初始状态视为松开。上电时已按住也会产生一个稳定的按下事件。
    debounce_ticks = TELEGRAPH_DEBOUNCE_TICKS;
    // 两个中断同优先级，更新按键记录时不会互相抢占。
    NVIC_SetPriority(EXTI0_IRQn, 1U);
    NVIC_SetPriority(TIM2_IRQn, 1U);
    NVIC_EnableIRQ(EXTI0_IRQn);
    NVIC_EnableIRQ(TIM2_IRQn);
    TIM_Cmd(TIM2, ENABLE);
}

bool Telegraph_TryReadButtonEvent(uint8_t *pressed)
{
    if (reported_changes == button_changes)
    {
        return false;
    }

    // 稳定状态从松开开始交替变化。用计数依次补发主循环忙时积累的事件。
    ++reported_changes;
    *pressed = (uint8_t)(reported_changes & 1U);
    return true;
}

TelegraphReadResult Telegraph_ReadTiming(TelegraphEdge *edge)
{
    uint32_t interrupt_mask = __get_PRIMASK();
    __disable_irq();
    TelegraphReadResult result;
    if (edge_overrun)
    {
        edge_read = edge_write;
        edge_overrun = false;
        edge->time_ms = stable_since_ms;
        edge->pressed = stable_pressed;
        result = TELEGRAPH_OVERRUN;
    }
    else if (edge_read != edge_write)
    {
        *edge = edge_queue[edge_read];
        edge_read = (edge_read + 1U) % TELEGRAPH_QUEUE_SIZE;
        result = TELEGRAPH_EDGE;
    }
    else
    {
        edge->time_ms = clock_ms;
        edge->pressed = stable_pressed;
        result = TELEGRAPH_IDLE;
    }
    __set_PRIMASK(interrupt_mask);
    return result;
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

bool Telegraph_TryTakeRefreshTick(void)
{
    uint32_t interrupt_mask = __get_PRIMASK();
    __disable_irq();
    bool ready = refresh_ready;
    refresh_ready = false;
    __set_PRIMASK(interrupt_mask);
    return ready;
}

void EXTI0_IRQHandler(void)
{
    if (EXTI_GetITStatus(EXTI_Line0) != RESET)
    {
        EXTI_ClearITPendingBit(EXTI_Line0);
        debounce_ticks = TELEGRAPH_DEBOUNCE_TICKS;
    }
}

void TIM2_IRQHandler(void)
{
    if (TIM_GetITStatus(TIM2, TIM_IT_Update) != RESET)
    {
        TIM_ClearITPendingBit(TIM2, TIM_IT_Update);
        clock_ms += TELEGRAPH_TICK_MS;

        if (debounce_ticks != 0U && --debounce_ticks == 0U)
        {
            bool pressed = GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_0) == Bit_RESET;
            if (pressed != stable_pressed)
            {
                stable_pressed = pressed;
                if (pressed)
                {
                    Beep_Start();
                }
                else
                {
                    Beep_Stop();
                }
                pressed_in_period = pressed_in_period || pressed;
                ++button_changes;
                stable_since_ms = clock_ms;

                uint8_t next = (edge_write + 1U) % TELEGRAPH_QUEUE_SIZE;
                if (next == edge_read)
                {
                    edge_overrun = true;
                }
                else if (!edge_overrun)
                {
                    edge_queue[edge_write].time_ms = clock_ms;
                    edge_queue[edge_write].pressed = pressed;
                    edge_write = next;
                }
            }
        }

        if (++history_ticks == TELEGRAPH_HISTORY_TICKS)
        {
            history_ticks = 0U;
            press_history = (uint8_t)(((press_history << 1) | pressed_in_period) & 0x07U);
            pressed_in_period = stable_pressed;
            history_ready = true;
            refresh_ready = true;
        }
    }
}

void Telegraph_TestHistory(void)
{
    uint8_t history;
    if (Telegraph_TryReadHistory(&history))
    {
        LCD_ShowButtonHistory(history);
    }
}

void Telegraph_TestBluetooth(void)
{
    uint8_t pressed;
    while (Telegraph_TryReadButtonEvent(&pressed))
    {
        const uint8_t digit = (uint8_t)('0' + pressed);
        UART_STM2ESP_Send(&digit, 1U);
    }
}
