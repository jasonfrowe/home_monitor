#include "ui.h"

#include <string.h>
#include <time.h>

#include "feeds.h"
#include "input.h"
#include "stage.h"
#include "story.h"
#include "text.h"

#define SIDE_WIDTH 23 // The feeds and the readings; then there's a line
#define MARK_X     24
#define LIST_X     26
#define LIST_WIDTH 52
#define SCROLL_X   79
#define VALUE_X    24 // From LIST_X: after "Min outside temperature"
#define DEGREE     0xF8 // In the font

#define READINGS_ROW 13 // In the list's rows
#define MAX_READINGS (LIST_ROWS - READINGS_ROW - 1)

#define TOUR_FRAMES 720 // 12 seconds for a story

static uint8_t shown;    // The feed
static uint8_t cursor, top; // Stories
static bool touring;
static uint16_t tour_for;

// What has to be drawn
static bool head, info, foot, scroll;
static uint32_t side = 0;     // A bit for each row
static uint8_t list_row = LIST_ROWS; // The next one of the list, from top to bottom
static uint8_t list_story, list_line;

static const char *said;

// ---- A story as lines ----

enum { TITLE, BODY, READING, BLANK };
static struct {
    const char *s;
    uint8_t n;
    uint8_t kind;
    bool cut; // There's more than what's shown
} lines[LIST_ROWS + 2];
static uint8_t line_count;

static story_t story;
static uint8_t laid_out = 255; // Which one it is
static bool laid_out_cursor;

static void add_line(const char *s, uint8_t n, uint8_t kind) {
    if (line_count == sizeof(lines) / sizeof(lines[0])) return;
    lines[line_count].s = s;
    lines[line_count].n = n;
    lines[line_count].kind = kind;
    lines[line_count].cut = false;
    ++line_count;
}

static void wrap(const char *s, uint8_t most, uint8_t kind) {
    while (*s) {
        uint8_t n = 0, space = 0;
        while (s[n] && n < LIST_WIDTH) {
            if (s[n] == ' ') space = n;
            ++n;
        }
        if (s[n] && s[n] != ' ' && space) n = space;
        add_line(s, n, kind);
        s += n;
        while (*s == ' ') ++s;
        if (--most == 0) {
            if (*s) lines[line_count - 1].cut = true;
            return;
        }
    }
}

// Returns how many lines it takes. All of the text is shown only for the one with the cursor
static uint8_t lay_out(uint8_t i) {
    bool here = i == cursor;
    if (laid_out == i && laid_out_cursor == here) return line_count;
    story_read(feeds[shown].slot, i, &story);
    laid_out = i;
    laid_out_cursor = here;
    line_count = 0;
    wrap(story.title, here ? 4 : 2, TITLE);
    if (story.readings) {
        for (const char *s = story.body; s;) {
            const char *next = strstr(s, "; ");
            add_line(s, next ? next - s : strlen(s), READING);
            s = next ? next + 2 : NULL;
        }
    } else {
        wrap(story.body, here ? 14 : 2, BODY);
    }
    add_line("", 0, BLANK);
    return line_count;
}

// ---- The menu, over the list ----

#define MENU_ROW   6 // In the list's rows
#define MENU_X     (LIST_X + 14)
#define MENU_WIDTH 22
static const char *const menu_text[] = {"RESUME", "TOUR", "REFRESH", "QUIT"};
static const uint8_t menu_does[] = {ACTION_NONE, ACTION_TOUR, ACTION_REFRESH, ACTION_QUIT};
#define MENU_LINES (sizeof(menu_does) / sizeof(menu_does[0]))

static uint8_t menu; // 0: it's closed; else the line, from 1

// ---- What changes ----

static void draw_list(void) {
    list_row = 0;
    list_story = top;
    list_line = 0;
    scroll = true;
}

