#ifndef STAGE_H
#define STAGE_H

#include <stdbool.h>
#include <stdint.h>

// The band with the big letters, and the bar under it
void stage_init(void);
void stage_title(const char *s);  // On the left
void stage_status(const char *s); // On the right: the temperature and the time. 0x7F is a degree sign
bool stage_draw(void);            // Draws a piece. False if there's nothing to do
void stage_bar(uint16_t x, bool loading); // 0 to 640

#endif
