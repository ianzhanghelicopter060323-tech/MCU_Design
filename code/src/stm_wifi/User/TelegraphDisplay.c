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

/* Unified dark telemetry palette (RGB565, matching Telegraph Studio / arm_trajec). */
#define UI_BG_CANVAS     0x08A3U  /* #0D141C */
#define UI_BG_PANEL      0x10E5U  /* #151F2B */
#define UI_BG_ELEVATED   0x1926U  /* #1B2736 */
#define UI_BORDER        0x29C9U  /* #2B3A4B */
#define UI_TEXT_PRIMARY  0xE77EU  /* #E7EEF6 */
#define UI_TEXT_SECOND   0xA5D9U  /* #A7B8CA */
#define UI_ACCENT_CYAN   0x4ED9U  /* #48D9CE */
#define UI_CYAN_TINT     0x1146U  /* #122A30 */

#define MODE_BADGE_NONE  0U
#define MODE_BADGE_LIVE  1U
#define MODE_BADGE_MSG   2U

/* The course LCD driver owns this printable ASCII bitmap table. */
extern const unsigned char asc2_2412[95][36];

static u16 columns, rows, column, row, text_top, title_top;
static u16 glyph_width, glyph_height, cell_width, cell_height;
static u16 line_lengths[MAX_ROWS];
static int previous_cr;
static unsigned char active_badge;

static void fill_rect(u16 x0, u16 y0, u16 x1, u16 y1, u16 color)
{
    u16 x, y;

    if (x1 < x0 || y1 < y0) {
        return;
    }
    for (y = y0; y <= y1; ++y) {
        for (x = x0; x <= x1; ++x) {
            LCD_Fast_DrawPoint(x, y, color);
        }
    }
}

static void draw_frame(u16 x0, u16 y0, u16 x1, u16 y1, u16 color)
{
    u16 x, y;

    if (x1 < x0 || y1 < y0) {
        return;
    }
    for (x = x0; x <= x1; ++x) {
        LCD_Fast_DrawPoint(x, y0, color);
        LCD_Fast_DrawPoint(x, y1, color);
    }
    for (y = y0; y <= y1; ++y) {
        LCD_Fast_DrawPoint(x0, y, color);
        LCD_Fast_DrawPoint(x1, y, color);
    }
}

static void draw_mode_badge(unsigned char mode)
{
    const char *label;
    u16 bg, fg, border;
    u16 box_w = 64U;
    u16 x0, y0, x1, y1, text_x, i;

    if (lcddev.width < 300U || active_badge == mode) {
        return;
    }
    active_badge = mode;

    if (mode == MODE_BADGE_MSG) {
        label = "MSG";
        bg = UI_CYAN_TINT;
        fg = UI_ACCENT_CYAN;
        border = UI_ACCENT_CYAN;
    } else {
        label = "LIVE";
        bg = UI_BG_ELEVATED;
        fg = UI_TEXT_SECOND;
        border = UI_BORDER;
    }

    x1 = lcddev.width - LEFT - 1U;
    x0 = x1 - box_w + 1U;
    y0 = title_top + 4U;
    y1 = title_top + TITLE_HEIGHT - 6U;

    fill_rect(x0, y0, x1, y1, bg);
    draw_frame(x0, y0, x1, y1, border);

    text_x = x0 + (box_w - (u16)strlen(label) * FONT_WIDTH) / 2U;
    for (i = 0; label[i] != '\0'; ++i) {
        LCD_ShowChar(text_x + i * FONT_WIDTH, title_top + 5U,
                     (u8)label[i], FONT_HEIGHT, fg, bg);
    }
}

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
    if (start_x > 0U && start_y > 0U &&
        start_x + width < lcddev.width && start_y + height < panel_height) {
        draw_frame(start_x - 1U, start_y - 1U,
                   start_x + width, start_y + height, UI_BORDER);
    }
}

