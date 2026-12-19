// display.h - HDMI frame buffer display for the Raspberry Pi
// Zero 2 W port.
// The BASIC core owns the character VRAM (32x24 max, 8x8 font);
// this layer rasterizes it into the Circle frame buffer (32bpp)
// handed over via plat_set_fb(). Mirrors the role of
// IchigoJam_P/src/display.h + the vram_to_framebuf conversion in
// IchigoJam_P/src/init.h, including software cursor rendering.
#ifndef __DISPLAY_H__
#define __DISPLAY_H__

#define CHAR_MAX_COLS 32
#define CHAR_MAX_ROWS 24

// Frame buffer parameters, set by plat_set_fb() (ijb.cpp) from the
// values the Circle kernel obtained from CBcmFrameBuffer.
static unsigned int s_fb_addr;
static unsigned s_fb_width;
static unsigned s_fb_height;
static unsigned s_fb_pitch;	// bytes per line
static int s_fb_scale;		// pixel scale of one font pixel (>=1)
static int s_fb_ox;		// origin of the 256x192 (x scale) image
static int s_fb_oy;
static int s_fb_ready;

static void fb_setup() {
	if (!s_fb_addr) {
		s_fb_ready = 0;
		return;
	}
	int sx = (int)(s_fb_width / 256);
	int sy = (int)(s_fb_height / 192);
	s_fb_scale = sx < sy ? sx : sy;
	if (s_fb_scale < 1)
		s_fb_scale = 1;
	s_fb_ox = ((int)s_fb_width - 256 * s_fb_scale) / 2;
	s_fb_oy = ((int)s_fb_height - 192 * s_fb_scale) / 2;
	s_fb_ready = 1;
}

static void fb_clear_all() {
	if (!s_fb_ready)
		return;
	for (unsigned y = 0; y < s_fb_height; y++) {
		unsigned int* row = (unsigned int*)(s_fb_addr + y * s_fb_pitch);
		for (unsigned x = 0; x < s_fb_width; x++)
			row[x] = 0xFF000000;
	}
}

#define FB_FG 0xFFFFFFFFu	// COLOR32(255,255,255,255)
#define FB_BG 0xFF000000u	// COLOR32(0,0,0,255)

// Draw one character cell of the current screen (SCREEN_W x SCREEN_H,
// magnification 1<<_g.screen_big like the Pico port).
static void fb_draw_cell(int cx, int cy, int cursor_on) {
	int mag = 1 << _g.screen_big;
	int unit = s_fb_scale * mag;	// frame pixels per font pixel
	uint8 ch = vram[cy * SCREEN_W + cx];
	for (int gy = 0; gy < 8; gy++) {
		uint8 bits;
		if (ch >= 0xE0) {
			bits = screen_pcg[(ch - 0xE0) * 8 + gy];
		} else {
			bits = CHAR_PATTERN[ch * 8 + gy];
		}
		bits ^= 0xff * _g.screen_invert;
		if (cursor_on) {
			// Same expression as the Pico port: insert mode
			// inverts the whole glyph, overwrite the left half.
			bits ^= key_flg.insert ? 0xff : 0xf0;
		}
		int py = s_fb_oy + (cy * 8 + gy) * unit;
		for (int gx = 0; gx < 8; gx++) {
			unsigned int col = ((bits >> (7 - gx)) & 1) ? FB_FG : FB_BG;
			int px = s_fb_ox + (cx * 8 + gx) * unit;
			for (int dy = 0; dy < unit; dy++) {
				unsigned int* row = (unsigned int*)(s_fb_addr + (py + dy) * s_fb_pitch);
				for (int dx = 0; dx < unit; dx++)
					row[px + dx] = col;
			}
		}
	}
}

// Redraw cells whose contents (or cursor state) changed since the
// previous call. Called from the 60 Hz tick.
static uint8 s_prev_vram[CHAR_MAX_COLS * CHAR_MAX_ROWS];
static int s_prev_valid;
static int s_prev_cx, s_prev_cy, s_prev_cursor_on;
static int s_prev_w, s_prev_h, s_prev_big, s_prev_invert;

