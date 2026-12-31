#ifndef INPUT_H
#define INPUT_H

#include <stdint.h>

typedef enum {
    ACTION_NONE,
    ACTION_UP,
    ACTION_DOWN,
    ACTION_PAGE_UP,
    ACTION_PAGE_DOWN,
    ACTION_FIRST,
    ACTION_LAST,
    ACTION_BACK,
    ACTION_NEXT,
    ACTION_REFRESH,
    ACTION_TOUR,
    ACTION_OK,     // Chooses in the menu; else it refreshes
    ACTION_CANCEL, // Closes the menu
    ACTION_MENU,
    ACTION_QUIT,
    ACTION_FEED_1, // and 9 more
} action_t;

void input_init(void);
uint8_t input_read(uint8_t frames); // Once a frame. A held key repeats, where that makes sense

#endif
