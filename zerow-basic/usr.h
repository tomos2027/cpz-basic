// usr.h - USR function for CardputerZero.
// Stub: the Pico/ARM32 USR calling convention (Thumb code called
// with +1 address, __aeabi helpers) does not exist on AArch64, so
// USR() always returns 0 in stage 1. Known incompatibility, see
// STAGE1_NOTES section 8-4.
#ifndef __USR_H__
#define __USR_H__

S_INLINE int IJB_usr(int ad, int n) {
	(void)ad;
	(void)n;
	return 0;
}

#endif
