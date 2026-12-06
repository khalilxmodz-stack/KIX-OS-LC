#ifndef KIX_WINDOW_HPP
#define KIX_WINDOW_HPP

#include "types.hpp"

enum WindowApplication {
    WINDOW_APP_TASK_MANAGER = 1,
    WINDOW_APP_CALCULATOR,
    WINDOW_APP_SYSTEM_MONITOR,
    WINDOW_APP_FILE_MANAGER,
    WINDOW_APP_NANO,
    WINDOW_APP_LAUNCHER,
    WINDOW_APP_PAINT,
    WINDOW_APP_PNG_VIEWER,
    WINDOW_APP_ASSEMBLY_STUDIO,
    WINDOW_APP_WALLPAPER_SETTINGS
};

void window_manager_init();
void window_manager_load_settings();
bool window_open_app(WindowApplication application, const char* argument);
void window_render_all();
bool window_region_covered(u32 x, u32 y, u32 width, u32 height);
bool window_mouse_update(u32 mouse_x, u32 mouse_y, i32 dx, i32 dy, u8 buttons);
bool window_handle_key(int key);
bool window_close_top();
void window_list();

#endif
