#include "console.hpp"
#include "keyboard.hpp"
#include "shell.hpp"

namespace {
    const unsigned int COMMAND_CAPACITY = 128;

    void print_prompt() {
        console_write("KIX:/> ");
    }
}

void shell_run() {
    char command_line[COMMAND_CAPACITY];

    for (;;) {
        unsigned int length = 0;
        print_prompt();

        for (;;) {
            const char value = keyboard_get_char();

            if (value == '\n') {
                console_put_char('\n');
                command_line[length] = '\0';
                shell_execute(command_line);
                break;
            }

            if (value == '\b') {
                if (length > 0) {
                    --length;
                    command_line[length] = '\0';
                    console_backspace();
                }
                continue;
            }

            if (value >= 32 && value <= 126) {
                if (length + 1 < COMMAND_CAPACITY) {
                    command_line[length++] = value;
                    console_put_char(value);
                }
            }
        }
    }
}
