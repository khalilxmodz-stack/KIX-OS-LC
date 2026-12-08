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

    inline void outb(u16 port, u8 value) {
        asm volatile ("outb %0, %1" :: "a"(value), "Nd"(port) : "memory");
    }

    const u32 PS2_WAIT_LIMIT = 100000u;
    bool ps2_aux_enabled = false;
    bool ps2_mouse_streaming = false;
    u8 ps2_mouse_packet[3] = {0, 0, 0};
    u8 ps2_mouse_packet_index = 0;
    u8 ps2_mouse_buttons = 0;
    i32 ps2_mouse_pending_dx = 0;
    i32 ps2_mouse_pending_dy = 0;
    u32 ps2_mouse_reports = 0;

    bool ps2_wait_input_empty() {
        for (u32 spin = 0; spin < PS2_WAIT_LIMIT; ++spin) {
            if ((inb(0x64u) & 0x02u) == 0) return true;
            asm volatile ("pause");
        }
        return false;
    }

    bool ps2_read_controller_byte(u8* value) {
        if (!value) return false;
        for (u32 spin = 0; spin < PS2_WAIT_LIMIT; ++spin) {
            const u8 status = inb(0x64u);
            if (status & 0x01u) {
                if (status & 0x20u) {
                    (void)inb(0x60u);
                    continue;
                }
                *value = inb(0x60u);
                return true;
            }
            asm volatile ("pause");
        }
        return false;
    }

    bool ps2_send_mouse_command(u8 command) {
        if (!ps2_wait_input_empty()) return false;
        outb(0x64u, 0xD4u);
        if (!ps2_wait_input_empty()) return false;
        outb(0x60u, command);

        for (u32 spin = 0; spin < PS2_WAIT_LIMIT; ++spin) {
            const u8 status = inb(0x64u);
            if (status & 0x01u) {
                const u8 response = inb(0x60u);
                return response == 0xFAu;
            }
            asm volatile ("pause");
        }
        return false;
    }

    void ps2_mouse_consume_byte(u8 value) {
        if (ps2_mouse_packet_index == 0u && (value & 0x08u) == 0) return;
        ps2_mouse_packet[ps2_mouse_packet_index++] = value;
        if (ps2_mouse_packet_index < 3u) return;

        ps2_mouse_packet_index = 0;
        ++ps2_mouse_reports;
        const u8 first = ps2_mouse_packet[0];
        ps2_mouse_buttons = (u8)(first & 0x07u);

        // Overflowed packets still carry button state, but their movement is invalid.
        if ((first & 0xC0u) == 0) {
            ps2_mouse_pending_dx += (i8)ps2_mouse_packet[1];
            // PS/2 positive Y is upward; the desktop coordinate system is downward.
            ps2_mouse_pending_dy -= (i8)ps2_mouse_packet[2];
        }
    }

    void ps2_mouse_poll() {
        if (!ps2_aux_enabled) return;
        // The 8042 shares its data port between keyboard and auxiliary input.
        // Only consume bytes marked as auxiliary data (status bit 5).
        for (u32 count = 0; count < 16u; ++count) {
            const u8 status = inb(0x64u);
            if ((status & 0x01u) == 0 || (status & 0x20u) == 0) break;
            ps2_mouse_consume_byte(inb(0x60u));
        }
    }

    void write_mouse_number(u32 value) {
        char digits[11];
        u32 count = 0;
        if (!value) {
            console_put_char('0');
            return;
        }
        while (value && count < sizeof(digits)) {
            digits[count++] = (char)('0' + value % 10u);
            value /= 10u;
        }
        while (count) console_put_char(digits[--count]);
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

bool keyboard_init() {
    ps2_aux_enabled = false;
    ps2_mouse_streaming = false;
    ps2_mouse_packet_index = 0;
    ps2_mouse_buttons = 0;
    ps2_mouse_pending_dx = ps2_mouse_pending_dy = 0;
    ps2_mouse_reports = 0;

    if (!ps2_wait_input_empty()) return false;
    outb(0x64u, 0xA8u); // Enable the 8042 auxiliary (PS/2 mouse) port.
    if (!ps2_wait_input_empty()) return false;
    ps2_aux_enabled = true;

    // Enable the auxiliary clock but keep IRQ12 disabled: input is polled,
    // just like the existing PS/2 keyboard path.
    outb(0x64u, 0x20u);
    u8 command_byte = 0;
    if (!ps2_read_controller_byte(&command_byte)) return false;
    command_byte = (u8)(command_byte & (u8)~0x22u);
    if (!ps2_wait_input_empty()) return false;
    outb(0x64u, 0x60u);
    if (!ps2_wait_input_empty()) return false;
    outb(0x60u, command_byte);

    if (!ps2_send_mouse_command(0xF6u)) return false; // Set defaults.
    if (!ps2_send_mouse_command(0xF4u)) return false; // Enable data reporting.
    ps2_mouse_streaming = true;
    return true;
}

void keyboard_mouse_stats() {
    console_write("PS/2 mouse: ");
    console_write_line(ps2_mouse_streaming ? "enabled" : "unavailable");
    console_write("PS/2 mouse reports: ");
    write_mouse_number(ps2_mouse_reports);
    console_write_line("");
    console_write("PS/2 mouse buttons: ");
    write_mouse_number(ps2_mouse_buttons);
    console_write_line("");
}

int keyboard_poll_key() {
    console_gui_clock_update();
    usb_poll();
    ps2_mouse_poll();

    i32 mouse_dx = 0, mouse_dy = 0;
    u8 mouse_buttons = 0;
    usb_hid_mouse_read(&mouse_dx, &mouse_dy, &mouse_buttons);
    mouse_dx += ps2_mouse_pending_dx;
    mouse_dy += ps2_mouse_pending_dy;
    ps2_mouse_pending_dx = 0;
    ps2_mouse_pending_dy = 0;
    mouse_buttons = (u8)(mouse_buttons | ps2_mouse_buttons);
    console_mouse_update(mouse_dx, mouse_dy, mouse_buttons);
    const int usb_key=usb_hid_get_key();
    if(usb_key)return usb_key;
    const u8 controller_status = inb(0x64u);
    if ((controller_status & 0x01u) == 0) return -1;

    const u8 raw = inb(0x60u);
    // A mouse packet can arrive after ps2_mouse_poll() ran. Demultiplex the
    // byte at the actual read point so an AUX byte is never decoded as a key.
    if (controller_status & 0x20u) {
        ps2_mouse_consume_byte(raw);
        return -1;
    }
    if (raw == 0xE0u) {
        extended_prefix = true;
        return -1;
    }

    const bool released = (raw & 0x80u) != 0;
    const u8 code = raw & 0x7Fu;

    if (code == 0x2Au || code == 0x36u) {
        shift_pressed = !released;
        extended_prefix = false;
        return -1;
    }
    if (code == 0x1Du) {
        control_pressed = !released;
        extended_prefix = false;
        return -1;
    }
    if (code == 0x3Au && !released) {
        caps_lock = !caps_lock;
        extended_prefix = false;
        return -1;
    }
    if (released) {
        extended_prefix = false;
        return -1;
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
            default: return -1;
        }
    }

    const int value = translate_scancode(code);
    return value != 0 ? value : -1;
}

int keyboard_get_key() {
    for (;;) {
        const int key = keyboard_poll_key();
        if (key >= 0) return key;
        asm volatile ("pause");
    }
}

char keyboard_get_char() {
    const int value = keyboard_get_key();
    return value >= 0 && value < 256 ? (char)value : 0;
}
