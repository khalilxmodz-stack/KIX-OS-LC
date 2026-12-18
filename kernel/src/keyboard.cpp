#include "keyboard.hpp"
#include "types.hpp"
#include "usb_hid.hpp"
#include "console.hpp"
#include "window.hpp"

namespace {
    bool shift_pressed = false;
    bool caps_lock = false;
    bool control_pressed = false;
    bool altgr_pressed = false;
    bool extended_prefix = false;
    KeyboardLayout active_layout = KEYBOARD_LAYOUT_EN;
    u32 pending_dead_key = 0;
    int deferred_unicode_key = 0;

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
    u8 ps2_mouse_packet[4] = {0, 0, 0, 0};
    u8 ps2_mouse_packet_index = 0;
    u8 ps2_mouse_packet_size = 3;
    u8 ps2_mouse_id = 0;
    u8 ps2_mouse_buttons = 0;
    i32 ps2_mouse_pending_dx = 0;
    i32 ps2_mouse_pending_dy = 0;
    i32 ps2_mouse_pending_wheel = 0;
    u32 ps2_mouse_reports = 0;
    u32 ps2_mouse_wheel_reports = 0;
    u8 ps2_deferred_scancodes[16] = {};
    u8 ps2_deferred_read = 0;
    u8 ps2_deferred_write = 0;

    void ps2_defer_scancode(u8 value) {
        const u8 next = (u8)((ps2_deferred_write + 1u) % sizeof(ps2_deferred_scancodes));
        if (next == ps2_deferred_read) return;
        ps2_deferred_scancodes[ps2_deferred_write] = value;
        ps2_deferred_write = next;
    }

    bool ps2_pop_deferred_scancode(u8* value) {
        if (!value || ps2_deferred_read == ps2_deferred_write) return false;
        *value = ps2_deferred_scancodes[ps2_deferred_read];
        ps2_deferred_read = (u8)((ps2_deferred_read + 1u) % sizeof(ps2_deferred_scancodes));
        return true;
    }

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

    bool ps2_read_aux_byte(u8* value) {
        if (!value) return false;
        for (u32 spin = 0; spin < PS2_WAIT_LIMIT; ++spin) {
            const u8 status = inb(0x64u);
            if (status & 0x01u) {
                const u8 byte = inb(0x60u);
                if (status & 0x20u) { *value = byte; return true; }
                ps2_defer_scancode(byte);
            }
            if (!(spin & 0x3FFu)) asm volatile ("pause");
        }
        return false;
    }

    bool ps2_send_mouse_command(u8 command) {
        for (u32 attempt = 0; attempt < 3u; ++attempt) {
            if (!ps2_wait_input_empty()) return false;
            outb(0x64u, 0xD4u);
            if (!ps2_wait_input_empty()) return false;
            outb(0x60u, command);
            bool resend = false;
            for (u32 spin = 0; spin < PS2_WAIT_LIMIT; ++spin) {
                const u8 status = inb(0x64u);
                if (status & 0x01u) {
                    const u8 response = inb(0x60u);
                    if (!(status & 0x20u)) { ps2_defer_scancode(response); continue; }
                    if (response == 0xFAu) return true;
                    if (response == 0xFEu) { resend = true; break; }
                    if (response == 0xFCu || response == 0xFDu) return false;
                }
                if (!(spin & 0x3FFu)) asm volatile ("pause");
            }
            if (!resend) return false;
        }
        return false;
    }
    bool ps2_send_mouse_sample_rate(u8 rate) {
        return ps2_send_mouse_command(0xF3u) && ps2_send_mouse_command(rate);
    }

    bool ps2_read_mouse_id(u8* id) {
        return id && ps2_send_mouse_command(0xF2u) && ps2_read_aux_byte(id);
    }

    void add_ps2_delta(i32* target, i32 delta) {
        if (!target) return;
        const i32 limit = 32767;
        if (delta > 0 && *target > limit - delta) *target = limit;
        else if (delta < 0 && *target < -limit - delta) *target = -limit;
        else *target += delta;
    }

