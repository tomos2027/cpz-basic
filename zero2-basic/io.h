// io.h - GPIO / analog / PWM platform layer for the Raspberry
// Pi Zero 2 W port. Unlike the CardputerZero (which had no GPIO
// of its own and used an M5Stack PbHub on the Grove connector),
// the BASIC ports here are the 40-pin header GPIOs directly, in
// ascending BCM order (see plat_bridge.h / kernel.cpp):
//   1=4, 2=7, 3=8, 4=9, 5=10, 6=11, 7=12, 8=13,
//   9=16, 10=17, 11=18, 12=19, 13=22, 14=23, 15=26, 16=27
// GPIO0/1 (ID EEPROM), GPIO2/3 (the I2C1 bus of the I2CR/I2CW
// commands) and GPIO14/15 (the UART) are deliberately not
// mapped. Inputs are input with pull-up (GPIO12/13 too, unlike
// the old CardputerZero EXT port 16 note - no level translator
// here). PWM works on ports 7/8 (GPIO12/13, the SoC's hardware
// PWM channels, fixed 50 Hz; the plen/period duty ratio is kept,
// like the PbHub backend of the CardputerZero port). There is no
// ADC on the SoC: ANA() returns 0. WS.LED is a no-op (no
// bit-banged WS2812 support in this port, see ext_ws.h). The LED
// command lights the on-board activity LED (GPIO29, active low,
// handled by Circle's CActLED - it also blinks on microSD
// access, so it may flicker while a program is saving).
// IJB_btn() is genuinely implemented from the USB keyboard state
// like the Pico port (cursor keys / space / X, and keycode
// checks).
#ifndef __IO_H__
#define __IO_H__

void io_init() {
	// Nothing to initialize: the header pins are created as
	// inputs with pull-up by the kernel's CKernel constructor.
}

// LED command: on != 0 lights the activity LED.
S_INLINE void IJB_led(int on) {
	plat_led(on);
}

void IJB_out(int port, int st) {
	if (port == 0) {
		// Bitmap form: bits 0-15 drive the header ports.
		plat_gpio_out_all(st);
	} else if (1 <= port && port <= 16) {
		plat_gpio_out(port, st);
	}
	// Out-of-range ports are silently ignored, like on the
	// Pico port / the CardputerZero with no PbHub connected.
}

int IJB_in() {
	return plat_gpio_in();
}

S_INLINE int IJB_ana(int n) {
	// The BCM2710A1 has no ADC. Always 0, like the CardputerZero
	// with no PbHub connected (never an error, to keep analog
	// code portable).
	(void)n;
	return 0;
}

void IJB_pwm(int port, int plen, int len) {
	// Hardware PWM on ports 7/8 only (GPIO12/13). Other ports
	// have no PWM channel here; the command does nothing on
	// them, like the CardputerZero with no PbHub connected.
	plat_gpio_pwm(port, plen, len);
}

S_INLINE void IJB_clo() {
	plat_gpio_reset();
}

// Same semantics as the Pico port, reading prev_report (the last
// USB keyboard report) instead of GPIO for BTN.
int IJB_btn(int n) {
	if (n < 0) {
		int res = 0;
		for (uint8 i = 0; i < 6; i++) {
			uint8 keycode = prev_report.keycode[i];
			uint8 ascii = keycode < 128 ? keycode2ascii[keycode][0] : 0;
			switch (ascii) {
			case 28:	// LEFT
				res |= 1 << 0;
				break;
			case 29:	// RIGHT
				res |= 1 << 1;
				break;
			case 30:	// UP
				res |= 1 << 2;
				break;
			case 31:	// DOWN
				res |= 1 << 3;
				break;
			case ' ':
				res |= 1 << 4;
				break;
			case 'x':
				res |= 1 << 5;
				break;
			}
		}
		return res;
	} else if (n == 0) {
		return 0;	// no BTN button on this machine
	} else {
		for (uint8 i = 0; i < 6; i++) {
			uint8 keycode = prev_report.keycode[i];
			if (0 < keycode && keycode < 128) {
				if (n == keycode2ascii[keycode][0] || n == keycode2ascii[keycode][1]) {
					return 1;
				}
			}
		}
		return 0;
	}
}

#endif