// Scrolls until all of the story with the cursor can be seen
static void see(void) {
    if (cursor < top) top = cursor;
    uint8_t rows = 0;
    for (uint8_t i = cursor;; --i) {
        rows += lay_out(i);
        if (rows > LIST_ROWS + 1) { // The last blank line needn't be
            if (i < cursor) top = i + 1;
            else top = cursor;
            break;
        }
        if (i == top) break;
    }
    draw_list();
}

static void show(uint8_t i) {
    side |= 2ul << shown | 2ul << i;
    shown = i;
    feeds[i].news = false;
    cursor = top = 0;
    laid_out = 255;
    tour_for = 0;
    stage_title(feeds[i].name);
    info = true;
    draw_list();
}

static void go(int8_t by) {
    uint8_t last = feeds[shown].stories, to;
    if (!last) return;
    --last;
    if (by < 0) to = cursor > -by ? cursor + by : 0;
    else to = cursor + by > last ? last : cursor + by;
    if (to == cursor) return;
    cursor = to;
    laid_out = 255;
    see();
}

void ui_action(uint8_t action) {
    tour_for = 0;
    switch (action) {
    case ACTION_UP: go(-1); break;
    case ACTION_DOWN: go(1); break;
    case ACTION_PAGE_UP: go(-4); break;
    case ACTION_PAGE_DOWN: go(4); break;
    case ACTION_FIRST: go(-MAX_STORIES); break;
    case ACTION_LAST: go(MAX_STORIES); break;
    case ACTION_BACK: show(shown ? shown - 1 : feed_count - 1); break;
    case ACTION_NEXT: show(shown + 1 < feed_count ? shown + 1 : 0); break;
    case ACTION_TOUR:
        touring = !touring;
        head = true;
        break;
    default:
        if (action >= ACTION_FEED_1 && action - ACTION_FEED_1 < feed_count) show(action - ACTION_FEED_1);
    }
}

uint8_t ui_menu(uint8_t action) {
    uint8_t does = ACTION_NONE;
    if (!menu) {
        if (action != ACTION_MENU) return action == ACTION_OK ? ACTION_REFRESH : action;
        menu = 1;
    } else if (action == ACTION_UP) {
        menu = menu > 1 ? menu - 1 : MENU_LINES;
    } else if (action == ACTION_DOWN) {
        menu = menu < MENU_LINES ? menu + 1 : 1;
    } else if (action == ACTION_OK) {
        does = menu_does[menu - 1];
        menu = 0;
    } else if (action == ACTION_MENU || action == ACTION_CANCEL) {
        menu = 0;
    } else {
        return action == ACTION_QUIT ? action : ACTION_NONE;
    }
    tour_for = 0;
    draw_list();
    return does;
}

void ui_feed(uint8_t i) {
    const feed_t *f = &feeds[i];
    side |= 2ul << i;
    head = true;
    if (f->weather && feed_loading != i) side |= ((1ul << LIST_ROWS) - 1) & ~((1ul << READINGS_ROW) - 1);
    if (i != shown) return;
    info = true;
    if (feed_loading == i && f->stories) return; // The old ones stay for now
    feeds[i].news = false;
    laid_out = 255;
    if (cursor >= f->stories) cursor = top = 0;
    if (f->stories) see();
    else draw_list();
}

void ui_say(const char *what) {
    said = what;
    foot = true;
}

uint8_t ui_shown(void) {
    return shown;
}

// ---- Drawing ----

static void two_digits(char *to, uint8_t n) {
    to[0] = '0' + n / 10;
    to[1] = '0' + n % 10;
    to[2] = '\0';
}

static char *add(char *to, const char *s) {
    while (*s) *to++ = *s++;
    *to = '\0';
    return to;
}

static void draw_head(void) {
    text_begin(PLAIN, PANEL);
    text_char(1, GLYPH_HOUSE, ACCENT);
    text_put(3, "Home Monitor", 12, BRIGHT);
    if (feed_loading < MAX_FEEDS) {
        text_char(LIST_X, GLYPH_WAIT, ACCENT);
        text_put(LIST_X + 2, "Loading", 7, DIM);
        text_put(LIST_X + 10, feeds[feed_loading].name, 24, PLAIN);
    }
    text_put(73, " TOUR ", 6, touring ? BACK : DIM);
    if (touring) text_back(73, 6, ACCENT);
    text_show(ROW_TOP, 0, COLS);
}

