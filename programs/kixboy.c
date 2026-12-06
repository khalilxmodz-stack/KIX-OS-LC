#include "kix_program.h"

#define GB_WIDTH 160u
#define GB_HEIGHT 144u
#define GB_PIXELS (GB_WIDTH * GB_HEIGHT * 3u)

typedef struct GameBoy {
    unsigned char memory[65536];
    unsigned char pixels[GB_PIXELS];
    unsigned short pc;
    unsigned short sp;
    unsigned short hl;
    unsigned char a, b, f;
    unsigned int steps;
    int halted;
    int fault;
} GameBoy;

static const unsigned char demo_rom[] = {
    0x21,0x00,0x80, 0x06,0x10, 0x3E,0xAA, 0x22, 0x2F, 0x05,
    0x20,0xF9, 0x21,0x00,0x98, 0x36,0x00, 0x76
};
static unsigned char fetch8(GameBoy* gb) { return gb->memory[gb->pc++]; }
static void write8(GameBoy* gb, unsigned short address, unsigned char value) {
    if ((address >= 0x8000u && address < 0xA000u) ||
        (address >= 0xC000u && address < 0xE000u) ||
        (address >= 0xFF80u && address <= 0xFFFEu) || address == 0xFF47u)
        gb->memory[address] = value;
}
static int cpu_step(GameBoy* gb) {
    unsigned char opcode = fetch8(gb);
    ++gb->steps;
    switch (opcode) {
        case 0x00: break;
        case 0x21: {
            unsigned char low = fetch8(gb), high = fetch8(gb);
            gb->hl = (unsigned short)(low | ((unsigned short)high << 8));
            break;
        }
        case 0x06: gb->b = fetch8(gb); break;
        case 0x3E: gb->a = fetch8(gb); break;
        case 0x22: write8(gb, gb->hl++, gb->a); break;
        case 0x2F:
            gb->a = (unsigned char)~gb->a;
            gb->f = (unsigned char)((gb->f & 0x90u) | 0x60u);
            break;
        case 0x05: {
            unsigned char before = gb->b;
            --gb->b;
            gb->f = (unsigned char)((gb->f & 0x10u) | 0x40u);
            if (!gb->b) gb->f |= 0x80u;
            if ((before & 0x0Fu) == 0u) gb->f |= 0x20u;
            break;
        }
        case 0x20: {
            signed char offset = (signed char)fetch8(gb);
            if ((gb->f & 0x80u) == 0u) gb->pc = (unsigned short)(gb->pc + offset);
            break;
        }
        case 0x36: write8(gb, gb->hl, fetch8(gb)); break;
        case 0x76: gb->halted = 1; break;
        default: gb->fault = opcode ? opcode : 0x100; return -1;
    }
    return gb->halted ? 1 : 0;
}
static void render_ppu(GameBoy* gb) {
    static const unsigned char shades[4][3] = {
        {232,240,210},{155,183,125},{76,112,78},{24,49,42}
    };
    unsigned int y, x;
    for (y = 0; y < GB_HEIGHT; ++y) {
        unsigned int tile_y = y >> 3, row = y & 7u;
        for (x = 0; x < GB_WIDTH; ++x) {
            unsigned int tile_x = x >> 3;
            unsigned int tile = gb->memory[0x9800u + tile_y * 32u + tile_x];
            unsigned int bit = 7u - (x & 7u);
            unsigned int address = 0x8000u + tile * 16u + row * 2u;
            unsigned int low = gb->memory[address], high = gb->memory[address + 1u];
            unsigned int colour = ((high >> bit) & 1u) * 2u + ((low >> bit) & 1u);
            unsigned int out = (y * GB_WIDTH + x) * 3u;
            gb->pixels[out] = shades[colour][0];
            gb->pixels[out + 1u] = shades[colour][1];
            gb->pixels[out + 2u] = shades[colour][2];
        }
    }
}
void _start(const KixProgramAPI* api) {
    GameBoy* gb;
    unsigned int i, window;
    if (!api || !api->alloc || !api->gui_open || !api->gui_blit) return;
    gb = (GameBoy*)api->alloc(sizeof(GameBoy));
    if (!gb) { api->puts("KIXBOY: emulator memory allocation failed.\n"); return; }
    for (i = 0; i < sizeof(GameBoy); ++i) ((unsigned char*)gb)[i] = 0u;
    gb->pc = 0x0100u;
    gb->sp = 0xFFFEu;
    for (i = 0; i < sizeof(demo_rom); ++i) gb->memory[0x0100u + i] = demo_rom[i];
    for (i = 0; i < 512u && !gb->halted; ++i)
        if (cpu_step(gb) < 0) break;
    if (!gb->halted || gb->fault) {
        api->puts("KIXBOY_ROM_FAIL\n");
        api->free(gb);
        return;
    }
    render_ppu(gb);
    window = api->gui_open("KIXBOY - GAME BOY LAB");
    if (!window) {
        api->puts("KIXBOY: Ring 3 graphics window unavailable.\n");
        api->free(gb);
        return;
    }
    if (api->gui_blit(window, gb->pixels, GB_WIDTH, GB_HEIGHT) != 0)
        api->puts("KIXBOY: framebuffer copy failed.\n");
    else
        api->puts("KIXBOY_ROM_PASS\n");
    api->free(gb);
}
