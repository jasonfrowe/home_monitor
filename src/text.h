#ifndef TEXT_H
#define TEXT_H

#include <stdint.h>

#include "xram.h"

enum { BACK, PANEL, DIM, PLAIN, BRIGHT, ACCENT, CURSOR, RED, ORANGE, YELLOW, GREEN, TEAL, SKY, VIOLET, PURPLE, PINK };
extern const uint16_t colors[16];

// The rows: 0 is the top line, 1 is under the title, 2-25 are the list, 26 is the last line
#define ROW_TOP   0
#define ROW_INFO  1
#define ROW_LIST  2
#define LIST_ROWS 24
#define ROW_FOOT  26

void text_init(void);

// A piece of a row is put together in RAM, then shown at once
void text_begin(uint8_t color, uint8_t back);                         // Blank
void text_put(uint8_t x, const char *s, uint8_t most, uint8_t color); // With an ellipsis if it's longer
void text_right(uint8_t end, const char *s, uint8_t color);           // end: one past its last column
void text_run(uint8_t x, const char *s, uint8_t n, uint8_t color);    // Just n characters
void text_char(uint8_t x, uint8_t c, uint8_t color);
void text_back(uint8_t x, uint8_t n, uint8_t back);
void text_show(uint8_t row, uint8_t from, uint8_t to);                // to: one past the last column

uint8_t number(char *to, uint16_t n); // Returns how many digits

#endif
