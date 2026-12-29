#ifndef BEEP_H
#define BEEP_H

#include "stm32f4xx.h"

/* Prompt tones on PC13: 1000 Hz (in 0.01 Hz units), short 200 ms / long 600 ms. */
#define BEEP_PROMPT_FREQ_CHZ  100000UL
#define BEEP_SHORT_TIME_MS    200U
#define BEEP_LONG_TIME_MS     600U

/* High-active board driver: idle low (0). */
#define BEEP_IDLE_HIGH        0U

/* Configure PC13 and TIM7; stays silent and idle low until triggered. */
void BEEP_Init(void);
/* Trigger one non-blocking short prompt beep (200 ms). */
void BEEP_TriggerShort(void);
/* Trigger one non-blocking long prompt beep (600 ms). */
void BEEP_TriggerLong(void);
/* Stop immediately and return PC13 to idle low. */
void BEEP_Stop(void);
/* Call once per millisecond from SysTick_Handler. */
void BEEP_Tick1ms(void);

#endif
