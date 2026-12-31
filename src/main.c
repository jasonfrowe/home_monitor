// Home Monitor: news and weather feeds on the Picocomputer 6502

#include <rp6502.h>
#include <stdbool.h>
#include <stddef.h>

#include "feeds.h"
#include "input.h"
#include "ui.h"

// Without malloc(), which takes 4 KB. The RIA has no more arguments than this.
void *__argv_mem(size_t size) {
    static char memory[512];
    return size <= sizeof(memory) ? memory : NULL;
}

int main(int argc, char **argv) {
    bool demo = !feeds_load(argc > 1 ? argv[1] : "feeds.txt");
    if (demo) feeds_load("ROM:demo.txt");
    input_init();
    ui_init();
    if (demo) ui_say("This is a demo: there's no feeds.txt. See help, or README.md    Esc: menu");

    uint8_t vsync = RIA.vsync, loading = MAX_FEEDS;
    for (;;) {
        // A piece of the screen or a piece of a feed at a time, so that the keys work at once
        if (!ui_draw()) {
            uint8_t which;
            if (feeds_poll(ui_shown(), &which)) loading = MAX_FEEDS + 1; // Done: show that
            if (feed_loading != loading) {
                loading = feed_loading;
                ui_feed(which);
            }
        }
        uint8_t frames = RIA.vsync - vsync;
        if (!frames) continue;
        vsync += frames;
        ui_frame(frames);
        uint8_t action = ui_menu(input_read(frames));
        if (action == ACTION_QUIT) return 0;
        if (action == ACTION_REFRESH) feeds_refresh();
        else if (action) ui_action(action);
    }
}
