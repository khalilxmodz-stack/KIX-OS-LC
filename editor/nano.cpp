#include "editor.hpp"
#include "console.hpp"
#include "filesystem.hpp"
#include "keyboard.hpp"

namespace {
    const u32 BUFFER_CAPACITY = 8192u;
    const u32 TEXT_ROWS = 22u;

    char document[BUFFER_CAPACITY];
    char file_name[128];
    u32 document_length = 0;
    u32 cursor = 0;
    u32 top_line = 0;
    u32 left_column = 0;
    bool modified = false;
    char status_message[80];
    bool gui_active = false;
    bool assembly_mode = false;
    bool gui_quit_pending = false;
    bool gui_draw_valid = false;
    bool gui_layout_dirty = false;
    bool gui_drawn_modified = false;
    u32 gui_drawn_cursor_line = 0;
    u32 gui_drawn_top_line = 0;
    u32 gui_drawn_left_column = 0;

    void copy_text(char* destination, u32 capacity, const char* source) {
        if (capacity == 0) {
            return;
        }
        u32 i = 0;
        while (source != 0 && source[i] != '\0' && i + 1u < capacity) {
            destination[i] = source[i];
            ++i;
        }
        destination[i] = '\0';
    }

    u32 line_start(u32 position) {
        while (position > 0 && document[position - 1u] != '\n') {
            --position;
        }
        return position;
    }

    u32 line_end(u32 position) {
        while (position < document_length && document[position] != '\n') {
            ++position;
        }
        return position;
    }

    void cursor_location(u32* line, u32* column) {
        u32 current_line = 0;
        u32 current_column = 0;

        for (u32 i = 0; i < cursor; ++i) {
            if (document[i] == '\n') {
                ++current_line;
                current_column = 0;
            } else {
                ++current_column;
            }
        }

        *line = current_line;
        *column = current_column;
    }

    u32 index_for_line(u32 wanted_line) {
        u32 line = 0;
        u32 index = 0;
        while (index < document_length && line < wanted_line) {
            if (document[index++] == '\n') {
                ++line;
            }
        }
        return index;
    }

    void set_status(const char* message) {
        copy_text(status_message, sizeof(status_message), message);
    }

    bool assembly_word_char(char value) {
        return (value >= 'a' && value <= 'z') ||
            (value >= 'A' && value <= 'Z') ||
            (value >= '0' && value <= '9') || value == '_' || value == '.';
    }

    char assembly_lower(char value) {
        return value >= 'A' && value <= 'Z' ? (char)(value + ('a' - 'A')) : value;
    }

    bool assembly_token_is(u32 start, u32 end, const char* token) {
        u32 i = 0;
        while (token[i] && start + i < end) {
            if (assembly_lower(document[start + i]) != token[i]) return false;
            ++i;
        }
        return token[i] == '\0' && start + i == end;
    }

    u32 assembly_token_color(u32 position) {
        if (!assembly_mode || position >= document_length) return 0xBBD9EBu;
        const u32 start_line = line_start(position);
        const u32 end_line = line_end(start_line);
        for (u32 i = start_line; i < end_line; ++i) {
            if ((document[i] == ';' || document[i] == '#') && position >= i)
                return 0x78C98Du;
        }
        if (!assembly_word_char(document[position])) return 0xBBD9EBu;
        u32 token_start = position;
        u32 token_end = position + 1u;
        while (token_start > start_line && assembly_word_char(document[token_start - 1u]))
            --token_start;
        while (token_end < end_line && assembly_word_char(document[token_end]))
            ++token_end;
        if (token_end < end_line && document[token_end] == ':') return 0xFFD27Au;
        if (document[token_start] == '.') return 0xC5A4FFu;
        if (document[token_start] >= '0' && document[token_start] <= '9') return 0xE6B86Cu;

        static const char* registers[] = {
            "eax","ebx","ecx","edx","esi","edi","esp","ebp",
            "ax","bx","cx","dx","si","di","sp","bp",
            "al","ah","bl","bh","cl","ch","dl","dh",
            "cs","ds","es","ss","fs","gs","eip","eflags"
        };
        static const char* instructions[] = {
            "mov","movzx","movsx","lea","add","adc","sub","sbb",
            "inc","dec","mul","imul","div","idiv","and","or","xor",
            "not","neg","shl","shr","sar","rol","ror","cmp","test",
            "jmp","je","jne","jz","jnz","ja","jae","jb","jbe",
            "jg","jge","jl","jle","call","ret","push","pop",
            "pusha","popa","int","iret","nop","hlt","cli","sti",
            "rep","repe","repne","movsb","stosb","lodsb"
        };
        for (u32 i = 0; i < sizeof(registers) / sizeof(registers[0]); ++i)
            if (assembly_token_is(token_start, token_end, registers[i])) return 0xE7B36Au;
        for (u32 i = 0; i < sizeof(instructions) / sizeof(instructions[0]); ++i)
            if (assembly_token_is(token_start, token_end, instructions[i])) return 0x77DFFFu;
        return 0xBBD9EBu;
    }

