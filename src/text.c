#include "text.h"

#include <string.h>

const uint16_t colors[16] = {
    RGB(1, 1, 3), RGB(3, 4, 8), RGB(12, 14, 20), RGB(20, 21, 26), RGB(31, 31, 31), RGB(31, 23, 8), RGB(6, 9, 19),
    RGB(31, 10, 11), RGB(31, 18, 4), RGB(30, 28, 8), RGB(13, 28, 10), RGB(4, 27, 23), RGB(8, 22, 31),
    RGB(15, 16, 31), RGB(24, 14, 31), RGB(31, 14, 25),
};

static uint8_t line[COLS * 2];

static void place(uint8_t i, uint8_t row, uint8_t rows, int16_t y) {
    mode1_config_t c = {
        .y_pos_px = y,
        .width_chars = COLS,
        .height_chars = rows,
        .xram_data_ptr = XRAM(text) + row * (COLS * 2),
        .xram_palette_ptr = XRAM(text_palette),
        .xram_font_ptr = XRAM(ui_font),
    };
    unsigned at = XRAM(text_config) + i * sizeof(c);
    xram0_write(at, &c, sizeof(c));
    xreg_vga_mode1(MODE1_4BPP | MODE1_8X16, at, 0, y, y + rows * 16);
}

void text_init(void) {
    xram0_set(XRAM(text), 0, sizeof(((xram_t *)0)->text));
    xram0_write(XRAM(text_palette), colors, sizeof(colors));
    place(0, ROW_TOP, 1, 0);
    place(1, ROW_INFO, 1, INFO_Y);
    place(2, ROW_LIST, LIST_ROWS + 1, LIST_Y);
}

void text_begin(uint8_t color, uint8_t back) {
    uint8_t both = back << 4 | color;
    for (uint8_t i = 0; i < COLS * 2; i += 2) {
        line[i] = ' ';
        line[i + 1] = both;
    }
}

void text_char(uint8_t x, uint8_t c, uint8_t color) {
    x *= 2;
    line[x] = c;
    line[x + 1] = (line[x + 1] & 0xF0) | color;
}

void text_put(uint8_t x, const char *s, uint8_t most, uint8_t color) {
    for (; *s && most; ++s, ++x, --most) text_char(x, most == 1 && s[1] ? GLYPH_ELLIPSIS : *s, color);
}

void text_right(uint8_t end, const char *s, uint8_t color) {
    uint8_t n = strlen(s);
    text_run(end - n, s, n, color);
}

void text_run(uint8_t x, const char *s, uint8_t n, uint8_t color) {
    for (; n; --n) text_char(x++, *s++, color);
}

void text_back(uint8_t x, uint8_t n, uint8_t back) {
    for (x *= 2; n; --n, x += 2) line[x + 1] = back << 4 | (line[x + 1] & 15);
}

void text_show(uint8_t row, uint8_t from, uint8_t to) {
    xram0_write(XRAM(text) + row * (COLS * 2) + from * 2, line + from * 2, (to - from) * 2);
}

uint8_t number(char *to, uint16_t n) {
    char digits[5];
    uint8_t count = 0, size;
    do digits[count++] = '0' + n % 10;
    while (n /= 10);
    size = count;
    while (count) *to++ = digits[--count];
    *to = '\0';
    return size;
}