static void draw_info(void) {
    static const char days[7][10] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char months[12][10] = {"January", "February", "March", "April", "May", "June", "July", "August",
                                        "September", "October", "November", "December"};
    char s[48], *end = s;
    const feed_t *f = &feeds[shown];
    text_begin(PLAIN, BACK);
    if (f->state == FEED_WRONG) {
        text_char(1, GLYPH_WRONG, RED);
        text_put(3, f->problem, 48, RED);
    } else if (!f->stories) {
        text_put(1, "Loading...", 20, DIM);
    } else {
        end += number(end, f->stories);
        end = add(end, f->stories == 1 ? " story" : " stories");
        if (f->hour < 24) {
            end = add(end, " \xFA updated at ");
            two_digits(end, f->hour);
            end[2] = ':';
            two_digits(end + 3, f->minute);
            end += 5;
        }
        end = add(end, " \xFA took ");
        end += number(end, f->took / 1000);
        *end++ = '.';
        *end++ = '0' + f->took % 1000 / 100;
        add(end, " s");
        text_put(1, s, 48, PLAIN);
    }
    time_t t = time(NULL);
    const struct tm *tm = localtime(&t);
    if (tm->tm_year >= 120) {
        end = add(s, days[tm->tm_wday]);
        *end++ = ' ';
        end += number(end, tm->tm_mday);
        *end++ = ' ';
        end = add(end, months[tm->tm_mon]);
        *end++ = ' ';
        number(end, tm->tm_year + 1900);
        text_right(COLS - 1, s, PLAIN);
    }
    text_show(ROW_INFO, 0, COLS);
}

// The color for a value: temperatures under zero are blue
static uint8_t value_color(const char *s, uint8_t n) {
    for (uint8_t i = 0; i < n; ++i)
        if ((uint8_t)s[i] == DEGREE && (s[i + 1] == 'C' || s[i + 1] == 'F')) return *s == '-' ? SKY : ORANGE;
    return BRIGHT;
}

// The readings that are always on the screen: from the first weather feed
static bool weather(void) {
    for (uint8_t i = 0; i < feed_count; ++i) {
        if (!feeds[i].weather) continue;
        for (uint8_t n = 0; n < feeds[i].stories; ++n) {
            laid_out = 255; // It takes the list's place
            story_read(feeds[i].slot, n, &story);
            if (story.readings) return true;
        }
    }
    return false;
}

static const char *reading(uint8_t i, uint8_t *n) {
    const char *s = story.body, *next;
    while ((next = strstr(s, "; ")) && i) {
        s = next + 2;
        --i;
    }
    if (i) return NULL;
    *n = next ? next - s : strlen(s);
    return s;
}

