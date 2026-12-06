#include "kix_program.h"

#define WIDTH 160
#define HEIGHT 144
#define PIXELS (WIDTH * HEIGHT * 3)

static const int sin_q15[64] = {
    0,3212,6393,9512,12539,15446,18204,20787,
    23170,25329,27245,28898,30274,31356,32137,32610,
    32767,32610,32137,31356,30274,28898,27245,25329,
    23170,20787,18204,15446,12539,9512,6393,3212,
    0,-3212,-6393,-9512,-12539,-15446,-18204,-20787,
    -23170,-25329,-27245,-28898,-30274,-31356,-32137,-32610,
    -32767,-32610,-32137,-31356,-30274,-28898,-27245,-25329,
    -23170,-20787,-18204,-15446,-12539,-9512,-6393,-3212
};
static const int vertices[8][3] = {
    {-34,-34,-34},{34,-34,-34},{34,34,-34},{-34,34,-34},
    {-34,-34,34},{34,-34,34},{34,34,34},{-34,34,34}
};
static const unsigned char edges[12][2] = {
    {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},
    {6,7},{7,4},{0,4},{1,5},{2,6},{3,7}
};
static int qmul(int value, int q15) { return (value * q15) / 32768; }
static int wrap64(int value) { return value & 63; }

static void put_pixel(unsigned char* pixels, int x, int y,
                      unsigned char r, unsigned char g, unsigned char b) {
    unsigned int offset;
    if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) return;
    offset = ((unsigned int)y * WIDTH + (unsigned int)x) * 3u;
    pixels[offset] = r;
    pixels[offset + 1u] = g;
    pixels[offset + 2u] = b;
}
static void draw_line(unsigned char* pixels, int x0, int y0, int x1, int y1,
                      unsigned char r, unsigned char g, unsigned char b) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    for (;;) {
        int twice;
        put_pixel(pixels, x0, y0, r, g, b);
        if (x0 == x1 && y0 == y1) break;
        twice = error * 2;
        if (twice >= dy) { error += dy; x0 += sx; }
        if (twice <= dx) { error += dx; y0 += sy; }
    }
}
static void render_cube(unsigned char* pixels, unsigned int frame) {
    int projected[8][2];
    int ax = (int)frame;
    int ay = (int)(frame * 2u + 9u);
    int az = (int)(frame + 23u);
    int sx = sin_q15[wrap64(ax)], cx = sin_q15[wrap64(ax + 16)];
    int sy = sin_q15[wrap64(ay)], cy = sin_q15[wrap64(ay + 16)];
    int sz = sin_q15[wrap64(az)], cz = sin_q15[wrap64(az + 16)];
    unsigned int i, edge, p;
    for (p = 0; p < PIXELS; p += 3u) {
        pixels[p] = 4u; pixels[p + 1u] = 12u; pixels[p + 2u] = 24u;
    }
    for (i = 0; i < 8u; ++i) {
        int x = vertices[i][0], y = vertices[i][1], z = vertices[i][2];
        int y1 = qmul(y, cx) - qmul(z, sx);
        int z1 = qmul(y, sx) + qmul(z, cx);
        int x2 = qmul(x, cy) + qmul(z1, sy);
        int z2 = -qmul(x, sy) + qmul(z1, cy);
        int x3 = qmul(x2, cz) - qmul(y1, sz);
        int y3 = qmul(x2, sz) + qmul(y1, cz);
        int depth = z2 + 112;
        if (depth < 28) depth = 28;
        projected[i][0] = 80 + (x3 * 94) / depth;
        projected[i][1] = 72 - (y3 * 94) / depth;
    }
    for (edge = 0; edge < 12u; ++edge) {
        unsigned int a = edges[edge][0], b = edges[edge][1];
        unsigned char r = (unsigned char)(65u + ((frame * 3u + edge * 17u) % 150u));
        unsigned char g = (unsigned char)(150u + ((frame + edge * 9u) % 100u));
        draw_line(pixels, projected[a][0], projected[a][1],
                  projected[b][0], projected[b][1], r, g, 240u);
    }
}
void _start(const KixProgramAPI* api) {
    unsigned char* pixels;
    unsigned int window, frame;
    int presented = 0;
    if (!api || !api->alloc || !api->gui_open || !api->gui_blit || !api->sleep) return;
    pixels = (unsigned char*)api->alloc(PIXELS);
    if (!pixels) { api->puts("KIX3D: surface allocation failed.\n"); return; }
    window = api->gui_open("KIX 3D LAB");
    if (!window) {
        api->puts("KIX3D: Ring 3 graphics window unavailable.\n");
        api->free(pixels);
        return;
    }
    for (frame = 0; frame < 96u; ++frame) {
        render_cube(pixels, frame);
        if (api->gui_blit(window, pixels, WIDTH, HEIGHT) != 0) break;
        if (!presented) {
            api->puts("KIX3D_FRAME_PASS\n");
            presented = 1;
        }
        api->sleep(1u);
    }
    api->puts(presented ? "KIX3D_DONE\n" : "KIX3D_PRESENT_FAIL\n");
    api->free(pixels);
}