    void format_line_number(u32 value, char* output, u32 capacity) {
        char reverse[11];
        u32 count = 0, out = 0;
        do {
            reverse[count++] = (char)('0' + value % 10u);
            value /= 10u;
        } while (value && count < sizeof(reverse));
        while (count && out + 1u < capacity) output[out++] = reverse[--count];
        output[out] = '\0';
    }

    void draw_editor() {
        u32 cursor_line = 0;
        u32 cursor_column = 0;
        cursor_location(&cursor_line, &cursor_column);

        if (cursor_line < top_line) {
            top_line = cursor_line;
        }
        if (cursor_line >= top_line + TEXT_ROWS) {
            top_line = cursor_line - TEXT_ROWS + 1u;
        }

        console_clear();
        console_set_color(0x1Fu);
        console_set_cursor(0, 0);
        console_write(" KIX Nano  |  ");
        console_write(file_name);
        if (modified) {
            console_write(" *");
        }

        console_set_color(0x0Au);
        u32 index = index_for_line(top_line);

        for (u32 row = 0; row < TEXT_ROWS; ++row) {
            console_set_cursor(0, row + 1u);
            u32 column = 0;

            while (index < document_length && document[index] != '\n' && column < 80u) {
                console_put_char(document[index]);
                ++index;
                ++column;
            }

            if (index < document_length && document[index] == '\n') {
                ++index;
            }
        }

        console_set_color(0x70u);
        console_fill_row(23u, ' ');
        console_set_cursor(0, 23u);
        console_write(" ^S Save   ^Q Quit   Arrows Move   Enter New Line ");

        console_set_color(0x0Au);
        console_fill_row(24u, ' ');
        console_set_cursor(0, 24u);
        console_write(status_message);

        u32 screen_y = cursor_line - top_line + 1u;
        u32 screen_x = cursor_column;
        if (screen_y > 22u) {
            screen_y = 22u;
        }
        if (screen_x > 79u) {
            screen_x = 79u;
        }
        console_set_cursor(screen_x, screen_y);
    }

    void insert_character(char value) {
        if (document_length + 1u >= BUFFER_CAPACITY) {
            set_status("File buffer full (8191 bytes maximum).");
            return;
        }

        for (u32 i = document_length; i > cursor; --i) {
            document[i] = document[i - 1u];
        }
        document[cursor++] = value;
        ++document_length;
        modified = true;
        status_message[0] = '\0';
    }

    void insert_newline_with_indent() {
        u32 indent = 0;
        const u32 start = line_start(cursor);
        while (start + indent < cursor && document[start + indent] == ' ') {
            ++indent;
        }
        if (indent > 32u) indent = 32u;
        insert_character('\n');
        for (u32 i = 0; i < indent; ++i) {
            insert_character(' ');
        }
    }

    void remove_character_before_cursor() {
        if (cursor == 0) {
            return;
        }

        for (u32 i = cursor - 1u; i + 1u < document_length; ++i) {
            document[i] = document[i + 1u];
        }
        --cursor;
        --document_length;
        modified = true;
    }

    void remove_character_at_cursor() {
        if (cursor >= document_length) {
            return;
        }

        for (u32 i = cursor; i + 1u < document_length; ++i) {
            document[i] = document[i + 1u];
        }
        --document_length;
        modified = true;
    }

    void move_vertical(bool down) {
        const u32 start = line_start(cursor);
        const u32 column = cursor - start;

        if (down) {
            const u32 end = line_end(cursor);
            if (end >= document_length) {
                return;
            }
            const u32 next_start = end + 1u;
            const u32 next_end = line_end(next_start);
            const u32 available = next_end - next_start;
            cursor = next_start + (column < available ? column : available);
        } else {
            if (start == 0) {
                return;
            }
            const u32 previous_end = start - 1u;
            const u32 previous_start = line_start(previous_end);
            const u32 available = previous_end - previous_start;
            cursor = previous_start + (column < available ? column : available);
        }
    }

