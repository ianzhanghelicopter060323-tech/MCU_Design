// gcc -std=c99 -Wall -Wextra -Werror -ITests/mock -IUser -ILibrary Tests/display_test.c User/Morse.c User/UART.c User/LCD.c -o display_test
#include <assert.h>
#include <stdio.h>
#define main firmware_main
#include "../User/main.c"
#undef main

void USART2_IRQHandler(void);
USART_TypeDef ports[2] = {{USART_FLAG_TXE, 0}, {USART_FLAG_TXE, 0}};
static char h1[512], tx[64];
static unsigned h1_count, tx_count;
void USART_SendData(USART_TypeDef *port, uint16_t data)
{
    if (port == USART1)
    {
        assert(h1_count < sizeof(h1) - 1);
        h1[h1_count++] = (char)data;
    }
    else
    {
        assert(tx_count < sizeof(tx) - 1);
        tx[tx_count++] = (char)data;
    }
}

void Delay_Init(void) {}
void delay_ms(uint32_t ms) { (void)ms; }
void ADC_BatteryInit(void) {}
uint16_t ADC_BatteryReadMillivolts(void) { return 3789; }
void Beep_Init(void) {}
void Telegraph_Init(void) {}
bool Telegraph_TryTakeRefreshTick(void) { return false; }
void SPI2_Init(void) {}
void RAM_Init(void) {}
void Flash_Init(void) {}

// Decode actual ST7735 windows and big-endian pixel bytes.
static bool dc;
static unsigned command, n, x0, x1, y0, y1, windows;
static uint16_t frame[LCD_HEIGHT][LCD_WIDTH];
void GPIO_SetBits(int port, int pins) { (void)port; if (pins & GPIO_Pin_10) dc = true; }
void GPIO_ResetBits(int port, int pins) { (void)port; if (pins & GPIO_Pin_10) dc = false; }

void SPI2_SendByte(uint8_t b)
{
    static unsigned hi;
    if (!dc)
    {
        if (command == 0x2C) assert(n == 2*(x1-x0+1)*(y1-y0+1));
        command = b;
        n = 0;
        if (b == 0x2C)
        {
            assert(x0 <= x1 && x1 < LCD_WIDTH && y0 <= y1 && y1 < LCD_HEIGHT);
            ++windows;
        }
        return;
    }
    if (command == 0x36) assert(b == 0x68);
    if (!(n & 1)) hi = b << 8;
    else
    {
        unsigned value = hi | b;
        if (command == 0x2A) { if (n == 1) x0 = value; else x1 = value; }
        if (command == 0x2B) { if (n == 1) y0 = value; else y1 = value; }
        if (command == 0x2C)
        {
            unsigned w = x1-x0+1;
            assert(y0+n/2/w <= y1);
            frame[y0+n/2/w][x0+n/2%w] = (uint16_t)value;
        }
    }
    ++n;
}

static TelegraphReadResult event;
static TelegraphEdge edge;
TelegraphReadResult Telegraph_ReadTiming(TelegraphEdge *out)
{
    TelegraphReadResult result = event;
    *out = edge;
    event = TELEGRAPH_IDLE;
    return result;
}

static void Step(unsigned ms, bool down)
{
    event = edge.pressed != down ? TELEGRAPH_EDGE : TELEGRAPH_IDLE;
    edge.time_ms += ms;
    edge.pressed = down;
    ProcessMorse();
}

