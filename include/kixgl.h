#ifndef KIXGL_SOFTWARE_HPP
#define KIXGL_SOFTWARE_HPP
#include "kix_program.h"

/*
 * KIXGL is a small, explicit-context software 3D API for Ring 3 programs.
 * It implements a deliberately limited OpenGL-style immediate-mode subset.
 * The context belongs on the caller's writable stack; it is never global.
 */
#define GL_COLOR_BUFFER_BIT 0x00004000u
#define GL_DEPTH_BUFFER_BIT 0x00000100u
#define GL_TRIANGLES 0x0004u
#define GL_DEPTH_TEST 0x0B71u

typedef struct KixGLVertex {
    int x, y, z;
    int r, g, b;
} KixGLVertex;

typedef struct KixGLContext {
    const KixProgramAPI* api;
    unsigned char* color;
    int* depth;
    unsigned int window;
    int width, height, mode, vertex_count;
    int rotation_x, rotation_y;
    int red, green, blue;
    int clear_red, clear_green, clear_blue;
    KixGLVertex vertices[3];
    int ready, depth_test, frames;
} KixGLContext;

static int kixgl_sin_q10(int degrees) {
    int a = degrees % 360;
    if (a < 0) a += 360;
    int sign = 1;
    if (a > 180) { a -= 180; sign = -1; }
    if (a > 90) a = 180 - a;
    int product = a * (180 - a);
    int denominator = 5 * 180 * 180 - 4 * product;
    if (!denominator) return 0;
    return sign * (16 * product * 1024 / denominator);
}
static int kixgl_cos_q10(int degrees) { return kixgl_sin_q10(degrees + 90); }
static int kixgl_min(int a, int b) { return a < b ? a : b; }
static int kixgl_max(int a, int b) { return a > b ? a : b; }
static int kixgl_edge(const KixGLVertex* a, const KixGLVertex* b, int x, int y) {
    return (x - a->x) * (b->y - a->y) - (y - a->y) * (b->x - a->x);
}

static void kixgl_project(KixGLContext* c, KixGLVertex* v) {
    int sy = kixgl_sin_q10(c->rotation_y), cy = kixgl_cos_q10(c->rotation_y);
    int sx = kixgl_sin_q10(c->rotation_x), cx = kixgl_cos_q10(c->rotation_x);
    int x = (v->x * cy + v->z * sy) >> 10;
    int z = (-v->x * sy + v->z * cy) >> 10;
    int y = (v->y * cx - z * sx) >> 10;
    z = (v->y * sx + z * cx) >> 10;
    int camera = 280 + z;
    if (camera < 60) camera = 60;
    v->x = c->width / 2 + x * 105 / camera;
    v->y = c->height / 2 - y * 105 / camera;
    v->z = camera;
}

static void kixgl_raster_triangle(KixGLContext* c,
                                  const KixGLVertex* a,
                                  const KixGLVertex* b,
                                  const KixGLVertex* d) {
    int area = kixgl_edge(a, b, d->x, d->y);
    if (!area) return;
    int minx = kixgl_max(0, kixgl_min(a->x, kixgl_min(b->x, d->x)));
    int maxx = kixgl_min(c->width - 1, kixgl_max(a->x, kixgl_max(b->x, d->x)));
    int miny = kixgl_max(0, kixgl_min(a->y, kixgl_min(b->y, d->y)));
    int maxy = kixgl_min(c->height - 1, kixgl_max(a->y, kixgl_max(b->y, d->y)));

    for (int y = miny; y <= maxy; ++y) {
        for (int x = minx; x <= maxx; ++x) {
            int w0 = kixgl_edge(b, d, x, y);
            int w1 = kixgl_edge(d, a, x, y);
            int w2 = kixgl_edge(a, b, x, y);
            if (area > 0) {
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            } else {
                if (w0 > 0 || w1 > 0 || w2 > 0) continue;
            }
            int z = (w0 * a->z + w1 * b->z + w2 * d->z) / area;
            unsigned int index = (unsigned int)y * (unsigned int)c->width + (unsigned int)x;
            if (c->depth_test && z >= c->depth[index]) continue;
            c->depth[index] = z;
            int r = (w0 * a->r + w1 * b->r + w2 * d->r) / area;
            int g = (w0 * a->g + w1 * b->g + w2 * d->g) / area;
            int bl = (w0 * a->b + w1 * b->b + w2 * d->b) / area;
            unsigned int offset = index * 3u;
            c->color[offset] = (unsigned char)kixgl_max(0, kixgl_min(255, r));
            c->color[offset + 1u] = (unsigned char)kixgl_max(0, kixgl_min(255, g));
            c->color[offset + 2u] = (unsigned char)kixgl_max(0, kixgl_min(255, bl));
        }
    }
}