    bool save_document() {
        if (!filesystem_write_file(file_name, document, document_length)) {
            set_status("Save failed: check filename, disk and free space.");
            return false;
        }
        modified = false;
        set_status("Saved.");
        return true;
    }
}

void editor_run(const char* filename) {
    if (!filesystem_ready() || filename == 0 || *filename == '\0') {
        console_write_line("nano: FAT32 volume and filename are required.");
        return;
    }

    assembly_mode = false;
    copy_text(file_name, sizeof(file_name), filename);
    document_length = 0;
    cursor = 0;
    top_line = 0;
    left_column = 0;
    modified = false;
    status_message[0] = '\0';

    u32 loaded = 0;
    if (filesystem_read_file(file_name, document, sizeof(document), &loaded)) {
        document_length = loaded;
    } else if (filesystem_file_exists(file_name)) {
        console_write_line("nano: file exists but cannot be loaded (directory, disk error, or larger than 8191 bytes).");
        return;
    } else {
        document[0] = '\0';
    }

    bool quit_pending = false;
    draw_editor();

    for (;;) {
        const int key = keyboard_get_key();

        if (key == 19) {
            if (save_document()) {
                quit_pending = false;
            }
            draw_editor();
            continue;
        }

        if (key == 17) {
            if (modified && !quit_pending) {
                set_status("Unsaved changes. Ctrl-S saves; Ctrl-Q again discards.");
                quit_pending = true;
                draw_editor();
                continue;
            }
            break;
        }

        quit_pending = false;

        if (key == KEY_LEFT) {
            if (cursor > 0) --cursor;
        } else if (key == KEY_RIGHT) {
            if (cursor < document_length) ++cursor;
        } else if (key == KEY_UP) {
            move_vertical(false);
        } else if (key == KEY_DOWN) {
            move_vertical(true);
        } else if (key == KEY_HOME) {
            cursor = line_start(cursor);
        } else if (key == KEY_END) {
            cursor = line_end(cursor);
        } else if (key == KEY_PAGE_UP) {
            for (u32 i = 0; i < TEXT_ROWS; ++i) move_vertical(false);
        } else if (key == KEY_PAGE_DOWN) {
            for (u32 i = 0; i < TEXT_ROWS; ++i) move_vertical(true);
        } else if (key == KEY_DELETE) {
            remove_character_at_cursor();
        } else if (key == '\b') {
            remove_character_before_cursor();
        } else if (key == '\n') {
            insert_character('\n');
        } else if (key >= 32 && key <= 126) {
            insert_character((char)key);
        }

        draw_editor();
    }

    console_set_color(0x0Au);
    console_clear();
    console_write_line("KIX Nano closed.");
}


bool editor_gui_open(const char* filename) {
    if (!filesystem_ready() || filename == 0 || *filename == '\0') {
        return false;
    }

    copy_text(file_name, sizeof(file_name), filename);
    document_length = 0;
    cursor = 0;
    top_line = 0;
    left_column = 0;
    modified = false;
    gui_quit_pending = false;
    status_message[0] = '\0';

    u32 loaded = 0;
    if (filesystem_read_file(file_name, document, sizeof(document), &loaded)) {
        document_length = loaded;
    } else if (filesystem_file_exists(file_name)) {
        return false;
    } else {
        document[0] = '\0';
    }

    gui_draw_valid = false;
    gui_layout_dirty = false;
    gui_drawn_modified = false;
    gui_active = true;
    return true;
}

namespace {
    void editor_gui_draw_row(u32 x, u32 y, u32 width, u32 columns,
                             u32 line_number, u32 cursor_line,
                             u32 top_line, u32 left_column) {
        if (line_number < top_line) return;
        const u32 row = line_number - top_line;
        const u32 line_y = y + 22u + row * 12u;
        const u32 text_offset = assembly_mode ? 50u : 6u;
        console_gui_fill_rect(x + 3u, line_y, width - 6u, 12u,
            (cursor_line == line_number) ? 0x102A43u : 0x081626u);
        if (assembly_mode) {
            char line_text[12];
            format_line_number(line_number + 1u, line_text, sizeof(line_text));
            console_gui_fill_rect(x + 3u, line_y, 42u, 12u, 0x0B1B2Bu);
            console_gui_draw_text(x + 6u, line_y, line_text, 0x6F91AAu);
            console_gui_fill_rect(x + 45u, line_y, 1u, 12u, 0x24425Bu);
        }
        u32 index = index_for_line(line_number);
        u32 skipped = 0;
        while (index < document_length && document[index] != '\n' &&
               skipped < left_column) {
            ++index;
            ++skipped;
        }
        u32 column = 0;
        while (index < document_length && document[index] != '\n' && column < columns) {
            console_gui_draw_char(x + text_offset + column * 8u, line_y,
                document[index], assembly_token_color(index));
            ++index;
            ++column;
        }
    }

