#include "keyboard.hpp"
#include "types.hpp"

namespace {
    bool shift_pressed = false;
    bool caps_lock = false;

    inline u8 inb(u16 port) {
        u8 value;
        asm volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
        return value;
    }

    char translate_scancode(u8 code) {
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

        if (code >= 128) {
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

        return value;
    }
}

char keyboard_get_char() {
    for (;;) {
        if ((inb(0x64) & 1u) == 0) {
            asm volatile ("pause");
            continue;
        }

        const u8 code = inb(0x60);

        if (code == 0xAA || code == 0xB6) {
            shift_pressed = false;
            continue;
        }

        if (code == 0x2A || code == 0x36) {
            shift_pressed = true;
            continue;
        }

        if (code == 0x3A) {
            caps_lock = !caps_lock;
            continue;
        }

        if ((code & 0x80u) != 0 || code == 0xE0) {
            continue;
        }

        const char value = translate_scancode(code);
        if (value != 0) {
            return value;
        }
    }
}