static int kixglInit(KixGLContext* c, const KixProgramAPI* api, const char* title) {
    if (!c || !api || !api->alloc || !api->free ||
        !api->gui_open || !api->gui_blit || !api->gui_poll_key) return 0;
    unsigned char* raw = (unsigned char*)c;
    for (unsigned int i = 0; i < sizeof(*c); ++i) raw[i] = 0;
    c->api = api;
    c->width = 160;
    c->height = 144;
    unsigned int pixels = (unsigned int)c->width * (unsigned int)c->height;
    c->color = (unsigned char*)api->alloc(pixels * 3u);
    c->depth = (int*)api->alloc(pixels * (unsigned int)sizeof(int));
    if (!c->color || !c->depth) {
        if (c->color) api->free(c->color);
        if (c->depth) api->free(c->depth);
        c->color = 0;
        c->depth = 0;
        return 0;
    }
    c->window = api->gui_open(title);
    if (!c->window) {
        api->free(c->depth);
        api->free(c->color);
        c->depth = 0;
        c->color = 0;
        return 0;
    }
    c->ready = 1;
    c->depth_test = 1;
    c->frames = 0;
    c->rotation_x = 18;
    c->rotation_y = 0;
    return 1;
}

static void kixglShutdown(KixGLContext* c) {
    if (!c || !c->ready) return;
    (void)c->api->gui_close(c->window);
    c->api->free(c->depth);
    c->api->free(c->color);
    c->ready = 0;
    c->depth = 0;
    c->color = 0;
    c->window = 0;
}

static void kixgl_glEnable(KixGLContext* c, unsigned int capability) {
    if (c && capability == GL_DEPTH_TEST) c->depth_test = 1;
}
static void kixgl_glLoadIdentity(KixGLContext* c) {
    if (c) { c->rotation_x = 0; c->rotation_y = 0; }
}
static void kixgl_glRotatef(KixGLContext* c, int degrees, int x, int y, int z) {
    if (!c) return;
    if (x && !y && !z) c->rotation_x += degrees;
    if (y && !x && !z) c->rotation_y += degrees;
}
static void kixgl_glClearColor(KixGLContext* c, int red, int green, int blue) {
    if (!c) return;
    c->clear_red = red;
    c->clear_green = green;
    c->clear_blue = blue;
}
static void kixgl_glClear(KixGLContext* c, unsigned int mask) {
    if (!c || !c->ready) return;
    unsigned int count = (unsigned int)c->width * (unsigned int)c->height;
    if (mask & GL_COLOR_BUFFER_BIT) {
        for (unsigned int i = 0; i < count; ++i) {
            unsigned int o = i * 3u;
            c->color[o] = (unsigned char)c->clear_red;
            c->color[o + 1u] = (unsigned char)c->clear_green;
            c->color[o + 2u] = (unsigned char)c->clear_blue;
        }
    }
    if (mask & GL_DEPTH_BUFFER_BIT) {
        for (unsigned int i = 0; i < count; ++i) c->depth[i] = 0x7fffffff;
    }
}
static void kixgl_glBegin(KixGLContext* c, unsigned int mode) {
    if (!c) return;
    c->mode = (int)mode;
    c->vertex_count = 0;
}
static void kixgl_glColor3ub(KixGLContext* c, int red, int green, int blue) {
    if (!c) return;
    c->red = red;
    c->green = green;
    c->blue = blue;
}
static void kixgl_glVertex3i(KixGLContext* c, int x, int y, int z) {
    if (!c || c->mode != (int)GL_TRIANGLES || c->vertex_count >= 3) return;
    KixGLVertex* v = &c->vertices[c->vertex_count++];
    v->x = x; v->y = y; v->z = z;
    v->r = c->red; v->g = c->green; v->b = c->blue;
    kixgl_project(c, v);
}
static void kixgl_glEnd(KixGLContext* c) {
    if (!c) return;
    if (c->vertex_count == 3)
        kixgl_raster_triangle(c, &c->vertices[0], &c->vertices[1], &c->vertices[2]);
    c->vertex_count = 0;
}
static int kixgl_glFlush(KixGLContext* c) {
    if (!c || !c->ready) return 0;
    if (c->api->gui_blit(c->window, c->color,
                         (unsigned int)c->width, (unsigned int)c->height) != 0) return 0;
    ++c->frames;
    if (c->api->sleep) c->api->sleep(1u);
    return 1;
}

/* Explicit context is the first argument to every operation. */
#define glEnable(context, capability) kixgl_glEnable((context), (capability))
#define glLoadIdentity(context) kixgl_glLoadIdentity((context))
#define glRotatef(context, degrees, x, y, z) kixgl_glRotatef((context), (degrees), (x), (y), (z))
#define glClearColor(context, r, g, b) kixgl_glClearColor((context), (int)((r) * 255), (int)((g) * 255), (int)((b) * 255))
#define glClear(context, mask) kixgl_glClear((context), (mask))
#define glBegin(context, mode) kixgl_glBegin((context), (mode))
#define glColor3ub(context, r, g, b) kixgl_glColor3ub((context), (r), (g), (b))
#define glVertex3f(context, x, y, z) kixgl_glVertex3i((context), (int)((x) * 100), (int)((y) * 100), (int)((z) * 100))
#define glEnd(context) kixgl_glEnd((context))
#define glFlush(context) kixgl_glFlush((context))

#endif
