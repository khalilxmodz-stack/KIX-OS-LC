#ifndef KIX_CONSOLE_HPP
#define KIX_CONSOLE_HPP

void console_init();
void console_clear();
void console_put_char(char value);
void console_backspace();
void console_write(const char* text);
void console_write_line(const char* text);

#endif
