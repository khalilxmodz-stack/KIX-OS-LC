#include "png_viewer.hpp"

/*
 * Compatibility hooks for the legacy in-kernel window renderer.
 * PNG parsing and decompression are intentionally absent from Ring 0.
 * The active PNG viewer is programs/pngview.cpp, an isolated Ring 3 task.
 */
bool png_viewer_open(const char*) { return false; }
void png_viewer_close() {}
void png_viewer_draw(u32, u32, u32, u32) {}
bool png_viewer_key(int) { return false; }
const char* png_viewer_filename() { return ""; }
bool png_viewer_apply_wallpaper() { return false; }
