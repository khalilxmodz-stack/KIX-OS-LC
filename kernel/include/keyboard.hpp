#ifndef KIX_KEYBOARD_HPP
#define KIX_KEYBOARD_HPP
#include "types.hpp"
enum KeyCode { KEY_UP=256, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_HOME, KEY_END, KEY_DELETE, KEY_PAGE_UP, KEY_PAGE_DOWN };
enum KeyboardLayout { KEYBOARD_LAYOUT_EN=0, KEYBOARD_LAYOUT_FR=1 };
bool keyboard_init();
void keyboard_mouse_stats();
void keyboard_set_layout(KeyboardLayout layout);
KeyboardLayout keyboard_get_layout();
int keyboard_translate_hid_key(u8 usage,u8 modifiers,bool caps_lock);
bool keyboard_layout_self_test();
bool keyboard_mouse_protocol_self_test();
int keyboard_poll_key();
int keyboard_get_key();
char keyboard_get_char();
#endif
