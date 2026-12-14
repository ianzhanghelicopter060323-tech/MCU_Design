#ifndef __DELAY_H
#define __DELAY_H

#include "stm32f10x.h"   // 如果是 F4 系列换成 "stm32f4xx.h"

void Delay_Init(void);
void delay_ms(uint32_t ms);
void delay_us(uint32_t us);

#endif