static void TestDisplay(void)
{
    Morse_Init(&morse);
    LCD_Init();
    LCD_ShowBackground();
    assert(x0==0 && x1==159 && y0==0 && y1==127);
    // The current grayscale photo must retain white pixels after RGB565 packing.
    bool has_white = false;
    for (unsigned y = 0; y < LCD_HEIGHT; ++y)
        for (unsigned x = 0; x < LCD_WIDTH; ++x)
        {
            uint16_t pixel = frame[y][x];
            assert((pixel >> 11) == ((pixel >> 6) & 31));
            assert((pixel >> 11) == (pixel & 31));
            if (pixel == 0xFFFF) has_white = true;
        }
    assert(has_white);
    LCD_ShowMarks("");
    LCD_ShowText(recent_text);
    unsigned before = windows;
    Step(0,true); Step(100,false);
    assert(!strcmp(morse.marks,".") && frame[16][79] == 0xFFFF);
    Step(100,true); Step(300,false);
    assert(!strcmp(morse.marks,".-") && !tx_count);
    Step(100,true); Step(100,false); Step(MORSE_CHAR_GAP_MS-1,false);
    assert(!strcmp(morse.marks,".-.") && !tx_count && windows == before+3);
    Step(1,false);
    assert(!strcmp(tx,"R") && recent_text[0]=='R' && text_length==1);
    for (unsigned y=6;y<28;y++)
        for (unsigned x=0;x<LCD_WIDTH;x++) assert(!frame[y][x]);
    Step(MORSE_WORD_GAP_MS-MORSE_CHAR_GAP_MS,false); Step(5000,false);
    assert(!strcmp(tx,"R ") && text_length==2 && recent_text[1]==' ');
    // 先敲点，停到字母边界前 1 ms 才按下划，跨过原边界仍应合成 A。
    Step(100,true); Step(100,false);
    Step(MORSE_CHAR_GAP_MS-1,false);
    assert(!strcmp(morse.marks,".") && !strcmp(tx,"R "));
    Step(0,true); Step(300,false);
    assert(!strcmp(morse.marks,".-") && !strcmp(tx,"R "));
    Step(MORSE_CHAR_GAP_MS,false);
    assert(!strcmp(tx,"R A") && recent_text[2]=='A');
    Step(MORSE_WORD_GAP_MS-MORSE_CHAR_GAP_MS-1,false);
    assert(!strcmp(tx,"R A"));
    Step(1,false);
    assert(!strcmp(tx,"R A "));

    const char *invalid[] = {"---.", ".-.-."};
    for (int count=4;count<=5;count++)
    {
        for (int i=0;i<count;i++) { Step(100,true); Step(invalid[count-4][i]=='.'?100:300,false); }
        assert(strlen(morse.marks)==(unsigned)count && text_length==count);
        Step(MORSE_CHAR_GAP_MS,false); Step(MORSE_WORD_GAP_MS-MORSE_CHAR_GAP_MS,false);
        assert(text_length==count+1 && !strcmp(tx,"R A "));
    }
    Step(100,true); Step(100,false); Step(MORSE_CHAR_GAP_MS,false);
    assert(!strcmp(tx,"R A E") && !memcmp(recent_text,"R A ??E",7));
    assert(frame[34][70]==0xF800 && frame[34][82]==0xF800);
    for (char c='A';c<='F';c++) AppendText(c);
    LCD_ShowText(recent_text);
    assert(!memcmp(recent_text," ??EABCDEF",10));
    assert(frame[34][34]==0xF800 && frame[34][46]==0xF800 && frame[34][58]==0xFFFF);
    text_length=0;
    for (char c='A';c<='J';c++) AppendText(c);
    assert(!memcmp(recent_text,"ABCDEFGHIJ",10));
    AppendText('K');
    assert(!memcmp(recent_text,"BCDEFGHIJK",10));

    Step(100,true); Step(100,false);
    assert(morse.mark_count==1);
    event = TELEGRAPH_OVERRUN;
    ProcessMorse();
    assert(!morse.marks[0] && !frame[16][79] && !strcmp(tx,"R A E"));
    assert(!memcmp(recent_text,"BCDEFGHIJK",10));
}

static void TestNumerals(void)
{
    Morse_Init(&morse);
    tx_count = 0;
    memset(tx, 0, sizeof(tx));
    for (int digit=0; digit<10; ++digit)
    {
        for (int i=0; i<5; ++i)
        {
            bool dot = digit<=5 ? i<digit : i>=digit-5;
            Step(100,true);
            Step(dot?100:300,false);
        }
        assert(strlen(morse.marks)==5 && tx_count==(unsigned)digit);
        Step(MORSE_CHAR_GAP_MS,false);
        assert(recent_text[9]=='0'+digit);
    }
    assert(!memcmp(recent_text,"0123456789",10) && !strcmp(tx,"0123456789"));
    for (int cell=0; cell<10; ++cell)
    {
        unsigned lit = 0;
        for (int x=20+12*cell; x<32+12*cell; ++x)
            for (int y=34; y<48; ++y)
                lit += frame[y][x]==0xFFFF;
        assert(lit>0);
    }
}

