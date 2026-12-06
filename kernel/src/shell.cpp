#include "console.hpp"
#include "filesystem.hpp"
#include "keyboard.hpp"
#include "shell.hpp"
#include "window.hpp"

void shell_run() {
    char command_line[128];

    for (;;) {
        u32 length = 0;
        console_write("KIX:");
        console_write(filesystem_current_path());
        console_write("> ");
        console_gui_redraw();

        for (;;) {
            const int key = keyboard_get_key();
            if (window_handle_key(key)) {
                continue;
            }

            if (key == '\n') {
                console_put_char('\n');
                command_line[length] = '\0';
                shell_execute(command_line);
                break;
            }

            if (key == '\b') {
                if (length > 0) {
                    --length;
                    command_line[length] = '\0';
                    console_backspace();
                    console_gui_redraw();
                }
                continue;
            }

            if (key >= 32 && key <= 126 && length + 1u < sizeof(command_line)) {
                command_line[length++] = (char)key;
                console_put_char((char)key);
                console_gui_redraw();
            }
        }
    }
}