static void plat_render() {
	if (!s_fb_ready)
		return;
	int cursor_on = _g.cursorflg && ((frames >> 4) & 1);
	int full = !s_prev_valid
		|| s_prev_w != SCREEN_W || s_prev_h != SCREEN_H
		|| s_prev_big != (int)_g.screen_big
		|| s_prev_invert != (int)_g.screen_invert;
	if (full)
		fb_clear_all();
	for (int cy = 0; cy < SCREEN_H; cy++) {
		for (int cx = 0; cx < SCREEN_W; cx++) {
			int is_cursor = (cx == _g.cursorx && cy == _g.cursory);
			int was_cursor = (cx == s_prev_cx && cy == s_prev_cy);
			if (full
				|| s_prev_vram[cy * SCREEN_W + cx] != vram[cy * SCREEN_W + cx]
				|| (is_cursor && cursor_on != s_prev_cursor_on)
				|| (was_cursor && !is_cursor && s_prev_cursor_on)) {
				fb_draw_cell(cx, cy, is_cursor && cursor_on);
			}
		}
	}
	for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
		s_prev_vram[i] = vram[i];
	s_prev_cx = _g.cursorx;
	s_prev_cy = _g.cursory;
	s_prev_cursor_on = cursor_on;
	s_prev_w = SCREEN_W;
	s_prev_h = SCREEN_H;
	s_prev_big = _g.screen_big;
	s_prev_invert = _g.screen_invert;
	s_prev_valid = 1;
}

// ----------------------------------------------------------------
// Internal LCD mirror (stage 2).
//
// The ST7789v3 panel is 170x320 native, addressed in landscape
// orientation as 320x170 (see kernel.cpp). The BASIC image is
// 256x192 font pixels (32x24 cells of 8x8).
//
// Cell size follows the mirror target (stage 12). The external
// ILI9341 keeps 10x10 px cells (32 cells x 10 = 320, the full
// width; at 240 px all 24 rows fit). The internal panel uses
// the font's native 8x8 px, unscaled: stages 2-11 drew it at
// 10x10 for readability, but any 8->10 sampling distorts the
// glyphs (stage 11 centre sampling only evened it out), and the
// user preferred the original size. 32 cells x 8 = 256 px are
// centred horizontally on the 320 px panel (32 px margins,
// painted with the background colour), and 170/8 = 21 of the
// 24 rows are visible. A font pixel maps by centre sampling
// inside each cell (stage 11), which at cell size 8 is the
// identity mapping. Enlarged modes (screen_big) scale the cell
// by the same magnification as the HDMI path.
//
// Only a viewport of the screen fits on the internal panel.
// The viewport follows the cursor with minimal scrolling: it
// moves only when the cursor row leaves the visible range, and
// only far enough to bring it back in. Whenever the viewport
// offset changes, all visible rows are redrawn. If the whole
// screen is shorter than the panel (possible only if SCREEN_H
// shrinks independently of screen_big), everything is shown,
// vertically centred.
//
// Update strategy mirrors plat_render(): the same dirty-cell
// logic, but transfers are batched per character row (one
// panel-width x cellheight RGB565 band per dirty row) to keep
// the number of SPI window setups small. The staging buffer
// holds the widest/tallest band (ST7796, magnification 8).
//
// Stage 6: the mirror target can also be an external ILI9341
// (320x240) on the EXT connector. The renderer reads the panel
// size from the kernel each frame (plat_lcd_panel_w/h()) and
// picks the cell size from it: 240 px tall -> external ILI9341
// (10x10 px), otherwise internal (8x8 px). LCD_H below remains
// the internal panel's height, used as the fallback when the
// kernel has no panel at all.
//
// Stage 21: an external ST7796 (480x320) joins the ILI9341 on
// the EXT connector. Its cells are 15x13 px, so the 32x24
// screen covers 480x312 of the panel, centred vertically with
// 4 px strips top and bottom. The 8 -> 15/13 centre sampling
// keeps every font row/column (host-checked, scratch-lcd).
// ----------------------------------------------------------------

#define LCD_W 320
#define LCD_H 170
#define LCD_CELL_W 10		// external ILI9341
#define LCD_CELL_H 10
#define LCD_CELL_W_INT 8	// internal ST7789v3: native font size
#define LCD_CELL_H_INT 8
#define LCD_CELL_W_ST 15	// external ST7796 (stage 21)
#define LCD_CELL_H_ST 13

#define LCD565_FG 0xFFFFu
#define LCD565_BG 0x0000u

// Tallest/widest band: the ST7796 at magnification 8.
static unsigned short s_lcd_band[480 * (LCD_CELL_H_ST * 8)];
static uint8 s_lcd_prev_vram[CHAR_MAX_COLS * CHAR_MAX_ROWS];
static int s_lcd_prev_valid;
static int s_lcd_prev_cx, s_lcd_prev_cy, s_lcd_prev_cursor_on;
static int s_lcd_prev_w, s_lcd_prev_h, s_lcd_prev_big, s_lcd_prev_invert;
static int s_lcd_view_top;	// first screen row shown on the LCD

