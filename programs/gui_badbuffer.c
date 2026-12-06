#include "kix_program.h"

#define GUI_PIXELS (160u * 144u * 3u)

void _start(const KixProgramAPI* api) {
    unsigned int window;
    unsigned int i;
    unsigned char* pixels;
    int result;
    if (!api || !api->alloc || !api->free ||
        !api->gui_open || !api->gui_blit || !api->gui_close) return;

    pixels = (unsigned char*)api->alloc(GUI_PIXELS);
    if (!pixels) {
        api->puts("GUI_PROBE_ALLOC_FAIL\n");
        return;
    }
    for (i = 0; i < GUI_PIXELS; ++i) pixels[i] = 0u;

    window = api->gui_open("KIX GUI ABI Safety Probe");
    if (!window) {
        api->puts("GUI_PROBE_WINDOW_FAIL\n");
        api->free(pixels);
        return;
    }

    result = api->gui_blit(window, pixels, 160u, 144u);
    if (result != 0) {
        api->puts("GUI_VALID_BUFFER_FAIL\n");
        (void)api->gui_close(window);
        api->free(pixels);
        return;
    }
    api->puts("GUI_VALID_BUFFER_PASS\n");

    result = api->gui_blit(window, (const unsigned char*)0x50000000u, 160u, 144u);
    if (result != 0) api->puts("GUI_BAD_POINTER_REJECTED\n");
    else api->puts("GUI_BAD_POINTER_ACCEPTED\n");

    result = api->gui_close(window);
    if (result == 0) api->puts("GUI_CLOSE_PASS\n");
    else api->puts("GUI_CLOSE_FAIL\n");
    api->free(pixels);
}
