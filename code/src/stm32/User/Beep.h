#ifndef BEEP_H
#define BEEP_H

void Beep_Init(void);

// 持续鸣响，直到调用 Beep_Stop()。
void Beep_Start(void);
void Beep_Stop(void);

// 阻塞鸣响 200 ms，供手动自测调用。
void Beep_Short(void);

// 初始化延时和蜂鸣器后调用，阻塞鸣响 200 ms。
void Beep_Test(void);

#endif
