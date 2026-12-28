#include "Morse.h"

enum { WAIT_CHAR_END, WAIT_WORD_END, GAP_DONE };

static const char character_tree[64] = {
    0, 0, 'E', 'T', 'I', 'A', 'N', 'M',
    'S', 'U', 'R', 'W', 'D', 'K', 'G', 'O',
    // 自定义 .-.- 为回车，---- 为退格。等字符结束后再输出，保留五位数字。
    'H', 'V', 'F', 0, 'L', '\r', 'P', 'J',
    'B', 'X', 'C', 'Y', 'Z', 'Q', 0, '\b',
    // 第五层从 32 开始，点为 0，划为 1。未使用的节点保持为零。
    [32] = '5', [33] = '4', [35] = '3', [39] = '2', [47] = '1',
    [48] = '6', [56] = '7', [60] = '8', [62] = '9', [63] = '0'
};

void Morse_Init(Morse *morse)
{
    *morse = (Morse){0};
    morse->tree_index = 1;
    morse->gap_stage = GAP_DONE;
}

void Morse_ResetAfterLoss(Morse *morse, bool pressed, uint32_t edge_ms)
{
    Morse_Init(morse);
    morse->resync = true;
    morse->pressed = pressed;
    morse->edge_ms = edge_ms;
}

static bool PushSymbol(Morse *morse, MorseSymbol symbol)
{
    if (morse->symbol_count == MORSE_SYMBOL_CAPACITY)
    {
        return false;
    }
    uint8_t index = (morse->read_index + morse->symbol_count) % MORSE_SYMBOL_CAPACITY;
    morse->symbols[index] = (uint8_t)symbol;
    ++morse->symbol_count;
    return true;
}

bool Morse_Advance(Morse *morse, uint32_t time_ms)
{
    if (morse->pressed)
    {
        return true;
    }

    uint32_t elapsed = time_ms - morse->edge_ms;
    if (morse->resync)
    {
        if (elapsed >= MORSE_WORD_GAP_MS)
        {
            morse->resync = false;
        }
        return true;
    }
    if (morse->gap_stage == WAIT_CHAR_END && elapsed >= MORSE_CHAR_GAP_MS)
    {
        if (!PushSymbol(morse, MORSE_CHAR_END))
        {
            return false;
        }
        morse->gap_stage = WAIT_WORD_END;
    }
    if (morse->gap_stage == WAIT_WORD_END && elapsed >= MORSE_WORD_GAP_MS)
    {
        if (!PushSymbol(morse, MORSE_WORD_END))
        {
            return false;
        }
        morse->gap_stage = GAP_DONE;
    }
    return true;
}

bool Morse_PushEdge(Morse *morse, bool pressed, uint32_t time_ms)
{
    if (pressed == morse->pressed)
    {
        return true;
    }
    if (pressed)
    {
        if (!Morse_Advance(morse, time_ms))
        {
            return false;
        }
    }
    else if (!morse->resync)
    {
        MorseSymbol mark = time_ms - morse->edge_ms < MORSE_DASH_MS ? MORSE_DOT : MORSE_DASH;
        if (!PushSymbol(morse, mark))
        {
            return false;
        }
        morse->gap_stage = WAIT_CHAR_END;
    }

    morse->pressed = pressed;
    morse->edge_ms = time_ms;
    return true;
}

bool Morse_PopSymbol(Morse *morse, MorseSymbol *symbol)
{
    if (morse->symbol_count == 0U)
    {
        return false;
    }
    *symbol = (MorseSymbol)morse->symbols[morse->read_index];
    morse->read_index = (morse->read_index + 1U) % MORSE_SYMBOL_CAPACITY;
    --morse->symbol_count;
    return true;
}

char Morse_DecodeSymbol(Morse *morse, MorseSymbol symbol)
{
    if (symbol == MORSE_CHAR_END)
    {
        char letter = morse->invalid ? 0 : character_tree[morse->tree_index];
        morse->word_pending = letter != 0 && letter != '\r' && letter != '\b';
        morse->tree_index = 1;
        morse->mark_count = 0;
        morse->marks[0] = '\0';
        morse->invalid = false;
        return letter;
    }
    if (symbol == MORSE_WORD_END)
    {
        char separator = morse->word_pending ? ' ' : 0;
        morse->word_pending = false;
        return separator;
    }

    bool dash = symbol == MORSE_DASH;
    if (morse->mark_count >= MORSE_MAX_MARKS)
    {
        morse->invalid = true;
    }
    else
    {
        morse->tree_index = 2U * morse->tree_index + dash;
    }
    // 超长码仍预览到屏幕行满，译码树最多接受五个点划。
    if (morse->mark_count < MORSE_PREVIEW_SIZE)
    {
        morse->marks[morse->mark_count++] = dash ? '-' : '.';
        morse->marks[morse->mark_count] = '\0';
    }
    return 0;
}
