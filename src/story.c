#include "story.h"

#include <string.h>

#define ART_TABLES
#include "text.h"
#include "xram.h"

// Not all of them are needed here
__attribute__((unused)) static const void *const unused[] = {title_at, title_columns, title_advance};

static uint16_t slot_size;
static bool used[MAX_FEEDS + 1];
static uint16_t at[MAX_FEEDS + 1][MAX_STORIES]; // Where each story is, from the start of its slot

void stories_init(uint8_t feeds) {
    slot_size = (XRAM_END - XRAM(stories)) / (feeds + 1);
}

uint8_t stories_spare(void) {
    uint8_t i = 0;
    while (used[i]) ++i;
    used[i] = true;
    return i;
}

void stories_free(uint8_t slot) {
    used[slot] = false;
}

static unsigned slot_at(uint8_t slot) {
    return XRAM(stories) + slot * slot_size;
}

static void read_string(char *to) {
    while ((*to++ = RIA.rw0)) {
    }
}

void story_read(uint8_t slot, uint8_t n, story_t *to) {
    RIA.addr0 = slot_at(slot) + at[slot][n];
    RIA.step0 = 1;
    to->readings = RIA.rw0;
    read_string(to->title);
    read_string(to->body);
}

// ---- A string that's being put together ----

static uint8_t slot, count;
static uint16_t end; // Of what's in the slot
static uint16_t sum;
static bool finished;

static story_t story;
static char *out; // NULL if the text isn't wanted
static uint16_t out_n, out_most;
static bool space;

static void put(char c) {
    if (!out) return;
    if ((uint8_t)c <= ' ') {
        space = out_n > 0;
        return;
    }
    if (out_n + 3 > out_most) return; // With a space before it and a 0 after it
    if (space) out[out_n++] = ' ';
    space = false;
    out[out_n++] = c;
}

static void put_string(const char *s) {
    while (*s) put(*s++);
}

// A Unicode character
static void put_code(uint16_t c) {
    if (c < 0x80) {
        put(c);
    } else if (c >= 0xA0 && c < 0x100) {
        if (c == 0xA0) put(' ');
        else if (c != 0xAD) put(latin[c - 0xA0]);
    } else {
        switch (c) {
        case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2015: case 0x2212: put('-'); break;
        case 0x2018: case 0x2019: case 0x201A: case 0x2032: put('\''); break;
        case 0x201C: case 0x201D: case 0x201E: case 0x2033: put('"'); break;
        case 0x2022: put(0xFA); break; // A dot
        case 0x2026: put_string("..."); break;
        case 0x2002: case 0x2003: case 0x2009: case 0x202F: put(' '); break;
        case 0x20AC: put_string("EUR"); break;
        case 0x2122: put_string("(TM)"); break;
        case 0x0152: put_string("OE"); break;
        case 0x0153: put_string("oe"); break;
        case 0x200B: case 0x200C: case 0x200D: case 0x200E: case 0x200F: case 0xFE0F: case 0xFEFF: break;
        default: put('?');
        }
    }
}

static uint8_t more; // Bytes of a character that are still to come

static void put_utf8(uint8_t c) {
    static uint16_t code;
    static bool large;
    if (c < 0x80) {
        more = 0;
        put_code(c);
    } else if (c >= 0xC0) {
        more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        large = more == 3; // An emoji or the like: it doesn't fit in 16 bits
        code = c & (more == 1 ? 0x1F : 0x0F);
    } else if (more) {
        code = code << 6 | (c & 0x3F);
        if (--more == 0 && !large) put_code(code);
    }
}

// ---- Entities ----

typedef struct {
    char s[9];
    uint8_t n; // 0: we're not in one
} entity_t;

