// keyboard.h - USB keyboard platform layer for the Raspberry Pi
// Zero 2 W port. Based on the CardputerZero port's keyboard.h
// (itself modeled on IchigoJam_P/src/keyboard.h): keys are kept
// in the BASIC RAM key buffer, and USB HID reports are converted
// with the Pico port's keycode2ascii tables (keymap_tables.h).
// The report conversion itself (ijb_key_report) lives in ijb.cpp
// and is a port of process_kbd_report() from
// IchigoJam_P/src/hid_app.c.
//
// There is no internal matrix keyboard on this machine: a USB
// keyboard (micro-USB OTG adapter) is the only input device.
// The layout selected with the KBD command applies to it and
// persists in the microSD config file CPZB/KBD.TXT (restored at
// boot by kbd_config_service() below).
#ifndef __KEYBOARD_H__
#define __KEYBOARD_H__

#define KEY_BUF_LEN (SIZE_RAM_KEYBUF - 2)
#define MODE_US 0
#define MODE_JA 1

#define DEFAULT_UARTMODE_TXD 2	// txd 0:disable, 1:only text, 2:with ctrl, +4:echo back mode, +8:screen off
#define DEFAULT_UARTMODE_RXD 1	// rxd 0:disable, 1:enable
#define UART_DEFAULT_BPS 115200

volatile static char* keybuf = (char*)(ram + (OFFSET_RAM_KEYBUF + 1));
struct keyflg_def key_flg;
uint8_t keycode2ascii[128][4];
static int uart_baudrate = UART_DEFAULT_BPS;

// Last USB HID keyboard report, kept for IJB_btn() (same role as
// prev_report in the Pico port's hid_app.c).
struct ijb_kbd_report {
	uint8 modifier;
	uint8 reserved;
	uint8 keycode[6];
};
struct ijb_kbd_report prev_report;

// Long-press auto-repeat state (port of "struct long_press lp"
// in the Pico port's hid_app.c, plus putc_long_press_key() timing).
struct ijb_long_press {
	uint8 last_char;
	int is_first_putc;
	unsigned long last_key_report_time;	// plat_time_us()
};
static struct ijb_long_press lp = { 0, 1, 0 };

// Current USB keyboard layout. VER(2) reads this through
// key_getKeyboardID(), so it tracks the KBD command and the
// boot-time restore.
static int kbd_mode = MODE_US;
static int kbd_config_done = 0;	// persisted layout restored
static int kbd_user_set = 0;	// KBD ran: restore must not override

static inline uint key_getKeyboardID() {
	return (uint)kbd_mode;
}

static void set_keymap(uint mode) {
	if (mode == MODE_JA) {
		memcpy((uint8*)keycode2ascii, (const uint8*)keycode_to_ascii_ja, sizeof(keycode2ascii));
	} else {
		memcpy((uint8*)keycode2ascii, (const uint8*)keycode_to_ascii_us, sizeof(keycode2ascii));
	}
}

S_INLINE void IJB_kbd(uint mode) {
	mode = !!mode;	// US or JA only
	kbd_mode = (int)mode;
	kbd_user_set = 1;
	set_keymap(mode);
	// Persist the choice so the next boot restores it.
	// A write failure (card not ready) is silent: the new
	// layout still applies until reset.
	plat_kbd_config_save((int)mode);
}

// One-shot restore of the persisted USB layout, called from
// ijb_service() in ijb.cpp. The microSD mount is lazy and
// retried, so while the card is not ready this simply tries
// again on a later pass; once the load succeeds (a
// missing/invalid file reads as US) the restore is final. An
// explicit KBD command cancels a pending restore, so a late
// mount can never override the user's choice.
static void kbd_config_service() {
	if (kbd_config_done || kbd_user_set) {
		return;
	}
	int mode = plat_kbd_config_load();
	if (mode < 0) {
		return;	// card not ready yet
	}
	kbd_config_done = 1;
	kbd_mode = mode ? MODE_JA : MODE_US;
	set_keymap((uint)kbd_mode);
}

INLINE void uart_init_IJ() {
	_g.uartmode_txd = DEFAULT_UARTMODE_TXD;
	_g.uartmode_rxd = DEFAULT_UARTMODE_RXD;
}

S_INLINE void IJB_uart(int16 txd, int16 rxd) {
	_g.uartmode_txd = txd;
	_g.uartmode_rxd = rxd;
}

// The UART is the PL011 UART0 on GPIO14/15 (the kernel logger
// shares the device). Received bytes are pumped into the key
// buffer by ijb_service() in ijb.cpp while reception is enabled.
static inline void uart_putc(char c) {
	plat_uart_write((unsigned char)c);
}

STATIC void put_chr(char c) {
	if (_g.uartmode_txd & 3) { // 1.3b2
		uart_putc(c);
	}
	if (!(_g.uartmode_txd & 8)) { // 1.3b11
		screen_putc(c);
	}
}

void key_pushc(char c) {
	if (*keybuf < KEY_BUF_LEN) {
		(*keybuf)++;
		keybuf[(uint8)*keybuf] = c;
	}
}

void key_push(char* s) { // for function keys
	for (;;) {
		char c = *s++;
		if (!c)
			break;
		key_pushc(c);
	}
}

int key_getKey() {
	if (!*keybuf) {
		return -1; // 1.2b19
	}
	int res = keybuf[1];
	(*keybuf)--;
	for (uint8 i = 0; i < *keybuf; i++)
		keybuf[i + 1] = keybuf[i + 2];
	return res;
}

void key_clearKey() {
	*keybuf = 0;
}

void uart_bps(int n) { // 0:115200, -1:57600, -2:38400
	if (n == 0) {
		n = 115200;
	} else if (n == -1) {
		n = 57600;
	} else if (n == -2) {
		n = 38400;
	} else if (n <= -100) {
		n *= -100;
	}
	uart_baudrate = n;
	// The value reaches the PL011 (the kernel re-initializes
	// the shared serial device at this rate).
	plat_uart_set_baud((unsigned)n);
}

// Called from the 60 Hz tick: generate auto-repeat for the held key,
// with the Pico port's timing (500 ms first, then every 100 ms).
static void plat_key_repeat_service() {
	if (!lp.last_char) {
		return;
	}
	unsigned long interval = lp.is_first_putc ? 500000 : 100000;
	unsigned long now = plat_time_us();
	if (now - lp.last_key_report_time > interval) {
		lp.last_key_report_time = now;
		key_pushc((char)lp.last_char);
		lp.is_first_putc = 0;
	}
}

INLINE int stopExecute() {
	ijb_service();
	return _g.key_flg_esc;
}

#endif
