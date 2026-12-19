// mainc_funcs.h - Functions that lived in the core main.c /
// IchigoJam_P/src/mainc_functions.h: PEEK/POKE, RND seed, INPUT,
// BPS. Copied from the Pico port's mainc_functions.h unchanged in
// behavior (they only use core state).
#ifndef __MAINC_FUNCS_H__
#define __MAINC_FUNCS_H__

S_INLINE int IJB_peek(int ad) {
	if (ad < 0) {
		return 0;
	} else if (ad < OFFSET_RAMROM) {
		return CHAR_PATTERN[ad];
	} else if (ad < OFFSET_RAMROM + SIZE_RAM) {
		return ram[ad - OFFSET_RAMROM];
	}
	return 0;
}

S_INLINE void IJB_poke(int ad, int n) {
	ad -= OFFSET_RAMROM;
	if (ad >= 0 && ad < SIZE_RAM) {
		ram[ad] = n;
	}
}

int IJB_random(int n) {
	uint r = rnd();
	if (n <= 0) {
		return 0;
	}
	return (r >> 1) % n;
}

S_INLINE void IJB_random_seed(int n) {
	random_seed(n);
}

STATIC void IJB_input(char** line) {
	screen_showCursor(1);
	key_flg.insert = key_flg.bkinsert;
	int8 ox = _g.cursorx;
	int8 oy = _g.cursory;
	for (;;) {
		if (stopExecute()) {
			break;
		}
		int key = key_getKey();
		if (key == '\n') {
			*line = (char*)(vram + ox + SCREEN_W * oy);
			break;
		} else if (key >= 0 && key != 27 && key != 30 && key != 31 && !((key == '\b' || key == 28) && _g.cursorx == ox)) {
			_g.screen_insertmode = key_flg.insert;

			if (_g.uartmode_txd & 4) { // 1.2b62 UART echo back
				put_chr(key);
			} else {
				screen_putc(key); // 1.2b61
			}
		}
	}
	key_flg.bkinsert = key_flg.insert;
	key_flg.insert = 1;
	_g.screen_insertmode = 1; // update
	screen_showCursor(0);
}

S_INLINE void IJB_bps(int uart, int i2c) {
	uart_bps(uart);
#ifdef ENABLE_I2C_BPS
	i2c0_bps(i2c);
#endif
}

// Declared in basic.h only inside comments in this core version,
// defined here so any reference still links.
S_INLINE int IJB_waitLittle(int n) {
	return IJB_wait(n, 1);
}

S_INLINE void IJB_motor(int ch, int n) {
	(void)ch;
	(void)n;
}

#endif