void TelegraphDisplay_Init(void)
{
    static const unsigned char title[] = "TELEGRAPH RX";
    u16 panel_height, card_top, i;

    LCD_Init();
    LCD_Clear(UI_BG_CANVAS);

    glyph_height = lcddev.width >= 320U ? 48U : 36U;
    glyph_width = glyph_height / 2U;
    cell_width = glyph_width + COLUMN_GAP;
    cell_height = glyph_height + ROW_GAP;
    panel_height = (u32)lcddev.height * 45U / 100U;
    title_top = panel_height;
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

    /* Dark telemetry title bar with top hairline and cyan bottom accent */
    fill_rect(0U, panel_height, lcddev.width - 1U, panel_height + TITLE_HEIGHT - 1U, UI_BG_PANEL);
    fill_rect(0U, panel_height, lcddev.width - 1U, panel_height, UI_BORDER);
    fill_rect(0U, panel_height + TITLE_HEIGHT - 2U, lcddev.width - 1U,
              panel_height + TITLE_HEIGHT - 1U, UI_ACCENT_CYAN);
    /* Cyan vertical accent pill on the left of the title */
    fill_rect(LEFT, panel_height + 7U, LEFT + 3U, panel_height + TITLE_HEIGHT - 9U, UI_ACCENT_CYAN);

    for (i = 0; title[i] && LEFT + 10U + (i + 1U) * FONT_WIDTH <= lcddev.width; ++i) {
        LCD_ShowChar(LEFT + 10U + i * FONT_WIDTH, panel_height + 5U, title[i],
                     FONT_HEIGHT, UI_TEXT_PRIMARY, UI_BG_PANEL);
    }

    active_badge = MODE_BADGE_NONE;
    draw_mode_badge(MODE_BADGE_LIVE);

    /* Dark elevated translation card below the title bar */
    card_top = panel_height + TITLE_HEIGHT + 4U;
    if (lcddev.width > 10U && lcddev.height > card_top + 6U) {
        fill_rect(4U, card_top, lcddev.width - 5U, lcddev.height - 5U, UI_BG_PANEL);
        draw_frame(4U, card_top, lcddev.width - 5U, lcddev.height - 5U, UI_BORDER);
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
                        ? UI_TEXT_PRIMARY : UI_BG_PANEL;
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
    previous_cr = 0;
}

void TelegraphDisplay_ClearText(void)
{
    if (rows == 0) {
        return;
    }
    clear_page();
}

unsigned int TelegraphDisplay_GetColumns(void)
{
    return (unsigned int)columns;
}

unsigned int TelegraphDisplay_GetRows(void)
{
    return (unsigned int)rows;
}

int TelegraphDisplay_FitsText(const unsigned char *data, unsigned int length)
{
    unsigned int i;
    unsigned int sim_row = 0;
    unsigned int sim_col = 0;
    int prev_cr = 0;
    int has_visible = 0;

    if (rows == 0 || columns == 0 || data == 0 || length == 0U) {
        return 0;
    }

    for (i = 0; i < length; ++i) {
        unsigned char byte = data[i];
        if (byte == '\r' || byte == '\n') {
            if (!(byte == '\n' && prev_cr)) {
                ++sim_row;
                sim_col = 0;
                if (sim_row >= (unsigned int)rows) {
                    return 0;
                }
            }
        } else if (byte >= ' ' && byte <= '~') {
            if (sim_col == (unsigned int)columns) {
                ++sim_row;
                sim_col = 0;
            }
            if (sim_row >= (unsigned int)rows) {
                return 0;
            }
            ++sim_col;
            if (byte > ' ') {
                has_visible = 1;
            }
        } else {
            return 0;
        }
        prev_cr = (byte == '\r');
    }

    return has_visible;
}

static void write_stream(const unsigned char *data, unsigned int length)
{
    unsigned char byte;

    while (length--) {
        byte = *data++;
        if (byte == '\r' || byte == '\n') {
            if (!(byte == '\n' && previous_cr) && row < rows) {
                ++row;
                column = 0;
            }
        } else if (byte == '\b') {
            while (column == 0 && row != 0) {
                column = line_lengths[--row];
            }
            if (column != 0) {
                --column;
                line_lengths[row] = column;
                draw_char(' ');
            }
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

void TelegraphDisplay_Write(const unsigned char *data, unsigned int length)
{
    if (rows == 0 || data == 0 || length == 0U) {
        return;
    }
    draw_mode_badge(MODE_BADGE_LIVE);
    write_stream(data, length);
}

int TelegraphDisplay_ShowTelegram(const unsigned char *data, unsigned int length)
{
    if (!TelegraphDisplay_FitsText(data, length)) {
        return 0;
    }
    draw_mode_badge(MODE_BADGE_MSG);
    TelegraphDisplay_ClearText();
    write_stream(data, length);
    return 1;
}