static uint16_t entity_code(const char *s) {
    static const struct {
        char name[7];
        uint16_t code;
    } names[] = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xA0}, {"deg", 0xB0},
        {"rsquo", 0x2019}, {"lsquo", 0x2018}, {"rdquo", 0x201D}, {"ldquo", 0x201C}, {"ndash", 0x2013}, {"mdash", 0x2014},
        {"hellip", 0x2026}, {"bull", 0x2022}, {"eacute", 0xE9}, {"egrave", 0xE8}, {"agrave", 0xE0}, {"ccedil", 0xE7},
    };
    if (*s == '#') {
        uint16_t v = 0;
        bool hex = *++s == 'x' || *s == 'X';
        if (hex) ++s;
        for (; *s; ++s) {
            uint8_t d = *s | 0x20;
            if (*s >= '0' && *s <= '9') d = *s - '0';
            else if (hex && d >= 'a' && d <= 'f') d -= 'a' - 10;
            else return 0;
            v = v * (hex ? 16 : 10) + d;
        }
        return v;
    }
    for (uint8_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        if (!strcmp(names[i].name, s)) return names[i].code;
    return 0;
}

// Takes a character if it's part of an entity. What it stands for, or its own text if it's
// none, goes to next()
static bool entity(entity_t *e, char c, void (*next)(uint8_t)) {
    if (!e->n) {
        if (c != '&') return false;
        e->n = 1;
        return true;
    }
    bool ends = c == ';';
    if (!ends && (uint8_t)c > ' ' && c != '&' && c != '<' && e->n < sizeof(e->s)) {
        e->s[e->n++ - 1] = c;
        return true;
    }
    e->s[e->n - 1] = '\0';
    e->n = 0;
    uint16_t code = ends ? entity_code(e->s) : 0;
    if (code && code < 0x80) {
        next(code);
    } else if (code) {
        put_code(code);
    } else {
        put('&');
        put_string(e->s);
        if (!ends) return entity(e, c, next);
        put(';');
    }
    return true;
}

// ---- HTML in the text ----

static entity_t html_entity;
static uint8_t tag_n; // Characters of a tag so far, with its <
static char tag_first;

static void html(uint8_t c) {
    if (tag_n) {
        uint8_t low = c | 0x20;
        if (tag_n == 1) {
            if (c != '/' && c != '!' && (low < 'a' || low > 'z')) {
                // Just a <
                tag_n = 0;
                put('<');
                html(c);
                return;
            }
            tag_first = low;
            tag_n = c == '/' ? 1 : 2;
            if (c == '/') tag_first = 0;
        } else if (tag_n == 2) {
            // Words on both sides of these aren't one word
            if (tag_first == 'p' || tag_first == 'd' || tag_first == 'l' || tag_first == 't' || tag_first == 'h' ||
                (tag_first == 'b' && low == 'r'))
                put(' ');
            tag_n = 3;
        }
        if (c == '>') tag_n = 0;
        return;
    }
    if (entity(&html_entity, c, put_utf8)) return;
    if (c == '<') tag_n = 1;
    else put_utf8(c);
}

// ---- XML ----

static enum { TEXT, TAG, CDATA, COMMENT } state;
static char tag[14];
static char before; // The last character
static uint8_t tag_len;
static bool tag_named;
static uint8_t brackets; // Of the ]]> or --> at the end
static entity_t xml_entity;
static bool in_story;

static void take(char *to, uint16_t most) {
    out = to;
    out_n = 0;
    out_most = most;
    space = false;
    html_entity.n = xml_entity.n = 0;
    tag_n = more = 0;
}

static void took(void) {
    if (out) out[out_n] = '\0';
    out = NULL;
}

// At least three of "name: value", with "; " between them
static bool are_readings(const char *s) {
    uint8_t n = 0;
    while (*s) {
        const char *colon = strstr(s, ": "), *next = strstr(s, "; ");
        if (!colon || colon - s > 28 || (next && next < colon)) return false;
        ++n;
        if (!next) break;
        s = next + 2;
    }
    return n >= 3;
}

static void write_string(const char *s) {
    do RIA.rw0 = *s;
    while (*s++);
}