    void ps2_mouse_consume_byte(u8 value) {
        // PS/2 packets begin with bit 3 set. Drop stray bytes rather than
        // allowing an out-of-sync packet to move the desktop pointer.
        if (ps2_mouse_packet_index == 0u && (value & 0x08u) == 0) return;
        ps2_mouse_packet[ps2_mouse_packet_index++] = value;
        if (ps2_mouse_packet_index < ps2_mouse_packet_size) return;

        ps2_mouse_packet_index = 0;
        ++ps2_mouse_reports;
        const u8 first = ps2_mouse_packet[0];
        ps2_mouse_buttons = (u8)(first & 0x07u);

        if ((first & 0xC0u) == 0) {
            add_ps2_delta(&ps2_mouse_pending_dx, (i8)ps2_mouse_packet[1]);
            add_ps2_delta(&ps2_mouse_pending_dy, -(i8)ps2_mouse_packet[2]);
        }
        if (ps2_mouse_id == 4u && ps2_mouse_packet_size >= 4u) {
            ps2_mouse_buttons = (u8)(ps2_mouse_buttons |
                ((ps2_mouse_packet[3] & 0x30u) >> 1));
        }
        if (ps2_mouse_packet_size >= 4u) {
            i32 wheel = (i32)(ps2_mouse_packet[3] & 0x0Fu);
            if (wheel & 0x08) wheel -= 16;
            if (wheel) {
                add_ps2_delta(&ps2_mouse_pending_wheel, wheel);
                ++ps2_mouse_wheel_reports;
            }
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

    u8 ps2_scancode_to_hid(u8 code) {
        if (code >= 0x02u && code <= 0x0Bu) return (u8)(0x1Eu + code - 0x02u);
        switch (code) {
            case 0x01: return 0x29; case 0x0C: return 0x2D; case 0x0D: return 0x2E;
            case 0x0E: return 0x2A; case 0x0F: return 0x2B;
            case 0x10: return 0x14; case 0x11: return 0x1A; case 0x12: return 0x08;
            case 0x13: return 0x15; case 0x14: return 0x17; case 0x15: return 0x1C;
            case 0x16: return 0x18; case 0x17: return 0x0C; case 0x18: return 0x12;
            case 0x19: return 0x13; case 0x1A: return 0x2F; case 0x1B: return 0x30;
            case 0x1C: return 0x28;
            case 0x1E: return 0x04; case 0x1F: return 0x16; case 0x20: return 0x07;
            case 0x21: return 0x09; case 0x22: return 0x0A; case 0x23: return 0x0B;
            case 0x24: return 0x0D; case 0x25: return 0x0E; case 0x26: return 0x0F;
            case 0x27: return 0x33; case 0x28: return 0x34; case 0x29: return 0x35;
            case 0x2B: return 0x31;
            case 0x2C: return 0x1D; case 0x2D: return 0x1B; case 0x2E: return 0x06;
            case 0x2F: return 0x19; case 0x30: return 0x05; case 0x31: return 0x11;
            case 0x32: return 0x10; case 0x33: return 0x36; case 0x34: return 0x37;
            case 0x35: return 0x38; case 0x37: return 0x55; case 0x39: return 0x2C;
            case 0x47: return 0x5F; case 0x48: return 0x60; case 0x49: return 0x61;
            case 0x4A: return 0x56; case 0x4B: return 0x5C; case 0x4C: return 0x5D;
            case 0x4D: return 0x5E; case 0x4E: return 0x57; case 0x4F: return 0x59;
            case 0x50: return 0x5A; case 0x51: return 0x5B; case 0x52: return 0x62;
            case 0x53: return 0x63;
            default: return 0;
        }
    }

    int uppercase_codepoint(int value) {
        if (value >= 'a' && value <= 'z') return value - ('a' - 'A');
        switch (value) {
            case 0x00E0: return 0x00C0; case 0x00E2: return 0x00C2;
            case 0x00E4: return 0x00C4; case 0x00E7: return 0x00C7;
            case 0x00E8: return 0x00C8; case 0x00E9: return 0x00C9;
            case 0x00EA: return 0x00CA; case 0x00EB: return 0x00CB;
            case 0x00EE: return 0x00CE; case 0x00EF: return 0x00CF;
            case 0x00F4: return 0x00D4; case 0x00F6: return 0x00D6;
            case 0x00F9: return 0x00D9; case 0x00FB: return 0x00DB;
            case 0x00FC: return 0x00DC; case 0x00FF: return 0x0178;
            default: return value;
        }
    }

    int compose_dead_key(u32 dead, int value) {
        if (dead == '^') {
            switch (value) {
                case 'a': return 0x00E2; case 'A': return 0x00C2;
                case 'e': return 0x00EA; case 'E': return 0x00CA;
                case 'i': return 0x00EE; case 'I': return 0x00CE;
                case 'o': return 0x00F4; case 'O': return 0x00D4;
                case 'u': return 0x00FB; case 'U': return 0x00DB;
            }
        }
        if (dead == 0x00A8u) {
            switch (value) {
                case 'a': return 0x00E4; case 'A': return 0x00C4;
                case 'e': return 0x00EB; case 'E': return 0x00CB;
                case 'i': return 0x00EF; case 'I': return 0x00CF;
                case 'o': return 0x00F6; case 'O': return 0x00D6;
                case 'u': return 0x00FC; case 'U': return 0x00DC;
                case 'y': return 0x00FF; case 'Y': return 0x0178;
            }
        }
        return 0;
    }

    int apply_dead_key(int value) {
        if (value <= 0 || value >= KEY_UP) return value;
        if (!pending_dead_key) return value;
        const u32 dead = pending_dead_key;
        pending_dead_key = 0;
        const int composed = compose_dead_key(dead, value);
        if (composed) return composed;
        deferred_unicode_key = value;
        return (int)dead;
    }

    int translate_scancode(u8 code) {
        const u8 usage = ps2_scancode_to_hid(code);
        if (!usage) return 0;
        const u8 modifiers = (u8)((shift_pressed ? 0x02u : 0u) |
            (control_pressed ? 0x01u : 0u) | (altgr_pressed ? 0x40u : 0u));
        return keyboard_translate_hid_key(usage, modifiers, caps_lock);
    }
}


void keyboard_set_layout(KeyboardLayout layout) {
    active_layout = layout == KEYBOARD_LAYOUT_FR ? KEYBOARD_LAYOUT_FR : KEYBOARD_LAYOUT_EN;
    pending_dead_key = 0;
    deferred_unicode_key = 0;
}

KeyboardLayout keyboard_get_layout() {
    return active_layout;
}

int keyboard_translate_hid_key(u8 usage, u8 modifiers, bool caps_lock_state) {
    const bool shift = (modifiers & 0x22u) != 0;
    const bool control = (modifiers & 0x11u) != 0;
    const bool altgr = (modifiers & 0x40u) != 0;
    int value = 0;

    if (usage >= 0x04u && usage <= 0x1Du) {
        if (active_layout == KEYBOARD_LAYOUT_FR) {
            static const char fr[26] = {
                'q','b','c','d','e','f','g','h','i','j','k','l',',',
                'n','o','p','a','r','s','t','u','v','z','x','y','w'
            };
            value = fr[usage - 0x04u];
        } else {
            static const char en[27] = "abcdefghijklmnopqrstuvwxyz";
            value = en[usage - 0x04u];
        }
        if (shift != caps_lock_state && value >= 'a' && value <= 'z')
            value = uppercase_codepoint(value);
    } else if (usage >= 0x1Eu && usage <= 0x27u) {
        static const char en_digits[] = "1234567890";
        static const int fr_base[] = {'&',0x00E9,'"','\'','(','-',0x00E8,'_',0x00E7,0x00E0};
        static const char fr_shift[] = "1234567890";
        const u32 index = usage - 0x1Eu;
        if (active_layout == KEYBOARD_LAYOUT_FR)
            value = shift ? fr_shift[index] : fr_base[index];
        else
            value = shift ? (index == 9u ? ')' : "!@#$%^&*("[index]) : en_digits[index];
    } else {
        switch (usage) {
            case 0x28: value = '\n'; break;
            case 0x29: value = 27; break;
            case 0x2A: value = '\b'; break;
            case 0x2B: value = '\t'; break;
            case 0x2C: value = ' '; break;
            case 0x2D: value = active_layout == KEYBOARD_LAYOUT_FR ? (shift ? 0x00B0 : ')') : (shift ? '_' : '-'); break;
            case 0x2E: value = shift ? '+' : '='; break;
            case 0x2F:
                if (active_layout == KEYBOARD_LAYOUT_FR && !altgr) {
                    pending_dead_key = shift ? 0x00A8u : (u32)'^';
                    value = 0;
                } else value = active_layout == KEYBOARD_LAYOUT_FR ? '{' : (shift ? '{' : '[');
                break;
            case 0x30: value = active_layout == KEYBOARD_LAYOUT_FR ? (shift ? 0x00A3 : '$') : (shift ? '}' : ']'); break;
            case 0x31: value = active_layout == KEYBOARD_LAYOUT_FR ? (shift ? 0x00B5 : '*') : (shift ? '|' : '\\'); break;
            case 0x32: value = active_layout == KEYBOARD_LAYOUT_FR ? (shift ? '>' : '<') : (shift ? '|' : '\\'); break;
            case 0x33: value = active_layout == KEYBOARD_LAYOUT_FR ? (shift ? 'M' : 'm') : (shift ? ':' : ';'); break;
            case 0x34: value = active_layout == KEYBOARD_LAYOUT_FR ? (shift ? '%' : 0x00F9) : (shift ? '"' : '\''); break;
            case 0x35: value = active_layout == KEYBOARD_LAYOUT_FR ? (shift ? '~' : 0x00B2) : (shift ? '~' : 0x60); break;
            case 0x36: value = active_layout == KEYBOARD_LAYOUT_FR ? (shift ? '.' : ';') : (shift ? '<' : ','); break;
            case 0x37: value = active_layout == KEYBOARD_LAYOUT_FR ? (shift ? '/' : ':') : (shift ? '>' : '.'); break;
            case 0x38: value = active_layout == KEYBOARD_LAYOUT_FR ? (shift ? '?' : '!') : (shift ? '?' : '/'); break;
            case 0x54: value = '/'; break;
            case 0x55: value = '*'; break;
            case 0x56: value = '-'; break;
            case 0x57: value = '+'; break;
            case 0x58: value = '\n'; break;
            case 0x59: value = '1'; break;
            case 0x5A: value = '2'; break;
            case 0x5B: value = '3'; break;
            case 0x5C: value = '4'; break;
            case 0x5D: value = '5'; break;
            case 0x5E: value = '6'; break;
            case 0x5F: value = '7'; break;
            case 0x60: value = '8'; break;
            case 0x61: value = '9'; break;
            case 0x62: value = '0'; break;
            case 0x63: value = '.'; break;
            case 0x4A: value = KEY_HOME; break;
            case 0x4B: value = KEY_PAGE_UP; break;
            case 0x4C: value = KEY_DELETE; break;
            case 0x4D: value = KEY_END; break;
            case 0x4E: value = KEY_PAGE_DOWN; break;
            case 0x4F: value = KEY_RIGHT; break;
            case 0x50: value = KEY_LEFT; break;
            case 0x51: value = KEY_DOWN; break;
            case 0x52: value = KEY_UP; break;
            default: value = 0; break;
        }
    }

    if (altgr && active_layout == KEYBOARD_LAYOUT_FR) {
        switch (usage) {
            case 0x08: value = 0x20AC; break; // AltGr+E: euro.
            case 0x1F: value = '~'; break;    // AltGr+2.
            case 0x20: value = '#'; break;    // AltGr+3.
            case 0x21: value = '{'; break;    // AltGr+4.
            case 0x22: value = '['; break;    // AltGr+5.
            case 0x23: value = '|'; break;    // AltGr+6.
            case 0x24: value = 0x60; break;   // AltGr+7.
            case 0x25: value = '\\'; break; // AltGr+8.
            case 0x26: value = '^'; break;    // AltGr+9.
            case 0x27: value = '@'; break;    // AltGr+0.
            case 0x2D: value = ']'; break;
            case 0x2E: value = '}'; break;
            default: break;
        }
    }
    if (control && value >= 'a' && value <= 'z') value = value - 'a' + 1;
    else if (control && value >= 'A' && value <= 'Z') value = value - 'A' + 1;
    return apply_dead_key(value);
}

bool keyboard_layout_self_test() {
    const KeyboardLayout original = active_layout;
    static const char english[27] = "abcdefghijklmnopqrstuvwxyz";
    static const char french[27] = "qbcdefghijkl,noparstuvzxyw";
    bool ok = true;

    pending_dead_key = 0;
    deferred_unicode_key = 0;
    keyboard_set_layout(KEYBOARD_LAYOUT_EN);
    for (u32 i = 0; i < 26u; ++i) {
        const int lower = keyboard_translate_hid_key((u8)(0x04u + i), 0u, false);
        const int upper = keyboard_translate_hid_key((u8)(0x04u + i), 0x02u, false);
        const int expected = (unsigned char)english[i];
        const int expected_upper = expected >= 'a' && expected <= 'z'
            ? expected - ('a' - 'A') : expected;
        if (lower != expected || upper != expected_upper) ok = false;
    }
    ok = ok && keyboard_translate_hid_key(0x1Eu,0u,false) == '1' &&
         keyboard_translate_hid_key(0x1Eu,0x02u,false) == '!' &&
         keyboard_translate_hid_key(0x27u,0x02u,false) == ')';
    ok = ok && keyboard_translate_hid_key(0x59u,0u,false) == '1' &&
         keyboard_translate_hid_key(0x5Du,0u,false) == '5' &&
         keyboard_translate_hid_key(0x62u,0u,false) == '0' &&
         keyboard_translate_hid_key(0x58u,0u,false) == '\n';

    keyboard_set_layout(KEYBOARD_LAYOUT_FR);
    for (u32 i = 0; i < 26u; ++i) {
        const int lower = keyboard_translate_hid_key((u8)(0x04u + i), 0u, false);
        const int upper = keyboard_translate_hid_key((u8)(0x04u + i), 0x02u, false);
        const int expected = (unsigned char)french[i];
        const int expected_upper = expected >= 'a' && expected <= 'z'
            ? expected - ('a' - 'A') : expected;
        if (lower != expected || upper != expected_upper) ok = false;
    }
    ok = ok && keyboard_translate_hid_key(0x1Eu,0u,false) == '&' &&
         keyboard_translate_hid_key(0x1Fu,0u,false) == 0x00E9 &&
         keyboard_translate_hid_key(0x24u,0u,false) == 0x00E8 &&
         keyboard_translate_hid_key(0x26u,0u,false) == 0x00E7 &&
         keyboard_translate_hid_key(0x27u,0u,false) == 0x00E0 &&
         keyboard_translate_hid_key(0x08u,0x40u,false) == 0x20AC &&
         keyboard_translate_hid_key(0x1Fu,0x40u,false) == '~' &&
         keyboard_translate_hid_key(0x20u,0x40u,false) == '#' &&
         keyboard_translate_hid_key(0x21u,0x40u,false) == '{' &&
         keyboard_translate_hid_key(0x22u,0x40u,false) == '[' &&
         keyboard_translate_hid_key(0x23u,0x40u,false) == '|' &&
         keyboard_translate_hid_key(0x24u,0x40u,false) == 0x60 &&
         keyboard_translate_hid_key(0x25u,0x40u,false) == '\\' &&
         keyboard_translate_hid_key(0x26u,0x40u,false) == '^' &&
         keyboard_translate_hid_key(0x27u,0x40u,false) == '@';

    pending_dead_key = 0;
    ok = ok && keyboard_translate_hid_key(0x2Fu,0u,false) == 0 &&
         keyboard_translate_hid_key(0x08u,0u,false) == 0x00EA;
    pending_dead_key = 0;
    ok = ok && keyboard_translate_hid_key(0x2Fu,0x02u,false) == 0 &&
         keyboard_translate_hid_key(0x08u,0u,false) == 0x00EB;

    keyboard_set_layout(original);
    return ok;
}


bool keyboard_mouse_protocol_self_test() {
    const u8 saved_id=ps2_mouse_id;
    const u8 saved_packet_size=ps2_mouse_packet_size;
    const u8 saved_packet_index=ps2_mouse_packet_index;
    const u8 saved_buttons=ps2_mouse_buttons;
    const u8 saved_packet[4]={ps2_mouse_packet[0],ps2_mouse_packet[1],
        ps2_mouse_packet[2],ps2_mouse_packet[3]};
    const i32 saved_dx=ps2_mouse_pending_dx,saved_dy=ps2_mouse_pending_dy;
    const i32 saved_wheel=ps2_mouse_pending_wheel;
    const u32 saved_reports=ps2_mouse_reports,saved_wheel_reports=ps2_mouse_wheel_reports;

    ps2_mouse_id=3u;ps2_mouse_packet_size=4u;ps2_mouse_packet_index=0u;
    ps2_mouse_buttons=0u;ps2_mouse_pending_dx=ps2_mouse_pending_dy=ps2_mouse_pending_wheel=0;
    ps2_mouse_reports=ps2_mouse_wheel_reports=0u;
    const u8 wheel_packet[4]={0x09u,5u,0xFCu,2u};
    for(u32 i=0;i<4u;++i)ps2_mouse_consume_byte(wheel_packet[i]);
    bool ok=ps2_mouse_reports==1u&&ps2_mouse_buttons==1u&&
        ps2_mouse_pending_dx==5&&ps2_mouse_pending_dy==4&&
        ps2_mouse_pending_wheel==2&&ps2_mouse_wheel_reports==1u;

    ps2_mouse_id=4u;ps2_mouse_packet_size=4u;ps2_mouse_packet_index=0u;
    const u8 explorer_packet[4]={0x08u,0u,0u,0x30u};
    for(u32 i=0;i<4u;++i)ps2_mouse_consume_byte(explorer_packet[i]);
    ok=ok&&ps2_mouse_reports==2u&&ps2_mouse_buttons==0x18u;

    ps2_mouse_id=saved_id;ps2_mouse_packet_size=saved_packet_size;
    ps2_mouse_packet_index=saved_packet_index;ps2_mouse_buttons=saved_buttons;
    for(u32 i=0;i<4u;++i)ps2_mouse_packet[i]=saved_packet[i];
    ps2_mouse_pending_dx=saved_dx;ps2_mouse_pending_dy=saved_dy;
    ps2_mouse_pending_wheel=saved_wheel;
    ps2_mouse_reports=saved_reports;ps2_mouse_wheel_reports=saved_wheel_reports;
    return ok;
}

bool keyboard_init() {
    ps2_aux_enabled = false;
    ps2_mouse_streaming = false;
    ps2_mouse_packet_index = 0;
    ps2_mouse_packet_size = 3u;
    ps2_mouse_id = 0u;
    ps2_mouse_buttons = 0;
    ps2_mouse_pending_dx = ps2_mouse_pending_dy = ps2_mouse_pending_wheel = 0;
    ps2_mouse_reports = ps2_mouse_wheel_reports = 0;
    ps2_deferred_read = ps2_deferred_write = 0;

    // Drain stale controller bytes without losing keyboard scan codes.
    for (u32 drain = 0; drain < 64u; ++drain) {
        const u8 status = inb(0x64u);
        if (!(status & 0x01u)) break;
        const u8 byte = inb(0x60u);
        if (!(status & 0x20u)) ps2_defer_scancode(byte);
    }

    // Firmware may leave the first PS/2 channel disabled after USB legacy
    // hand-off. Explicitly enable it: keyboard input is polled from port 0x60,
    // so IRQ1 is not required for the polling path.
    if (!ps2_wait_input_empty()) return false;
    outb(0x64u, 0xAEu); // Enable first PS/2 port (keyboard).
    if (!ps2_wait_input_empty()) return false;

    // Enable the second PS/2 channel for a directly attached mouse.
    outb(0x64u, 0xA8u);
    if (!ps2_wait_input_empty()) return false;
    ps2_aux_enabled = true;

    // Clear both channel-disable bits while keeping IRQ12 masked: keyboard
    // and mouse input are polled by keyboard_poll_key().
    outb(0x64u, 0x20u);
    u8 command_byte = 0;
    if (!ps2_read_controller_byte(&command_byte)) { ps2_aux_enabled = false; return false; }
    command_byte = (u8)(command_byte & (u8)~0x32u);
    if (!ps2_wait_input_empty()) { ps2_aux_enabled = false; return false; }
    outb(0x64u, 0x60u);
    if (!ps2_wait_input_empty()) { ps2_aux_enabled = false; return false; }
    outb(0x60u, command_byte);
    if (!ps2_wait_input_empty()) { ps2_aux_enabled = false; return false; }

    // Reset, read the device ID, then negotiate standard wheel/explorer modes.
    if (ps2_send_mouse_command(0xFFu)) {
        u8 bat = 0, device_id = 0;
        if (ps2_read_aux_byte(&bat) && bat == 0xAAu) {
            if (ps2_read_aux_byte(&device_id)) ps2_mouse_id = device_id;
        }
    }
    if (!ps2_send_mouse_command(0xF6u)) {
        ps2_aux_enabled = false;
        return false;
    }

    // IntelliMouse wheel detection: 200, 100, 80 -> ID 3.
    if (ps2_send_mouse_sample_rate(200u) &&
        ps2_send_mouse_sample_rate(100u) &&
        ps2_send_mouse_sample_rate(80u)) {
        u8 device_id = 0;
        if (ps2_read_mouse_id(&device_id) && device_id == 3u) {
            ps2_mouse_id = 3u;
            ps2_mouse_packet_size = 4u;

            // Explorer detection: 200, 200, 80 -> ID 4 (five buttons).
            if (ps2_send_mouse_sample_rate(200u) &&
                ps2_send_mouse_sample_rate(200u) &&
                ps2_send_mouse_sample_rate(80u) &&
                ps2_read_mouse_id(&device_id) && device_id == 4u) {
                ps2_mouse_id = 4u;
            }
        }
    }
    if (ps2_mouse_id == 3u || ps2_mouse_id == 4u)
        ps2_mouse_packet_size = 4u;

    if (!ps2_send_mouse_command(0xF4u)) {
        ps2_aux_enabled = false;
        return false;
    }
    ps2_mouse_streaming = true;
    return true;
}

void keyboard_mouse_stats() {
    console_write("PS/2 mouse: ");
    console_write_line(ps2_mouse_streaming ? "enabled" : "unavailable");
    console_write("PS/2 mouse ID: ");
    write_mouse_number(ps2_mouse_id);
    console_write(" packet bytes: ");
    write_mouse_number(ps2_mouse_packet_size);
    console_write_line("");
    console_write("PS/2 mouse reports: ");
    write_mouse_number(ps2_mouse_reports);
    console_write(" wheel reports: ");
    write_mouse_number(ps2_mouse_wheel_reports);
    console_write_line("");
    console_write("PS/2 mouse buttons: ");
    write_mouse_number(ps2_mouse_buttons);
    console_write_line("");
    usb_hid_mouse_stats();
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
    i32 usb_wheel = 0;
    usb_hid_mouse_wheel_read(&usb_wheel);
    const i32 wheel = usb_wheel + ps2_mouse_pending_wheel;
    ps2_mouse_pending_wheel = 0;
    if (wheel) window_handle_wheel(wheel);
    const int usb_key = usb_hid_get_key();
    if (usb_key) return usb_key;
    if (deferred_unicode_key) {
        const int value = deferred_unicode_key;
        deferred_unicode_key = 0;
        return value;
    }

    u8 raw = 0;
    if (!ps2_pop_deferred_scancode(&raw)) {
        const u8 controller_status = inb(0x64u);
        if ((controller_status & 0x01u) == 0) return -1;
        raw = inb(0x60u);
        if (controller_status & 0x20u) {
            ps2_mouse_consume_byte(raw);
            return -1;
        }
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
    if (code == 0x38u) {
        if (extended_prefix) altgr_pressed = !released;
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
            case 0x1C: return '\n'; // Numeric keypad Enter.
            case 0x35: return '/';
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
