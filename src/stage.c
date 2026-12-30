#include "stage.h"

#include <string.h>

#define ART_TABLES
#include "text.h"
#include "xram.h"

#define TITLE_TOP 5
#define LEFT_X    12
#define RIGHT_END 628
#define MIDDLE    392 // The right part begins here

typedef struct {
    char s[40];
    const char *next;
    uint16_t x;
    uint8_t clear; // Lines still to be cleared
    uint8_t from, bytes;
} part_t;
static part_t left = {.next = "", .from = 0, .bytes = MIDDLE / 4};
static part_t right = {.next = "", .from = MIDDLE / 4, .bytes = TITLE_STRIDE - MIDDLE / 4};

static uint16_t width_of(const char *s) {
    uint16_t w = 0;
    for (; *s; ++s) w += title_advance[*s - 32];
    return w;
}

static void set(part_t *p, const char *s) {
    uint8_t n = 0;
    for (; s[n] && n < sizeof(p->s) - 1; ++n) p->s[n] = (uint8_t)s[n] < 32 || (uint8_t)s[n] > 127 ? '?' : s[n];
    p->s[n] = '\0';
    while (width_of(p->s) > MIDDLE - LEFT_X - 8) p->s[--n] = '\0';
    p->next = p->s;
    p->clear = TITLE_LINES;
}

void stage_title(const char *s) {
    set(&left, s);
    left.x = LEFT_X;
}

void stage_status(const char *s) {
    if (!strcmp(right.s, s)) return;
    set(&right, s);
    uint16_t w = width_of(right.s);
    right.x = RIGHT_END - w;
    if (right.x < MIDDLE) right.x = MIDDLE;
}

static bool draw(part_t *p) {
    static uint8_t glyph[6 * TITLE_FONT_LINES];
    if (p->clear) {
        for (uint8_t n = 8; n; --n) {
            --p->clear;
            xram0_set(XRAM(title) + p->clear * (unsigned)TITLE_STRIDE + p->from, 0, p->bytes);
        }
        return true;
    }
    if (!*p->next) return false;
    uint8_t c = *p->next++ - 32, columns = title_columns[c], shift = (p->x & 3) * 2;
    xram0_read(glyph, XRAM_TITLE_FONT + title_at[c], columns * TITLE_FONT_LINES);
    unsigned to = XRAM(title) + TITLE_TOP * TITLE_STRIDE + p->x / 4;
    const uint8_t *from = glyph;
    for (uint8_t y = TITLE_FONT_LINES; y; --y, to += TITLE_STRIDE) {
        // The letters overlap by up to a byte or two, so they're added to what's there
        RIA.addr0 = to;
        RIA.step0 = 1;
        RIA.addr1 = to;
        RIA.step1 = 1;
        uint8_t rest = 0;
        for (uint8_t x = columns; x; --x) {
            uint8_t b = *from++;
            uint8_t v = RIA.rw0 | rest | b >> shift;
            RIA.rw1 = v;
            rest = shift ? b << (8 - shift) : 0;
        }
        if (rest) {
            uint8_t v = RIA.rw0 | rest;
            RIA.rw1 = v;
        }
    }
    p->x += title_advance[c];
    return true;
}

bool stage_draw(void) {
    return draw(&left) || draw(&right);
}

// ---- The bar ----

static uint16_t bar_x = 0xFFFF;
static bool bar_loading;

void stage_bar(uint16_t x, bool loading) {
    x &= ~3; // A byte is 4 pixels
    if (x == bar_x && loading == bar_loading) return;
    uint8_t color = loading ? 0xAA : 0x55, n = x / 4;
    // Mostly it's a little longer or shorter than it was
    if (bar_x <= 640 && loading == bar_loading) {
        uint8_t old = bar_x / 4;
        if (n > old) xram0_set(XRAM(bar) + old, color, n - old);
        else xram0_set(XRAM(bar) + n, 0, old - n);
    } else {
        if (n) xram0_set(XRAM(bar), color, n);
        if (n < BAR_STRIDE) xram0_set(XRAM(bar) + n, 0, BAR_STRIDE - n);
    }
    bar_x = x;
    bar_loading = loading;
}

// ---- All of it ----

static uint16_t mix(uint16_t from, uint16_t to, uint8_t n, uint8_t of) {
    static const uint8_t shift[3] = {0, 6, 11};
    uint8_t c[3];
    for (uint8_t i = 0; i < 3; ++i) {
        uint8_t a = from >> shift[i] & 31, b = to >> shift[i] & 31;
        c[i] = (uint8_t)((a * (of - n) + b * n + of / 2) / of);
    }
    return RGB(c[0], c[1], c[2]);
}

static void place(unsigned config, int16_t y, int16_t height, unsigned data, unsigned palette, uint8_t plane, int16_t begin,
                  int16_t end) {
    mode3_config_t c = {
        .y_wrap = true,
        .y_pos_px = y,
        .width_px = 640,
        .height_px = height,
        .xram_data_ptr = data,
        .xram_palette_ptr = palette,
    };
    xram0_write(config, &c, sizeof(c));
    xreg_vga_mode3(MODE3_2BPP, config, plane, begin, end);
}

void stage_init(void) {
    uint16_t row[4];
    xram0_set(XRAM(title), 0, TITLE_LINES * TITLE_STRIDE);
    // The letters go from white to amber
    for (uint8_t i = 0; i < TITLE_SLICES; ++i) {
        uint16_t ink = mix(RGB(31, 31, 31), RGB(31, 20, 6), i, TITLE_SLICES - 1);
        for (uint8_t n = 0; n < 4; ++n) row[n] = mix(colors[BACK], ink, n, 3);
        xram0_write(XRAM(title_palette[0]) + i * 8, row, 8);
        place(XRAM(title_config[0]) + i * sizeof(mode3_config_t), TITLE_Y, TITLE_LINES, XRAM(title), XRAM(title_palette[0]) + i * 8, 0,
              TITLE_Y + i * 4, TITLE_Y + i * 4 + 4);
    }
    row[0] = colors[PANEL];
    row[1] = RGB(9, 12, 22);
    row[2] = colors[ACCENT];
    row[3] = colors[RED];
    xram0_write(XRAM(bar_palette), row, 8);
    xram0_set(XRAM(bar), 0, BAR_STRIDE);
    place(XRAM(bar_config), 0, 1, XRAM(bar), XRAM(bar_palette), 0, BAR_Y, BAR_Y + 4);
}
