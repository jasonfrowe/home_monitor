#include "input.h"

#include <stdbool.h>
#include <string.h>

#include "hidkeys.h"
#include "xram.h"

#define PADS 4
#define PAD_SIZE 10
#define PAD_CONNECTED 0x80

#define KEY(k) ((k) >> 3), (1 << ((k) & 7))
#define PAD(field, mask) (32 + (field)), (mask) // After the keyboard's 32 bytes

// Repeats, in frames: how long until the first one; and until the next
#define DELAY 24

typedef struct {
    uint8_t byte, mask;
    uint8_t action, shifted; // shifted: with Shift
    uint8_t repeat;          // 0: it doesn't
} control_t;

static const control_t controls[] = {
    {KEY(HID_KEY_ESCAPE), ACTION_MENU, ACTION_MENU, 0},
    {KEY(HID_KEY_ENTER), ACTION_OK, ACTION_OK, 0},
    {KEY(HID_KEY_BACKSPACE), ACTION_CANCEL, ACTION_CANCEL, 0},
    {KEY(HID_KEY_Q), ACTION_QUIT, ACTION_QUIT, 0},
    {KEY(HID_KEY_ARROW_UP), ACTION_UP, ACTION_PAGE_UP, 8},
    {KEY(HID_KEY_ARROW_DOWN), ACTION_DOWN, ACTION_PAGE_DOWN, 8},
    {KEY(HID_KEY_PAGE_UP), ACTION_PAGE_UP, ACTION_PAGE_UP, 12},
    {KEY(HID_KEY_PAGE_DOWN), ACTION_PAGE_DOWN, ACTION_PAGE_DOWN, 12},
    {KEY(HID_KEY_HOME), ACTION_FIRST, ACTION_FIRST, 0},
    {KEY(HID_KEY_END), ACTION_LAST, ACTION_LAST, 0},
    {KEY(HID_KEY_ARROW_LEFT), ACTION_BACK, ACTION_BACK, 0},
    {KEY(HID_KEY_ARROW_RIGHT), ACTION_NEXT, ACTION_NEXT, 0},
    {KEY(HID_KEY_TAB), ACTION_NEXT, ACTION_BACK, 0},
    {KEY(HID_KEY_R), ACTION_REFRESH, ACTION_REFRESH, 0},
    {KEY(HID_KEY_SPACE), ACTION_TOUR, ACTION_TOUR, 0},
    {KEY(HID_KEY_1), ACTION_FEED_1, ACTION_FEED_1, 0},
    {KEY(HID_KEY_2), ACTION_FEED_1 + 1, ACTION_FEED_1 + 1, 0},
    {KEY(HID_KEY_3), ACTION_FEED_1 + 2, ACTION_FEED_1 + 2, 0},
    {KEY(HID_KEY_4), ACTION_FEED_1 + 3, ACTION_FEED_1 + 3, 0},
    {KEY(HID_KEY_5), ACTION_FEED_1 + 4, ACTION_FEED_1 + 4, 0},
    {KEY(HID_KEY_6), ACTION_FEED_1 + 5, ACTION_FEED_1 + 5, 0},
    {KEY(HID_KEY_7), ACTION_FEED_1 + 6, ACTION_FEED_1 + 6, 0},
    {KEY(HID_KEY_8), ACTION_FEED_1 + 7, ACTION_FEED_1 + 7, 0},
    {KEY(HID_KEY_9), ACTION_FEED_1 + 8, ACTION_FEED_1 + 8, 0},
    {KEY(HID_KEY_0), ACTION_FEED_1 + 9, ACTION_FEED_1 + 9, 0},
    {PAD(0, 0x01), ACTION_UP, ACTION_UP, 8},
    {PAD(0, 0x02), ACTION_DOWN, ACTION_DOWN, 8},
    {PAD(0, 0x04), ACTION_BACK, ACTION_BACK, 0},
    {PAD(0, 0x08), ACTION_NEXT, ACTION_NEXT, 0},
    {PAD(2, 0x01), ACTION_OK, ACTION_OK, 0},         // A
    {PAD(2, 0x02), ACTION_CANCEL, ACTION_CANCEL, 0}, // B
    {PAD(2, 0x08), ACTION_TOUR, ACTION_TOUR, 0},     // X
    {PAD(3, 0x08), ACTION_MENU, ACTION_MENU, 0},     // Start
};
#define CONTROLS (sizeof(controls) / sizeof(controls[0]))

static uint8_t now[36], before[36]; // The keyboard, and the first gamepad's buttons
static const control_t *held;       // The last one pressed
static uint8_t held_action, held_for;

static void read(void) {
    xram0_read(now, XRAM_KEYBOARD, 32);
    memset(now + 32, 0, 4);
    for (uint8_t p = 0; p < PADS; ++p) {
        xram0_read(now + 32, XRAM_GAMEPADS + p * PAD_SIZE, 4);
        if (now[32] & PAD_CONNECTED) return;
    }
    memset(now + 32, 0, 4);
}

void input_init(void) {
    xram0_set(XRAM_KEYBOARD, 0, 32);
    xram0_set(XRAM_GAMEPADS, 0, PADS * PAD_SIZE);
    xreg(0, 0, 0x00, XRAM_KEYBOARD);
    xreg(0, 0, 0x02, XRAM_GAMEPADS);
    memset(before, 0xFF, sizeof(before)); // The Enter that started the program isn't for us
}

uint8_t input_read(uint8_t frames) {
    uint8_t action = ACTION_NONE;
    read();
    bool shift = now[HID_KEY_SHIFT_LEFT >> 3] & (1 << (HID_KEY_SHIFT_LEFT & 7) | 1 << (HID_KEY_SHIFT_RIGHT & 7));
    const control_t *c = controls;
    for (uint8_t i = CONTROLS; i; --i, ++c) {
        if (now[c->byte] & ~before[c->byte] & c->mask) {
            held = c;
            held_for = 0;
            action = held_action = shift ? c->shifted : c->action;
            break;
        }
    }
    if (!action && held) {
        if (!(now[held->byte] & held->mask) || !held->repeat) {
            held = 0;
        } else {
            held_for += frames;
            if (held_for >= DELAY) {
                held_for = DELAY - held->repeat;
                action = held_action;
            }
        }
    }
    memcpy(before, now, sizeof(before));
    return action;
}
