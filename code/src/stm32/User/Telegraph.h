#ifndef TELEGRAPH_H
#define TELEGRAPH_H

#include <stdbool.h>
#include <stdint.h>

void Telegraph_Init(void);

// 每 500 ms 更新一次。低三位为最近三个周期，最低位最新。
bool Telegraph_TryReadHistory(uint8_t *history);

#endif
