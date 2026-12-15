#ifndef BEEP_H
#define BEEP_H

void Beep_Init(void);

// 短响 100 ms 后自动停止。在 Beep_Init() 和 Delay_Init() 后从主循环调用。
void Beep_Short(void);

// 初始化延时和蜂鸣器后调用，阻塞鸣响 200 ms。
void Beep_Test(void);

#endif
