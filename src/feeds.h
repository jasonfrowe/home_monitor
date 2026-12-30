#ifndef FEEDS_H
#define FEEDS_H

#include <stdbool.h>
#include <stdint.h>

#include "story.h"

typedef enum { FEED_NEW, FEED_OK, FEED_WRONG } feed_state_t; // FEED_NEW: not read yet

typedef struct {
    char name[24];
    char host[48]; // "-": path is a file
    char path[80];
    uint16_t port;
    bool weather;        // Its first readings are always on the screen
    feed_state_t state;  // Of the last try
    const char *problem; // if it's FEED_WRONG
    uint8_t slot, stories; // What there is to show, also if the last try went wrong
    bool news;           // since it was looked at
    uint16_t sum;
    uint8_t hour, minute; // It's from then. hour is 255 if there's no clock
    uint16_t took;       // ms
    uint32_t due;        // On ms_now()'s clock
} feed_t;

extern feed_t feeds[MAX_FEEDS];
extern uint8_t feed_count;
extern uint8_t feed_loading; // Which one, or MAX_FEEDS

#define EVERY_MS 300000UL // 5 minutes

uint32_t ms_now(void);
bool feeds_load(const char *file);
void feeds_refresh(void);
// Does a little of the work: first for the feed on the screen. Returns true when a feed is done, well or not
bool feeds_poll(uint8_t first, uint8_t *which);
uint16_t feeds_progress(void); // 0 to 640

#endif
