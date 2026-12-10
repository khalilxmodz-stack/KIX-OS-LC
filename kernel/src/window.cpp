#include "window.hpp"
#include "console.hpp"
#include "editor.hpp"
#include "filesystem.hpp"
#include "keyboard.hpp"
#include "memory.hpp"
#include "process.hpp"
#include "service.hpp"
#include "paint.hpp"
#include "png_viewer.hpp"
#include "html_viewer.hpp"
#include "program.hpp"
#include "arch.hpp"

namespace {
const u32 WINDOW_LIMIT = 8u;
const u32 FILE_LIMIT = 24u;
const u32 FILE_VIEW_ROWS = 6u;
const u32 APP_TASK = WINDOW_APP_TASK_MANAGER;
const u32 APP_CALC = WINDOW_APP_CALCULATOR;
const u32 APP_MONITOR = WINDOW_APP_SYSTEM_MONITOR;
const u32 APP_FILES = WINDOW_APP_FILE_MANAGER;
const u32 APP_NANO = WINDOW_APP_NANO;
const u32 APP_LAUNCHER = WINDOW_APP_LAUNCHER;
const u32 APP_PAINT = WINDOW_APP_PAINT;
const u32 APP_PNG = WINDOW_APP_PNG_VIEWER;
const u32 APP_ASM = WINDOW_APP_ASSEMBLY_STUDIO;
const u32 APP_WALLPAPER = WINDOW_APP_WALLPAPER_SETTINGS;
const u32 APP_USER = WINDOW_APP_USER_PROCESS;
const u32 APP_HTML = WINDOW_APP_HTML_VIEWER;
const u32 APP_GAMES = WINDOW_APP_GAMES;
const u32 APP_PACMAN = WINDOW_APP_PACMAN;
const u32 APP_TETRIS = WINDOW_APP_TETRIS;
const u32 USER_SURFACE_MAX_WIDTH = 320u;
const u32 USER_SURFACE_MAX_HEIGHT = 240u;
const u32 USER_SURFACE_BYTES = USER_SURFACE_MAX_WIDTH * USER_SURFACE_MAX_HEIGHT * 3u;
const u32 APP_LAUNCHER_COUNT = 25u;
const u32 FILE_CLIPBOARD_MAX = 65536u;
u8 file_clipboard[FILE_CLIPBOARD_MAX + 1u];
u32 file_clipboard_size = 0u;
bool file_clipboard_valid = false, file_clipboard_cut = false;
char file_clipboard_source[160] = "";

struct Window {
    bool used;
    u32 application;
    u32 x, y, width, height;
    bool minimized, maximized;
    u32 restore_x, restore_y, restore_width, restore_height;
    u32 selected, offset, entry_count;
    u32 game_score, game_lines, game_rng, game_piece, game_rotation;
    i32 game_x, game_y, game_ghost_x[2], game_ghost_y[2], game_piece_x, game_piece_y;
    u8 game_maze[13u * 19u];
    u8 game_board[20u * 10u];
    bool game_paused, game_over, game_won;
    bool gameboy_pick;
    char title[48];
    char input[96];
    u32 input_length;
    char result[64];
    char status[64];
    char prompt[13];
    char pending_name[13];
    u32 user_owner;
    u32 user_surface_slot;
    u32 user_surface_width, user_surface_height;
    int user_keys[16];
    u32 user_key_head, user_key_count;
    u32 prompt_length;
    u32 prompt_mode;
    FilesystemEntry entries[FILE_LIMIT];
};

Window windows[WINDOW_LIMIT];
u8 user_surfaces[WINDOW_LIMIT][USER_SURFACE_BYTES];
bool user_surface_used[WINDOW_LIMIT];
u32 window_count = 0;
i32 focused_window = -1;
i32 dragging_window = -1;
i32 resizing_window = -1;
i32 resize_origin_x = 0;
i32 resize_origin_y = 0;
u32 resize_start_width = 0;
u32 resize_start_height = 0;
i32 drag_offset_x = 0;
i32 drag_offset_y = 0;
u8 previous_buttons = 0;
u32 last_mouse_x = 0xFFFFFFFFu, last_mouse_y = 0xFFFFFFFFu;
u8 last_mouse_buttons = 0u;

void copy_text(char* destination, u32 capacity, const char* source) {
    if (!destination || !capacity) return;
    u32 i = 0;
    while (source && source[i] && i + 1u < capacity) {
        destination[i] = source[i];
        ++i;
    }
    destination[i] = '\0';
}

void append_text(char* destination, u32 capacity, const char* source) {
    if (!destination || !capacity || !source) return;
    u32 length = 0;
    while (length < capacity && destination[length]) ++length;
    if (length >= capacity) return;
    u32 i = 0;
    while (source[i] && length + 1u < capacity) destination[length++] = source[i++];
    destination[length] = '\0';
}

void number_text(u32 value, char* output, u32 capacity) {
    if (!capacity) return;
    char reverse[11];
    u32 count = 0;
    do {
        reverse[count++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value && count < sizeof(reverse));
    u32 out = 0;
    while (count && out + 1u < capacity) output[out++] = reverse[--count];
    output[out] = '\0';
}

void signed_text(i32 value, char* output, u32 capacity) {
    if (!capacity) return;
    if (value >= 0) {
        number_text((u32)value, output, capacity);
        return;
    }
    output[0] = '-';
    if (capacity == 1u) return;
    const u32 magnitude = (u32)(-(value + 1)) + 1u;
    char digits[12];
    number_text(magnitude, digits, sizeof(digits));
    copy_text(output + 1u, capacity - 1u, digits);
}

void draw_text(u32 x, u32 y, const char* text, u32 color = 0xD6EAF8u) {
    console_gui_draw_text(x, y, text, color);
}

void draw_number(u32 x, u32 y, u32 value, u32 color = 0xD6EAF8u) {
    char text[12];
    number_text(value, text, sizeof(text));
    draw_text(x, y, text, color);
}

void draw_bar(u32 x, u32 y, u32 width, u32 percent, u32 color) {
    if (percent > 100u) percent = 100u;
    console_gui_fill_rect(x, y, width, 9u, 0x172B3Du);
    console_gui_fill_rect(x, y, (width * percent) / 100u, 9u, color);
}

struct ExpressionParser {
    const char* cursor;
    bool valid;
};

void skip_spaces(ExpressionParser& parser) {
    while (*parser.cursor == ' ' || *parser.cursor == '\t') ++parser.cursor;
}

bool checked_add(i32 left, i32 right, i32* output) {
    if ((right > 0 && left > 2147483647 - right) ||
        (right < 0 && left < (-2147483647 - 1) - right)) return false;
    *output = left + right;
    return true;
}

bool checked_subtract(i32 left, i32 right, i32* output) {
    if ((right > 0 && left < (-2147483647 - 1) + right) ||
        (right < 0 && left > 2147483647 + right)) return false;
    *output = left - right;
    return true;
}

bool checked_multiply(i32 left, i32 right, i32* output) {
    if (left == 0 || right == 0) {
        *output = 0;
        return true;
    }
    const bool negative = (left < 0) != (right < 0);
    const u32 a = left < 0 ? (u32)(-(left + 1)) + 1u : (u32)left;
    const u32 b = right < 0 ? (u32)(-(right + 1)) + 1u : (u32)right;
    const u32 limit = negative ? 2147483648u : 2147483647u;
    if (a && b > limit / a) return false;
    const u32 product = a * b;
    if (negative) {
        *output = product == 2147483648u ? (-2147483647 - 1) : -(i32)product;
    } else {
        *output = (i32)product;
    }
    return true;
}

i32 parse_expression(ExpressionParser& parser);

i32 parse_primary(ExpressionParser& parser) {
    skip_spaces(parser);
    bool negative = false;
    if (*parser.cursor == '+' || *parser.cursor == '-') {
        negative = *parser.cursor == '-';
        ++parser.cursor;
        skip_spaces(parser);
    }

    if (*parser.cursor == '(') {
        ++parser.cursor;
        const i32 value = parse_expression(parser);
        skip_spaces(parser);
        if (*parser.cursor != ')') parser.valid = false;
        else ++parser.cursor;
        if (negative && value == (-2147483647 - 1)) {
            parser.valid = false;
            return 0;
        }
        return negative ? -value : value;
    }

    if (*parser.cursor < '0' || *parser.cursor > '9') {
        parser.valid = false;
        return 0;
    }

    const u32 limit = negative ? 2147483648u : 2147483647u;
    u32 value = 0;
    while (*parser.cursor >= '0' && *parser.cursor <= '9') {
        const u32 digit = (u32)(*parser.cursor - '0');
        if (value > (limit - digit) / 10u) {
            parser.valid = false;
            return 0;
        }
        value = value * 10u + digit;
        ++parser.cursor;
    }
    if (negative) {
        return value == 2147483648u ? (-2147483647 - 1) : -(i32)value;
    }
    return (i32)value;
}

i32 parse_term(ExpressionParser& parser) {
    i32 value = parse_primary(parser);
    while (parser.valid) {
        skip_spaces(parser);
        const char operation = *parser.cursor;
        if (operation != '*' && operation != '/' && operation != '%') break;
        ++parser.cursor;
        const i32 right = parse_primary(parser);
        if (!parser.valid) return 0;
        i32 next = 0;
        if (operation == '/' || operation == '%') {
            if (!right || (value == (-2147483647 - 1) && right == -1)) {
                parser.valid = false;
                return 0;
            }
            next = operation == '/' ? value / right : value % right;
        } else if (!checked_multiply(value, right, &next)) {
            parser.valid = false;
            return 0;
        }
        value = next;
    }
    return value;
}

i32 parse_expression(ExpressionParser& parser) {
    i32 value = parse_term(parser);
    while (parser.valid) {
        skip_spaces(parser);
        const char operation = *parser.cursor;
        if (operation != '+' && operation != '-') break;
        ++parser.cursor;
        const i32 right = parse_term(parser);
        if (!parser.valid) return 0;
        i32 next = 0;
        const bool success = operation == '+' ?
            checked_add(value, right, &next) :
            checked_subtract(value, right, &next);
        if (!success) {
            parser.valid = false;
            return 0;
        }
        value = next;
    }
    return value;
}

void calculate(Window& window) {
    if (!window.input_length) {
        copy_text(window.result, sizeof(window.result), "Enter an expression first.");
        return;
    }
    ExpressionParser parser = {window.input, true};
    const long long value = parse_expression(parser);
    skip_spaces(parser);
    if (!parser.valid || *parser.cursor) {
        copy_text(window.result, sizeof(window.result), "Error: invalid expression.");
        return;
    }
    char number[16];
    signed_text((i32)value, number, sizeof(number));
    copy_text(window.result, sizeof(window.result), "Result: ");
    append_text(window.result, sizeof(window.result), number);
}

bool make_file_path(const char* directory,const char* name,char* output,u32 capacity){
    if(!directory||!name||!output||!capacity)return false;
    u32 n=0;while(directory[n]&&n+1u<capacity){output[n]=directory[n];++n;}
    if(directory[n])return false;
    if(n&&output[n-1u]!='/'){if(n+1u>=capacity)return false;output[n++]='/';}
    for(u32 i=0;name[i];++i){if(n+1u>=capacity)return false;output[n++]=name[i];}
    output[n]='\0';return true;
}

void refresh_files(Window& window) {
    window.entry_count = filesystem_list_entries(window.entries, FILE_LIMIT);
    if (window.selected >= window.entry_count) {
        window.selected = window.entry_count ? window.entry_count - 1u : 0u;
    }
    if (window.offset > window.selected) window.offset = window.selected;
    if (window.selected >= window.offset + FILE_VIEW_ROWS) {
        window.offset = window.selected - (FILE_VIEW_ROWS - 1u);
    }
}

char ascii_upper(char value) {
    return value >= 'a' && value <= 'z' ? (char)(value - 'a' + 'A') : value;
}

bool text_equals(const char* left, const char* right) {
    if (!left || !right) return false;
    while (*left && *right && ascii_upper(*left) == ascii_upper(*right)) {
        ++left;
        ++right;
    }
    return *left == '\0' && *right == '\0';
}

void select_entry_by_name(Window& window, const char* name) {
    for (u32 i = 0; i < window.entry_count; ++i) {
        if (text_equals(window.entries[i].name, name)) {
            window.selected = i;
            if (window.selected < window.offset) window.offset = window.selected;
            if (window.selected >= window.offset + FILE_VIEW_ROWS) {
                window.offset = window.selected - (FILE_VIEW_ROWS - 1u);
            }
            return;
        }
    }
}

void begin_file_prompt(Window& window, u32 mode) {
    window.prompt_mode = mode;
    window.prompt_length = 0;
    window.prompt[0] = '\0';
    window.pending_name[0] = '\0';
    window.status[0] = '\0';
}

void handle_file_prompt(Window& window, int key) {
    if (window.prompt_mode == 3u) {
        if (key == 'y' || key == 'Y') {
            const bool removed = filesystem_remove(window.pending_name);
            window.prompt_mode = 0;
            if (removed) {
                copy_text(window.status, sizeof(window.status), "Item deleted.");
                refresh_files(window);
            } else {
                copy_text(window.status, sizeof(window.status), "Delete failed: folder not empty.");
            }
        } else if (key == 'n' || key == 'N' || key == 27) {
            window.prompt_mode = 0;
            copy_text(window.status, sizeof(window.status), "Delete cancelled.");
        }
        return;
    }

    if (key == 27) {
        window.prompt_mode = 0;
        window.prompt_length = 0;
        window.prompt[0] = '\0';
        copy_text(window.status, sizeof(window.status), "Operation cancelled.");
    } else if (key == '\b') {
        if (window.prompt_length) {
            window.prompt[--window.prompt_length] = '\0';
        }
    } else if (key == '\n') {
        if(window.prompt_mode==4u||window.prompt_mode==5u){
            if(!file_clipboard_valid||!window.prompt_length){copy_text(window.status,sizeof(window.status),"Clipboard empty or target name missing.");window.prompt_mode=0;return;}
            char target[160];
            if(!make_file_path(filesystem_current_path(),window.prompt,target,sizeof(target))||filesystem_file_exists(target)){
                copy_text(window.status,sizeof(window.status),"Paste failed: invalid name or target exists.");window.prompt_mode=0;return;
            }
            if(!filesystem_write_file(target,(const char*)file_clipboard,file_clipboard_size)){
                copy_text(window.status,sizeof(window.status),"Paste failed: disk write error.");window.prompt_mode=0;return;
            }
            bool moved=true;
            if(window.prompt_mode==5u){moved=filesystem_remove(file_clipboard_source);if(moved){file_clipboard_valid=false;file_clipboard_cut=false;}}
            copy_text(window.status,sizeof(window.status),window.prompt_mode==5u?(moved?"File moved.":"Copied, but source remains."): "File copied.");
            window.prompt_mode=0;window.prompt_length=0;window.prompt[0]='\0';refresh_files(window);return;
        }
        if (window.prompt_mode == 2u) {
            console_write_line("File Manager: folder creation requested.");
        }
        if (!window.prompt_length) {
            copy_text(window.status, sizeof(window.status), "Enter a FAT 8.3 name.");
            window.prompt_mode = 0;
            return;
        }
        char name[13];
        copy_text(name, sizeof(name), window.prompt);
        const u32 mode = window.prompt_mode;
        const bool created = mode == 1u ?
            filesystem_touch(name) : filesystem_make_directory(name);
        window.prompt_mode = 0;
        window.prompt_length = 0;
        window.prompt[0] = '\0';
        if (mode == 2u) {
            console_write_line(created ?
                "File Manager: folder creation succeeded." :
                "File Manager: folder creation failed.");
        }
        if (created) {
            refresh_files(window);
            select_entry_by_name(window, name);
            copy_text(window.status, sizeof(window.status),
                mode == 1u ? "File ready." : "Folder created.");
        } else {
            copy_text(window.status, sizeof(window.status), "Create failed: invalid FAT name.");
        }
    } else if (key >= 32 && key <= 126 && key != '/' &&
               window.prompt_length + 1u < sizeof(window.prompt)) {
        window.prompt[window.prompt_length++] = (char)key;
        window.prompt[window.prompt_length] = '\0';
    }
}

bool close_window(u32 index, bool terminate_user=false) {
    if (index >= window_count) return false;
    if ((windows[index].application == APP_NANO || windows[index].application == APP_ASM) &&
        !editor_gui_request_close()) {
        return false;
    }
    const u32 old_x = windows[index].x;
    const u32 old_y = windows[index].y;
    const u32 old_width = windows[index].width;
    const u32 old_height = windows[index].height;
    if (windows[index].application == APP_NANO || windows[index].application == APP_ASM) editor_gui_close();
    if (windows[index].application == APP_PAINT) paint_app_close();
    if (windows[index].application == APP_PNG) png_viewer_close();
    if (windows[index].application == APP_HTML) html_viewer_close();
    const u32 closed_user_owner =
        windows[index].application == APP_USER ? windows[index].user_owner : 0u;
    if (windows[index].application == APP_USER && windows[index].user_owner &&
        windows[index].user_surface_slot < WINDOW_LIMIT)
        user_surface_used[windows[index].user_surface_slot] = false;
    for (u32 i = index; i + 1u < window_count; ++i) windows[i] = windows[i + 1u];
    --window_count;
    windows[window_count] = {};
    if (!window_count) {
        focused_window = -1;
    } else if (focused_window == (i32)index || focused_window >= (i32)window_count) {
        // Closing a focused GUI window returns keyboard input to the shell only
        // when the shell initiated the close (focus was already -1).
        focused_window = -1;
        for (i32 v = (i32)window_count - 1; v >= 0; --v) {
            if (!windows[(u32)v].minimized) { focused_window = v; break; }
        }
    } else if (focused_window > (i32)index) {
        --focused_window;
    }
    if (focused_window >= 0 && (u32)focused_window < window_count &&
        windows[(u32)focused_window].minimized) {
        focused_window = -1;
        for (i32 v = (i32)window_count - 1; v >= 0; --v) {
            if (!windows[(u32)v].minimized) { focused_window = v; break; }
        }
    }
    if (dragging_window == (i32)index) dragging_window = -1;
    else if (dragging_window > (i32)index) --dragging_window;
    if (resizing_window == (i32)index) resizing_window = -1;
    else if (resizing_window > (i32)index) --resizing_window;
    console_gui_redraw_region(old_x, old_y, old_width, old_height);
    // A title-bar/desktop close is an application exit, not just a hidden
    // surface. Stop its Ring 3 owner so it cannot keep polling forever.
    if (terminate_user && closed_user_owner)
        (void)process_request_terminate(closed_user_owner);
    return true;
}

void raise_window(u32 index) {
    if (index >= window_count || index + 1u == window_count) {
        focused_window = (i32)index;
        return;
    }
    Window selected = windows[index];
    for (u32 i = index; i + 1u < window_count; ++i) windows[i] = windows[i + 1u];
    windows[window_count - 1u] = selected;
    if (dragging_window == (i32)index) dragging_window = (i32)window_count - 1;
    else if (dragging_window > (i32)index) --dragging_window;
    focused_window = (i32)window_count - 1;
}

void launcher_icon_line(i32 x0,i32 y0,i32 x1,i32 y1,u32 color){
    i32 dx=x1>x0?x1-x0:x0-x1,sx=x0<x1?1:-1;
    i32 dy=-(y1>y0?y1-y0:y0-y1),sy=y0<y1?1:-1,error=dx+dy;
    for(;;){if(x0>=0&&y0>=0)console_gui_fill_rect((u32)x0,(u32)y0,1u,1u,color);
        if(x0==x1&&y0==y1)break;
        const i32 twice=error*2;
        if(twice>=dy){error+=dy;x0+=sx;}
        if(twice<=dx){error+=dx;y0+=sy;}
    }
}

void draw_launcher_icon(u32 kind,u32 x,u32 y) {
    const u32 white=0xF2F8FFu,dark=0x10283Bu,accent=0x7DE0FFu;
    if(kind==0u){
        console_gui_fill_rect(x+4u,y+14u,4u,7u,white);console_gui_fill_rect(x+11u,y+9u,4u,12u,white);
        console_gui_fill_rect(x+18u,y+4u,4u,17u,white);launcher_icon_line(x+3u,y+10u,x+21u,y+2u,accent);
    }else if(kind==1u){
        console_gui_fill_rect(x+5u,y+2u,16u,6u,dark);console_gui_fill_rect(x+5u,y+10u,4u,4u,white);
        console_gui_fill_rect(x+11u,y+10u,4u,4u,white);console_gui_fill_rect(x+17u,y+10u,4u,4u,white);
        console_gui_fill_rect(x+5u,y+16u,4u,4u,white);console_gui_fill_rect(x+11u,y+16u,4u,4u,white);
        console_gui_fill_rect(x+17u,y+16u,4u,4u,accent);
    }else if(kind==2u){
        console_gui_fill_rect(x+3u,y+3u,20u,14u,dark);launcher_icon_line(x+5u,y+14u,x+10u,y+9u,accent);
        launcher_icon_line(x+10u,y+9u,x+14u,y+12u,accent);launcher_icon_line(x+14u,y+12u,x+20u,y+6u,accent);
        console_gui_fill_rect(x+10u,y+18u,7u,2u,white);
    }else if(kind==3u){
        console_gui_fill_rect(x+2u,y+7u,22u,14u,white);console_gui_fill_rect(x+3u,y+4u,9u,4u,accent);
        console_gui_fill_rect(x+4u,y+10u,18u,2u,0xC6DCECu);
    }else if(kind==4u){
        console_gui_fill_rect(x+5u,y+2u,16u,20u,white);console_gui_fill_rect(x+8u,y+7u,10u,2u,accent);
        console_gui_fill_rect(x+8u,y+12u,10u,1u,0x7897ADu);console_gui_fill_rect(x+8u,y+16u,8u,1u,0x7897ADu);
    }else if(kind==5u){
        console_gui_fill_rect(x+3u,y+3u,19u,18u,white);
        console_gui_fill_rect(x+7u,y+6u,5u,5u,0xE85D75u);console_gui_fill_rect(x+14u,y+6u,5u,5u,0xF5C45Bu);
        console_gui_fill_rect(x+7u,y+13u,5u,5u,0x58C98Bu);console_gui_fill_rect(x+14u,y+13u,5u,5u,0x6AA8E8u);
    }else if(kind==6u){
        console_gui_fill_rect(x+3u,y+3u,20u,18u,white);launcher_icon_line(x+5u,y+17u,x+11u,y+9u,0x2E9D76u);
        launcher_icon_line(x+11u,y+9u,x+16u,y+15u,0x2E9D76u);launcher_icon_line(x+16u,y+15u,x+20u,y+10u,0x2E9D76u);
        console_gui_fill_rect(x+17u,y+5u,3u,3u,0xF3C65Au);
    }else if(kind==7u){
        launcher_icon_line(x+10u,y+5u,x+5u,y+12u,white);launcher_icon_line(x+5u,y+12u,x+10u,y+19u,white);
        launcher_icon_line(x+14u,y+5u,x+19u,y+12u,accent);launcher_icon_line(x+19u,y+12u,x+14u,y+19u,accent);
        launcher_icon_line(x+13u,y+4u,x+10u,y+20u,white);
    }else if(kind==8u){
        console_gui_fill_rect(x+3u,y+13u,20u,8u,0x234E71u);console_gui_fill_rect(x+8u,y+4u,8u,8u,0xF3C65Au);
        launcher_icon_line(x+3u,y+17u,x+9u,y+11u,white);launcher_icon_line(x+9u,y+11u,x+14u,y+16u,white);
        launcher_icon_line(x+14u,y+16u,x+21u,y+9u,white);
    }else if(kind==9u){
        launcher_icon_line(x+10u,y+5u,x+5u,y+12u,white);launcher_icon_line(x+5u,y+12u,x+10u,y+19u,white);
        launcher_icon_line(x+14u,y+5u,x+19u,y+12u,accent);launcher_icon_line(x+19u,y+12u,x+14u,y+19u,accent);
        launcher_icon_line(x+12u,y+4u,x+12u,y+20u,white);
    }else if(kind==10u){
        console_gui_fill_rect(x+3u,y+8u,20u,11u,white);console_gui_fill_rect(x+6u,y+11u,8u,3u,dark);
        console_gui_fill_rect(x+8u,y+9u,3u,7u,dark);console_gui_fill_rect(x+16u,y+11u,3u,3u,accent);
        console_gui_fill_rect(x+19u,y+14u,2u,2u,0xE85D75u);
    }else if(kind>=11u&&kind<=14u){
        launcher_icon_line(x+12u,y+2u,x+22u,y+8u,white);launcher_icon_line(x+22u,y+8u,x+12u,y+22u,accent);
        launcher_icon_line(x+12u,y+22u,x+2u,y+15u,white);launcher_icon_line(x+2u,y+15u,x+12u,y+2u,accent);
        launcher_icon_line(x+2u,y+15u,x+12u,y+9u,white);launcher_icon_line(x+22u,y+8u,x+12u,y+9u,white);
    }else if(kind==15u){
        launcher_icon_line(x+9u,y+4u,x+4u,y+12u,white);launcher_icon_line(x+4u,y+12u,x+9u,y+20u,white);
        launcher_icon_line(x+15u,y+4u,x+20u,y+12u,accent);launcher_icon_line(x+20u,y+12u,x+15u,y+20u,accent);
    }else if(kind==16u){
        console_gui_fill_rect(x+4u,y+2u,16u,20u,dark);console_gui_fill_rect(x+6u,y+4u,12u,10u,accent);
        console_gui_fill_rect(x+9u,y+17u,6u,2u,white);
    }else if(kind==17u){
        console_gui_fill_rect(x+2u,y+4u,22u,14u,dark);console_gui_fill_rect(x+5u,y+7u,16u,8u,accent);
        console_gui_fill_rect(x+7u,y+20u,12u,2u,white);
    }else if(kind==18u){
        console_gui_fill_rect(x+4u,y+8u,5u,9u,white);launcher_icon_line(x+10u,y+7u,x+17u,y+3u,accent);
        launcher_icon_line(x+10u,y+12u,x+20u,y+12u,accent);launcher_icon_line(x+10u,y+17u,x+17u,y+21u,accent);
    }else if(kind==19u){
        launcher_icon_line(x+2u,y+13u,x+7u,y+13u,white);launcher_icon_line(x+7u,y+13u,x+11u,y+5u,accent);
        launcher_icon_line(x+11u,y+5u,x+16u,y+19u,white);launcher_icon_line(x+16u,y+19u,x+22u,y+9u,accent);
    }else{
        console_gui_fill_rect(x+3u,y+5u,18u,14u,dark);launcher_icon_line(x+4u,y+15u,x+12u,y+8u,white);
        launcher_icon_line(x+12u,y+8u,x+20u,y+15u,accent);console_gui_fill_rect(x+9u,y+19u,7u,2u,white);
    }
}

void draw_app_launcher(const Window& window, u32 x, u32 y, u32 width, u32 height) {
    static const char* names[APP_LAUNCHER_COUNT] = {
        "Task Manager", "Calculator", "System Monitor", "File Manager",
        "Nano Editor", "Paint Studio", "PNG Image Viewer",
        "Assembly Studio", "Wallpaper Settings", "HTML Viewer", "Games",
        "Mesh Studio", "3D Lab", "KIXGL Triangle", "KIXGL Lab",
        "C++ Studio", "KixBoy Emulator", "DOSBox Lite", "Sound Player",
        "WAV Player", "KIXGL DevGames", "C Program Demo", "C++ Program Demo", "Assembly Demo", "KIX BASIC Studio"
    };
    static const char* details[APP_LAUNCHER_COUNT] = {
        "Processes and task control", "Integer and expression calculator",
        "Memory, heap and uptime metrics", "Browse, create and manage files",
        "Edit text documents", "Draw and save bitmap artwork",
        "Open, zoom and apply PNG images", "Write x86 Assembly source code",
        "Choose a built-in or PNG background", "Render a local HTML page", "Pac-Man and Tetris GUI games",
        "3D sculpt, paint and export models", "Interactive 3D model viewer",
        "Software-rendered triangle demo", "KIXGL texture and world lab",
        "Freestanding C++ source editor", "Run a local Game Boy ROM",
        "Run bounded DOS COM and EXE files", "PC speaker sound effects",
        "Play PCM WAV audio files", "Create and preview KGL scenes", "Run the native C sample", "Run the native C++ sample", "Run the x86 Assembly sample", "Edit, save and run KIX BASIC programs"
    };
    static const u32 icon_colors[APP_LAUNCHER_COUNT] = {
        0x287DADu,0x2E9A78u,0x426CA8u,0xB17A34u,0x557CBAu,
        0xA94F82u,0x376A9Au,0x9A6839u,0x6757A8u,0xB45E36u,0x2F9E9Au,
        0x287DADu,0x426CA8u,0x2E9A78u,0x376A9Au,0x557CBAu,
        0xA94F82u,0xB17A34u,0x2F9E9Au,0x426CA8u,0x6757A8u,
        0x2E9A78u,0x557CBAu,0x9A6839u,0x2F9E9Au
    };
    /* Each launcher tile has a small pictogram drawn from primitives, not text initials. */
    draw_text(x, y, "KIX APPLICATIONS", 0x77D4FFu);
    draw_text(x, y + 20u, "Select an application  /  Enter to launch", 0xA9C6DAu);
    u32 rows = height > 105u ? (height - 91u) / 32u : 1u;
    if (rows > APP_LAUNCHER_COUNT) rows = APP_LAUNCHER_COUNT;
    for (u32 row = 0; row < rows; ++row) {
        const u32 index = window.offset + row;
        if (index >= APP_LAUNCHER_COUNT) break;
        const u32 row_y = y + 50u + row * 32u;
        if (index == window.selected) {
            console_gui_fill_rect(x - 4u, row_y - 4u, width - 8u, 28u, 0x173A57u);
            console_gui_fill_rect(x - 4u, row_y - 4u, 3u, 28u, 0x58D8FFu);
        }
        console_gui_fill_rect(x + 2u, row_y - 2u, 26u, 24u, icon_colors[index]);
        draw_launcher_icon(index,x+2u,row_y-2u);
        draw_text(x + 38u, row_y, names[index], 0xE7F4FFu);
        draw_text(x + 208u, row_y, details[index], 0x8CB8D4u);
    }
    if (window.status[0])
        draw_text(x, y + height - 44u, window.status, 0xFFB7A3u);
    draw_text(x, y + height - 24u, "Arrows Select  Enter Launch  1-9 / 0 Quick Launch", 0x8CB8D4u);
}

WindowApplication launcher_application(u32 selected) {
    switch (selected) {
        case 0: return WINDOW_APP_TASK_MANAGER;
        case 1: return WINDOW_APP_CALCULATOR;
        case 2: return WINDOW_APP_SYSTEM_MONITOR;
        case 3: return WINDOW_APP_FILE_MANAGER;
        case 4: return WINDOW_APP_NANO;
        case 5: return WINDOW_APP_PAINT;
        case 6: return WINDOW_APP_PNG_VIEWER;
        case 7: return WINDOW_APP_ASSEMBLY_STUDIO;
        case 8: return WINDOW_APP_WALLPAPER_SETTINGS;
        case 9: return WINDOW_APP_HTML_VIEWER;
        default: return WINDOW_APP_GAMES;
    }
}
bool launch_launcher_app(u32 selected){
 switch(selected){
  case 1u:return program_run("CALC.KX");
  case 3u:return program_run("FILES.KX");
  case 5u:return program_run("PAINT.KX");
  case 11u:return program_run("MODEL3D.KX");
  case 12u:return program_run("CUBE3D.KX");
  case 13u:return program_run("GLTRI.KX");
  case 14u:return program_run("KIXGLAB.KX");
  case 15u:return program_run("CPPEDIT.KX");
  case 16u:return window_open_app(WINDOW_APP_FILE_MANAGER,"GAMEBOY");
  case 17u:return program_run("DOSBOX.KX");
  case 18u:return program_run("SOUND.KX");
  case 19u:return program_run("WAVPLAY.KX");
  case 20u:return program_run("KIXGLDG.KX");
  case 21u:return program_run("HELLO.KX");
  case 22u:return program_run("HELLOCPP.KX");
  case 23u:return program_run("HELLOASM.KX");
  case 24u:
   if(!filesystem_write_file("BASPATH.TXT","DEMO.BAS",8u))return false;
   return program_run("BASICST.KX");
  default:return selected<11u&&window_open_app(launcher_application(selected),"");
 }
}

int launcher_digit_value(int key) {
    if (key >= '1' && key <= '9') return key - '0';
    if (key == '0' || key == 0x00E0) return 0;
    // French AZERTY number-row symbols when Shift is not held.
    switch (key) {
        case '&': return 1;
        case 0x00E9: return 2;
        case '"': return 3;
        case '\'': return 4;
        case '(': return 5;
        case '-': return 6;
        case 0x00E8: return 7;
        case '_': return 8;
        case 0x00E7: return 9;
        default: return -1;
    }
}

bool launcher_launch_key(Window& window, u32 selected) {
    const bool started = selected == 10u
        ? window_open_app(WINDOW_APP_GAMES, "")
        : (selected < APP_LAUNCHER_COUNT && launch_launcher_app(selected));
    if (!started) {
        copy_text(window.status, sizeof(window.status),
            "Launch failed. Check the app image and FAT32 volume.");
        window_render_all();
    } else {
        window.status[0] = '\0';
    }
    // Always consume launcher input, including failed launches.
    return true;
}


const u32 WALLPAPER_PRESET_COUNT = 12u;
const u32 WALLPAPER_IMAGE_COUNT = 4u;
const u32 WALLPAPER_CHOICE_COUNT = WALLPAPER_PRESET_COUNT + WALLPAPER_IMAGE_COUNT;

void draw_wallpaper_settings(const Window& window, u32 x, u32 y, u32 width, u32 height) {
    static const char* names[WALLPAPER_CHOICE_COUNT] = {
        "Classic Blue", "Starfield", "Sunset Mountains", "Forest", "Cyber Grid",
        "Deep Ocean", "Aurora", "Desert Dunes", "Graphite", "Matrix Green",
        "Ember Glow", "Arctic Ice", "KIX Nebula", "KIX Mountain Dawn",
        "KIX Forest Valley", "KIX Circuit"
    };
    static const u32 colors[WALLPAPER_CHOICE_COUNT] = {
        0x0B315Au, 0x080F2Du, 0xA64D55u, 0x124A37u, 0x35145Au,
        0x063C5Au, 0x174D55u, 0x9A5936u, 0x293448u, 0x075020u,
        0x7B251Cu, 0x386A92u, 0x38236Fu, 0xD16D4Fu, 0x17533Bu, 0x145B78u
    };
    draw_text(x, y, "DESKTOP BACKGROUND", 0x77D4FFu);
    draw_text(x, y + 19u, console_gui_wallpaper_has_image() ?
        "Custom PNG wallpaper is active." : "12 procedural themes + 4 bundled PNGs", 0xA9C6DAu);
    u32 visible = height > 88u ? (height - 84u) / 30u : 1u;
    if (visible > WALLPAPER_CHOICE_COUNT) visible = WALLPAPER_CHOICE_COUNT;
    for (u32 row = 0; row < visible; ++row) {
        const u32 index = window.offset + row;
        if (index >= WALLPAPER_CHOICE_COUNT) break;
        const u32 row_y = y + 48u + row * 30u;
        if (window.selected == index) {
            console_gui_fill_rect(x - 4u, row_y - 3u, width - 8u, 26u, 0x173A57u);
            console_gui_fill_rect(x - 4u, row_y - 3u, 3u, 26u, 0x58D8FFu);
        }
        console_gui_fill_rect(x + 5u, row_y, 68u, 19u, colors[index]);
        console_gui_fill_rect(x + 5u, row_y + 16u, 68u, 3u, 0x58D8FFu);
        draw_text(x + 88u, row_y + 2u, names[index], 0xE7F4FFu);
        if (index < WALLPAPER_PRESET_COUNT &&
            console_gui_wallpaper_theme() == index && !console_gui_wallpaper_has_image())
            draw_text(x + 310u, row_y + 2u, "ACTIVE", 0x8BE0A8u);
    }
    draw_text(x, y + height - 24u, "Up/Down Select  Enter Preview/Apply  1-9 Quick Select", 0x8CB8D4u);
}

void apply_wallpaper_theme(Window& window, u32 theme) {
    if (theme >= WALLPAPER_PRESET_COUNT) return;
    console_gui_set_wallpaper_theme(theme);
    copy_text(window.status, sizeof(window.status),
        "Wallpaper changed for this session; it resets on reboot.");
}

void apply_wallpaper_choice(Window& window, u32 choice) {
    static const char* images[WALLPAPER_IMAGE_COUNT] = {
        "NEBULA.PNG", "DAWN.PNG", "FOREST.PNG", "CIRCUIT.PNG"
    };
    if (choice < WALLPAPER_PRESET_COUNT) {
        apply_wallpaper_theme(window, choice);
        return;
    }
    const u32 image_index = choice - WALLPAPER_PRESET_COUNT;
    if (image_index >= WALLPAPER_IMAGE_COUNT) return;
    if (window_open_app(WINDOW_APP_PNG_VIEWER, images[image_index])) {
        copy_text(window.status, sizeof(window.status),
            "Preview opened. Press W in PNG Viewer to set wallpaper.");
    } else {
        copy_text(window.status, sizeof(window.status),
            "Wallpaper image could not be opened. Check FAT32 mount.");
    }
}

bool filename_is_assembly(const char* name) {
    if (!name) return false;
    u32 length = 0;
    while (name[length]) ++length;
    if (length >= 4u && name[length - 4u] == '.' &&
        ascii_upper(name[length - 3u]) == 'A' &&
        ascii_upper(name[length - 2u]) == 'S' &&
        ascii_upper(name[length - 1u]) == 'M') return true;
    return length >= 2u && name[length - 2u] == '.' &&
        ascii_upper(name[length - 1u]) == 'S';
}

bool filename_is_png(const char* name) {
    if (!name) return false;
    u32 length = 0;
    while (name[length]) ++length;
    if (length < 4u || name[length - 4u] != '.') return false;
    return ascii_upper(name[length - 3u]) == 'P' &&
        ascii_upper(name[length - 2u]) == 'N' &&
        ascii_upper(name[length - 1u]) == 'G';
}

bool filename_is_gameboy(const char* name) {
    if (!name) return false;
    u32 length = 0;
    while (name[length]) ++length;
    return length >= 4u && name[length - 3u] == '.' &&
        ascii_upper(name[length - 2u]) == 'G' &&
        ascii_upper(name[length - 1u]) == 'B';
}

bool filename_is_gba(const char* name) {
    if (!name) return false;
    u32 length = 0;
    while (name[length]) ++length;
    return length >= 5u && name[length - 4u] == '.' &&
        ascii_upper(name[length - 3u]) == 'G' &&
        ascii_upper(name[length - 2u]) == 'B' &&
        ascii_upper(name[length - 1u]) == 'A';
}

bool filename_is_html(const char* name) {
    if (!name) return false;
    u32 length = 0;
    while (name[length]) ++length;
    if (length >= 4u && name[length - 4u] == '.') {
        const char a = ascii_upper(name[length - 3u]);
        const char b = ascii_upper(name[length - 2u]);
        const char c = ascii_upper(name[length - 1u]);
        if (a == 'H' && b == 'T' && c == 'M') return true;
    }
    return length >= 5u && name[length - 5u] == '.' &&
        ascii_upper(name[length - 4u]) == 'H' &&
        ascii_upper(name[length - 3u]) == 'T' &&
        ascii_upper(name[length - 2u]) == 'M' &&
        ascii_upper(name[length - 1u]) == 'L';
}

void draw_task_manager(const Window& window, u32 x, u32 y, u32 width, u32 height) {
    draw_text(x, y, "RUNNING PROCESSES", 0x77D4FFu);
    draw_text(x, y + 20u, "PID       STATE       PROGRAM", 0x83AFC9u);
    const u32 count = process_count();
    draw_text(x + width - 115u, y, "Total:", 0x83AFC9u);
    draw_number(x + width - 62u, y, count, 0xF0F8FFu);

    for (u32 row = 0; row < 7u; ++row) {
        const u32 index = window.offset + row;
        const u32 row_y = y + 42u + row * 22u;
        ProcessInfo info = {};
        if (!process_get_info(index, &info)) break;
        if (window.selected == index) {
            console_gui_fill_rect(x - 4u, row_y - 3u, width - 4u, 19u, 0x173A57u);
        }
        draw_number(x, row_y, info.pid, 0xE7F4FFu);
        const char* state = info.state == 1u ? "READY" :
            info.state == 2u ? "RUNNING" :
            info.state == 3u ? "BLOCKED" : "EXITED";
        draw_text(x + 78u, row_y, state, info.state == 2u ? 0x8BE0A8u : 0xA8C6D8u);
        draw_text(x + 170u, row_y, info.name, 0xD6EAF8u);
    }
    if (window.status[0]) draw_text(x, y + height - 46u, window.status, 0xFFD27Au);
    draw_text(x, y + height - 26u, "Up/Down Select   K Stop   R Refresh   Esc Terminal", 0x8CB8D4u);
}

void draw_calculator(const Window& window, u32 x, u32 y, u32 width, u32 height) {
    draw_text(x, y, "INTEGER EXPRESSION  (+ - * / %)", 0x77D4FFu);
    console_gui_fill_rect(x - 3u, y + 26u, width - 2u, 39u, 0x102B43u);
    draw_text(x + 7u, y + 38u, window.input_length ? window.input : "_", 0xF1FAFFu);
    draw_text(x, y + 82u, window.result, 0x9CE6B4u);
    draw_text(x, y + 125u, "Examples: 12+4*3   (80-20)/5", 0xA5C4D8u);
    draw_text(x, y + height - 23u, "Type + - * / ( )   Enter =   C Clear   Esc Terminal", 0x8CB8D4u);
}

void draw_system_monitor(const Window& window, u32 x, u32 y, u32 width, u32 height) {
    const u32 total = memory_total_pages();
    const u32 free_pages = memory_free_pages();
    const u32 used = memory_used_pages();
    const u32 heap_reserved = memory_heap_reserved_bytes();
    const u32 heap_used = memory_heap_used_bytes();
    const u32 uptime = service_uptime_seconds();
    const u32 processes = process_count();
    const u32 percent = total ? (used * 100u) / total : 0u;
    const u32 heap_percent = heap_reserved ? (heap_used * 100u) / heap_reserved : 0u;

    draw_text(x, y, "MEMORY", 0x77D4FFu);
    draw_text(x, y + 24u, "Physical pages used", 0xA9C6DAu);
    draw_number(x + width - 90u, y + 24u, percent, 0xF0F8FFu);
    draw_text(x + width - 64u, y + 24u, "%", 0xF0F8FFu);
    draw_bar(x, y + 45u, width - 10u, percent, 0x41BDEB);

    draw_text(x, y + 70u, "Total pages:", 0xA9C6DAu);
    draw_number(x + 112u, y + 70u, total, 0xF0F8FFu);
    draw_text(x + 220u, y + 70u, "Free:", 0xA9C6DAu);
    draw_number(x + 265u, y + 70u, free_pages, 0x9CE6B4u);
    draw_text(x, y + 91u, "Used:", 0xA9C6DAu);
    draw_number(x + 52u, y + 91u, used, 0xF0F8FFu);
    draw_text(x + 150u, y + 91u, "RAM MiB:", 0xA9C6DAu);
    draw_number(x + 230u, y + 91u, total / 256u, 0xF0F8FFu);

    draw_text(x, y + 132u, "KERNEL HEAP", 0x77D4FFu);
    draw_bar(x, y + 155u, width - 10u, heap_percent, 0x7BCB9Fu);
    draw_text(x, y + 174u, "Used bytes:", 0xA9C6DAu);
    draw_number(x + 100u, y + 174u, heap_used, 0xF0F8FFu);
    draw_text(x + 220u, y + 174u, "Reserved:", 0xA9C6DAu);
    draw_number(x + 292u, y + 174u, heap_reserved, 0xF0F8FFu);

    draw_text(x, y + 213u, "SYSTEM", 0x77D4FFu);
    draw_text(x, y + 237u, "Uptime seconds:", 0xA9C6DAu);
    draw_number(x + 135u, y + 237u, uptime, 0xF0F8FFu);
    draw_text(x + 220u, y + 237u, "Processes:", 0xA9C6DAu);
    draw_number(x + 305u, y + 237u, processes, 0xF0F8FFu);
    if (window.status[0]) draw_text(x, y + height - 46u, window.status, 0xFFD27Au);
    draw_text(x, y + height - 23u, "R Refresh metrics   |   Offline   |   Esc Terminal", 0x8CB8D4u);
}

void draw_file_manager(const Window& window, u32 x, u32 y, u32 width, u32 height) {
    draw_text(x, y, "LOCATION", 0x77D4FFu);
    draw_text(x + 82u, y, filesystem_current_path(), 0xF0F8FFu);
    draw_text(x, y + 19u, "VOLUME", 0x77D4FFu);
    draw_text(x + 58u, y + 19u, filesystem_device_name(), 0xA9C6DAu);
    draw_text(x, y + 43u, "TYPE / NAME", 0x83AFC9u);
    draw_text(x + width - 95u, y + 43u, "SIZE", 0x83AFC9u);

    u32 visible_rows = height > 150u ? 1u + (height - 150u) / 22u : 0u;
    if (visible_rows > FILE_VIEW_ROWS) visible_rows = FILE_VIEW_ROWS;
    for (u32 row = 0; row < visible_rows; ++row) {
        const u32 index = window.offset + row;
        if (index >= window.entry_count) break;
        const u32 row_y = y + 66u + row * 22u;
        const FilesystemEntry& entry = window.entries[index];
        if (window.selected == index) {
            console_gui_fill_rect(x - 4u, row_y - 3u, width - 4u, 19u, 0x173A57u);
        }
        draw_text(x, row_y, entry.is_directory ? "[DIR]" : "FILE",
            entry.is_directory ? 0x8BE0A8u : 0xA8C6D8u);
        draw_text(x + 52u, row_y, entry.name, 0xE1F1FBu);
        if (!entry.is_directory) draw_number(x + width - 90u, row_y, entry.size, 0x9BBBD0u);
    }
    if (!window.entry_count) draw_text(x, y + 72u, "This directory is empty.", 0xA9C6DAu);
    if (window.status[0]) draw_text(x, y + height - 48u, window.status, 0xFFD27Au);
    if (window.prompt_mode == 1u) {
        console_gui_fill_rect(x, y + height - 72u, width - 4u, 19u, 0x173A57u);
        draw_text(x + 5u, y + height - 68u, "NEW FILE:", 0x77D4FFu);
        draw_text(x + 84u, y + height - 68u, window.prompt, 0xF0F8FFu);
    } else if (window.prompt_mode == 2u) {
        console_gui_fill_rect(x, y + height - 72u, width - 4u, 19u, 0x173A57u);
        draw_text(x + 5u, y + height - 68u, "NEW FOLDER:", 0x77D4FFu);
        draw_text(x + 100u, y + height - 68u, window.prompt, 0xF0F8FFu);
    } else if (window.prompt_mode == 3u) {
        console_gui_fill_rect(x, y + height - 72u, width - 4u, 19u, 0x512D3Bu);
        draw_text(x + 5u, y + height - 68u, "DELETE:", 0xFFD27Au);
        draw_text(x + 68u, y + height - 68u, window.pending_name, 0xF0F8FFu);
        draw_text(x + 180u, y + height - 68u, "Y / N", 0xFFD27Au);
    } else if (window.prompt_mode == 4u || window.prompt_mode == 5u) {
        console_gui_fill_rect(x, y + height - 72u, width - 4u, 19u, 0x173A57u);
        draw_text(x + 5u, y + height - 68u, window.prompt_mode == 4u ? "COPY AS:" : "MOVE AS:", 0x77D4FFu);
        draw_text(x + 84u, y + height - 68u, window.prompt, 0xF0F8FFu);
    } else if (window.gameboy_pick) {
        draw_text(x, y + height - 25u,
            "Select a .GB ROM  /  Enter Play  /  Esc Cancel  /  .GBA is not supported", 0x8CB8D4u);
    } else {
        draw_text(x, y + height - 25u,
            "N New  M Folder  C Copy  X Cut  V Paste  D Delete  Enter Open", 0x8CB8D4u);
    }
}

void init_pacman(Window& w) {
    static const char* maze[13] = {
        "###################", "#........#........#", "#.###.##.#.##.###.#",
        "#o...............o#", "#.###.#.###.#.###.#", "#.....#...#...#...#",
        "#####.#.#.#.#.#####", "#.....#...#...#...#", "#.###.#.###.#.###.#",
        "#o...............o#", "#.###.##.#.##.###.#", "#........#........#",
        "###################"
    };
    w.game_score=0; w.game_paused=false; w.game_over=false; w.game_won=false;
    w.game_lines=3; w.game_rng=0x4B495853u; w.game_x=1; w.game_y=1; w.game_ghost_x[0]=17; w.game_ghost_y[0]=1;
    w.game_ghost_x[1]=9; w.game_ghost_y[1]=9;
    for(u32 y=0;y<13u;++y) for(u32 x=0;x<19u;++x) {
        const char c=maze[y][x];
        w.game_maze[y*19u+x]=c=='#'?1u:(c=='o'?3u:(c=='.'?2u:0u));
    }
    w.game_maze[20]=0u;
}
bool pac_open(const Window& w,i32 x,i32 y) {
    return x>=0&&x<19&&y>=0&&y<13&&w.game_maze[(u32)y*19u+(u32)x]!=1u;
}
void pac_reset(Window& w) {
    w.game_x=1;w.game_y=1;w.game_ghost_x[0]=17;w.game_ghost_y[0]=1;
    w.game_ghost_x[1]=9;w.game_ghost_y[1]=9;
}
void pac_move_ghost(Window& w,u32 ghost) {
    static const i32 dx[4]={1,-1,0,0},dy[4]={0,0,1,-1};
    const i32 gx=w.game_ghost_x[ghost],gy=w.game_ghost_y[ghost];
    i32 bx=gx,by=gy,best=0x7FFFFFFF;
    for(u32 i=0;i<4u;++i) {
        const i32 nx=gx+dx[i],ny=gy+dy[i];
        if(!pac_open(w,nx,ny))continue;
        const i32 d=(nx>w.game_x?nx-w.game_x:w.game_x-nx)+(ny>w.game_y?ny-w.game_y:w.game_y-ny);
        if(d<best){best=d;bx=nx;by=ny;}
    }
    w.game_ghost_x[ghost]=bx;w.game_ghost_y[ghost]=by;
}
void pac_key(Window& w,int key) {
    if(key=='r'||key=='R'){init_pacman(w);return;}
    if(key=='p'||key=='P'||key=='\n'){w.game_paused=!w.game_paused;return;}
    if(w.game_paused||w.game_over||w.game_won)return;
    i32 dx=0,dy=0;
    if(key==KEY_LEFT)dx=-1;else if(key==KEY_RIGHT)dx=1;else if(key==KEY_UP)dy=-1;else if(key==KEY_DOWN)dy=1;else return;
    const i32 nx=w.game_x+dx,ny=w.game_y+dy;
    if(pac_open(w,nx,ny)){
        w.game_x=nx;w.game_y=ny;const u32 p=(u32)ny*19u+(u32)nx;
        if(w.game_maze[p]==2u){w.game_score+=10u;w.game_maze[p]=0;}
        else if(w.game_maze[p]==3u){w.game_score+=50u;w.game_maze[p]=0;}
    }
    pac_move_ghost(w,0);pac_move_ghost(w,1);
    for(u32 i=0;i<2u;++i)if(w.game_x==w.game_ghost_x[i]&&w.game_y==w.game_ghost_y[i]){
        if(w.game_lines)--w.game_lines;
        if(!w.game_lines)w.game_over=true;else pac_reset(w);
        break;
    }
    bool dots=false;for(u32 i=0;i<247u;++i)if(w.game_maze[i]==2u||w.game_maze[i]==3u)dots=true;
    if(!dots)w.game_won=true;
}
void draw_pacman(const Window& w,u32 x,u32 y,u32 width,u32 height) {
    draw_text(x,y,"PAC-MAN  Arrows: move   P: pause   R: restart",0x77D4FFu);
    draw_text(x,y+18u,"SCORE",0x9BBBD0u);draw_number(x+52u,y+18u,w.game_score,0xF6D85Au);
    draw_text(x+145u,y+18u,"LIVES",0x9BBBD0u);draw_number(x+200u,y+18u,w.game_lines,0xFF9D9Du);
    u32 tile=(width-12u)/19u;const u32 byh=(height>70u?(height-70u)/13u:8u);
    if(tile>byh)tile=byh;if(tile>22u)tile=22u;if(tile<8u)tile=8u;
    const u32 bw=tile*19u,bh=tile*13u,bx=x+(width>bw?(width-bw)/2u:0u),by=y+44u;
    console_gui_fill_rect(bx-3u,by-3u,bw+6u,bh+6u,0x060D20u);
    for(u32 cy=0;cy<13u;++cy)for(u32 cx=0;cx<19u;++cx){
        const u8 c=w.game_maze[cy*19u+cx];const u32 px=bx+cx*tile,py=by+cy*tile;
        if(c==1u)console_gui_fill_rect(px,py,tile-1u,tile-1u,0x184A91u);
        else {console_gui_fill_rect(px,py,tile-1u,tile-1u,0x090F20u);
            if(c==2u)console_gui_fill_rect(px+tile/2u-2u,py+tile/2u-2u,4u,4u,0xF1E6B7u);
            if(c==3u)console_gui_fill_rect(px+tile/2u-3u,py+tile/2u-3u,7u,7u,0xF8C8FFu);}
    }
    const u32 ps=tile>8u?tile-6u:tile-2u;
    console_gui_fill_rect(bx+(u32)w.game_x*tile+(tile-ps)/2u,by+(u32)w.game_y*tile+(tile-ps)/2u,ps,ps,0xFFD84Au);
    for(u32 i=0;i<2u;++i)console_gui_fill_rect(bx+(u32)w.game_ghost_x[i]*tile+3u,by+(u32)w.game_ghost_y[i]*tile+3u,tile-6u,tile-6u,i?0xE56FB0u:0xF16A58u);
    if(w.game_paused)draw_text(bx,by+bh+8u,"PAUSED - press P to continue",0xFFD27Au);
    else if(w.game_over)draw_text(bx,by+bh+8u,"GAME OVER - press R",0xFF8585u);
    else if(w.game_won)draw_text(bx,by+bh+8u,"MAZE CLEARED - press R",0x8BE0A8u);
}
static const u8 TETRIS[7][16]={
 {0,0,0,0,1,1,1,1,0,0,0,0,0,0,0,0},{0,1,1,0,0,1,1,0,0,0,0,0,0,0,0,0},
 {0,1,0,0,1,1,1,0,0,0,0,0,0,0,0,0},{0,1,1,0,1,1,0,0,0,0,0,0,0,0,0,0},
 {1,1,0,0,0,1,1,0,0,0,0,0,0,0,0,0},{1,0,0,0,1,1,1,0,0,0,0,0,0,0,0,0},
 {0,0,1,0,1,1,1,0,0,0,0,0,0,0,0,0}
};
bool tet_cell(u32 piece,u32 rot,i32 x,i32 y){
 for(i32 sy=0;sy<4;++sy)for(i32 sx=0;sx<4;++sx)if(TETRIS[piece%7u][sy*4+sx]){
  i32 rx=sx,ry=sy;for(u32 r=0;r<(rot&3u);++r){i32 t=rx;rx=3-ry;ry=t;}
  if(rx==x&&ry==y)return true;
 }return false;
}
bool tet_fits(const Window& w,i32 px,i32 py,u32 piece,u32 rot){
 for(i32 cy=0;cy<4;++cy)for(i32 cx=0;cx<4;++cx)if(tet_cell(piece,rot,cx,cy)){
  const i32 xx=px+cx,yy=py+cy;if(xx<0||xx>=10||yy>=20)return false;
  if(yy>=0&&w.game_board[(u32)yy*10u+(u32)xx])return false;
 }return true;
}
void tet_spawn(Window& w){
 w.game_rng=w.game_rng*1664525u+1013904223u;w.game_piece=(w.game_rng>>16)%7u;
 w.game_rotation=0;w.game_piece_x=3;w.game_piece_y=0;
 if(!tet_fits(w,w.game_piece_x,w.game_piece_y,w.game_piece,w.game_rotation))w.game_over=true;
}
void init_tetris(Window& w){
 for(u32 i=0;i<200u;++i)w.game_board[i]=0;
 w.game_score=0;w.game_lines=0;w.game_rng=0x4B495853u;w.game_paused=false;w.game_over=false;tet_spawn(w);
}
void tet_lock(Window& w){
 for(i32 y=0;y<4;++y)for(i32 x=0;x<4;++x)if(tet_cell(w.game_piece,w.game_rotation,x,y)){
  const i32 xx=w.game_piece_x+x,yy=w.game_piece_y+y;
  if(xx>=0&&xx<10&&yy>=0&&yy<20)w.game_board[(u32)yy*10u+(u32)xx]=(u8)(w.game_piece+1u);
 }
 u32 cleared=0;
 for(i32 y=19;y>=0;--y){bool full=true;for(u32 x=0;x<10u;++x)if(!w.game_board[(u32)y*10u+x])full=false;
  if(full){++cleared;for(i32 row=y;row>0;--row)for(u32 x=0;x<10u;++x)w.game_board[(u32)row*10u+x]=w.game_board[(u32)(row-1)*10u+x];
   for(u32 x=0;x<10u;++x)w.game_board[x]=0;++y;}
 }
 w.game_lines+=cleared;w.game_score+=cleared==1u?100u:cleared==2u?300u:cleared==3u?500u:cleared>=4u?800u:0u;
 tet_spawn(w);
}
void tet_key(Window& w,int key){
 if(key=='r'||key=='R'){init_tetris(w);return;}
 if(key=='p'||key=='P'||key=='\n'){w.game_paused=!w.game_paused;return;}
 if(w.game_paused||w.game_over)return;
 if(key==KEY_LEFT&&tet_fits(w,w.game_piece_x-1,w.game_piece_y,w.game_piece,w.game_rotation))--w.game_piece_x;
 else if(key==KEY_RIGHT&&tet_fits(w,w.game_piece_x+1,w.game_piece_y,w.game_piece,w.game_rotation))++w.game_piece_x;
 else if(key==KEY_UP){u32 rot=(w.game_rotation+1u)&3u;if(tet_fits(w,w.game_piece_x,w.game_piece_y,w.game_piece,rot))w.game_rotation=rot;}
 else if(key==' '){while(tet_fits(w,w.game_piece_x,w.game_piece_y+1,w.game_piece,w.game_rotation))++w.game_piece_y;tet_lock(w);return;}
 else if(key==KEY_DOWN){if(tet_fits(w,w.game_piece_x,w.game_piece_y+1,w.game_piece,w.game_rotation))++w.game_piece_y;else tet_lock(w);return;}
 else return;
 if(tet_fits(w,w.game_piece_x,w.game_piece_y+1,w.game_piece,w.game_rotation))++w.game_piece_y;else tet_lock(w);
}
void draw_tetris(const Window& w,u32 x,u32 y,u32 width,u32 height){
 draw_text(x,y,"TETRIS  Left/Right move   Up rotate   Down drop   Space hard drop",0x77D4FFu);
 u32 tx=width>150u?(width-145u)/10u:12u,ty=height>45u?(height-45u)/20u:12u;
 u32 tile=tx<ty?tx:ty;if(tile>20u)tile=20u;if(tile<9u)tile=9u;
 const u32 bw=tile*10u,bh=tile*20u,bx=x+(width>bw+130u?(width-bw-130u)/2u:0u),by=y+24u;
 console_gui_fill_rect(bx-3u,by-3u,bw+6u,bh+6u,0xC4D3DEu);
 console_gui_fill_rect(bx,by,bw,bh,0x091321u);
 static const u32 colors[7]={0x45D9E8u,0xF0D34Eu,0xAE72E8u,0x53CE82u,0xE66A70u,0x5E91E8u,0xE99B4Cu};
 for(u32 cy=0;cy<20u;++cy)for(u32 cx=0;cx<10u;++cx){u8 c=w.game_board[cy*10u+cx];if(c)console_gui_fill_rect(bx+cx*tile+1u,by+cy*tile+1u,tile-2u,tile-2u,colors[(c-1u)%7u]);}
 if(!w.game_over&&!w.game_paused)for(i32 cy=0;cy<4;++cy)for(i32 cx=0;cx<4;++cx)if(tet_cell(w.game_piece,w.game_rotation,cx,cy)){
  i32 px=w.game_piece_x+cx,py=w.game_piece_y+cy;if(px>=0&&px<10&&py>=0&&py<20)
   console_gui_fill_rect(bx+(u32)px*tile+1u,by+(u32)py*tile+1u,tile-2u,tile-2u,colors[w.game_piece%7u]);
 }
 const u32 panel=bx+bw+20u;draw_text(panel,by+6u,"SCORE",0x9BBBD0u);draw_number(panel,by+22u,w.game_score,0xF6D85Au);
 draw_text(panel,by+58u,"LINES",0x9BBBD0u);draw_number(panel,by+74u,w.game_lines,0x8BE0A8u);
 draw_text(panel,by+118u,"P: pause",0x77D4FFu);draw_text(panel,by+164u,"R: restart",0x77D4FFu);
 if(w.game_paused)draw_text(panel,by+210u,"PAUSED",0xFFD27Au);if(w.game_over)draw_text(panel,by+210u,"GAME OVER",0xFF8585u);
}
void draw_games_menu(const Window& w,u32 x,u32 y,u32 width,u32 height){
 draw_text(x,y,"KIX GAMES",0x77D4FFu);draw_text(x,y+24u,"Choose a graphical game",0xA9C6DAu);
 const u32 cw=width>80u?(width-26u)/2u:width/2u,cy=y+68u,ch=height>120u?height-116u:100u;
 const u32 left=x+3u,right=left+cw+18u;
 console_gui_fill_rect(left,cy,cw,ch,w.selected==0u?0x183F5Eu:0x10283Du);
 console_gui_fill_rect(right,cy,cw,ch,w.selected==1u?0x183F5Eu:0x10283Du);
 draw_text(left+16u,cy+18u,"PAC-MAN",0xFFD84Au);draw_text(left+16u,cy+48u,"Maze / dots / ghosts",0xC6DCEC);
 draw_text(left+16u,cy+82u,"1  Play Pac-Man",0x8BE0A8u);
 draw_text(right+16u,cy+18u,"TETRIS",0x52D6E8u);draw_text(right+16u,cy+48u,"Blocks / rotation / lines",0xC6DCEC);
 draw_text(right+16u,cy+82u,"2  Play Tetris",0x8BE0A8u);
 draw_text(x,y+height-24u,"Up/Down select   Enter launch   1/2 quick launch",0x8CB8D4u);
}

void draw_window(const Window& window, bool focused) {
    const u32 x = window.x;
    const u32 y = window.y;
    const u32 width = window.width;
    const u32 height = window.height;
    const u32 border = focused ? 0x49B9F0u : 0x315B78u;

    console_gui_fill_rect(x - 3u, y - 3u, width + 6u, height + 6u, 0x020914u);
    console_gui_fill_rect(x, y, width, height, 0x081725u);
    console_gui_fill_rect(x, y, width, 28u, focused ? 0x17496Fu : 0x18364Fu);
    console_gui_fill_rect(x, y, width, 2u, border);
    console_gui_fill_rect(x, y + height - 2u, width, 2u, border);
    console_gui_fill_rect(x, y, 2u, height, border);
    console_gui_fill_rect(x + width - 2u, y, 2u, height, border);
    draw_text(x + 10u, y + 8u, window.title, 0xE5F5FFu);

    const u32 close_x = x + width - 25u;
    const u32 max_x = x + width - 47u;
    const u32 min_x = x + width - 69u;
    console_gui_fill_rect(min_x, y + 5u, 16u, 18u, 0x315D7Au);
    draw_text(min_x + 4u, y + 8u, "_", 0xFFFFFFu);
    console_gui_fill_rect(max_x, y + 5u, 16u, 18u, 0x287B80u);
    draw_text(max_x + 4u, y + 8u, "[]", 0xFFFFFFu);
    console_gui_fill_rect(close_x, y + 5u, 18u, 18u, 0xA83D50u);
    draw_text(close_x + 5u, y + 8u, "X", 0xFFFFFFu);

    const u32 content_x = x + 14u;
    const u32 content_y = y + 41u;
    const u32 content_width = width - 28u;
    const u32 content_height = height - 54u;

    if (window.application == APP_TASK) {
        draw_task_manager(window, content_x, content_y, content_width, content_height);
    } else if (window.application == APP_CALC) {
        draw_calculator(window, content_x, content_y, content_width, content_height);
    } else if (window.application == APP_MONITOR) {
        draw_system_monitor(window, content_x, content_y, content_width, content_height);
    } else if (window.application == APP_FILES) {
        draw_file_manager(window, content_x, content_y, content_width, content_height);
    } else if (window.application == APP_NANO) {
        editor_gui_draw(content_x, content_y, content_width, content_height);
    } else if (window.application == APP_LAUNCHER) {
        draw_app_launcher(window, content_x, content_y, content_width, content_height);
    } else if (window.application == APP_PAINT) {
        paint_app_draw(content_x, content_y, content_width, content_height);
    } else if (window.application == APP_PNG) {
        png_viewer_draw(content_x, content_y, content_width, content_height);
    } else if (window.application == APP_ASM) {
        editor_gui_draw(content_x, content_y, content_width, content_height);
    } else if (window.application == APP_WALLPAPER) {
        draw_wallpaper_settings(window, content_x, content_y, content_width, content_height);
    } else if (window.application == APP_HTML) {
        html_viewer_draw(content_x, content_y, content_width, content_height, window.offset);
    } else if (window.application == APP_GAMES) {
        draw_games_menu(window, content_x, content_y, content_width, content_height);
    } else if (window.application == APP_PACMAN) {
        draw_pacman(window, content_x, content_y, content_width, content_height);
    } else if (window.application == APP_TETRIS) {
        draw_tetris(window, content_x, content_y, content_width, content_height);
    } else if (window.application == APP_USER) {
        console_gui_fill_rect(content_x, content_y, content_width, content_height, 0x050D18u);
        if (window.user_owner && window.user_surface_slot < WINDOW_LIMIT && user_surface_used[window.user_surface_slot]) {
            const u32 source_w = window.user_surface_width ? window.user_surface_width : 160u;
            const u32 source_h = window.user_surface_height ? window.user_surface_height : 144u;
            u32 out_w = content_width;
            u32 out_h = out_w * source_h / source_w;
            if (out_h > content_height) { out_h = content_height; out_w = out_h * source_w / source_h; }
            const u32 out_x = content_x + (content_width > out_w ? (content_width - out_w) / 2u : 0u);
            const u32 out_y = content_y + (content_height > out_h ? (content_height - out_h) / 2u : 0u);
            console_gui_blit_rgb24_scaled(out_x, out_y, out_w, out_h,
                user_surfaces[window.user_surface_slot], source_w, source_h);
        } else {
            draw_text(content_x + 8u, content_y + 8u, "Ring 3 surface is not initialized.", 0xA9C6DAu);
        }
    }
    console_gui_fill_rect(x + width - 15u, y + height - 4u, 10u, 2u, 0x70BFE8u);
    console_gui_fill_rect(x + width - 9u, y + height - 10u, 2u, 8u, 0x70BFE8u);
    console_gui_fill_rect(x + width - 5u, y + height - 6u, 2u, 4u, 0x70BFE8u);
}

void redraw_rect_union(u32 x1, u32 y1, u32 width1, u32 height1,
                       u32 x2, u32 y2, u32 width2, u32 height2) {
    const u32 screen_width = console_gui_screen_width();
    const u32 screen_height = console_gui_screen_height();
    if (!screen_width || !screen_height) return;
    u32 left = x1 < x2 ? x1 : x2;
    u32 top = y1 < y2 ? y1 : y2;
    const u32 right1 = x1 + width1;
    const u32 right2 = x2 + width2;
    const u32 bottom1 = y1 + height1;
    const u32 bottom2 = y2 + height2;
    u32 right = right1 > right2 ? right1 : right2;
    u32 bottom = bottom1 > bottom2 ? bottom1 : bottom2;
    left = left > 3u ? left - 3u : 0u;
    top = top > 3u ? top - 3u : 0u;
    right = right + 3u < screen_width ? right + 3u : screen_width;
    bottom = bottom + 3u < screen_height ? bottom + 3u : screen_height;
    if (right > left && bottom > top) {
        console_gui_redraw_region(left, top, right - left, bottom - top);
    }
}

void redraw_nano_update(const Window& window) {
    const u32 content_x = window.x + 14u;
    const u32 content_y = window.y + 41u;
    const u32 content_width = window.width - 28u;
    const u32 content_height = window.height - 54u;
    console_gui_begin_window_update(content_x, content_y, content_width, content_height);
    editor_gui_draw_update(content_x, content_y, content_width, content_height);
    console_gui_end_window_update();
}

void redraw_window_region(const Window& window) {
    if (window.minimized) return;
    const u32 x = window.x > 3u ? window.x - 3u : 0u;
    const u32 y = window.y > 3u ? window.y - 3u : 0u;
    console_gui_begin_window_update(x, y, window.width + 6u, window.height + 6u);
    const bool focused = focused_window >= 0 &&
        &window == &windows[(u32)focused_window];
    draw_window(window, focused);
    console_gui_end_window_update();
}

bool point_inside(const Window& window, u32 x, u32 y) {
    if (window.minimized) return false;
    return x >= window.x && y >= window.y &&
        x < window.x + window.width && y < window.y + window.height;
}
}

bool window_launcher_key_self_test() {
    return launcher_digit_value('1') == 1 &&
        launcher_digit_value('9') == 9 &&
        launcher_digit_value('0') == 0 &&
        launcher_digit_value('&') == 1 &&
        launcher_digit_value(0x00E9) == 2 &&
        launcher_digit_value('"') == 3 &&
        launcher_digit_value('\'') == 4 &&
        launcher_digit_value('(') == 5 &&
        launcher_digit_value('-') == 6 &&
        launcher_digit_value(0x00E8) == 7 &&
        launcher_digit_value('_') == 8 &&
        launcher_digit_value(0x00E7) == 9 &&
        launcher_digit_value(0x00E0) == 0 &&
        launcher_digit_value('x') == -1;
}

void window_manager_init() {
    for (u32 i = 0; i < WINDOW_LIMIT; ++i) windows[i] = {};
    window_count = 0;
    focused_window = -1;
    dragging_window = -1;
    resizing_window = -1;
    previous_buttons = 0;
}

bool window_open_app(WindowApplication application, const char* argument) {
    if (!console_gui_available()) {
        console_write_line("GUI apps need a supported framebuffer; VGA text mode is active.");
        return false;
    }
    if (application == APP_PNG || application == APP_HTML ||
        application == APP_WALLPAPER || application == APP_GAMES ||
        application == WINDOW_APP_PACMAN || application == WINDOW_APP_TETRIS) {
        if (!filesystem_ready() && (application == APP_PNG || application == APP_HTML ||
            application == APP_WALLPAPER)) {
            console_write_line("This application needs a mounted FAT32 volume.");
            return false;
        }
        const auto valid_name = [](const char* name, const char* extension) -> bool {
            if (!name || !*name) return false;
            u32 length=0,dot=13u;
            while(name[length]){
                const char ch=name[length];
                if(length>=12u)return false;
                if(ch=='.'){if(dot!=13u)return false;dot=length;}
                else if(!((ch>='A'&&ch<='Z')||(ch>='a'&&ch<='z')||
                          (ch>='0'&&ch<='9')||ch=='_'||ch=='-'))return false;
                ++length;
            }
            if(!length||!dot||dot==13u||length-dot-1u!=3u)return false;
            for(u32 i=0;i<3u;++i){
                char a=name[dot+1u+i],b=extension[i];
                if(a>='a'&&a<='z')a=(char)(a-'a'+'A');
                if(a!=b)return false;
            }
            return true;
        };
        if(application == APP_PNG){
            const char* filename=argument&&*argument?argument:"";
            if(*filename&&!valid_name(filename,"PNG")){
                console_write_line("PNG Viewer: use a root FAT32 .PNG filename (8.3 format).");
                return false;
            }
            u32 length=0;while(filename[length])++length;
            if(!filesystem_write_file("PNGNAME.TXT",filename,length)){
                console_write_line("PNG Viewer: could not store the image selection.");
                return false;
            }
            return program_run("PNGVIEW.KX");
        }
        if(application == APP_HTML){
            const char* filename=argument&&*argument?argument:"HTMLEXP.HTM";
            if(!valid_name(filename,"HTM")){
                console_write_line("HTML Viewer: use a root FAT32 .HTM filename (8.3 format).");
                return false;
            }
            u32 length=0;while(filename[length])++length;
            if(!filesystem_write_file("HTMLNAME.TXT",filename,length)){
                console_write_line("HTML Viewer: could not store the page selection.");
                return false;
            }
            const bool started=program_run("HTMLVIEW.KX");
            if(started)console_write_line("HTML Viewer opened. Up/Down scroll; R reloads; Escape returns to the shell.");
            return started;
        }
        if(application == APP_WALLPAPER)return program_run("WALLPAP.KX");
        return program_run("GAMES.KX");
    }
    if (application == APP_TASK) return program_run("TASKMGR.KX");
    if (application == APP_MONITOR) return program_run("SYSMON.KX");
    if (application == APP_CALC) return program_run("CALC.KX");
    if (application == APP_PAINT) return program_run("PAINT.KX");
    if (application == APP_FILES && !(argument && text_equals(argument, "GAMEBOY")))
        return program_run("FILES.KX");
    if (application == APP_NANO || application == APP_ASM) {
        if (!filesystem_ready()) {
            console_write_line("Editor: mount a FAT32 volume first.");
            return false;
        }
        const char* filename = argument && *argument ? argument :
            (application == APP_ASM ? "UNTITLED.ASM" : "UNTITLED.TXT");
        u32 length = 0, dot = 13u;
        bool valid = true;
        while (filename[length]) {
            const char ch = filename[length];
            if (length >= 12u) { valid = false; break; }
            if (ch == '.') { if (dot != 13u) { valid = false; break; } dot = length; }
            else if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                       (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) {
                valid = false; break;
            }
            ++length;
        }
        const u32 base = dot == 13u ? length : dot;
        const u32 extension = dot == 13u ? 0u : length - dot - 1u;
        if (!valid || !length || !base || base > 8u || extension > 3u ||
            filename[0] == '.' || filename[length - 1u] == '.') {
            console_write_line("Editor: use a root FAT32 8.3 filename.");
            return false;
        }
        if (!filesystem_write_file("NANOPATH.TXT", filename, length)) {
            console_write_line("Editor: could not store the requested filename.");
            return false;
        }
        return program_run("NANO.KX");
    }
    if ((application == WINDOW_APP_FILE_MANAGER || application == WINDOW_APP_PAINT ||
         application == WINDOW_APP_PNG_VIEWER || application == WINDOW_APP_ASSEMBLY_STUDIO ||
         application == APP_HTML) &&
        !filesystem_ready()) {
        console_write_line("This application needs a mounted FAT32 volume.");
        return false;
    }

    const bool requested_editor = application == APP_NANO || application == APP_ASM;
    if (requested_editor || application == APP_PAINT || application == APP_PNG ||
        application == APP_HTML || application == APP_LAUNCHER || application == APP_WALLPAPER ||
        application == APP_GAMES) {
        for (u32 i = 0; i < window_count; ++i) {
            const u32 existing = windows[i].application;
            const bool existing_editor = existing == APP_NANO || existing == APP_ASM;
            if (requested_editor && existing_editor) {
                if (existing == (u32)application) {
                    const Window previous_top = windows[window_count - 1u];
                    raise_window(i);
                    const Window& top = windows[window_count - 1u];
                    redraw_rect_union(previous_top.x, previous_top.y,
                        previous_top.width, previous_top.height,
                        top.x, top.y, top.width, top.height);
                    return true;
                }
                // Nano and Assembly Studio share one editor buffer. Close the current
                // editor before switching modes so the wrong document is never shown.
                if (!close_window(i)) {
                    console_write_line("Editor has unsaved changes; save or confirm close before switching.");
                    return false;
                }
                break;
            }
            if (!requested_editor && existing == (u32)application) {
                const Window previous_top = windows[window_count - 1u];
                windows[i].minimized = false;
                if (application == APP_PNG) (void)png_viewer_open(argument);
                if (application == APP_HTML && !html_viewer_open(argument)) return false;
                if (application == APP_HTML) {
                    copy_text(windows[i].title, sizeof(windows[i].title), "HTML Viewer - ");
                    append_text(windows[i].title, sizeof(windows[i].title), html_viewer_filename());
                    windows[i].offset = 0;
                }
                raise_window(i);
                const Window& top = windows[window_count - 1u];
                redraw_rect_union(previous_top.x, previous_top.y, previous_top.width, previous_top.height,
                    top.x, top.y, top.width, top.height);
                return true;
            }
        }
    }

    if (window_count >= WINDOW_LIMIT) {
        console_write_line("Window Manager: the 8-window limit has been reached.");
        return false;
    }

    if (application == WINDOW_APP_NANO || application == APP_ASM) {
        for (u32 i = 0; i < window_count; ++i) {
            if (windows[i].application == APP_NANO) {
                const Window previous_top = windows[window_count - 1u];
                raise_window(i);
                const Window& top = windows[window_count - 1u];
                redraw_rect_union(previous_top.x, previous_top.y,
                    previous_top.width, previous_top.height,
                    top.x, top.y, top.width, top.height);
                return true;
            }
        }
        const char* filename = argument && *argument ? argument :
            (application == APP_ASM ? "UNTITLED.ASM" : "UNTITLED.TXT");
        const bool opened = application == APP_ASM ?
            editor_gui_open_assembly(filename) : editor_gui_open(filename);
        if (!opened) {
            console_write_line(application == APP_ASM ?
                "Assembly Studio: source file could not be opened." :
                "Nano: file could not be opened or is too large.");
            return false;
        }
    }
    if (application == APP_PAINT && !paint_app_open()) {
        console_write_line("Paint Studio could not initialize its canvas.");
        return false;
    }
    if (application == APP_PNG && !png_viewer_open(argument)) {
        console_write_line("PNG Viewer could not open the requested image.");
        return false;
    }
    if (application == APP_HTML && !html_viewer_open(argument)) {
        console_write_line("HTML Viewer: file could not be read (limit 4095 bytes).");
        return false;
    }

    Window& window = windows[window_count];
    window = {};
    window.used = true;
    window.application = (u32)application;
    window.gameboy_pick = application == WINDOW_APP_FILE_MANAGER &&
        argument && text_equals(argument, "GAMEBOY");
    const u32 screen_width = console_gui_screen_width();
    const u32 screen_height = console_gui_screen_height();
    const bool spacious = application == APP_LAUNCHER ||
        application == APP_PAINT || application == APP_PNG || application == APP_ASM ||
        application == APP_WALLPAPER || application == APP_USER || application == APP_HTML ||
        application == APP_GAMES || application == APP_PACMAN || application == APP_TETRIS;
    window.width = (screen_width * (spacious ? 82u : 68u)) / 100u;
    window.height = (screen_height * (spacious ? 80u : 66u)) / 100u;
    if (window.width > 860u) window.width = 860u;
    if (window.height > 680u) window.height = 680u;
    if (window.width > screen_width) window.width = screen_width;
    if (window.height > screen_height) window.height = screen_height;
    const u32 desktop_height = screen_height > 34u ? screen_height - 34u : screen_height;
    if (window.height > desktop_height) window.height = desktop_height;
    if (window.width < 250u) window.width = screen_width > 24u ? screen_width - 24u : screen_width;
    if (window.height < 190u) window.height = desktop_height > 32u ? desktop_height - 32u : desktop_height;
    const u32 span_x = screen_width > window.width ? screen_width - window.width : 0u;
    const u32 span_y = desktop_height > window.height ? desktop_height - window.height : 0u;
    window.x = span_x ? (span_x / 2u + ((window_count * 23u) % (span_x / 2u + 1u))) : 0u;
    window.y = span_y ? (span_y / 2u + ((window_count * 19u) % (span_y / 2u + 1u))) : 0u;

    if (application == WINDOW_APP_TASK_MANAGER) {
        copy_text(window.title, sizeof(window.title), "Task Manager");
    } else if (application == WINDOW_APP_CALCULATOR) {
        copy_text(window.title, sizeof(window.title), "Calculator");
        copy_text(window.result, sizeof(window.result), "Ready.");
    } else if (application == WINDOW_APP_SYSTEM_MONITOR) {
        copy_text(window.title, sizeof(window.title), "System Monitor");
    } else if (application == WINDOW_APP_FILE_MANAGER) {
        copy_text(window.title, sizeof(window.title),
            window.gameboy_pick ? "Select Game Boy ROM" : "File Manager");
        refresh_files(window);
        if (window.gameboy_pick) {
            copy_text(window.status, sizeof(window.status),
                "Choose a classic Game Boy .GB cartridge.");
            select_entry_by_name(window, "GAMEBOY.GB");
        }
    } else if (application == WINDOW_APP_NANO) {
        copy_text(window.title, sizeof(window.title), "Nano Editor");
        if (argument && *argument) {
            append_text(window.title, sizeof(window.title), " - ");
            append_text(window.title, sizeof(window.title), argument);
        } else {
            append_text(window.title, sizeof(window.title), " - UNTITLED.TXT");
        }
    } else if (application == APP_LAUNCHER) {
        copy_text(window.title, sizeof(window.title), "Applications");
    } else if (application == APP_PAINT) {
        copy_text(window.title, sizeof(window.title), "Paint Studio");
    } else if (application == APP_PNG) {
        copy_text(window.title, sizeof(window.title), "PNG Image Viewer");
        if (png_viewer_filename()[0]) {
            append_text(window.title, sizeof(window.title), " - ");
            append_text(window.title, sizeof(window.title), png_viewer_filename());
        }
    } else if (application == APP_ASM) {
        copy_text(window.title, sizeof(window.title), "Assembly Studio");
        append_text(window.title, sizeof(window.title), " - ");
        append_text(window.title, sizeof(window.title), argument && *argument ? argument : "UNTITLED.ASM");
    } else if (application == APP_WALLPAPER) {
        copy_text(window.title, sizeof(window.title), "Wallpaper Settings");
    } else if (application == APP_HTML) {
        copy_text(window.title, sizeof(window.title), "HTML Viewer - ");
        append_text(window.title, sizeof(window.title), html_viewer_filename());
    } else if (application == APP_GAMES) {
        copy_text(window.title, sizeof(window.title), "Games");
    } else if (application == APP_PACMAN) {
        copy_text(window.title, sizeof(window.title), "Pac-Man"); init_pacman(window);
    } else if (application == APP_TETRIS) {
        copy_text(window.title, sizeof(window.title), "Tetris"); init_tetris(window);
    } else if (application == APP_USER) {
        copy_text(window.title, sizeof(window.title), argument && *argument ? argument : "Ring 3 Application");
    }

    ++window_count;
    focused_window = (i32)window_count - 1;
    redraw_window_region(window);
    return true;
}

 
void window_handle_wheel(i32 delta) {
    if (!delta || focused_window < 0 || (u32)focused_window >= window_count) return;
    Window& window = windows[(u32)focused_window];
    u32 steps = (u32)(delta < 0 ? -delta : delta);
    if (steps > 8u) steps = 8u;
    bool changed = false;
    for (u32 i = 0; i < steps; ++i) {
        if (window.application == APP_LAUNCHER) {
            if (delta > 0 && window.selected) { --window.selected; changed = true; }
            else if (delta < 0 && window.selected + 1u < APP_LAUNCHER_COUNT) { ++window.selected; changed = true; }
        } else if (window.application == APP_FILES) {
            if (delta > 0 && window.selected) { --window.selected; changed = true; }
            else if (delta < 0 && window.selected + 1u < window.entry_count) { ++window.selected; changed = true; }
        } else if (window.application == APP_HTML) {
            const u32 max_scroll = html_viewer_line_count(window.width - 28u);
            if (delta > 0 && window.offset) { --window.offset; changed = true; }
            else if (delta < 0 && window.offset < max_scroll) { ++window.offset; changed = true; }
        } else if (window.application == APP_WALLPAPER) {
            if (delta > 0 && window.selected) { --window.selected; changed = true; }
            else if (delta < 0 && window.selected + 1u < WALLPAPER_CHOICE_COUNT) { ++window.selected; changed = true; }
        } else {
            break;
        }
    }
    if (!changed) return;
    if (window.selected < window.offset) window.offset = window.selected;
    if (window.application == APP_LAUNCHER) {
        const u32 visible = window.height > 150u ? (window.height - 145u) / 32u : 1u;
        if (visible && window.selected >= window.offset + visible)
            window.offset = window.selected - visible + 1u;
    } else if (window.application == APP_FILES) {
        if (window.selected >= window.offset + FILE_VIEW_ROWS)
            window.offset = window.selected - (FILE_VIEW_ROWS - 1u);
    }
    redraw_window_region(window);
}

void window_render_all() {
    if (!console_gui_available()) return;
    const u32 width = console_gui_screen_width();
    const u32 height = console_gui_screen_height();
    console_gui_begin_window_update(0u, 0u, width, height);
    for (u32 i = 0; i < window_count; ++i) {
        if (!windows[i].minimized) draw_window(windows[i], focused_window == (i32)i);
    }
    console_gui_draw_taskbar();
    console_gui_end_window_update();
}

void window_render_region(u32 x, u32 y, u32 width, u32 height) {
    if (!console_gui_available() || !width || !height) return;
    const u32 right = x + width;
    const u32 bottom = y + height;
    for (u32 i = 0; i < window_count; ++i) {
        const Window& window = windows[i];
        if (window.minimized) continue;
        const u32 left_edge = window.x > 3u ? window.x - 3u : 0u;
        const u32 top_edge = window.y > 3u ? window.y - 3u : 0u;
        const u32 right_edge = window.x + window.width + 3u;
        const u32 bottom_edge = window.y + window.height + 3u;
        if (x < right_edge && right > left_edge &&
            y < bottom_edge && bottom > top_edge) {
            draw_window(window, focused_window == (i32)i);
        }
    }
}

bool window_region_covered(u32 x, u32 y, u32 width, u32 height) {
    if (!width || !height) return false;
    const u32 right = x + width;
    const u32 bottom = y + height;
    for (u32 i = 0; i < window_count; ++i) {
        const Window& window = windows[i];
        if (window.minimized) continue;
        const u32 left_edge = window.x > 3u ? window.x - 3u : 0u;
        const u32 top_edge = window.y > 3u ? window.y - 3u : 0u;
        const u32 right_edge = window.x + window.width + 3u;
        const u32 bottom_edge = window.y + window.height + 3u;
        if (x < right_edge && right > left_edge &&
            y < bottom_edge && bottom > top_edge) return true;
    }
    return false;
}

bool window_mouse_update(u32 mouse_x, u32 mouse_y, i32 dx, i32 dy, u8 buttons) {
    last_mouse_x = mouse_x;
    last_mouse_y = mouse_y;
    last_mouse_buttons = buttons;
    (void)dx;
    (void)dy;
    const bool pressed = (buttons & 1u) != 0;
    const bool just_pressed = pressed && (previous_buttons & 1u) == 0;
    const bool was_dragging = dragging_window >= 0 || resizing_window >= 0;

    if (just_pressed) {
        arch_ui_sound(1u);
        for (i32 i = (i32)window_count - 1; i >= 0; --i) {
            Window& window = windows[(u32)i];
            if (window.minimized || !point_inside(window, mouse_x, mouse_y)) continue;
            const Window previous_top = windows[window_count - 1u];
            raise_window((u32)i);
            Window& top = windows[window_count - 1u];
            const u32 close_x = top.x + top.width - 25u;
            const u32 max_x = top.x + top.width - 47u;
            const u32 min_x = top.x + top.width - 69u;
            if (mouse_y < top.y + 28u && mouse_x >= close_x && mouse_x < close_x + 18u) {
                if (!close_window(window_count - 1u, true)) window_render_all();
            } else if (mouse_y < top.y + 28u && mouse_x >= min_x && mouse_x < min_x + 16u) {
                top.minimized = true; dragging_window = resizing_window = -1; focused_window = -1;
                for (i32 v = (i32)window_count - 1; v >= 0; --v)
                    if (!windows[(u32)v].minimized) { focused_window = v; break; }
                window_render_all();
            } else if (mouse_y < top.y + 28u && mouse_x >= max_x && mouse_x < max_x + 16u) {
                const u32 sw = console_gui_screen_width(), sh = console_gui_screen_height();
                if (!top.maximized) {
                    top.restore_x=top.x; top.restore_y=top.y; top.restore_width=top.width; top.restore_height=top.height;
                    top.maximized=true; top.x=0u; top.y=0u; top.width=sw; top.height=sh>34u?sh-34u:sh;
                } else {
                    top.maximized=false; top.x=top.restore_x; top.y=top.restore_y;
                    top.width=top.restore_width; top.height=top.restore_height;
                }
                dragging_window=resizing_window=-1; window_render_all();
            } else {
                redraw_rect_union(previous_top.x, previous_top.y,
                    previous_top.width, previous_top.height,
                    top.x, top.y, top.width, top.height);
                if (mouse_x >= top.x + top.width - 18u &&
                    mouse_y >= top.y + top.height - 18u) {
                    resizing_window = (i32)window_count - 1;
                    resize_origin_x = (i32)mouse_x;
                    resize_origin_y = (i32)mouse_y;
                    resize_start_width = top.width;
                    resize_start_height = top.height;
                } else if (mouse_y < top.y + 28u && mouse_x < top.x + top.width - 73u) {
                    if (top.maximized) {
                        top.maximized = false;
                        top.width = top.restore_width; top.height = top.restore_height;
                        top.x = mouse_x > top.width / 2u ? mouse_x - top.width / 2u : 0u;
                        top.y = mouse_y > 14u ? mouse_y - 14u : 0u;
                        const u32 sw = console_gui_screen_width();
                        const u32 sh = console_gui_screen_height() > 34u ? console_gui_screen_height() - 34u : console_gui_screen_height();
                        if (top.x + top.width > sw) top.x = sw > top.width ? sw - top.width : 0u;
                        if (top.y + top.height > sh) top.y = sh > top.height ? sh - top.height : 0u;
                    }
                    dragging_window = (i32)window_count - 1;
                    drag_offset_x = (i32)mouse_x - (i32)top.x;
                    drag_offset_y = (i32)mouse_y - (i32)top.y;
                } else if (top.application == APP_PAINT) {
                    (void)paint_app_mouse(mouse_x, mouse_y, buttons);
                } else if (top.application == APP_LAUNCHER) {
                    const u32 content_top=top.y+41u;
                    const u32 visible=top.height>150u?(top.height-145u)/32u:1u;
                    if(mouse_x>=top.x+10u&&mouse_x<top.x+top.width-10u&&
                       mouse_y>=content_top+46u&&mouse_y<content_top+46u+visible*32u){
                        const u32 row=(mouse_y-(content_top+46u))/32u;
                        const u32 selected=top.offset+row;
                        if(row<visible&&selected<APP_LAUNCHER_COUNT){
                            top.selected=selected;(void)launcher_launch_key(top,selected);
                        }
                    }
                } else if (top.application == APP_GAMES) {
                    const u32 cx=top.x+14u, cy=top.y+41u;
                    if(mouse_y>=cy+68u&&mouse_y<cy+160u){
                        const u32 split=cx+14u+(top.width-28u-26u)/2u;
                        (void)window_open_app(mouse_x>split?WINDOW_APP_TETRIS:WINDOW_APP_PACMAN,"");
                    }
                } else if (top.application == APP_WALLPAPER) {
                    const u32 content_top = top.y + 41u;
                    const u32 content_left = top.x + 14u;
                    const u32 content_height = top.height > 54u ? top.height - 54u : 0u;
                    const u32 visible_rows = content_height > 88u ? (content_height - 84u) / 30u : 1u;
                    if (mouse_x >= content_left && mouse_x < top.x + top.width - 8u &&
                        mouse_y >= content_top + 48u &&
                        mouse_y < content_top + 48u + visible_rows * 30u) {
                        const u32 row = (mouse_y - (content_top + 48u)) / 30u;
                        const u32 selected = windows[window_count - 1u].offset + row;
                        if (row < visible_rows && selected < WALLPAPER_CHOICE_COUNT) {
                            windows[window_count - 1u].selected = selected;
                            apply_wallpaper_choice(windows[window_count - 1u], selected);
                        }
                        redraw_window_region(windows[window_count - 1u]);
                    }
                }
            }
            previous_buttons = buttons;
            return true;
        }
    }

    if (resizing_window >= 0 && pressed) {
        Window& window = windows[(u32)resizing_window];
        const u32 old_width = window.width;
        const u32 old_height = window.height;
        const i32 delta_x = (i32)mouse_x - resize_origin_x;
        const i32 delta_y = (i32)mouse_y - resize_origin_y;
        const i32 max_width = (i32)console_gui_screen_width() - (i32)window.x;
        const i32 desktop_height = (i32)console_gui_screen_height() - 34;
        const i32 max_height = desktop_height - (i32)window.y;
        i32 next_width = (i32)resize_start_width + delta_x;
        i32 next_height = (i32)resize_start_height + delta_y;
        if (next_width < 250) next_width = 250;
        if (next_height < 180) next_height = 180;
        if (next_width > max_width) next_width = max_width;
        if (next_height > max_height) next_height = max_height;
        window.width = (u32)next_width;
        window.height = (u32)next_height;
        if (window.width != old_width || window.height != old_height)
            redraw_rect_union(window.x, window.y, old_width, old_height,
                window.x, window.y, window.width, window.height);
        previous_buttons = buttons;
        return true;
    }

    if (dragging_window >= 0 && pressed) {
        Window& window = windows[(u32)dragging_window];
        const u32 old_x = window.x;
        const u32 old_y = window.y;
        const u32 old_width = window.width;
        const u32 old_height = window.height;
        i32 next_x = (i32)mouse_x - drag_offset_x;
        i32 next_y = (i32)mouse_y - drag_offset_y;
        const i32 max_x = (i32)console_gui_screen_width() - (i32)window.width;
        const i32 max_y = (i32)console_gui_screen_height() - 34 - (i32)window.height;
        if (next_x < 0) next_x = 0;
        if (next_y < 0) next_y = 0;
        if (next_x > max_x) next_x = max_x > 0 ? max_x : 0;
        if (next_y > max_y) next_y = max_y > 0 ? max_y : 0;
        window.x = (u32)next_x;
        window.y = (u32)next_y;
        if (window.x != old_x || window.y != old_y) {
            redraw_rect_union(old_x, old_y, old_width, old_height,
                window.x, window.y, window.width, window.height);
        }
        previous_buttons = buttons;
        return true;
    }

    if (!pressed && dragging_window >= 0) dragging_window = -1;
    if (!pressed && resizing_window >= 0) resizing_window = -1;
    previous_buttons = buttons;

    if (was_dragging) return true;
    if (focused_window >= 0 && (u32)focused_window < window_count &&
        windows[(u32)focused_window].application == APP_PAINT) {
        const Window& paint_window = windows[(u32)focused_window];
        const bool inside = point_inside(paint_window, mouse_x, mouse_y);
        if (pressed || inside) {
            (void)paint_app_mouse(mouse_x, mouse_y, buttons);
            if (inside) return true;
        } else if (!pressed) {
            (void)paint_app_mouse(mouse_x, mouse_y, 0u);
        }
    }
    for (u32 i = 0; i < window_count; ++i) {
        if (point_inside(windows[i], mouse_x, mouse_y)) return true;
    }
    return false;
}

bool window_handle_key(int key) {
    if (focused_window < 0 || (u32)focused_window >= window_count) return false;
    Window& window = windows[(u32)focused_window];

    if (key == 27) {
        if (window.application == APP_USER) {
            (void)window_user_push_key(window.user_owner, key);
            return true;
        }
        focused_window = -1;
        redraw_window_region(window);
        return true;
    }

    if (window.application == APP_LAUNCHER) {
        if (key == KEY_UP && window.selected) --window.selected;
        else if (key == KEY_DOWN && window.selected + 1u < APP_LAUNCHER_COUNT) ++window.selected;
        else if (key == '\n' || key == '\r')
            return launcher_launch_key(window, window.selected);
        else {
            const int digit = launcher_digit_value(key);
            if (digit >= 1 && digit <= 9)
                return launcher_launch_key(window, (u32)(digit - 1));
            if (digit == 0)
                return launcher_launch_key(window, 10u);
        }
        if (window.selected < window.offset) window.offset = window.selected;
        const u32 visible = window.height > 150u ? (window.height - 145u) / 32u : 1u;
        if (visible && window.selected >= window.offset + visible)
            window.offset = window.selected - visible + 1u;
    } else if (window.application == APP_TASK) {
        if (key == KEY_UP && window.selected) {
            --window.selected;
        } else if (key == KEY_DOWN && window.selected + 1u < process_count()) {
            ++window.selected;
        } else if (key == 'r' || key == 'R') {
            if (window.selected >= process_count()) {
                window.selected = process_count() ? process_count() - 1u : 0u;
            }
            copy_text(window.status, sizeof(window.status), "Process list refreshed.");
        } else if (key == 'k' || key == 'K') {
            ProcessInfo info = {};
            if (process_get_info(window.selected, &info)) {
                if (!process_kill(info.pid)) {
                    copy_text(window.status, sizeof(window.status),
                        "Selected process is active or cannot stop.");
                } else {
                    process_reap();
                    copy_text(window.status, sizeof(window.status),
                        "Process stopped; resources released.");
                    if (window.selected >= process_count() && window.selected) {
                        --window.selected;
                    }
                }
            } else {
                copy_text(window.status, sizeof(window.status), "No process selected.");
            }
        }
        if (window.selected < window.offset) window.offset = window.selected;
        if (window.selected >= window.offset + 7u) window.offset = window.selected - 6u;
    } else if (window.application == APP_CALC) {
        if (key == '\b') {
            if (window.input_length) window.input[--window.input_length] = '\0';
        } else if (key == '\n' || key == '=') {
            calculate(window);
        } else if (key == 'c' || key == 'C') {
            window.input_length = 0;
            window.input[0] = '\0';
            copy_text(window.result, sizeof(window.result), "Cleared.");
        } else if ((key >= '0' && key <= '9') || key == '+' || key == '-' ||
                   key == '*' || key == '/' || key == '%' ||
                   key == '(' || key == ')' || key == ' ') {
            if (window.input_length + 1u < sizeof(window.input)) {
                window.input[window.input_length++] = (char)key;
                window.input[window.input_length] = '\0';
            }
        }
    } else if (window.application == APP_MONITOR) {
        if (key == 'r' || key == 'R') {
            copy_text(window.status, sizeof(window.status), "Live kernel metrics refreshed.");
        }
    } else if (window.application == APP_FILES) {
        if (window.prompt_mode) {
            handle_file_prompt(window, key);
        } else if (key == KEY_UP && window.selected) {
            --window.selected;
        } else if (key == KEY_DOWN && window.selected + 1u < window.entry_count) {
            ++window.selected;
        } else if (key == KEY_HOME) {
            window.selected = 0;
        } else if (key == KEY_END && window.entry_count) {
            window.selected = window.entry_count - 1u;
        } else if (key == 'n' || key == 'N') {
            begin_file_prompt(window, 1u);
        } else if (key == 'm' || key == 'M') {
            begin_file_prompt(window, 2u);
        } else if ((key == 'd' || key == 'D') && window.selected < window.entry_count) {
            begin_file_prompt(window, 3u);
            copy_text(window.pending_name, sizeof(window.pending_name),
                window.entries[window.selected].name);
        } else if ((key == 'c' || key == 'C' || key == 'x' || key == 'X') &&
                   window.selected < window.entry_count && !window.entries[window.selected].is_directory) {
            const FilesystemEntry& selected=window.entries[window.selected];
            u32 size=0;char source[160];u32 bytes=0;
            if(!filesystem_file_size(selected.name,&size)||size>FILE_CLIPBOARD_MAX||
               !make_file_path(filesystem_current_path(),selected.name,source,sizeof(source))||
               !filesystem_read_file(selected.name,(char*)file_clipboard,FILE_CLIPBOARD_MAX+1u,&bytes)||bytes!=size){
                copy_text(window.status,sizeof(window.status),"Copy failed: file too large or unreadable.");
            }else{
                file_clipboard_size=size;file_clipboard_valid=true;file_clipboard_cut=(key=='x'||key=='X');
                copy_text(file_clipboard_source,sizeof(file_clipboard_source),source);
                copy_text(window.status,sizeof(window.status),file_clipboard_cut?"File cut; choose destination and press V.":"File copied; choose destination and press V.");
            }
        } else if ((key == 'v' || key == 'V') && file_clipboard_valid) {
            begin_file_prompt(window,file_clipboard_cut?5u:4u);
        } else if (key == 'r' || key == 'R') {
            refresh_files(window);
            window.status[0] = '\0';
        } else if (key == '\b') {
            if (filesystem_change_directory("..")) {
                window.selected = window.offset = 0;
                refresh_files(window);
            }
        } else if (key == '\n' && window.selected < window.entry_count) {
            FilesystemEntry selected = window.entries[window.selected];
            if (selected.is_directory) {
                if (filesystem_change_directory(selected.name)) {
                    window.selected = window.offset = 0;
                    window.status[0] = '\0';
                    refresh_files(window);
                } else {
                    copy_text(window.status, sizeof(window.status), "Cannot open this directory.");
                }
            } else if (window.gameboy_pick) {
                if (filename_is_gba(selected.name)) {
                    copy_text(window.status, sizeof(window.status),
                        ".GBA needs a separate Game Boy Advance emulator.");
                } else if (!filename_is_gameboy(selected.name)) {
                    copy_text(window.status, sizeof(window.status),
                        "Choose a .GB file, not an ordinary document.");
                } else {
                    u32 name_length = 0;
                    while (selected.name[name_length]) ++name_length;
                    if (!filesystem_write_file("GBROM.TXT", selected.name, name_length)) {
                        copy_text(window.status, sizeof(window.status),
                            "Could not save ROM selection to FAT32.");
                    } else {
                        const u32 closing = (u32)focused_window;
                        (void)close_window(closing);
                        (void)program_run("KIXBOY.KX");
                        return true;
                    }
                }
            } else if (filename_is_png(selected.name)) {
                (void)window_open_app(WINDOW_APP_PNG_VIEWER, selected.name);
            } else if (filename_is_assembly(selected.name)) {
                (void)window_open_app(WINDOW_APP_ASSEMBLY_STUDIO, selected.name);
            } else if (filename_is_html(selected.name)) {
                (void)window_open_app(WINDOW_APP_HTML_VIEWER, selected.name);
            } else {
                (void)window_open_app(WINDOW_APP_NANO, selected.name);
            }
        }
        if (window.selected < window.offset) window.offset = window.selected;
        if (window.selected >= window.offset + FILE_VIEW_ROWS) {
            window.offset = window.selected - (FILE_VIEW_ROWS - 1u);
        }
    } else if (window.application == APP_NANO) {
        editor_gui_key(key);
        if (!editor_gui_is_active()) (void)close_window((u32)focused_window);
        else redraw_nano_update(window);
    } else if (window.application == APP_PAINT) {
        (void)paint_app_key(key, window.x + 14u, window.y + 41u,
            window.width - 28u, window.height - 54u);
    } else if (window.application == APP_PNG) {
        const i32 previous_focus = focused_window;
        (void)png_viewer_key(key);
        if (focused_window == previous_focus) redraw_window_region(window);
    } else if (window.application == APP_ASM) {
        editor_gui_key(key);
        if (!editor_gui_is_active()) (void)close_window((u32)focused_window);
        else redraw_nano_update(window);
    } else if (window.application == APP_GAMES) {
        if (key == KEY_UP && window.selected) --window.selected;
        else if (key == KEY_DOWN && window.selected == 0u) ++window.selected;
        else if (key == '1') (void)window_open_app(WINDOW_APP_PACMAN, "");
        else if (key == '2') (void)window_open_app(WINDOW_APP_TETRIS, "");
        else if (key == '\n') (void)window_open_app(window.selected ? WINDOW_APP_TETRIS : WINDOW_APP_PACMAN, "");
    } else if (window.application == APP_PACMAN) {
        pac_key(window, key);
    } else if (window.application == APP_TETRIS) {
        tet_key(window, key);
    } else if (window.application == APP_USER) {
        (void)window_user_push_key(window.user_owner, key);
    } else if (window.application == APP_HTML) {
        const u32 max_scroll = html_viewer_line_count(window.width - 28u);
        if (key == KEY_UP && window.offset) --window.offset;
        else if (key == KEY_DOWN && window.offset + 1u < max_scroll) ++window.offset;
        else if (key == KEY_PAGE_UP) window.offset = window.offset > 8u ? window.offset - 8u : 0u;
        else if (key == KEY_PAGE_DOWN) window.offset = window.offset + 8u < max_scroll ? window.offset + 8u : max_scroll;
        else if (key == 'r' || key == 'R') { (void)html_viewer_open(html_viewer_filename()); window.offset = 0u; }
    } else if (window.application == APP_WALLPAPER) {
        if (key == KEY_UP && window.selected) --window.selected;
        else if (key == KEY_DOWN && window.selected + 1u < WALLPAPER_CHOICE_COUNT) ++window.selected;
        else if (key >= '1' && key <= '9') window.selected = (u32)(key - '1');
        else if (key == '0') window.selected = 9u;
        const u32 content_height = window.height > 54u ? window.height - 54u : 0u;
        const u32 visible = content_height > 88u ? (content_height - 84u) / 30u : 1u;
        if (window.selected < window.offset) window.offset = window.selected;
        if (visible && window.selected >= window.offset + visible)
            window.offset = window.selected - visible + 1u;
        if (key == '\n' || (key >= '1' && key <= '9'))
            apply_wallpaper_choice(window, window.selected);
    }

    if (focused_window >= 0 && (u32)focused_window < window_count &&
        window.application != APP_NANO && window.application != APP_ASM &&
        window.application != APP_PAINT && window.application != APP_PNG &&
        !window.minimized) {
        redraw_window_region(windows[(u32)focused_window]);
    }
    return true;
}

bool window_close_top() {
    if (!window_count) return false;
    if (focused_window >= 0 && (u32)focused_window < window_count && !windows[(u32)focused_window].minimized)
        return close_window((u32)focused_window, true);
    for (i32 v=(i32)window_count-1; v>=0; --v)
        if (!windows[(u32)v].minimized) return close_window((u32)v, true);
    return false;
}

void window_clear_focus() {
    if (focused_window >= 0 && (u32)focused_window < window_count) {
        focused_window = -1;
        window_render_all();
    }
}

void window_list() {
    if (!window_count) {
        console_write_line("No application windows are open.");
        return;
    }
    console_write_line("OPEN WINDOWS");
    for (u32 i = 0; i < window_count; ++i) {
        console_write(i == (u32)focused_window ? "* " : "  ");
        if (windows[i].minimized) console_write("[minimized] ");
        console_write_line(windows[i].title);
    }
}


void window_taskbar_draw() {
    const u32 screen=console_gui_screen_width(),height=console_gui_screen_height();
    if(screen<=370u||height<34u)return;
    const u32 slots=(screen-350u)/86u,visible=window_count<slots?window_count:slots,start=window_count-visible;
    const u32 y=height-29u;
    for(u32 n=0;n<visible;++n){
        const u32 index=start+n,x=210u+n*86u;const Window& w=windows[index];
        console_gui_fill_rect(x,y,80u,20u,w.minimized?0x172A3Du:(focused_window==(i32)index?0x24658Au:0x18364Fu));
        char label[10];u32 j=0;while(w.title[j]&&j<9u){label[j]=w.title[j];++j;}label[j]=0;
        console_gui_draw_text(x+5u,y+6u,label,w.minimized?0x86A5B9u:0xE1F1FBu);
    }
}
bool window_taskbar_mouse_update(u32 mouse_x,u32 mouse_y,u8 buttons) {
    static u8 old_buttons=0;
    const bool edge=(buttons&1u)!=0&&(old_buttons&1u)==0;old_buttons=buttons;
    const u32 screen=console_gui_screen_width(),height=console_gui_screen_height();
    if(!edge||height<34u||mouse_y<height-34u||mouse_x<210u||screen<=370u)return false;
    const u32 slots=(screen-350u)/86u,visible=window_count<slots?window_count:slots;
    if(!visible)return false;
    const u32 start=window_count-visible,slot=(mouse_x-210u)/86u;
    if(slot>=visible)return false;
    const u32 index=start+slot;windows[index].minimized=false;raise_window(index);window_render_all();return true;
}

u32 window_user_create(u32 owner, const char* title) {
    if (!owner || !title || !*title || !console_gui_available()) return 0;
    for (u32 i = 0; i < window_count; ++i)
        if (windows[i].application == APP_USER && windows[i].user_owner == owner) return owner;
    u32 slot = WINDOW_LIMIT;
    for (u32 i = 0; i < WINDOW_LIMIT; ++i)
        if (!user_surface_used[i]) { slot = i; break; }
    if (slot == WINDOW_LIMIT || !window_open_app(WINDOW_APP_USER_PROCESS, title)) return 0;
    user_surface_used[slot] = true;
    for (u32 i = 0; i < USER_SURFACE_BYTES; ++i) user_surfaces[slot][i] = 0u;
    Window& window = windows[window_count - 1u];
    window.user_owner = owner;
    window.user_surface_slot = slot;
    window.user_surface_width = 160u;
    window.user_surface_height = 144u;
    // window_open_app() focuses the new Ring 3 window. Keep it focused so
    // gui_poll_key() can deliver input only to this window's owning process.
    redraw_window_region(window);
    return owner;
}

bool window_user_blit(u32 owner, const u8* rgb24, u32 width, u32 height) {
    if (!owner || !rgb24 || !width || !height ||
        width > USER_SURFACE_MAX_WIDTH || height > USER_SURFACE_MAX_HEIGHT) return false;
    const u32 bytes = width * height * 3u;
    for (u32 i = 0; i < window_count; ++i) {
        Window& window = windows[i];
        if (window.application != APP_USER || window.user_owner != owner ||
            window.user_surface_slot >= WINDOW_LIMIT || !user_surface_used[window.user_surface_slot]) continue;
        u8* destination = user_surfaces[window.user_surface_slot];
        for (u32 n = 0; n < bytes; ++n) destination[n] = rgb24[n];
        window.user_surface_width = width;
        window.user_surface_height = height;
        redraw_window_region(window);
        return true;
    }
    return false;
}

bool window_user_close(u32 owner) {
    if (!owner) return false;
    for (u32 i = 0; i < window_count; ++i)
        if (windows[i].application == APP_USER && windows[i].user_owner == owner) return close_window(i);
    return false;
}

bool window_user_push_key(u32 owner, int key) {
    if (!owner) return false;
    for (u32 i = 0; i < window_count; ++i) {
        Window& window = windows[i];
        if (window.application != APP_USER || window.user_owner != owner) continue;
        if (window.user_key_count >= 16u) {
            window.user_key_head = (window.user_key_head + 1u) & 15u;
            --window.user_key_count;
        }
        const u32 tail = (window.user_key_head + window.user_key_count) & 15u;
        window.user_keys[tail] = key;
        ++window.user_key_count;
        return true;
    }
    return false;
}

bool window_user_poll_mouse(u32 owner,u32* x,u32* y,u32* buttons) {
    if(!owner||!x||!y||!buttons||!window_user_is_focused(owner))return false;
    for(u32 i=0;i<window_count;++i){
        const Window& window=windows[i];
        if(window.application!=APP_USER||window.user_owner!=owner||window.minimized)continue;
        const u32 content_width=window.width>28u?window.width-28u:0u;
        const u32 content_height=window.height>54u?window.height-54u:0u;
        const u32 source_w=window.user_surface_width?window.user_surface_width:160u;
        const u32 source_h=window.user_surface_height?window.user_surface_height:144u;
        u32 out_width=content_width,out_height=out_width*source_h/source_w;
        if(out_height>content_height){out_height=content_height;out_width=out_height*source_w/source_h;}
        const u32 out_x=window.x+14u+(content_width>out_width?(content_width-out_width)/2u:0u);
        const u32 out_y=window.y+41u+(content_height>out_height?(content_height-out_height)/2u:0u);
        if(out_width&&out_height&&last_mouse_x>=out_x&&last_mouse_y>=out_y&&last_mouse_x<out_x+out_width&&last_mouse_y<out_y+out_height){
            *x=(last_mouse_x-out_x)*source_w/out_width;*y=(last_mouse_y-out_y)*source_h/out_height;
        }else{*x=0xFFFFFFFFu;*y=0xFFFFFFFFu;}
        *buttons=(u32)last_mouse_buttons;return true;
    }
    return false;
}

int window_user_poll_key(u32 owner) {
    if (!owner) return -1;
    for (u32 i = 0; i < window_count; ++i) {
        Window& window = windows[i];
        if (window.application != APP_USER || window.user_owner != owner) continue;
        if (!window.user_key_count) return -1;
        const int key = window.user_keys[window.user_key_head];
        window.user_key_head = (window.user_key_head + 1u) & 15u;
        --window.user_key_count;
        return key;
    }
    return -1;
}

bool window_user_is_focused(u32 owner) {
    if (!owner || focused_window < 0 || (u32)focused_window >= window_count) return false;
    const Window& window = windows[(u32)focused_window];
    return !window.minimized && window.application == APP_USER && window.user_owner == owner;
}
