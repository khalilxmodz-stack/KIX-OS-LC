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
    WINDOW_APP_WALLPAPER_SETTINGS,
    WINDOW_APP_USER_PROCESS,
    WINDOW_APP_HTML_VIEWER,
    WINDOW_APP_GAMES,
    WINDOW_APP_PACMAN,
    WINDOW_APP_TETRIS
};

void window_manager_init();
bool window_open_app(WindowApplication application, const char* argument);
void window_render_all();
bool window_region_covered(u32 x, u32 y, u32 width, u32 height);
bool window_mouse_update(u32 mouse_x, u32 mouse_y, i32 dx, i32 dy, u8 buttons);
bool window_handle_key(int key);
void window_handle_wheel(i32 delta);
bool window_launcher_key_self_test();
bool window_close_top();
void window_list();
void window_taskbar_draw();
bool window_taskbar_mouse_update(u32 mouse_x,u32 mouse_y,u8 buttons);
void window_clear_focus();
u32 window_user_create(u32 owner, const char* title);
bool window_user_blit(u32 owner, const u8* rgb24, u32 width, u32 height);
bool window_user_close(u32 owner);
bool window_user_push_key(u32 owner, int key);
int window_user_poll_key(u32 owner);
bool window_user_poll_mouse(u32 owner,u32* x,u32* y,u32* buttons);
bool window_user_is_focused(u32 owner);

#endif
