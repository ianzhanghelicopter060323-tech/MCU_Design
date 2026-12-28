#ifndef MORSE_H
#define MORSE_H

#include <stdbool.h>
#include <stdint.h>

// 按下时长判点划。两个松开间隔都从最后一次松键开始计算。
enum
{
    MORSE_UNIT_MS = 100,
    MORSE_DASH_MS = 2 * MORSE_UNIT_MS,
    MORSE_CHAR_GAP_MS = 800,
    MORSE_WORD_GAP_MS = 2000
};

enum { MORSE_MAX_MARKS = 5, MORSE_PREVIEW_SIZE = 10, MORSE_SYMBOL_CAPACITY = 64 };

typedef enum
{
    MORSE_DOT,
    MORSE_DASH,
    MORSE_CHAR_END,
    MORSE_WORD_END
} MorseSymbol;

typedef struct
{
    uint32_t edge_ms;
    bool pressed;
    bool resync;
    uint8_t gap_stage;
    uint8_t symbols[MORSE_SYMBOL_CAPACITY];
    uint8_t read_index;
    uint8_t symbol_count;
    uint8_t tree_index;
    uint8_t mark_count;
    bool invalid;
    bool word_pending;
    char marks[MORSE_PREVIEW_SIZE + 1];
} Morse;

void Morse_Init(Morse *morse);
void Morse_ResetAfterLoss(Morse *morse, bool pressed, uint32_t edge_ms);

// 按时间顺序输入边沿。队列满时返回 false，排出符号后重试同一调用。
bool Morse_PushEdge(Morse *morse, bool pressed, uint32_t time_ms);
bool Morse_Advance(Morse *morse, uint32_t time_ms);

bool Morse_PopSymbol(Morse *morse, MorseSymbol *symbol);
// 无 ASCII 输出时返回 0。当前点划保存在 marks 中。
char Morse_DecodeSymbol(Morse *morse, MorseSymbol symbol);

#endif
