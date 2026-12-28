#ifndef TELEGRAPH_H
#define TELEGRAPH_H

#include <stdbool.h>
#include <stdint.h>

void Telegraph_Init(void);

typedef struct
{
    uint32_t time_ms;
    bool pressed;
} TelegraphEdge;

typedef enum
{
    TELEGRAPH_EDGE,
    TELEGRAPH_IDLE,
    TELEGRAPH_OVERRUN
} TelegraphReadResult;

// EDGE 返回最旧的边沿，IDLE 返回当前时间和稳定状态。
// OVERRUN 丢弃积压并返回最新稳定边沿，以便译码器重新同步。
TelegraphReadResult Telegraph_ReadTiming(TelegraphEdge *edge);

// 依次读取消抖后的状态变化，按下为 1，松开为 0。
bool Telegraph_TryReadButtonEvent(uint8_t *pressed);

// 每 500 ms 更新一次。低三位为最近三个周期，最低位最新。
bool Telegraph_TryReadHistory(uint8_t *history);

// Telegraph_Init() 后轮询，独立获取 500 ms 显示刷新信号。
bool Telegraph_TryTakeRefreshTick(void);

// 初始化电键和 LCD 后在主循环调用，显示最近三个周期。
void Telegraph_TestHistory(void);

// 初始化电键和 USART2 后在主循环调用，按下发送 1，松开发送 0。
void Telegraph_TestBluetooth(void);

#endif