static void lcd_draw_band(int cy, int cursor_on, int csx, int csy,
			  int lcd_w) {
	// Stage 12: on the internal panel the cells cover only
	// 256 of the 320 px (32 x 8 at magnification 1, the same
	// total at every magnification); centre them horizontally
	// and paint the side margins with the background colour,
	// so the full-width blit leaves no stale pixels there.
	// On the external panels xoff is 0 and the margins are
	// empty. The margin colour matches a blank cell, which
	// the invert flag turns into the foreground colour.
	int xoff = (lcd_w - SCREEN_W * csx) / 2;
	unsigned short bg = _g.screen_invert ? LCD565_FG : LCD565_BG;
	for (int row = 0; row < csy; row++) {
		// Stage 11: centre sampling for the 8 -> csy mapping.
		// The plain row*8/csy duplicated source rows 0 and 4;
		// row 0 of the font is blank, which pushed the glyph
		// body down and squeezed its upper half (3 rows against
		// 5 for the lower half). Sampling at the destination
		// pixel centres spreads the duplicated rows over the
		// glyph body instead.
		int gy = ((row * 2 + 1) * 8) / (csy * 2);
		unsigned short* band_row = &s_lcd_band[row * lcd_w];
		for (int x = 0; x < xoff; x++)
			band_row[x] = bg;
		for (int x = xoff + SCREEN_W * csx; x < lcd_w; x++)
			band_row[x] = bg;
		for (int cx = 0; cx < SCREEN_W; cx++) {
			uint8 ch = vram[cy * SCREEN_W + cx];
			uint8 bits;
			if (ch >= 0xE0) {
				bits = screen_pcg[(ch - 0xE0) * 8 + gy];
			} else {
				bits = CHAR_PATTERN[ch * 8 + gy];
			}
			bits ^= 0xff * _g.screen_invert;
			if (cursor_on && cx == _g.cursorx && cy == _g.cursory) {
				bits ^= key_flg.insert ? 0xff : 0xf0;
			}
			unsigned short* dst = &band_row[xoff + cx * csx];
			for (int col = 0; col < csx; col++) {
				int gx = ((col * 2 + 1) * 8) / (csx * 2);
				dst[col] = ((bits >> (7 - gx)) & 1)
					 ? LCD565_FG : LCD565_BG;
			}
		}
	}
}

