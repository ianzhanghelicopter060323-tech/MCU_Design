/* Host test: gcc -std=c99 -Wall -Wextra -Werror -IUser User/Morse.c Tests/morse_test.c -o morse_test */
#include "Morse.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *const alphabet[] = {
    ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..",
    ".---", "-.-", ".-..", "--", "-.", "---", ".--.", "--.-", ".-.",
    "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--.."
};

static const char *const numerals[] = {
    "-----", ".----", "..---", "...--", "....-",
    ".....", "-....", "--...", "---..", "----."
};

static uint32_t FeedMarks(Morse *morse, uint32_t now, const char *marks)
{
    for (; *marks != '\0'; ++marks)
    {
        assert(Morse_PushEdge(morse, true, now));
        now += *marks == '.' ? 100U : 300U;
        assert(Morse_PushEdge(morse, false, now));
        if (marks[1] != '\0')
        {
            now += 100U;
        }
    }
    return now;
}

static void ExpectSymbol(Morse *morse, MorseSymbol expected, char output)
{
    MorseSymbol symbol;
    assert(Morse_PopSymbol(morse, &symbol));
    assert(symbol == expected);
    assert(Morse_DecodeSymbol(morse, symbol) == output);
}

static void ExpectEmpty(Morse *morse)
{
    MorseSymbol symbol;
    assert(!Morse_PopSymbol(morse, &symbol));
}

static void TestMessages(const char *message)
{
    Morse morse;
    Morse_Init(&morse);
    uint32_t now = 0;
    char actual[40] = {0};
    unsigned length = 0;
    for (const char *letter = message; *letter != '\0'; ++letter)
    {
        if (*letter == ' ')
        {
            now += MORSE_WORD_GAP_MS - MORSE_CHAR_GAP_MS;
        }
        else
        {
            const char *marks = *letter >= '0' && *letter <= '9'
                              ? numerals[*letter - '0'] : alphabet[*letter - 'A'];
            now = FeedMarks(&morse, now, marks) + MORSE_CHAR_GAP_MS;
        }
    }
    assert(Morse_Advance(&morse, now + MORSE_WORD_GAP_MS));
    MorseSymbol symbol;
    while (Morse_PopSymbol(&morse, &symbol))
    {
        char output = Morse_DecodeSymbol(&morse, symbol);
        if (output != '\0')
        {
            assert(length + 1U < sizeof(actual));
            actual[length++] = output;
        }
    }
    assert(length == strlen(message) + 1U);
    assert(actual[length - 1U] == ' ');
    actual[length - 1U] = '\0';
    assert(strcmp(actual, message) == 0);
}

static void TestBoundaries(void)
{
    for (uint32_t delta = 0; delta <= 20; delta += 10)
    {
        Morse morse;
        Morse_Init(&morse);
        assert(Morse_Advance(&morse, 10000));
        ExpectEmpty(&morse);
        uint32_t start = UINT32_MAX - 100;
        uint32_t release = start + 190 + delta;
        assert(Morse_PushEdge(&morse, true, start));
        assert(Morse_PushEdge(&morse, false, release));
        ExpectSymbol(&morse, delta == 0 ? MORSE_DOT : MORSE_DASH, 0);
        assert(Morse_Advance(&morse, release + MORSE_CHAR_GAP_MS - 10U));
        ExpectEmpty(&morse);
        assert(Morse_Advance(&morse, release + MORSE_CHAR_GAP_MS - 10U + delta));
        if (delta == 0)
        {
            ExpectEmpty(&morse);
            assert(Morse_Advance(&morse, release + MORSE_CHAR_GAP_MS));
        }
        ExpectSymbol(&morse, MORSE_CHAR_END, delta == 0 ? 'E' : 'T');
        assert(Morse_Advance(&morse, release + MORSE_WORD_GAP_MS - 10U));
        ExpectEmpty(&morse);
        assert(Morse_Advance(&morse, release + MORSE_WORD_GAP_MS - 10U + delta));
        if (delta == 0)
        {
            ExpectEmpty(&morse);
            assert(Morse_Advance(&morse, release + MORSE_WORD_GAP_MS));
        }
        ExpectSymbol(&morse, MORSE_WORD_END, ' ');
        assert(Morse_Advance(&morse, release + 10000));
        ExpectEmpty(&morse);
    }
}

static void TestInvalidAndOverflow(void)
{
    Morse morse;
    Morse_Init(&morse);
    uint32_t now = FeedMarks(&morse, 0, "---.");
    assert(Morse_Advance(&morse, now + MORSE_WORD_GAP_MS));
    for (unsigned i = 0; i < 4; ++i)
    {
        ExpectSymbol(&morse, i == 3 ? MORSE_DOT : MORSE_DASH, 0);
    }
    ExpectSymbol(&morse, MORSE_CHAR_END, 0);
    ExpectSymbol(&morse, MORSE_WORD_END, 0);
    now = FeedMarks(&morse, now + MORSE_WORD_GAP_MS + 100U, "......");
    assert(Morse_Advance(&morse, now + MORSE_CHAR_GAP_MS));
    for (unsigned i = 0; i < 6; ++i)
    {
        ExpectSymbol(&morse, MORSE_DOT, 0);
    }
    ExpectSymbol(&morse, MORSE_CHAR_END, 0);

    Morse_Init(&morse);
    now = 0;
    for (unsigned i = 0; i < MORSE_SYMBOL_CAPACITY; ++i)
    {
        now = FeedMarks(&morse, now, ".") + 100;
    }
    assert(Morse_PushEdge(&morse, true, now));
    assert(!Morse_PushEdge(&morse, false, now + 300));
    for (unsigned i = 0; i < MORSE_SYMBOL_CAPACITY; ++i)
    {
        ExpectSymbol(&morse, MORSE_DOT, 0);
    }
    assert(Morse_PushEdge(&morse, false, now + 300));
    ExpectSymbol(&morse, MORSE_DASH, 0);

    Morse_ResetAfterLoss(&morse, true, now);
    assert(Morse_PushEdge(&morse, false, now + 300));
    assert(Morse_Advance(&morse, now + 300U + MORSE_WORD_GAP_MS - 10U));
    ExpectEmpty(&morse);
    now = FeedMarks(&morse, now + 300U + MORSE_WORD_GAP_MS, ".-.");
    assert(Morse_Advance(&morse, now + MORSE_WORD_GAP_MS));
    ExpectSymbol(&morse, MORSE_DOT, 0);
    ExpectSymbol(&morse, MORSE_DASH, 0);
    ExpectSymbol(&morse, MORSE_DOT, 0);
    ExpectSymbol(&morse, MORSE_CHAR_END, 'R');
    ExpectSymbol(&morse, MORSE_WORD_END, ' ');
    ExpectEmpty(&morse);
}

int main(void)
{
    TestMessages("0123456789");
    TestMessages("A5 9Z");
    TestMessages("AB");
    TestMessages("SOS");
    TestMessages("HELLO WORLD");
    for (char letter = 'A'; letter <= 'Z'; ++letter)
    {
        const char message[] = {letter, '\0'};
        TestMessages(message);
    }
    TestBoundaries();
    TestInvalidAndOverflow();
    puts("Morse simulation passed.");
    return 0;
}
