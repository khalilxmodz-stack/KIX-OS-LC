#ifndef KIX_KEYBOARD_HPP
#define KIX_KEYBOARD_HPP

enum KeyCode {
    KEY_UP = 256,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_HOME,
    KEY_END,
    KEY_DELETE,
    KEY_PAGE_UP,
    KEY_PAGE_DOWN
};

bool keyboard_init();
void keyboard_mouse_stats();

int keyboard_poll_key();
int keyboard_get_key();
char keyboard_get_char();

#endif
