#ifndef BATTERY_ADC_H
#define BATTERY_ADC_H

#include <stdint.h>

// 调用前先执行 Delay_Init()。
void ADC_BatteryInit(void);

// 返回 PA1 的 12 位 ADC 原始值。
uint16_t ADC_BatteryReadRaw(void);

// 对多次采样取平均，返回分压前的 VIN，单位为 mV。
uint16_t ADC_BatteryReadMillivolts(void);

// ADC 和 H1 初始化后调用，采样并输出毫伏值。
void ADC_TestVoltage(void);

#endif
