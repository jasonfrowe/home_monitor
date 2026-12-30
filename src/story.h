#ifndef STORY_H
#define STORY_H

#include <stdbool.h>
#include <stdint.h>

// Stories are kept in XRAM, a slot for each feed and one more: a feed is read into the spare
// one, and what's shown stays until all of it is there.

#define MAX_FEEDS   10
#define MAX_STORIES 16
#define MAX_TITLE   180
#define MAX_BODY    640

typedef struct {
    char title[MAX_TITLE + 1];
    char body[MAX_BODY + 1]; // Plain text, or readings: "Humidity: 85 %; Wind: 21 km/h"
    bool readings;
} story_t;

void stories_init(uint8_t feeds);
uint8_t stories_spare(void); // A slot nobody uses
void stories_free(uint8_t slot);
void story_read(uint8_t slot, uint8_t n, story_t *to);

// Reads RSS, RDF or Atom, a piece at a time, and keeps the titles and the texts without HTML
void parse_begin(uint8_t slot);
bool parse(const char *from, uint16_t n); // True once there's nothing more to read
uint8_t parse_count(void);
uint16_t parse_sum(void); // Of the first title: another one means there's news

#endif