static void draw_side(uint8_t row) {
    text_begin(PLAIN, BACK);
    text_char(SIDE_WIDTH - 1, GLYPH_TRACK, PANEL);
    if (!row) {
        text_begin(PLAIN, PANEL);
        text_char(1, GLYPH_FEED, ACCENT);
        text_put(3, "FEEDS", 5, PLAIN);
    } else if (row <= feed_count) {
        uint8_t i = row - 1;
        const feed_t *f = &feeds[i];
        bool here = i == shown;
        text_char(1, '0' + row % 10, here ? ACCENT : DIM);
        text_put(3, f->name, SIDE_WIDTH - 6, here ? BRIGHT : f->stories ? PLAIN : DIM);
        if (feed_loading == i) text_char(SIDE_WIDTH - 3, GLYPH_WAIT, ACCENT);
        else if (f->state == FEED_WRONG) text_char(SIDE_WIDTH - 3, GLYPH_WRONG, RED);
        else if (f->news) text_char(SIDE_WIDTH - 3, GLYPH_NEW, TEAL);
        if (here) text_back(0, SIDE_WIDTH - 1, CURSOR);
    } else if (row >= READINGS_ROW && weather()) {
        uint8_t n;
        if (row == READINGS_ROW) {
            text_begin(PLAIN, PANEL);
            text_put(1, "NOW", 3, PLAIN);
        } else {
            const char *s = reading(row - READINGS_ROW - 1, &n);
            if (s) {
                const char *colon = strstr(s, ": "), *value = colon + 2;
                uint8_t name = colon - s, size = n - name - 2;
                // "Outside temperature" is long, and the degrees say enough
                for (uint8_t i = 1; i < name; ++i)
                    if (!memcmp(s + i, " temperature", 12)) name = i;
                for (uint8_t i = 0; i < size && size > 11; ++i)
                    if (!memcmp(value + i, " from", 5)) size = i;
                if (size > 13) size = 13;
                if (name > SIDE_WIDTH - 3 - size) name = SIDE_WIDTH - 3 - size; // The margin, and a space
                text_run(1, s, name, DIM);
                text_run(SIDE_WIDTH - 1 - size, value, size, value_color(value, size));
            }
        }
    }
    text_show(ROW_LIST + row, 0, SIDE_WIDTH);
}

static void draw_list_row(void) {
    const feed_t *f = &feeds[shown];
    text_begin(PLAIN, BACK);
    if (list_story < f->stories) {
        uint8_t count = lay_out(list_story);
        bool here = list_story == cursor;
        const char *s = lines[list_line].s;
        uint8_t n = lines[list_line].n, kind = lines[list_line].kind;
        if (here && kind != BLANK) text_char(MARK_X, GLYPH_MARK, ACCENT);
        if (kind == TITLE) {
            text_run(LIST_X, s, n, here ? ACCENT : BRIGHT);
        } else if (kind == BODY) {
            text_run(LIST_X, s, n, here ? PLAIN : DIM);
        } else if (kind == READING) {
            const char *colon = strstr(s, ": ");
            uint8_t name = colon - s, size = n - name - 2;
            const char *value = colon + 2;
            uint8_t x = name < VALUE_X ? VALUE_X : name + 1;
            if (size > LIST_WIDTH - x) {
                size = LIST_WIDTH - x;
                lines[list_line].cut = true;
                n = LIST_WIDTH;
            }
            text_run(LIST_X, s, name, DIM);
            for (uint8_t dot = name + 1; dot + 1 < x; ++dot) text_char(LIST_X + dot, GLYPH_DOTS, PANEL);
            text_run(LIST_X + x, value, size, value_color(value, size));
        }
        if (lines[list_line].cut) text_char(LIST_X + (n < LIST_WIDTH ? n : LIST_WIDTH - 1), GLYPH_ELLIPSIS, DIM);
        if (++list_line == count) {
            list_line = 0;
            ++list_story;
        }
    } else if (!f->stories && list_row == 1) {
        if (f->state == FEED_WRONG) {
            text_put(LIST_X, f->problem, LIST_WIDTH, PLAIN);
        } else {
            text_put(LIST_X, "Loading...", LIST_WIDTH, DIM);
        }
    } else if (!f->stories && list_row == 3 && f->state == FEED_WRONG) {
        text_put(LIST_X, "It's tried again every few seconds. R: now", LIST_WIDTH, DIM);
    }
    if (menu && list_row >= MENU_ROW && list_row < MENU_ROW + MENU_LINES + 2) {
        uint8_t i = list_row - MENU_ROW; // The first and the last are margins
        for (uint8_t x = MENU_X; x < MENU_X + MENU_WIDTH; ++x) text_char(x, ' ', PLAIN);
        text_back(MENU_X, MENU_WIDTH, i == menu ? ACCENT : PANEL);
        if (i && i <= MENU_LINES) text_put(MENU_X + 3, menu_text[i - 1], MENU_WIDTH - 4, i == menu ? BACK : PLAIN);
    }
    text_show(ROW_LIST + list_row, SIDE_WIDTH, SCROLL_X);
    ++list_row;
}

