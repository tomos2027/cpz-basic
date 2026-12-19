// plat_bridge.h - bridge between the Circle kernel TU (kernel.cpp)
// and the CPZ BASIC TU (ijb.cpp) on the Raspberry Pi Zero W.
// Adapted from the CardputerZero port's plat_bridge.h: the Grove /
// PbHub / M5IOE1 / TCA8418 / battery parts are gone, replaced by
// direct 40-pin-header GPIO access (plat_gpio_*) and a plain
// I2C1 bus on GPIO2/3. Plain C linkage only, so the
// IchigoJam_BASIC core headers (which define their own uint/uint8
// types) never have to be mixed with Circle headers in one
// translation unit.
#ifndef PLAT_BRIDGE_H
#define PLAT_BRIDGE_H

#ifdef __cplusplus
extern "C" {
#endif

// ---- implemented in ijb.cpp, called from kernel.cpp ----

// Runs the BASIC init + REPL loop. Returns only when a reboot
// was requested (RESET command or Ctrl+Alt+Del on the USB keyboard).
void ijb_run(void);

// One USB HID boot-protocol keyboard report (called at task level
// from plat_service(), never from interrupt context).
void ijb_key_report(unsigned char modifiers, const unsigned char keys[6]);

// 60 Hz tick: frames/linecnt advance, psg_tick(), key repeat, render.
void ijb_tick_60hz(void);

// USB keyboard LED byte (bit0 NumLock, bit1 CapsLock, bit2 ScrollLock)
// reflecting the current BASIC keyboard state.
int ijb_led_status(void);

// Fill nFrames stereo frames (interleaved signed 16-bit, the
// mono mix on both channels) with the tone synth's output.
// Called at task level from the kernel's PCM pump; returns the
// number of frames written (always nFrames).
unsigned ijb_sound_fill(short *pBuffer, unsigned nFrames);

// ---- implemented in kernel.cpp, called from ijb.cpp ----

// Hands the HDMI frame buffer to the BASIC side before ijb_run().
// buffer is the CPU address of the frame buffer (32bpp), pitch in bytes.
void plat_set_fb(unsigned int buffer, unsigned width, unsigned height,
                 unsigned pitch);

// Periodic service: USB plug-and-play update, keyboard attach,
// pending keyboard report dispatch, 60 Hz tick dispatch, LED update.
// Returns 1 when a reboot was requested, otherwise 0.
int plat_service(void);

// ---- display select ----

// The selected main display: 0 = internal LCD (does not exist on
// the Pi Zero W: always unavailable), 1 = HDMI, 2 = external SPI
// LCD (ILI9341 320x240 or ST7796 480x320) wired to the 40-pin
// header (see kernel.cpp). At boot the external panel is selected
// when it answers its ID read, otherwise HDMI. The HDMI signal
// always carries the BASIC picture; selecting HDMI only stops the
// LCD mirror rendering (there is no second backlight to manage).

// 1 when an LCD panel is selected (target 2) and that panel was
// initialized successfully. The BASIC side mirrors its VRAM
// rendering to the LCD only then.
int plat_lcd_ready(void);

// Copy a rectangle of RGB565 pixels (host byte order, row-major,
// w*h entries) to the selected LCD panel at position (x, y).
// The logical area is 320x240 (ILI9341) or 480x320 (ST7796); the
// kernel serializes the pixels big-endian. A no-op while HDMI is
// selected.
void plat_lcd_blit(int x, int y, int w, int h,
                   const unsigned short *pixels);

// Select the main display (0/1/2 as above). Returns 1 when the
// requested display is available and is now selected; on 0
// (target 0, an unavailable external panel, or anything out of
// range) the previous selection stays in effect and the BASIC
// side raises an Illegal argument error for an explicit request.
int plat_display_set_target(int target);

// The currently selected display (0/1/2 as above).
int plat_display_target(void);

// Width/height in pixels of the selected LCD panel (320x240
// ILI9341, 480x320 ST7796; 320x170 while HDMI is selected, the
// internal panel's former size). The BASIC renderer asks every
// frame, so a switch takes effect immediately.
int plat_lcd_panel_w(void);
int plat_lcd_panel_h(void);

// ---- 40-pin header general-purpose I/O ----

// BASIC ports 1-16 are header GPIOs (BCM numbering, see
// GPIO_PORT_PINS in kernel.cpp):
//   1=2, 2=3, 3=4, 4=17, 5=27, 6=22, 7=23, 8=24,
//   9=10, 10=9, 11=11, 12=25, 13=8, 14=7, 15=12, 16=13
// GPIO14/15 (UART) and GPIO18/19 (free) are deliberately not
// mapped. Inputs default to input with the SoC pull-up enabled
// (GPIO2/3 already carry the board's 1.8 kohm I2C pull-ups).
// PWM is available on ports 15/16 (GPIO12/13, hardware PWM
// channels 1/2, fixed 50 Hz; the requested plen/period ratio is
// applied as the duty). There is no ADC: ANA() returns 0.

// Drive one port (1-16) as an output (st != 0: high). Returns 1
// on success, 0 on an invalid port.
int plat_gpio_out(int port, int st);

// Drive all 16 ports from bits 0-15 of a bitmap (bit n-1 = port n).
// Returns 1 on success.
int plat_gpio_out_all(int bits);

// Input bitmap, bit n-1 = port n. A port that is currently an
// output reports its driven state.
int plat_gpio_in(void);

// Hardware PWM on a port. Ports 15/16 only (GPIO12/13); returns 0
// for other ports. plen and len are in 0.01 ms units like the
// core's PWM command (len <= 0: period defaults to 2000); the
// fixed 50 Hz output keeps the plen/period duty ratio.
void plat_gpio_pwm(int port, int plen, int len);

// Return all ports to inputs and stop the PWM outputs (the CLO
// command).
void plat_gpio_reset(void);

// On-board LED command (the Zero W activity LED (GPIO47), active low,
// handled by Circle's CActLED). on != 0 lights it.
void plat_led(int on);

// ---- I2C1 on GPIO2/3 ----

// Set the I2C clock in Hz (the BPS command).
void plat_i2c_set_clock(unsigned hz);

// Plain I2C1 write / read. Return the number of bytes
// transferred, or -1 on error (e.g. no ACK from the address).
int plat_i2c_write(unsigned addr, const unsigned char *data,
                   unsigned len);
int plat_i2c_read(unsigned addr, unsigned char *data, unsigned len);

// I2C1 write followed by a repeated-start read. 0 = success,
// -1 = error.
int plat_i2c_write_read(unsigned addr, const unsigned char *wdata,
                        unsigned wlen, unsigned char *rdata,
                        unsigned rlen);

// ---- UART0 on GPIO14/15 ----

// The UART is the PL011 UART0 that Circle's serial device already
// runs for the kernel log (115200 8N1 at boot). plat_uart_set_baud
// re-initializes the device, so the log output changes baud rate
// together with the BASIC UART.
void plat_uart_set_baud(unsigned baud);

// Next received UART byte (0-255), or -1 when none is available.
// Polled from the BASIC side's service loop; never blocks.
int plat_uart_read(void);

// Send one raw byte (no NL translation), waiting for TX FIFO
// space like CSerialDevice::Write does.
void plat_uart_write(unsigned char c);

// ---- microSD storage ----

// Mount the boot microSD's FAT partition (idempotent, retried on
// each call until it succeeds). Returns 1 when the card is ready.
int plat_sd_prepare(void);

// Read the file for slot n into data (at most maxsize bytes).
// Returns the number of bytes read (>= 0), or -1 when the slot
// has no file or the card is unavailable.
int plat_sd_load(int slot, void *data, unsigned maxsize);

// Write size bytes from data to the file for slot n (created or
// truncated, flushed to the card before returning).
// 0 = success, 1 = error.
int plat_sd_save(int slot, const void *data, unsigned size);

// ---- keyboard layout config ----

// Load the persisted USB keyboard layout (the KBD command's
// choice) from the config file "CPZB/KBD.TXT" on the microSD.
// Returns -1 while the card is not ready yet (mount pending;
// the caller retries later). Any non-negative result is
// final: 0 = US, 1 = JA, where a missing or invalid file
// reads as US.
int plat_kbd_config_load(void);

// Persist the USB keyboard layout (0 = US, 1 = JA) to the
// config file, flushed before returning. 0 = success,
// 1 = error (e.g. card unavailable); the caller keeps the
// in-RAM layout either way.
int plat_kbd_config_save(int mode);

// ---- battery gauge ----

// No battery on the Pi Zero W: always returns -1 (the boot
// title then shows no percentage).
int plat_battery_percent(void);

// Monotonic time in microseconds.
unsigned long plat_time_us(void);

// Hide the boot diagnostics on the HDMI screen (the BASIC side
// calls this when it takes the display over; later kernel log
// lines go to the serial console only).
void plat_bootlog_hide(void);

// Ask the kernel to reboot: the next plat_service() call returns 1
// (used by the BASIC RESET command and Ctrl+Alt+Del handling).
void plat_request_reboot(void);

#ifdef __cplusplus
}
#endif

#endif
