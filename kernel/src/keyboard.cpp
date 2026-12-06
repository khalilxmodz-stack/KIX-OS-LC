#include "keyboard.hpp"
#include "types.hpp"
#include "usb_hid.hpp"
#include "console.hpp"

namespace {
    bool shift_pressed = false;
    bool caps_lock = false;
    bool control_pressed = false;
    bool extended_prefix = false;

    inline u8 inb(u16 port) {
        u8 value;
        asm volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
        return value;
    }

    int translate_scancode(u8 code) {
        static const char normal[128] = {
            0, 27,
            '1','2','3','4','5','6','7','8','9','0','-','=',
            '\b','\t',
            'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,
            'a','s','d','f','g','h','j','k','l',';','\'','`',0,'\\',
            'z','x','c','v','b','n','m',',','.','/',0,'*',0,' '
        };

        static const char shifted[128] = {
            0, 27,
            '!','@','#','$','%','^','&','*','(',')','_','+',
            '\b','\t',
            'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,
            'A','S','D','F','G','H','J','K','L',':','"','~',0,'|',
            'Z','X','C','V','B','N','M','<','>','?',0,'*',0,' '
        };

        if (code >= 128u) {
            return 0;
        }

        char value = normal[code];
        if (value >= 'a' && value <= 'z') {
            if (shift_pressed != caps_lock) {
                value = (char)(value - 'a' + 'A');
            }
        } else if (shift_pressed) {
            value = shifted[code];
        }

        if (control_pressed && value >= 'a' && value <= 'z') {
            return value - 'a' + 1;
        }
        if (control_pressed && value >= 'A' && value <= 'Z') {
            return value - 'A' + 1;
        }
        return (int)(u8)value;
    }
}

int keyboard_get_key() {
    for (;;) {
        usb_poll();
        i32 mouse_dx=0,mouse_dy=0;u8 mouse_buttons=0;
        usb_hid_mouse_read(&mouse_dx,&mouse_dy,&mouse_buttons);
        console_mouse_update(mouse_dx,mouse_dy,mouse_buttons);
        const int usb_key=usb_hid_get_key();
        if(usb_key)return usb_key;
        if ((inb(0x64) & 1u) == 0) {
            asm volatile ("pause");
            continue;
        }

        const u8 raw = inb(0x60);
        if (raw == 0xE0u) {
            extended_prefix = true;
            continue;
        }

        const bool released = (raw & 0x80u) != 0;
        const u8 code = raw & 0x7Fu;

        if (code == 0x2Au || code == 0x36u) {
            shift_pressed = !released;
            extended_prefix = false;
            continue;
        }
        if (code == 0x1Du) {
            control_pressed = !released;
            extended_prefix = false;
            continue;
        }
        if (code == 0x3Au && !released) {
            caps_lock = !caps_lock;
            extended_prefix = false;
            continue;
        }

        if (released) {
            extended_prefix = false;
            continue;
        }

        if (extended_prefix) {
            extended_prefix = false;
            switch (code) {
                case 0x48: return KEY_UP;
                case 0x50: return KEY_DOWN;
                case 0x4B: return KEY_LEFT;
                case 0x4D: return KEY_RIGHT;
                case 0x47: return KEY_HOME;
                case 0x4F: return KEY_END;
                case 0x53: return KEY_DELETE;
                case 0x49: return KEY_PAGE_UP;
                case 0x51: return KEY_PAGE_DOWN;
                default: continue;
            }
        }

        const int value = translate_scancode(code);
        if (value != 0) {
            return value;
        }
    }
}

char keyboard_get_char() {
    const int value = keyboard_get_key();
    return value >= 0 && value < 256 ? (char)value : 0;
}
