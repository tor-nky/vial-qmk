/* Copyright 2022 QMK / 2026 Satoru NAKAYA <@tor-nky>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

// 参考: quantum/unicode/unicode.c

#include QMK_KEYBOARD_H
#include "utf8.h"
#include "bmp_send_string.h"

// Keycodes used for starting Unicode input on different platforms
#ifndef BMP_UNICODE_KEY_MAC
#    define BMP_UNICODE_KEY_MAC X_LEFT_ALT
#endif
#ifndef BMP_UNICODE_KEY_LNX
#    define BMP_UNICODE_KEY_LNX SS_LCTL(SS_LSFT("u"))
#endif
#ifndef BMP_UNICODE_KEY_WINC
#    define BMP_UNICODE_KEY_WINC X_RIGHT_ALT
#endif

extern unicode_config_t unicode_config;
extern uint8_t          unicode_saved_mods;
extern led_t            unicode_saved_led_state;

void bmp_unicode_input_start(void) {
    unicode_saved_led_state = host_keyboard_led_state();

    // Note the order matters here!
    // Need to do this before we mess around with the mods, or else
    // UNICODE_KEY_LNX (which is usually Ctrl-Shift-U) might not work
    // correctly in the shifted case.
    if (unicode_config.input_mode == UNICODE_MODE_LINUX && unicode_saved_led_state.caps_lock) {
        bmp_send_string(SS_TAP(X_CAPS_LOCK));
    }

    unicode_saved_mods = get_mods(); // Save current mods
    clear_mods();                    // Unregister mods to start from a clean state
    clear_weak_mods();

    switch (unicode_config.input_mode) {
        case UNICODE_MODE_MACOS:
            bmp_send_string(SS_DOWN(BMP_UNICODE_KEY_MAC));
            break;
        case UNICODE_MODE_LINUX:
            bmp_send_string(BMP_UNICODE_KEY_LNX);
            break;
        case UNICODE_MODE_WINDOWS:
            // For increased reliability, use numpad keys for inputting digits
            if (!unicode_saved_led_state.num_lock) {
                bmp_send_string(SS_TAP(X_NUM_LOCK));
            }
            bmp_send_string(SS_DOWN(X_LEFT_ALT)SS_DELAY(UNICODE_TYPE_DELAY)SS_TAP(X_KP_PLUS));
            break;
        case UNICODE_MODE_WINCOMPOSE:
            bmp_send_string(SS_TAP(BMP_UNICODE_KEY_WINC)"u");
            break;
        case UNICODE_MODE_EMACS:
            // The usual way to type unicode in emacs is C-x-8 <RET> then the unicode number in hex
            bmp_send_string(SS_LCTL("x")"8\n");
            break;
    }

    bmp_send_string(SS_DELAY(UNICODE_TYPE_DELAY));
}

void bmp_unicode_input_finish(void) {
    switch (unicode_config.input_mode) {
        case UNICODE_MODE_MACOS:
            bmp_send_string(SS_UP(BMP_UNICODE_KEY_MAC));
            break;
        case UNICODE_MODE_LINUX:
            bmp_send_string(" ");
            if (unicode_saved_led_state.caps_lock) {
                bmp_send_string(SS_TAP(X_CAPS_LOCK));
            }
            break;
        case UNICODE_MODE_WINDOWS:
            bmp_send_string(SS_UP(X_LEFT_ALT));
            if (!unicode_saved_led_state.num_lock) {
                bmp_send_string(SS_TAP(X_NUM_LOCK));
            }
            break;
        case UNICODE_MODE_BSD:  // Windows MS-IME
            bmp_send_string(SS_TAP(X_F5)"\n");
            break;
        case UNICODE_MODE_WINCOMPOSE:
            bmp_send_string("\n");
            break;
        case UNICODE_MODE_EMACS:
            bmp_send_string("\n");
            break;
    }

    set_mods(unicode_saved_mods); // Reregister previously set mods
}

// clang-format off

static void bmp_send_nibble_wrapper(uint8_t digit) {
    if (unicode_config.input_mode == UNICODE_MODE_WINDOWS) {
        bmp_send_string(digit == 0 ? SS_TAP(X_KP_0) :
                        digit == 1 ? SS_TAP(X_KP_1) :
                        digit == 2 ? SS_TAP(X_KP_2) :
                        digit == 3 ? SS_TAP(X_KP_3) :
                        digit == 4 ? SS_TAP(X_KP_4) :
                        digit == 5 ? SS_TAP(X_KP_5) :
                        digit == 6 ? SS_TAP(X_KP_6) :
                        digit == 7 ? SS_TAP(X_KP_7) :
                        digit == 8 ? SS_TAP(X_KP_8) :
                        digit == 9 ? SS_TAP(X_KP_9) :
                        digit == 10 ? "a" :
                        digit == 11 ? "b" :
                        digit == 12 ? "c" :
                        digit == 13 ? "d" :
                        digit == 14 ? "e" :
                                      "f");
        return;
    }
    // send_nibble(digit);
    char str[2] = "\0\0";
    switch (digit & 0xF) {
        case 0 ... 9:
            str[0] = digit + '0';
            break;
        case 10 ... 15:
            str[0] = digit - 10 + 'a';
            break;
    }
    bmp_send_string(str);
}

// clang-format on

static void bmp_register_hex32(uint32_t hex) {
    bool first_digit        = true;
    bool needs_leading_zero = (unicode_config.input_mode == UNICODE_MODE_WINCOMPOSE);
    for (int i = 7; i >= 0; i--) {
        // Work out the digit we're going to transmit
        uint8_t digit = ((hex >> (i * 4)) & 0xF);

        // If we're still searching for the first digit, and found one
        // that needs a leading zero sent out, send the zero.
        if (first_digit && needs_leading_zero && digit > 9) {
            bmp_send_nibble_wrapper(0);
        }

        // Always send digits (including zero) if we're down to the last
        // two bytes of nibbles.
        bool must_send = i < 4;

        // If we've found a digit worth transmitting, do so.
        if (digit != 0 || !first_digit || must_send) {
            bmp_send_nibble_wrapper(digit);
            first_digit = false;
        }
    }
}

void bmp_register_unicode(uint32_t code_point) {
    if (code_point > 0x10FFFF || (code_point > 0xFFFF && unicode_config.input_mode == UNICODE_MODE_WINDOWS)) {
        // Code point out of range, do nothing
        return;
    }

    bmp_unicode_input_start();
    if (code_point > 0xFFFF && unicode_config.input_mode == UNICODE_MODE_MACOS) {
        // Convert code point to UTF-16 surrogate pair on macOS
        code_point -= 0x10000;
        uint32_t lo = code_point & 0x3FF, hi = (code_point & 0xFFC00) >> 10;
        bmp_register_hex32(hi + 0xD800);
        bmp_register_hex32(lo + 0xDC00);
    } else {
        bmp_register_hex32(code_point);
    }
    bmp_unicode_input_finish();
}

void bmp_send_unicode_string(const char *str) {
    if (!str) {
        return;
    }

    while (*str) {
        int32_t code_point = 0;
        str                = decode_utf8(str, &code_point);

        if (code_point >= 0) {
            bmp_register_unicode(code_point);
        }
    }
}
