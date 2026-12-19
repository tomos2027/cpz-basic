// ijb.cpp - CPZ BASIC translation unit for the Raspberry Pi
// Zero W port (32-bit RASPPI=1 build).
//
// Single-TU layout modeled on the Pico port (IchigoJam_P): the
// header-only IchigoJam_BASIC core is included together with this
// port's platform headers (config/keyboard/display/io/system/sound/
// storage/i2c/ext_ws/usr/mainc_funcs), and the REPL at the bottom
// follows IchigoJam_P/src/main.c. The Circle kernel (kernel.cpp)
// talks to this TU only through plat_bridge.h.
//
// Adapted from the CardputerZero port's ijb.cpp: the internal
// matrix keyboard (TCA8418 + M5IOE1 LED composition) is gone - a
// USB keyboard is the only input device - and the Grove UART RX
// gate became a plain UART RX join (the UART lives on GPIO14/15
// and needs no mode switching).
//
// Platform timing model: there is no timer interrupt on this side.
// ijb_service() (called from the REPL loop, IJB_wait and
// stopExecute) lets the kernel pump USB input and advance the
// 60 Hz tick, which drives frames/linecnt, psg_tick(), key
// auto-repeat and frame buffer rendering.

#define IJB_BUILD 0
#define IJB_VER 161
#define printf(...)	// like the Pico port's IJB_PICO_NO_PRINT

#include "plat_bridge.h"
#include <circle/setjmp.h>

// Forward declaration: defined at the bottom of this file, used by
// platform headers (stopExecute, IJB_wait, video_waitSync, ...).
static void ijb_service(void);

// IchigoJam_BASIC core (same include order as IchigoJam_P's
// all_includes.h, minus the pico-sdk/PicoDVI/TinyUSB parts).
#include "config.h"
#include "ichigojam-stddef.h"
// This port's ram.h is included before the remaining core headers
// (it needs ichigojam-stddef.h's types, hence this position). It
// is a copy of the core's ram.h with SIZE_RAM_LIST enlarged to
// (8192 + 2); once its include guard is set, the core's own ram.h
// (included by screen.h and basic.h below) is skipped, so the
// enlarged layout applies to the whole translation unit. This
// port's basic.h (a copy with IJB_SIZEOF_LIST (8192 + 2)) is
// likewise picked up instead of the core's, because this file's
// directory is searched first for quoted includes.
#include "ram.h"
#include "random.h"
#include "lang.h"
#include "vars.h"
#include "screen.h"
#include "error.h"
#include "psg.h"
#include "basic.h"

// Key conversion tables (used by keyboard.h's set_keymap()).
#include "keymap_tables.h"

// Platform layer.
#include "i2c.h"
#include "storage.h"
#include "keyboard.h"
#include "display.h"
#include "io.h"
#include "system.h"
#include "sound.h"
#include "ext_ws.h"
#include "mainc_funcs.h"
#include "usr.h"

// Romaji-kana conversion (core header; uses key_pushc, so it comes
// after keyboard.h, as in the Pico port's include order).
#include "romajikana.h"

// ----------------------------------------------------------------
// Bridge functions called from kernel.cpp
// ----------------------------------------------------------------

static jmp_buf s_reboot_jmp;
static int s_in_service;

static void ijb_service(void) {
	if (s_in_service)
		return;
	s_in_service = 1;
	// Restore the persisted USB keyboard layout before any
	// pending key report is dispatched, retrying while the
	// microSD mount is still pending (no-op once restored or
	// once KBD has been used).
	kbd_config_service();
	int reboot = plat_service();
	// UART receive: while reception is enabled (the UART
	// command's rxd mode), bytes arriving on the UART0
	// (GPIO14/15) join the key input, mirroring the Pico
	// port's UART RX interrupt.
	if (_g.uartmode_rxd) {
		for (int i = 0; i < 64; i++) {
			int c = plat_uart_read();
			if (c < 0)
				break;
			key_pushc((char)c);
		}
	}
	s_in_service = 0;
	if (reboot)
		longjmp(s_reboot_jmp, 1);
}

void plat_set_fb(unsigned int buffer, unsigned width, unsigned height,
                 unsigned pitch) {
	s_fb_addr = buffer;
	s_fb_width = width;
	s_fb_height = height;
	s_fb_pitch = pitch;
	fb_setup();
	s_prev_valid = 0;
}

int ijb_led_status(void) {
	// USB LED byte: bit1 = CapsLock. The core's key_flg.caps is
	// inverted against PC convention (caps=1 at boot produces
	// uppercase letters); light the LED in the lowercase mode.
	return key_flg.caps ? 0 : 2;
}