static void lcd_render() {
	if (!plat_lcd_ready())
		return;
	int cursor_on = _g.cursorflg && ((frames >> 4) & 1);
	// Panel size of the current mirror target (stage 6/21):
	// 320x170 internal, 320x240 external ILI9341, 480x320
	// external ST7796; on both external panels all 24 rows
	// fit and the viewport never scrolls. The cell size
	// follows the target (stage 12/21): 8x8 native on the
	// internal panel, 10x10 on the ILI9341, 15x13 on the
	// ST7796 (32x24 cells cover 480x312, centred).
	int lcd_w = plat_lcd_panel_w();
	int lcd_h = plat_lcd_panel_h();
	int cell_w = (lcd_h >= 320) ? LCD_CELL_W_ST
		   : (lcd_h >= 240) ? LCD_CELL_W : LCD_CELL_W_INT;
	int cell_h = (lcd_h >= 320) ? LCD_CELL_H_ST
		   : (lcd_h >= 240) ? LCD_CELL_H : LCD_CELL_H_INT;
	int csx = cell_w * (1 << _g.screen_big);
	int csy = cell_h * (1 << _g.screen_big);

	// Viewport: how many character rows fit on the panel, and
	// where the window sits. Follow the cursor with the smallest
	// shift that brings its row back into view.
	int visible = lcd_h / csy;
	if (visible > SCREEN_H)
		visible = SCREEN_H;
	if (visible < 1)
		visible = 1;
	int top = s_lcd_view_top;
	int cursory = _g.cursory;
	if (cursory < 0)
		cursory = 0;
	if (cursory > SCREEN_H - 1)
		cursory = SCREEN_H - 1;
	if (cursory < top)
		top = cursory;
	if (cursory >= top + visible)
		top = cursory - visible + 1;
	if (top > SCREEN_H - visible)
		top = SCREEN_H - visible;
	if (top < 0)
		top = 0;
	int view_changed = (top != s_lcd_view_top);
	s_lcd_view_top = top;
	int oy = (lcd_h - visible * csy) / 2;	// centre the window

	int full = !s_lcd_prev_valid
		|| s_lcd_prev_w != SCREEN_W || s_lcd_prev_h != SCREEN_H
		|| s_lcd_prev_big != (int)_g.screen_big
		|| s_lcd_prev_invert != (int)_g.screen_invert
		|| view_changed;
	if (full) {
		// Paint the panel rows the window does not cover
		// (internal panel at 8 px cells: 1 px at the top and
		// bottom) so no stale pixels survive a target switch
		// or a size change. The band buffer doubles as the
		// strip source; the bands are drawn afterwards. The
		// strip height is always smaller than a band.
		int bottom = lcd_h - (oy + visible * csy);
		if (oy > 0 || bottom > 0) {
			unsigned short bg = _g.screen_invert
				? LCD565_FG : LCD565_BG;
			int rows = oy > bottom ? oy : bottom;
			for (int i = 0; i < lcd_w * rows; i++)
				s_lcd_band[i] = bg;
			if (oy > 0)
				plat_lcd_blit(0, 0, lcd_w, oy, s_lcd_band);
			if (bottom > 0)
				plat_lcd_blit(0, oy + visible * csy,
					      lcd_w, bottom, s_lcd_band);
		}
	}
	for (int i = 0; i < visible; i++) {
		int cy = top + i;
		int dirty = full;
		for (int cx = 0; cx < SCREEN_W && !dirty; cx++) {
			int is_cursor = (cx == _g.cursorx && cy == _g.cursory);
			int was_cursor = (cx == s_lcd_prev_cx && cy == s_lcd_prev_cy);
			if (s_lcd_prev_vram[cy * SCREEN_W + cx] != vram[cy * SCREEN_W + cx]
				|| (is_cursor && cursor_on != s_lcd_prev_cursor_on)
				|| (was_cursor && !is_cursor && s_lcd_prev_cursor_on)) {
				dirty = 1;
			}
		}
		if (dirty) {
			lcd_draw_band(cy, cursor_on, csx, csy, lcd_w);
			plat_lcd_blit(0, oy + i * csy, lcd_w, csy,
				      s_lcd_band);
		}
	}
	for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
		s_lcd_prev_vram[i] = vram[i];
	s_lcd_prev_cx = _g.cursorx;
	s_lcd_prev_cy = _g.cursory;
	s_lcd_prev_cursor_on = cursor_on;
	s_lcd_prev_w = SCREEN_W;
	s_lcd_prev_h = SCREEN_H;
	s_lcd_prev_big = _g.screen_big;
	s_lcd_prev_invert = _g.screen_invert;
	s_lcd_prev_valid = 1;
}

void video_on() {
	SCREEN_W = CHAR_MAX_COLS >> _g.screen_big;
	SCREEN_H = CHAR_MAX_ROWS >> _g.screen_big;
	s_prev_valid = 0;	// force full redraw at the new size
	s_lcd_prev_valid = 0;
}

void video_off(int clkdiv) {
	(void)clkdiv;
	// The HDMI output stays on; there is no display clock to stop.
}

inline int video_active() {
	return s_fb_ready;
}

// Display select, adapted to this machine: HDMI is the only
// display. The CardputerZero SWITCH numbering is kept for
// compatibility (0 = internal LCD, 1 = HDMI, 2 = external LCD);
// on the Pi Zero 2 W targets 0 and 2 always fail, so an explicit
// SWITCH 0 / SWITCH 2 (or LCD 0 / LCD 2) raises an Illegal
// argument error, while SWITCH 1 keeps HDMI selected. The
// no-argument form arrives as mode -32768 (a sentinel no typed
// value reaches in practice) and simply selects HDMI.
// plat_lcd_ready() is always 0, so the LCD mirror below never
// runs; the band renderer is kept for compatibility.
static int display_select(int target) {
	if (plat_display_set_target(target)) {
		s_lcd_prev_valid = 0;
		s_lcd_view_top = 0;
		return 1;
	}
	return 0;
}

INLINE int IJB_switch(int mode) {
	if (mode == -32768) {
		return display_select(1); // HDMI is the only display
	}
	if (mode < 0 || mode > 2)
		return 0; // out of range: error
	return display_select(mode);
}

INLINE int IJB_lcd(int mode) {
	if (mode == -32768) {
		return display_select(1); // HDMI is the only display
	}
	if (mode < 0 || mode > 2)
		return 0; // out of range: error
	return display_select(mode == 0 ? 0 : 1);
}

void video_waitSync(uint num) {
	// Wait for num frame ticks while keeping input/timing alive.
	while (num--) {
		uint16 f = frames;
		while (frames == f)
			ijb_service();
	}
}

#endif
