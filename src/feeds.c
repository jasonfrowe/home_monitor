#include "feeds.h"

#include <fcntl.h>
#include <rp6502.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "text.h"

// The RIA counts milliseconds
#define ATTR_CLK_RUN_MS 0x10

#define SILENCE_MS 15000 // How long a server may say nothing
#define RETRY_MS   10000UL

feed_t feeds[MAX_FEEDS];
uint8_t feed_count;
uint8_t feed_loading = MAX_FEEDS;

static uint8_t buffer[256];

uint32_t ms_now(void) {
    return ria_attr_get(ATTR_CLK_RUN_MS);
}

// ---- The list of feeds ----

static void copy(char *to, const char *from, uint8_t size) {
    strncpy(to, from, size - 1);
    to[size - 1] = '\0';
}

// Type|Name|Host|Port|Path. Old files have more fields, which aren't needed now
static void add(char *line) {
    char *field[5];
    uint8_t n = 0;
    if (*line == '#' || feed_count == MAX_FEEDS) return;
    for (char *s = line; n < 5; ++n) {
        field[n] = s;
        while (*s && *s != '|') ++s;
        if (!*s) {
            ++n;
            break;
        }
        *s++ = '\0';
    }
    if (n < 5) return;
    feed_t *f = &feeds[feed_count++];
    f->weather = *field[0] == '0';
    copy(f->name, field[1], sizeof(f->name));
    copy(f->host, field[2], sizeof(f->host));
    f->port = atoi(field[3]);
    copy(f->path, field[4], sizeof(f->path));
}

bool feeds_load(const char *file) {
    static char line[200];
    uint8_t n = 0;
    int got;
    int fd = open(file, O_RDONLY);
    if (fd < 0) return false;
    while ((got = read(fd, buffer, sizeof(buffer))) > 0) {
        for (int i = 0; i < got; ++i) {
            char c = buffer[i];
            if (c == '\n') {
                line[n] = '\0';
                add(line);
                n = 0;
            } else if (c != '\r' && n < sizeof(line) - 1) {
                line[n++] = c;
            }
        }
    }
    line[n] = '\0';
    add(line);
    close(fd);
    stories_init(feed_count);
    return feed_count > 0;
}

// ---- Reading a feed ----

static enum { IDLE, DIALING, HEADERS, BODY } step;
static int fd;
static bool from_file;
static uint8_t spare;
static uint32_t started, heard;
static char line[64]; // Of the modem's answer, or of the headers
static uint8_t line_n;
static uint16_t status;
static bool has_length;
static uint32_t length, got_length;

static void put(char **to, const char *s) {
    while (*s) *(*to)++ = *s++;
    **to = '\0';
}

static bool finish(feed_state_t state, const char *problem) {
    feed_t *f = &feeds[feed_loading];
    if (fd >= 0) close(fd); // Hangs up, too
    f->state = state;
    f->problem = problem;
    f->took = ms_now() - started;
    if (state == FEED_OK) {
        if (f->stories) {
            stories_free(f->slot);
            if (f->sum != parse_sum()) f->news = true;
        }
        f->slot = spare;
        f->stories = parse_count();
        f->sum = parse_sum();
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        f->hour = tm->tm_year < 120 ? 255 : tm->tm_hour;
        f->minute = tm->tm_min;
    } else {
        stories_free(spare);
    }
    // One that never worked is tried again sooner
    f->due = started + (state == FEED_WRONG && !f->stories ? RETRY_MS : EVERY_MS);
    step = IDLE;
    feed_loading = MAX_FEEDS;
    return true;
}

static bool begin(uint8_t i) {
    static char dial[96];
    char *s = dial;
    const feed_t *f = &feeds[i];
    feed_loading = i;
    spare = stories_spare();
    parse_begin(spare);
    started = heard = ms_now();
    line_n = 0;
    status = 0;
    has_length = false;
    got_length = 0;
    from_file = f->host[0] == '-';
    if (from_file) {
        fd = open(f->path, O_RDONLY);
        if (fd < 0) return finish(FEED_WRONG, "The file isn't there");
        step = BODY;
        return false;
    }
    // A modem takes commands in its name: no echo, not telnet, and dial
    put(&s, "AT:E0\\N0D");
    put(&s, f->host);
    *s++ = ':';
    number(s, f->port);
    fd = open(dial, O_RDWR);
    if (fd < 0) return finish(FEED_WRONG, "No modem: this needs a Picocomputer with WiFi");
    step = DIALING;
    return false;
}