    void editor_gui_draw_footer(u32 x, u32 y, u32 width, u32 height) {
        const u32 footer_y = y + height - 27u;
        console_gui_fill_rect(x, footer_y, width, 27u, 0x143A57u);
        console_gui_draw_text(x + 6u, footer_y + 3u,
            assembly_mode ? "Ctrl-S Save  Ctrl-Q Close  | GNU AS Intel | Line numbers" :
                "Ctrl-S Save  Ctrl-Q Close  Tab=4 Spaces", 0xB9E5FFu);
        console_gui_fill_rect(x, y + height - 13u, width, 13u, 0x07111Du);
        console_gui_draw_text(x + 6u, y + height - 11u,
            status_message[0] ? status_message : (modified ? "Modified" : "Ready"),
            modified ? 0xFFD27Au : 0x7FBAE4u);
    }
}

void editor_gui_draw(u32 x, u32 y, u32 width, u32 height) {
    if (!gui_active || width < 48u || height < 48u) {
        return;
    }

    const u32 text_offset = assembly_mode ? 50u : 6u;
    const u32 columns = width > text_offset + 6u ? (width - text_offset - 6u) / 8u : 1u;
    const u32 rows = height > 54u ? (height - 54u) / 12u : 1u;
    u32 cursor_line = 0;
    u32 cursor_column = 0;
    cursor_location(&cursor_line, &cursor_column);

    if (cursor_line < top_line) {
        top_line = cursor_line;
    }
    if (cursor_line >= top_line + rows) {
        top_line = cursor_line - rows + 1u;
    }
    if (cursor_column < left_column) {
        left_column = cursor_column;
    }
    if (columns && cursor_column >= left_column + columns) {
        left_column = cursor_column - columns + 1u;
    }
    gui_drawn_cursor_line = cursor_line;
    gui_drawn_top_line = top_line;
    gui_drawn_left_column = left_column;
    gui_drawn_modified = modified;
    gui_layout_dirty = false;
    gui_draw_valid = true;

    console_gui_fill_rect(x, y, width, height, 0x081626u);
    console_gui_fill_rect(x, y, width, 19u, 0x123554u);
    console_gui_draw_text(x + 6u, y + 3u, assembly_mode ? "KIX ASM STUDIO" : "KIX NANO", 0xA9DFFFu);
    console_gui_draw_text(x + 90u, y + 3u, file_name, 0xE5F4FFu);
    if (modified) {
        console_gui_draw_text(x + width - 20u, y + 3u, "*", 0xFFD27Au);
    }

    for (u32 row = 0; row < rows; ++row) {
        editor_gui_draw_row(x, y, width, columns, top_line + row,
            cursor_line, top_line, left_column);
    }

    editor_gui_draw_footer(x, y, width, height);

    if (cursor_line >= top_line && cursor_line < top_line + rows &&
        cursor_column >= left_column && cursor_column - left_column < columns) {
        const u32 caret_x = x + text_offset + (cursor_column - left_column) * 8u;
        const u32 caret_y = y + 22u + (cursor_line - top_line) * 12u + 10u;
        console_gui_fill_rect(caret_x, caret_y, 7u, 2u, 0x55D9FFu);
    }
}

