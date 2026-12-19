// config.h - CPZ BASIC platform configuration for the original
// Raspberry Pi Zero W. Adapted from the CardputerZero port's
// config.h. The IchigoJam_BASIC core includes this header from
// random.h, so it must not include anything platform-specific.
#ifndef __CONFIG_H__
#define __CONFIG_H__

#define ICHIGOJAM

#define PLATFORM_RPIZEROW 13
#define VER_PLATFORM PLATFORM_RPIZEROW

#define IJB_VER_STR 1.6.1

// Boot title (display-only; VER() reports the core version 16100,
// VER(1) PLATFORM_RPIZEROW, VER(2) the keyboard layout, as on
// CardputerZero).
#define IJB_TITLE "CPZ BASIC ZeroW 1.0.0\n"

#define ENABLE_I2C_BPS

// Number of SAVE/LOAD slots (microSD files CPZB00.TXT-CPZB99.TXT
// in the card's "CPZB" folder, see storage.h). Same layout as the
// CardputerZero, so program files are directly interchangeable.
#define N_FLASH_STORAGE 100

#define VERSION15

// EXT_IOT is not defined: no I2C device at 0x4F on this board.

#endif