unsigned ijb_sound_fill(short* buf, unsigned nFrames) {
	// PCM pump entry for the kernel side: the synth itself
	// lives in sound.h and reads _g.psgtone directly.
	return snd_fill_pcm(buf, nFrames);
}

void ijb_tick_60hz(void) {
	frames++;
	_g.linecnt += 261;	// one frame of scanlines, as on the Pico port
	psg_tick();
	plat_key_repeat_service();
	plat_render();
	lcd_render();	// LCD mirror (no-op while no LCD panel exists)
}

// ----------------------------------------------------------------
// USB keyboard report conversion.
// Port of process_kbd_report() in IchigoJam_P/src/hid_app.c,
// including function keys, caps semantics and kana toggling.
// Differences: no deep-sleep early return (no deep sleep here),
// time source is plat_time_us().
// ----------------------------------------------------------------

static int find_key_in_report(const struct ijb_kbd_report* report, uint8 keycode) {
	for (int i = 0; i < 6; i++) {
		if (report->keycode[i] == keycode)
			return 1;
	}
	return 0;
}

static void toggle_kana_mode() {
	key_flg.kana = !key_flg.kana;
	_g.key_kana_buf_0 = _g.key_kana_buf_1 = 0;
}

static void delete_line_and_key_push(char* s) {
	key_pushc(24);
	key_push(s);
}

static void put_function_key(uint8 key) {
	switch (key) {
	case 0x3a: // F1
		key_push((char*)"\x13\x0c");
		break;
	case 0x3b: // F2
		delete_line_and_key_push((char*)"LOAD");
		break;
	case 0x3c: // F3
		delete_line_and_key_push((char*)"SAVE");
		break;
	case 0x3d: // F4
		delete_line_and_key_push((char*)"LIST\n");
		break;
	case 0x3e: // F5
		delete_line_and_key_push((char*)"RUN\n");
		break;
	case 0x3f: // F6
		delete_line_and_key_push((char*)"?FREE()\n");
		break;
	case 0x40: // F7
		delete_line_and_key_push((char*)"OUT0\n");
		break;
	case 0x41: // F8
		delete_line_and_key_push((char*)"VIDEO1\n");
		break;
	case 0x42: // F9
		delete_line_and_key_push((char*)"FILES");
		break;
	case 0x43: // F10
		delete_line_and_key_push((char*)"SWITCH\n");
		break;
	case 0x44: // F11
		key_pushc(0x0c);
		break;
	case 0x45: // F12
		key_pushc(24);
		break;
	default:
		break;
	}
}

void ijb_key_report(unsigned char modifiers, const unsigned char keys[6]) {
	static uint8 last_keycode = 0;

	struct ijb_kbd_report report;
	report.modifier = modifiers;
	report.reserved = 0;
	for (int i = 0; i < 6; i++)
		report.keycode[i] = keys[i];

	lp.last_key_report_time = plat_time_us();
	int no_keycode = 1;
	int should_reset_last_char = 1;
	const int is_ctrl = modifiers & 0x11;	// L/R Ctrl
	const int is_shift = modifiers & 0x22;	// L/R Shift
	const int is_alt = (modifiers & 0x44)	// L/R Alt
		|| find_key_in_report(&report, NOCHG);
	for (int i = 0; i < 6; i++) {
		uint8 keycode = report.keycode[i];
		if (keycode) {
			no_keycode = 0;
			if (find_key_in_report(&prev_report, keycode)) {
				// key is being held
				if (keycode == last_keycode) {
					should_reset_last_char = 0;
				}
			} else {
				// key was newly pressed
				int mods = ((is_alt ? 1 : 0) << 1) | (is_shift ? 1 : 0);
				uint8 ch = 0;
				if (keycode >= 128) {
					if (keycode == UNDBAR) {
						ch = '_';
					} else if (keycode == JAKANA) {
						toggle_kana_mode();
					} else if (keycode == YENPIPE) {
						ch = is_shift ? '|' : '\\';
					}
				} else {
					ch = keycode2ascii[keycode][mods];
				}

				if (is_ctrl && ch == ' ') {
					toggle_kana_mode();
				} else if (ch == 0) {
					if (keycode == 0x48) {	// Pause/Break = F12
						keycode = 0x45;
					}
					if (0x3a <= keycode && keycode <= 0x45) {
						put_function_key(keycode);
					} else if (keycode == 0x39) {	// CapsLock
						key_flg.caps = !key_flg.caps;
					}
				} else {
					if (key_flg.caps) {
						if ('a' <= ch && ch <= 'z') {
							ch -= 32;
						} else if ('A' <= ch && ch <= 'Z') {
							ch += 32;
						}
					}
					if (key_flg.kana) {
						ch = romajikana_input(ch);
					}
					if (ch == ESC) {
						_g.key_flg_esc = 1;
					}
					key_pushc(ch);
				}
				lp.last_char = ch;
				lp.is_first_putc = 1;
				last_keycode = keycode;
				should_reset_last_char = 0;
			}
		}
	}

	if (no_keycode) {
		if (is_ctrl && is_shift) {
			toggle_kana_mode();
		}
		if (is_ctrl && is_alt) {
			key_flg.insert = !key_flg.insert;
		}
	}
	if (should_reset_last_char) {
		lp.last_char = 0;
	}
	prev_report = report;
}