void editor_gui_draw_update(u32 x, u32 y, u32 width, u32 height) {
    if (!gui_active || width < 48u || height < 48u) return;
    const u32 text_offset = assembly_mode ? 50u : 6u;
    const u32 columns = width > text_offset + 6u ? (width - text_offset - 6u) / 8u : 1u;
    const u32 rows = height > 54u ? (height - 54u) / 12u : 1u;
    u32 cursor_line = 0;
    u32 cursor_column = 0;
    cursor_location(&cursor_line, &cursor_column);

    u32 desired_top = top_line;
    if (cursor_line < desired_top) desired_top = cursor_line;
    if (cursor_line >= desired_top + rows) desired_top = cursor_line - rows + 1u;
    u32 desired_left = left_column;
    if (cursor_column < desired_left) desired_left = cursor_column;
    if (columns && cursor_column >= desired_left + columns) {
        desired_left = cursor_column - columns + 1u;
    }

    if (gui_layout_dirty || !gui_draw_valid ||
        desired_top != gui_drawn_top_line ||
        desired_left != gui_drawn_left_column ||
        gui_drawn_cursor_line < desired_top ||
        gui_drawn_cursor_line >= desired_top + rows) {
        editor_gui_draw(x, y, width, height);
        return;
    }

    editor_gui_draw_row(x, y, width, columns, gui_drawn_cursor_line,
        cursor_line, desired_top, desired_left);
    if (cursor_line != gui_drawn_cursor_line) {
        editor_gui_draw_row(x, y, width, columns, cursor_line,
            cursor_line, desired_top, desired_left);
    }

    if (cursor_line >= desired_top && cursor_line < desired_top + rows &&
        cursor_column >= desired_left && cursor_column - desired_left < columns) {
        const u32 caret_x = x + text_offset + (cursor_column - desired_left) * 8u;
        const u32 caret_y = y + 22u + (cursor_line - desired_top) * 12u + 10u;
        console_gui_fill_rect(caret_x, caret_y, 7u, 2u, 0x55D9FFu);
    }

    if (modified != gui_drawn_modified) {
        console_gui_fill_rect(x + width - 24u, y + 1u, 20u, 16u, 0x123554u);
        if (modified) {
            console_gui_draw_text(x + width - 20u, y + 3u, "*", 0xFFD27Au);
        }
        gui_drawn_modified = modified;
    }

    editor_gui_draw_footer(x, y, width, height);
    gui_drawn_cursor_line = cursor_line;
    gui_drawn_top_line = desired_top;
    gui_drawn_left_column = desired_left;
    top_line = desired_top;
    left_column = desired_left;
}

void editor_gui_key(int key) {
    if (!gui_active) {
        return;
    }

    if (key == 19) {
        if (save_document()) {
            gui_quit_pending = false;
        }
        return;
    }
    if (key == 17) {
        (void)editor_gui_request_close();
        return;
    }

    gui_quit_pending = false;
    if (key == '\n' ||
        (key == KEY_DELETE && cursor < document_length && document[cursor] == '\n') ||
        (key == '\b' && cursor > 0u && document[cursor - 1u] == '\n')) {
        gui_layout_dirty = true;
    }
    if (key == KEY_LEFT) {
        if (cursor > 0) --cursor;
    } else if (key == KEY_RIGHT) {
        if (cursor < document_length) ++cursor;
    } else if (key == KEY_UP) {
        move_vertical(false);
    } else if (key == KEY_DOWN) {
        move_vertical(true);
    } else if (key == KEY_HOME) {
        cursor = line_start(cursor);
    } else if (key == KEY_END) {
        cursor = line_end(cursor);
    } else if (key == KEY_PAGE_UP) {
        for (u32 i = 0; i < 12u; ++i) move_vertical(false);
    } else if (key == KEY_PAGE_DOWN) {
        for (u32 i = 0; i < 12u; ++i) move_vertical(true);
    } else if (key == KEY_DELETE) {
        remove_character_at_cursor();
    } else if (key == '\b') {
        remove_character_before_cursor();
    } else if (key == '\n') {
        insert_newline_with_indent();
    } else if (key == '\t') {
        for (u32 i = 0; i < 4u; ++i) insert_character(' ');
    } else if (key >= 32 && key <= 126) {
        insert_character((char)key);
    }
}


bool editor_gui_open_assembly(const char* filename) {
    if (!editor_gui_open(filename)) return false;
    assembly_mode = true;
    gui_draw_valid = false;
    gui_layout_dirty = true;
    set_status("Assembly source: GNU AS Intel syntax. Ctrl-S saves.");
    return true;
}

bool editor_gui_is_active() {
    return gui_active;
}

bool editor_gui_request_close() {
    if (!gui_active) {
        return true;
    }
    if (modified && !gui_quit_pending) {
        set_status("Unsaved changes: Ctrl-S saves; close again to discard.");
        gui_quit_pending = true;
        return false;
    }
    gui_active = false;
    return true;
}

void editor_gui_close() {
    gui_active = false;
    assembly_mode = false;
    gui_quit_pending = false;
    gui_draw_valid = false;
    gui_layout_dirty = false;
}
