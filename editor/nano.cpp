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
    bool modified = false;
    char status_message[80];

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

    copy_text(file_name, sizeof(file_name), filename);
    document_length = 0;
    cursor = 0;
    top_line = 0;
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
