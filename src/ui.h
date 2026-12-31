#ifndef UI_H
#define UI_H

#include <stdbool.h>
#include <stdint.h>

void ui_init(void);
void ui_action(uint8_t action);   // Moves around
uint8_t ui_menu(uint8_t action);  // Gives the menu its keys. Returns what's left to do
void ui_feed(uint8_t i);          // Something changed in this feed
void ui_say(const char *what);    // In the last line, instead of the keys
void ui_frame(uint8_t frames);    // The clock, the bar and the tour
bool ui_draw(void);               // Draws a piece. False if there's nothing to do
uint8_t ui_shown(void);           // Which feed is on the screen

#endif