static bool ask(void) {
    static char request[256];
    char *s = request;
    const feed_t *f = &feeds[feed_loading];
    put(&s, "GET ");
    put(&s, f->path);
    put(&s, " HTTP/1.0\r\nHost: ");
    put(&s, f->host);
    if (f->port != 80) {
        *s++ = ':';
        s += number(s, f->port);
    }
    put(&s, "\r\nUser-Agent: Picocomputer\r\nAccept: */*\r\nConnection: close\r\n\r\n");
    uint16_t size = s - request;
    for (const char *from = request; size;) {
        int n = write(fd, from, size);
        if (n < 0 || ms_now() - heard > SILENCE_MS) return false;
        from += n;
        size -= n;
    }
    return true;
}

static bool starts(const char *with) {
    for (const char *s = line; *with; ++s, ++with)
        if ((*s >= 'A' && *s <= 'Z' ? *s | 0x20 : *s) != *with) return false;
    return true;
}

// Returns a problem, or NULL
static const char *modem_line(void) {
    if (starts("connect")) {
        step = HEADERS;
        return ask() ? NULL : "The connection broke";
    }
    if (starts("no dialtone")) return "WiFi isn't connected";
    if (starts("no ") || starts("busy")) return "The server doesn't answer";
    if (starts("error")) return "The modem can't dial this";
    return NULL;
}

static const char *header_line(void) {
    if (!line_n) {
        step = BODY;
        if (status >= 300 && status < 400) return "The server wants HTTPS: that takes the proxy";
        if (status == 404) return "The server has no such feed (404)";
        if (status != 200) return "The server can't give this feed";
    } else if (starts("http/")) {
        const char *s = strchr(line, ' ');
        if (s) status = atoi(s);
    } else if (starts("content-length:")) {
        has_length = true;
        length = atol(line + 15);
    } else if (starts("no carrier")) {
        return "The server hung up";
    }
    return NULL;
}

static bool more(void) {
    // Smaller pieces of a feed, as the parser takes longer than the modem
    int n = read(fd, buffer, step == BODY ? 128 : 64);
    if (n < 0) return finish(FEED_WRONG, "The connection broke");
    if (!n) {
        if (from_file || ms_now() - heard > SILENCE_MS) {
            if (step == BODY && parse_count()) return finish(FEED_OK, NULL);
            return finish(FEED_WRONG, from_file ? "No stories in the file" : "The server doesn't answer");
        }
        return false;
    }
    heard = ms_now();
    uint8_t i = 0;
    while (step != BODY && i < n) {
        char c = buffer[i++];
        if (c == '\n') {
            line[line_n] = '\0';
            const char *problem = step == DIALING ? modem_line() : header_line();
            if (problem) return finish(FEED_WRONG, problem);
            line_n = 0;
        } else if (c != '\r' && line_n < sizeof(line) - 1) {
            line[line_n++] = c;
        }
    }
    if (step != BODY) return false;
    got_length += n - i;
    bool all = parse((char *)buffer + i, n - i) || (has_length && got_length >= length);
    if (!all) return false;
    return parse_count() ? finish(FEED_OK, NULL) : finish(FEED_WRONG, "No stories in what came");
}

void feeds_refresh(void) {
    uint32_t t = ms_now();
    for (uint8_t i = 0; i < feed_count; ++i) feeds[i].due = t;
}

bool feeds_poll(uint8_t first, uint8_t *which) {
    if (step != IDLE) {
        *which = feed_loading;
        return more();
    }
    uint32_t t = ms_now();
    for (uint8_t n = 0; n <= feed_count; ++n) {
        uint8_t i = n ? n - 1 : first;
        if ((int32_t)(t - feeds[i].due) >= 0) {
            *which = i;
            return begin(i);
        }
    }
    return false;
}

uint16_t feeds_progress(void) {
    if (step != BODY) return 32;
    // Without a length it's a guess: 16 KB
    uint32_t of = has_length && length ? length : 16384, at = got_length;
    if (at > of) at = of;
    return 32 + (uint16_t)(at * 608 / of);
}
