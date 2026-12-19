// ext_ws.h - WS2812 LED extension for the Raspberry Pi Zero 2 W.
// The CardputerZero drove a WS2812 strip through the M5Stack
// PbHub's RGB LED registers, which generated the timing-critical
// waveform on the unit's own MCU. The SoC has no such helper and
// this port does not bit-bang WS2812 timing, so WS.LED is a
// no-op here (like the CardputerZero with no PbHub connected).
#ifndef __EXT_WS_H__
#define __EXT_WS_H__

S_INLINE void ws_out(int port, int nled, int repeat) {
	(void)port;
	(void)nled;
	(void)repeat;
}

#endif