static void TypeCode(const char *code)
{
    unsigned before = tx_count;
    while (*code)
    {
        Step(100,true);
        Step(*code++ == '.' ? 100 : 300,false);
    }
    Step(MORSE_CHAR_GAP_MS-1,false);
    assert(tx_count == before);
    Step(1,false);
}

static void TestControls(void)
{
    Morse_Init(&morse);
    tx_count = 0;
    memset(tx, 0, sizeof(tx));
    memset(recent_text, 0, sizeof(recent_text));
    text_length = 0;
    TypeCode(".-");
    Step(MORSE_WORD_GAP_MS,false);
    TypeCode("----");
    Step(MORSE_WORD_GAP_MS,false);
    assert(!strcmp(tx,"A \b") && text_length==1 && recent_text[0]=='A');
    TypeCode(".-.-.");
    assert(recent_text[1]=='?');
    TypeCode("----");
    assert(!strcmp(tx,"A \b") && text_length==1 && !recent_text[1]);
    TypeCode("----");
    assert(!strcmp(tx,"A \b\b") && !text_length);
    TypeCode("----");
    assert(!strcmp(tx,"A \b\b\b") && !text_length);
    TypeCode("----.");
    TypeCode("-----");
    assert(!memcmp(recent_text,"90",2));
    TypeCode(".-.-");
    Step(MORSE_WORD_GAP_MS,false);
    assert(!strcmp(tx,"A \b\b\b90\r") && !text_length);
    for (unsigned y=30;y<52;y++)
        for (unsigned x=0;x<LCD_WIDTH;x++) assert(!frame[y][x]);
    TypeCode(".");
    assert(!strcmp(tx,"A \b\b\b90\rE") && recent_text[0]=='E');
}

static void Receive(const char *s)
{
    while (*s)
    {
        USART2->SR |= USART_FLAG_RXNE;
        USART2->DR = *s++;
        USART2_IRQHandler();
    }
}
static void Drain(void) { for (int i=0;i<150;i++) ProcessBle(); }

static void TestBle(void)
{
    memset(h1,0,sizeof(h1));
    h1_count = 0;
    UART_STM2ESP_Init();
    LCD_ShowBle(BLE_UNKNOWN);
    assert(x0==0 && x1==51 && y0==100 && y1==121);
    LCD_ShowBatteryVoltage(3789);
    assert(x0==52 && x1==159 && y0==100 && y1==121);
    unsigned before = windows;
    Receive("junkBLE:1\nBLE:0x\nBLE:1\r\r\n123456789BLE:1\nBL"); Drain();
    assert(UART_GetBleStatus()==BLE_UNKNOWN && windows==before);
    Receive("E:1\r\nBLE:1\n"); Drain();
    assert(UART_GetBleStatus()==BLE_CONNECTED && windows==before+1);
    assert(!strcmp(h1,"junkBLE:1\nBLE:0x\nBLE:1\r\r\n123456789BLE:1\nBLE:1\r\nBLE:1\n"));
    USART1->SR |= USART_FLAG_RXNE;
    USART1->DR = 'Z';
    UART_TestEcho();
    assert(h1[h1_count-1]=='Z');
    Receive("BLE:0\nBLE:1\n"); Drain();
    assert(windows==before+3 && UART_GetBleStatus()==BLE_CONNECTED);
    Receive("BLE:");
    USART2->SR |= USART_FLAG_ORE;
    USART2_IRQHandler();
    Receive("0\n"); Drain();
    assert(UART_GetBleStatus()==BLE_CONNECTED);
    for (int i=0;i<123;i++) Receive("\n");
    Receive("BLE:X"); Drain(); // queue holds BLE: but loses X
    Receive("0\n"); Drain();
    assert(UART_GetBleStatus()==BLE_CONNECTED);
    Receive("BLE:0\n"); Drain();
    assert(UART_GetBleStatus()==BLE_DISCONNECTED && windows==before+4);
}

int main(void)
{
    TestDisplay();
    TestNumerals();
    TestControls();
    TestBle();
    puts("Display, UART and BLE simulation passed.");
    return 0;
}
