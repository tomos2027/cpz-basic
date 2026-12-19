#
# Makefile - Raspberry Pi Zero 2 W CPZ BASIC (port of the
# CardputerZero CPZ BASIC to a regular Pi Zero 2 W). The BASIC
# core and the include-only platform layers are shared or
# adapted from cardputerzero-basic/; this directory carries its
# own kernel.cpp/kernel.h (HDMI-only display, HDMI sound,
# 40-pin-header GPIO instead of the Grove/PbHub, no internal
# keyboard/LCD/codec/battery), io.h, i2c.h, ext_ws.h,
# keyboard.h and display.h adaptations, and the same local
# copies of basic.h/ram.h/psg.h/tokens_v1.5.h (program area
# enlarged to 8192 bytes, stage 15 MML extensions, LCD alias
# keyword).
#
# Built outside the Circle tree against the already-configured
# Circle in ../circle (configure -r 3 -p aarch64-none-elf-, libs
# built with ./makeall). The IchigoJam_BASIC core headers are used
# read-only from ../ichigojam-firm. The SDCard and FatFs addons
# must be built once first:
#   make -C ../circle/addon/SDCard
#   make -C ../circle/addon/fatfs
# (ChaN FatFs is used for storage because Circle's own
# CFATFileSystem only supports the root directory, while the
# SAVE/LOAD files live in the "CPZB" folder on the card.)

CIRCLEHOME = ../circle

OBJS	= main.o kernel.o ijb.o

LIBS	= $(CIRCLEHOME)/addon/SDCard/libsdcard.a \
	  $(CIRCLEHOME)/addon/fatfs/libfatfs.a \
	  $(CIRCLEHOME)/lib/sound/libsound.a \
	  $(CIRCLEHOME)/lib/usb/libusb.a \
	  $(CIRCLEHOME)/lib/input/libinput.a \
	  $(CIRCLEHOME)/lib/fs/libfs.a \
	  $(CIRCLEHOME)/lib/libcircle.a

# -fpermissive / -Wno-write-strings: the BASIC core is C code
# compiled as C++ in this single-TU layout (same approach as other
# C++ hosted ports); these flags downgrade the C-isms it relies on.
CFLAGS	+= -I. -I../ichigojam-firm/IchigoJam_BASIC \
	   -I$(CIRCLEHOME)/addon \
	   -fpermissive -Wno-write-strings -Wno-narrowing

include $(CIRCLEHOME)/Rules.mk

-include $(DEPS)