static void draw_scroll(void) {
    uint8_t n = feeds[shown].stories;
    // By stories: the thumb is the cursor's
    uint8_t thumb = n ? (LIST_ROWS + n - 1) / n : 0;
    uint8_t at = n > 1 ? cursor * (LIST_ROWS - thumb) / (n - 1) : 0;
    text_begin(PANEL, BACK);
    for (uint8_t row = 0; row < LIST_ROWS; ++row) {
        bool on = n > 1 && row >= at && row < at + thumb;
        text_char(SCROLL_X, n < 2 ? ' ' : on ? GLYPH_THUMB : GLYPH_TRACK, on ? DIM : PANEL);
        text_show(ROW_LIST + row, SCROLL_X, COLS);
    }
}

static void draw_foot(void) {
    text_begin(DIM, PANEL);
    if (said) text_put(1, said, COLS - 2, BRIGHT);
    else text_put(1, "\x1B \x1A 1-9 feed    \x18 \x19 PgUp PgDn story    R refresh    Space tour    Esc menu", COLS - 2, DIM);
    text_show(ROW_FOOT, 0, COLS);
}

// The big temperature and time
static void draw_status(void) {
    static uint8_t minute = 255;
    char s[32], *end = s;
    uint8_t n;
    if (weather()) {
        for (uint8_t i = 0; i < MAX_READINGS; ++i) {
            const char *r = reading(i, &n);
            if (!r) break;
            const char *value = strstr(r, ": ") + 2;
            uint8_t size = r + n - value;
            if (size > 9 || value_color(value, size) == BRIGHT) continue;
            for (; size; --size, ++value) *end++ = (uint8_t)*value == DEGREE ? 127 : *value;
            end = add(end, "    ");
            break;
        }
    }
    time_t t = time(NULL);
    const struct tm *tm = localtime(&t);
    if (tm->tm_year >= 120) {
        two_digits(end, tm->tm_hour);
        end[2] = ':';
        two_digits(end + 3, tm->tm_min);
        end += 5;
        if (tm->tm_min != minute && !tm->tm_min) info = true; // Maybe it's another day
        minute = tm->tm_min;
    }
    *end = '\0';
    stage_status(s);
}

void ui_init(void) {
    xreg_vga_canvas(CANVAS_640X480);
    text_init();
    stage_init();
    head = foot = true;
    side = (1ul << LIST_ROWS) - 1;
    show(0);
}

void ui_frame(uint8_t frames) {
    static uint8_t since;
    since += frames;
    if (since < 30) return;
    since -= 30;
    draw_status();

    // How long until this feed is read again; or how much of it is there
    if (feed_loading == shown) {
        stage_bar(feeds_progress(), true);
    } else {
        int32_t left = feeds[shown].due - ms_now();
        if (left < 0) left = 0;
        if (left > (int32_t)EVERY_MS) left = EVERY_MS;
        stage_bar((uint16_t)(left / (EVERY_MS / 640 + 1)), false);
    }

    if (!touring || menu) return;
    tour_for += 30;
    if (tour_for < TOUR_FRAMES) return;
    tour_for = 0;
    if (cursor + 1 < feeds[shown].stories) go(1);
    else ui_action(ACTION_NEXT);
}

bool ui_draw(void) {
    if (head) {
        head = false;
        draw_head();
    } else if (list_row < LIST_ROWS) {
        draw_list_row();
    } else if (scroll) {
        scroll = false;
        draw_scroll();
    } else if (info) {
        info = false;
        draw_info();
    } else if (stage_draw()) {
    } else if (side) {
        uint8_t row = 0;
        while (!(side >> row & 1)) ++row;
        side &= ~(1ul << row);
        draw_side(row);
    } else if (foot) {
        foot = false;
        draw_foot();
    } else {
        return false;
    }
    return true;
}
