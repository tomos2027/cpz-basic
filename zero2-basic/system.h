// system.h - System platform layer for CardputerZero:
// WAIT timing, sleep flag, sleep and reset.
// Timing is driven by plat_service() (kernel.cpp), which advances
// the 60 Hz tick (frames, psg_tick, render, key repeat) and pumps
// USB keyboard input, so waiting here keeps the machine responsive
// and ESC (stopExecute) can interrupt, like on hardware.
#ifndef __SYSTEM_H__
#define __SYSTEM_H__

static void system_init() {
	// Nothing to initialize in stage 1.
}

int getSleepFlag() {
	return IJB_btn(0);	// always 0 in stage 1 (no boot button)
}

static void IJB_sleep() {
	// Stage 1 stub: no dormant/wake hardware path yet. SLEEP
	// returns immediately instead of powering down.
}

S_INLINE void IJB_reset() {
	// Ask the kernel to reboot, then keep servicing until
	// ijb_service() unwinds to ijb_run() via longjmp.
	plat_request_reboot();
	for (;;) {
		ijb_service();
	}
}

static int IJB_wait(int n, int active) {
	if (n < 0) {
		// Line-count wait: _g.linecnt advances 261 per tick in
		// this port (one frame's worth of scanlines at 60 Hz).
		int target = (int)_g.linecnt - n;
		while ((int)_g.linecnt < target) {
			ijb_service();
			if (_g.key_flg_esc)
				return 1;
		}
		return 0;
	}
	// n is in 1/60 s units, for both the active and the
	// (originally deep-sleep) inactive form; stage 1 has no
	// deep sleep, so both wait normally with input serviced.
	(void)active;
	unsigned long start = plat_time_us();
	unsigned long goal = (unsigned long)n * 16667;	// 1000000/60
	while (plat_time_us() - start < goal) {
		ijb_service();
		if (_g.key_flg_esc)
			return 1;
	}
	return 0;
}

#endif