static void keep(void) {
    if (!story.title[0]) {
        if (!story.body[0]) return;
        strcpy(story.title, "Untitled");
    }
    uint16_t size = strlen(story.title) + strlen(story.body) + 3;
    if (end + size > slot_size) {
        finished = true;
        return;
    }
    if (!count)
        for (const char *s = story.title; *s; ++s) sum = (sum << 5) + (sum >> 11) + *s;
    at[slot][count] = end;
    RIA.addr0 = slot_at(slot) + end;
    RIA.step0 = 1;
    RIA.rw0 = are_readings(story.body);
    write_string(story.title);
    write_string(story.body);
    end += size;
    if (++count == MAX_STORIES) finished = true;
}

static bool is(const char *name) {
    return !strcmp(tag, name);
}

static void tag_done(void) {
    if (is("item") || is("entry")) {
        in_story = true;
        story.title[0] = story.body[0] = '\0';
    } else if (is("/item") || is("/entry")) {
        took();
        if (in_story) keep();
        in_story = false;
    } else if (is("/rss") || is("/feed") || is("/rdf:rdf")) {
        finished = true;
    } else if (in_story) {
        if (is("title")) take(story.title, sizeof(story.title));
        else if (is("description") || is("summary") || (is("content") && !story.body[0])) take(story.body, sizeof(story.body));
        else if (is("/title") || is("/description") || is("/summary") || is("/content")) took();
    }
}

void parse_begin(uint8_t to) {
    slot = to;
    count = 0;
    end = 0;
    sum = 0;
    finished = in_story = false;
    out = NULL;
    state = TEXT;
}

bool parse(const char *from, uint16_t n) {
    for (; n && !finished; --n) {
        char c = *from++;
        // Most characters are just text, or not wanted. This is for speed: the rest does the same
        if ((state == TEXT && c != '<') || (state == CDATA && !brackets && c != ']')) {
            if (!out) continue;
            if ((uint8_t)c > ' ' && (uint8_t)c < 0x80 && c != '&' && c != '<' && !(more | tag_n | xml_entity.n | html_entity.n) &&
                out_n + 3 <= out_most) {
                if (space) out[out_n++] = ' ';
                space = false;
                out[out_n++] = c;
                continue;
            }
        }
        switch (state) {
        case TEXT:
            if (c == '<') {
                state = TAG;
                tag_len = 0;
                tag_named = false;
            } else if (out && !entity(&xml_entity, c, html)) {
                html(c);
            }
            break;
        case TAG:
            if (c == '>') {
                state = TEXT;
                tag[tag_len] = '\0';
                // <title/> has nothing in it
                if (before != '/' || !tag_len) tag_done();
            } else if ((uint8_t)c <= ' ' || (c == '/' && tag_len)) {
                tag_named = true;
            } else if (!tag_named) {
                if (tag_len < sizeof(tag) - 1) tag[tag_len++] = c >= 'A' && c <= 'Z' ? c | 0x20 : c;
                else tag[1] = '?'; // A longer one than any we know
                if (tag_len == 8 && !memcmp(tag, "![cdata[", 8)) {
                    state = CDATA;
                    brackets = 0;
                } else if (tag_len == 3 && !memcmp(tag, "!--", 3)) {
                    state = COMMENT;
                    brackets = 0;
                }
            }
            break;
        case CDATA:
            if (c == ']') {
                if (++brackets > 2) {
                    brackets = 2;
                    html(']');
                }
            } else if (c == '>' && brackets == 2) {
                state = TEXT;
            } else {
                for (; brackets; --brackets) html(']');
                if (out) html(c);
            }
            break;
        case COMMENT:
            if (c == '-') ++brackets;
            else if (c == '>' && brackets >= 2) state = TEXT;
            else brackets = 0;
            break;
        }
        before = c;
    }
    return finished;
}

uint8_t parse_count(void) {
    return count;
}

uint16_t parse_sum(void) {
    return sum;
}
