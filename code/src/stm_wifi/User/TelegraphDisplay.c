#include "TelegraphDisplay.h"
#include "lcd.h"
#include "../../stm32/Static/lcd_test_photo_rgb565.h"
#include <string.h>

#define FONT_WIDTH 12U
#define FONT_HEIGHT 24U
#define FONT_COLUMN_BYTES 3U
#define LEFT 8U
#define TITLE_HEIGHT 36U
#define TEXT_PADDING 8U
#define COLUMN_GAP 2U
#define ROW_GAP 6U
#define MAX_ROWS 32U

/* The course LCD driver owns this printable ASCII bitmap table. */
extern const unsigned char asc2_2412[95][36];

static u16 columns, rows, column, row, text_top;
static u16 glyph_width, glyph_height, cell_width, cell_height;
static u16 line_lengths[MAX_ROWS];
static int previous_cr;

static void draw_photo(u16 panel_height)
{
    u16 width = lcddev.width - 2U * LEFT;
    u16 height = (u32)width * LCD_TEST_PHOTO_HEIGHT / LCD_TEST_PHOTO_WIDTH;
    u16 max_height = panel_height - 2U * LEFT;
    u16 start_x, start_y, x, y;

    if (height > max_height) {
        height = max_height;
        width = (u32)height * LCD_TEST_PHOTO_WIDTH / LCD_TEST_PHOTO_HEIGHT;
    }
    start_x = (lcddev.width - width) / 2U;
    start_y = (panel_height - height) / 2U;
    for (y = 0; y < height; ++y) {
        u32 source_row = ((u32)y * LCD_TEST_PHOTO_HEIGHT / height) * LCD_TEST_PHOTO_WIDTH;
        for (x = 0; x < width; ++x) {
            u32 offset = 2U * (source_row + (u32)x * LCD_TEST_PHOTO_WIDTH / width);
            u16 pixel = ((u16)lcd_test_photo_rgb565[offset] << 8) |
                        lcd_test_photo_rgb565[offset + 1U];
            LCD_Fast_DrawPoint(start_x + x, start_y + y, pixel);
        }
    }
}

void TelegraphDisplay_Init(void)
{
    static const unsigned char title[] = "TELEGRAPH RX";
    u16 panel_height, x, y, i;

    LCD_Init();
    glyph_height = lcddev.width >= 320U ? 48U : 36U;
    glyph_width = glyph_height / 2U;
    cell_width = glyph_width + COLUMN_GAP;
    cell_height = glyph_height + ROW_GAP;
    panel_height = (u32)lcddev.height * 45U / 100U;
    text_top = panel_height + TITLE_HEIGHT + TEXT_PADDING;
    if (lcddev.width < 2U * LEFT + cell_width || panel_height <= 2U * LEFT ||
        lcddev.height < text_top + cell_height) {
        return;
    }
    columns = (lcddev.width - 2U * LEFT) / cell_width;
    rows = (lcddev.height - text_top) / cell_height;
    if (rows > MAX_ROWS) {
        rows = MAX_ROWS;
    }
    draw_photo(panel_height);
    for (y = panel_height; y < panel_height + TITLE_HEIGHT; ++y) {
        for (x = 0; x < lcddev.width; ++x) {
            LCD_Fast_DrawPoint(x, y, DARKBLUE);
        }
    }
    for (i = 0; title[i] && LEFT + (i + 1U) * FONT_WIDTH <= lcddev.width; ++i) {
        LCD_ShowChar(LEFT + i * FONT_WIDTH, panel_height + 6U, title[i],
                     FONT_HEIGHT, WHITE, DARKBLUE);
    }
}

static void draw_char(unsigned char byte)
{
    const unsigned char *glyph = asc2_2412[byte - ' '];
    u16 left = LEFT + column * cell_width;
    u16 top = text_top + row * cell_height;
    u16 x, y;

    for (x = 0; x < glyph_width; ++x) {
        u16 source_x = x * FONT_WIDTH / glyph_width;
        const unsigned char *bits = glyph + source_x * FONT_COLUMN_BYTES;
        for (y = 0; y < glyph_height; ++y) {
            u16 source_y = y * FONT_HEIGHT / glyph_height;
            u16 color = bits[source_y / 8U] & (0x80U >> (source_y % 8U))
                        ? BLACK : WHITE;
            LCD_Fast_DrawPoint(left + x, top + y, color);
        }
    }
}

static void clear_page(void)
{
    for (row = 0; row < rows; ++row) {
        for (column = 0; column < line_lengths[row]; ++column) {
            draw_char(' ');
        }
    }
    memset(line_lengths, 0, sizeof(line_lengths));
    column = row = 0;
}

static void erase_char(void)
{
    while (column == 0 && row != 0) {
        column = line_lengths[--row];
    }
    if (column != 0) {
        --column;
        line_lengths[row] = column;
        draw_char(' ');
    }
}

void TelegraphDisplay_Write(const unsigned char *data, unsigned int length)
{
    unsigned char byte;

    if (rows == 0) {
        return;
    }
    while (length--) {
        byte = *data++;
        if (byte == '\r' || byte == '\n') {
            if (!(byte == '\n' && previous_cr) && row < rows) {
                ++row;
                column = 0;
            }
        } else if (byte == '\b') {
            erase_char();
        } else if (byte >= ' ' && byte <= '~') {
            if (column == columns) {
                ++row;
                column = 0;
            }
            if (row == rows) {
                clear_page();
            }
            draw_char(byte);
            line_lengths[row] = ++column;
        }
        previous_cr = byte == '\r';
    }
}