// ----------------------------------------------------------------
// Init + REPL (modeled on IchigoJam_P/src/init.h ichigojam_init()
// and IchigoJam_P/src/main.c main()).
// ----------------------------------------------------------------

static void ichigojam_init() {
	// The BASIC screen takes the HDMI display over now (its first
	// render repaints everything): hide the boot diagnostics.
	plat_bootlog_hide();

	SCREEN_W = CHAR_MAX_COLS;
	SCREEN_H = CHAR_MAX_ROWS;
	screen_clear();

	key_clearKey();
	key_flg.caps = 1;
	set_keymap(key_getKeyboardID());
	random_init();
	io_init();
	screen_clp();
	sound_init();
	uart_init_IJ();
	i2c0_init();
	flash_init();
	basic_init();

	// Always show the title and prompt; the boot beep sounds
	// (HDMI sound). When a battery gauge answered, the title
	// line would carry a percentage suffix - there is no
	// battery on this machine, so plat_battery_percent()
	// returns -1 and the title stays the plain IJB_TITLE
	// string (the CardputerZero suffix code is kept verbatim).
	psg_beep(10, 3);
	for (int i = 0;; i++) {
		char c = IJB_TITLE[i];
		if (c == '\n') {
			int batt = plat_battery_percent();
			if (batt >= 0) {
				char buf[16];
				int n = 0;
				buf[n++] = ' ';
				buf[n++] = ' ';
				buf[n++] = ' ';
				buf[n++] = ' ';
				buf[n++] = ' ';
				buf[n++] = 'b';
				buf[n++] = 'a';
				buf[n++] = 't';
				buf[n++] = 't';
				buf[n++] = '.';
				if (batt >= 100) {
					buf[n++] = '1';
					buf[n++] = '0';
					buf[n++] = '0';
				} else if (batt >= 10) {
					buf[n++] = (char)('0' + batt / 10);
					buf[n++] = (char)('0' + batt % 10);
				} else {
					buf[n++] = (char)('0' + batt);
				}
				buf[n++] = '%';
				buf[n] = '\0';
				put_str(buf);
			}
			put_chr('\n');
			break;
		}
		put_chr(c);
	}
	put_str("OK\n");
	_g.sleepflg = 0;
}

static void exec(char* s) {
	key_flg.bkinsert = key_flg.insert;
	key_flg.insert = 1;

	_g.screen_insertmode = 1;
	_g.key_flg_esc = 0;
	screen_showCursor(0);
	int res = basic_execute(s);
	if (_g.cursory == -1)
		_g.cursory = 0;
	if (res == BASIC_RESULT_EXECUTE && !noresmode) {
		put_str("OK\n");
	}
	if (res == BASIC_RESULT_STOP_OR_ERR) {
		key_clearKey();
	}

	key_flg.insert = key_flg.bkinsert;
}

void ijb_run(void) {
	if (setjmp(s_reboot_jmp)) {
		return;	// reboot requested (RESET command or Ctrl+Alt+Del)
	}
	ichigojam_init();

	char* linebuf = (char*)ram + OFFSET_RAM_LINEBUF;
	while (1) {
		ijb_service();
		screen_showCursor(1);
		IJB_random(1);
		int ch = key_getKey();
		if (ch <= 0) {
			continue;
		}
		if (_g.uartmode_txd & 4) {	// UART echo back
			uart_putc(ch);
		}
		if (ch == ESC) {
			continue;
		}
		_g.screen_insertmode = key_flg.insert;
		screen_putc(ch);
		if (ch == RETURN) {
			uint8* s = screen_gets();
			if (*s == '\'') {
			} else if (*s != 0) {
				uint8 i;
				for (i = 0; i < N_LINEBUF; i++) {
					linebuf[i] = s[i];
					if (!s[i])
						break;
				}
				if (s[i]) {
					put_str("Too long\n");
				} else {
					linebuf[i] = 0;
					exec(linebuf);
				}
			}
		}
	}
}
