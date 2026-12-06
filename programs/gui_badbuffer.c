#include "kix_program.h"

void _start(const KixProgramAPI* api) {
    unsigned int window;
    int result;
    if (!api || !api->gui_open || !api->gui_blit || !api->gui_close) return;
    window = api->gui_open("KIX GUI ABI Safety Probe");
    if (!window) {
        api->puts("GUI_PROBE_WINDOW_FAIL\n");
        return;
    }
    result = api->gui_blit(window, (const unsigned char*)0x60000000u, 160u, 144u);
    if (result != 0) api->puts("GUI_BAD_POINTER_REJECTED\n");
    else api->puts("GUI_BAD_POINTER_ACCEPTED\n");
    (void)api->gui_close(window);
}
