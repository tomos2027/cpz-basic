// sound.h - Sound platform layer for CardputerZero.
// The ES8389 codec, the speaker amp and the I2S/DMA stream
// are set up on the kernel side (see SoundInit() in
// kernel.cpp); this header holds the tone synth whose PCM
// the kernel pumps out through ijb_sound_fill(). The core's
// PSG logic (psg.h) runs as before - psg_tick() at 60 Hz
// advances _g.psgtone - and the synth turns _g.psgtone into
// sound, the same role set_tone() plays in the Pico port
// (frequency = 7830 / psgtone Hz).
//
// Sound stage 2 of 4 (stage 14): the stage 8 fixed sine is
// replaced by a wavetable synth. The playing wave is built
// at init from a harmonic recipe (struct snd_timbre), so a
// note carries overtones and even low notes stay audible on
// the small internal speaker through their harmonics (the
// pure-sine fundamental of a low note is barely radiated
// by it - see STAGE1_NOTES section 48). Each note is shaped
// by an ADSR envelope. The kernel side stays untouched.
// Polyphony (stage 4) grows the voice table below the
// same way.
//
// Sound stage 3 of 4 (stage 15): instrument presets and
// volume, both driven from the MML parser extensions in
// this port's psg.h copy. '@' + letter selects a timbre
// (@V violin, @F flute, @P piano, @O organ, @S square,
// @G guitar, plus the percussion modes @D drum, @K kick,
// @H hi-hat) through sound_set_timbre(); 'V' + number sets
// the volume (V0-V15) through sound_set_volume(). Both
// selections persist across PLAY calls - the volume also
// applies to BEEP - and reset to the defaults at init.
// The timbre table below carries, per preset, the harmonic
// recipe, the ADSR, optional vibrato (strings/flute) and,
// for the percussion modes, the noise/kick parameters.
//
// Sound stage 17 (click fix + preset differentiation):
// users heard a click ("kachi") at note onsets regardless
// of timbre or volume, and found the presets hard to tell
// apart. The click's root cause was in the stage 14
// trigger: snd_voice_trigger() reset the phase accumulator
// to 0 on EVERY tone change, so a sounding note's waveform
// value stepped straight to the wave's zero point (up to a
// full-scale jump in one sample) at every PLAY note change
// and at every retrigger out of a not-yet-finished release.
// The trigger now keeps the phase (and the noise filter
// state) continuous whenever the voice is still sounding
// and only resets them from true silence; a 1 ms crossfade
// from the previous raw sample (the dezipper below) covers
// the residual steps, e.g. a generator-mode change at a
// mid-sound '@'. The ADSR still re-articulates from the
// current level on a pitch change - it is the waveform,
// not the envelope, that no longer jumps. Host-measured
// worst step at the transition sample (the settled wave's
// own steepest slope in the same stream in parentheses),
// before -> after: legato pitch change 7403 (1853) -> 35,
// retrigger out of a release 4584 (1160) -> 71, start from
// silence 4 (928) -> 4 (was already clean; see the stage
// 17 host test).
// For differentiation, a timbre may now carry a brightness
// trajectory: snd_build_wave() sums a second, mellower
// table (the same recipe under a progressive harmonic
// rolloff) and the voice crossfades bright -> mellow over
// bright_ms (piano, guitar), while the sustained presets
// (organ, violin) stay constant. The violin's vibrato is
// deeper (+-1.2%), the flute's stays shallow (+-0.4%) with
// a slower, softer attack and a breath-noise mix (the
// breath_pct field) the other presets do not have, and
// the organ now attacks to full level at once.
//
// Sound stage 20 (preset retune from the stage 17/19
// hardware listening report): the user found the flute
// too noisy, the piano like a cheap electronic piano,
// the violin like a stuffy organ, the drum like a
// hi-hat, the hi-hat too short and the kick not a kick
// at all. The fixes, per preset: the flute's breath mix
// drops 7% -> 3%; the piano strikes with a thicker
// harmonic stack whose brightness falls faster (380 ms
// to an 8% floor), so the highs die before the level
// does; the violin gets stronger high harmonics, a
// deeper vibrato (+-1.6%), a slower bow-like swell and
// a faint bow-noise mix (2%), which together separate
// it from the organ's steady drawbar tone; the drum
// gains a sine body under its noise (new SND_MODE_DRUM:
// a body sweeping 170 -> 85 Hz while the noise fades
// to an attack-only role); the hi-hat's decay lengthens
// to the old drum's 140 ms; and the kick becomes a
// proper kick - a fixed pitch envelope (150 Hz falling
// geometrically to 45 Hz, no longer following the note)
// under a 320 ms decay, with a 2 ms noise click at the
// head. Host-measured characters are in the stage 20
// host test.
//
// Volume: the core itself exposes no volume setting. The
// MML parser in the core's psg.h has no V command (an
// unrecognized letter stops playback), SOUND() is a status
// function that returns psg_sound(), and vars.h has no
// volume variable - the original hardware is a
// fixed-volume buzzer design. The stage 15 parser
// extension therefore lands here, as the synth's single
// master volume snd_master_vol. The level is V0-V15 with a
// square-law gain (see sound_set_volume()): the default
// V10 reproduces exactly the stage 8-14 loudness, and V15
// reaches 2.25x that amplitude (peak 22500, about
// -3.3 dBFS; the codec DAC volume stays at its -6 dB
// setting, so the chain keeps headroom at the top).
#ifndef __SOUND_H__
#define __SOUND_H__

// PCM format shared with the kernel side (its
// CI2SSoundBaseDevice is configured for exactly this).
#define SND_SAMPLE_RATE		48000
#define SND_PEAK		10000	// output peak, about -10 dBFS
#define SND_GAIN_MAX		256	// gain full scale (envelope, master)

// sound_init() is defined further down, after the wavetable
// it has to build (psg.h carries its prototype).
static void sound_switch(int on) {
	(void)on;
	// The I2S stream runs continuously once the kernel has
	// started it; "off" is simply the envelope releasing to
	// zero in the synth below.
}

// ----------------------------------------------------------------
// Wavetable (built from a harmonic recipe)
// ----------------------------------------------------------------

// One full sine cycle, 512 entries, Q15 (peak 32767), read
// with linear interpolation. Since stage 14 this is no
// longer the playing wave itself; it is the harmonic source
// the playing wave is summed from (and it stays the
// interpolation source of nothing else).
static const short snd_sine_table[512] = {
	0, 402, 804, 1206, 1608, 2009, 2410, 2811,
	3212, 3612, 4011, 4410, 4808, 5205, 5602, 5998,
	6393, 6786, 7179, 7571, 7962, 8351, 8739, 9126,
	9512, 9896, 10278, 10659, 11039, 11417, 11793, 12167,
	12539, 12910, 13279, 13645, 14010, 14372, 14732, 15090,
	15446, 15800, 16151, 16499, 16846, 17189, 17530, 17869,
	18204, 18537, 18868, 19195, 19519, 19841, 20159, 20475,
	20787, 21096, 21403, 21705, 22005, 22301, 22594, 22884,
	23170, 23452, 23731, 24007, 24279, 24547, 24811, 25072,
	25329, 25582, 25832, 26077, 26319, 26556, 26790, 27019,
	27245, 27466, 27683, 27896, 28105, 28310, 28510, 28706,
	28898, 29085, 29268, 29447, 29621, 29791, 29956, 30117,
	30273, 30424, 30571, 30714, 30852, 30985, 31113, 31237,
	31356, 31470, 31580, 31685, 31785, 31880, 31971, 32057,
	32137, 32213, 32285, 32351, 32412, 32469, 32521, 32567,
	32609, 32646, 32678, 32705, 32728, 32745, 32757, 32765,
	32767, 32765, 32757, 32745, 32728, 32705, 32678, 32646,
	32609, 32567, 32521, 32469, 32412, 32351, 32285, 32213,
	32137, 32057, 31971, 31880, 31785, 31685, 31580, 31470,
	31356, 31237, 31113, 30985, 30852, 30714, 30571, 30424,
	30273, 30117, 29956, 29791, 29621, 29447, 29268, 29085,
	28898, 28706, 28510, 28310, 28105, 27896, 27683, 27466,
	27245, 27019, 26790, 26556, 26319, 26077, 25832, 25582,
	25329, 25072, 24811, 24547, 24279, 24007, 23731, 23452,
	23170, 22884, 22594, 22301, 22005, 21705, 21403, 21096,
	20787, 20475, 20159, 19841, 19519, 19195, 18868, 18537,
	18204, 17869, 17530, 17189, 16846, 16499, 16151, 15800,
	15446, 15090, 14732, 14372, 14010, 13645, 13279, 12910,
	12539, 12167, 11793, 11417, 11039, 10659, 10278, 9896,
	9512, 9126, 8739, 8351, 7962, 7571, 7179, 6786,
	6393, 5998, 5602, 5205, 4808, 4410, 4011, 3612,
	3212, 2811, 2410, 2009, 1608, 1206, 804, 402,
	0, -402, -804, -1206, -1608, -2009, -2410, -2811,
	-3212, -3612, -4011, -4410, -4808, -5205, -5602, -5998,
	-6393, -6786, -7179, -7571, -7962, -8351, -8739, -9126,
	-9512, -9896, -10278, -10659, -11039, -11417, -11793, -12167,
	-12539, -12910, -13279, -13645, -14010, -14372, -14732, -15090,
	-15446, -15800, -16151, -16499, -16846, -17189, -17530, -17869,
	-18204, -18537, -18868, -19195, -19519, -19841, -20159, -20475,
	-20787, -21096, -21403, -21705, -22005, -22301, -22594, -22884,
	-23170, -23452, -23731, -24007, -24279, -24547, -24811, -25072,
	-25329, -25582, -25832, -26077, -26319, -26556, -26790, -27019,
	-27245, -27466, -27683, -27896, -28105, -28310, -28510, -28706,
	-28898, -29085, -29268, -29447, -29621, -29791, -29956, -30117,
	-30273, -30424, -30571, -30714, -30852, -30985, -31113, -31237,
	-31356, -31470, -31580, -31685, -31785, -31880, -31971, -32057,
	-32137, -32213, -32285, -32351, -32412, -32469, -32521, -32567,
	-32609, -32646, -32678, -32705, -32728, -32745, -32757, -32765,
	-32767, -32765, -32757, -32745, -32728, -32705, -32678, -32646,
	-32609, -32567, -32521, -32469, -32412, -32351, -32285, -32213,
	-32137, -32057, -31971, -31880, -31785, -31685, -31580, -31470,
	-31356, -31237, -31113, -30985, -30852, -30714, -30571, -30424,
	-30273, -30117, -29956, -29791, -29621, -29447, -29268, -29085,
	-28898, -28706, -28510, -28310, -28105, -27896, -27683, -27466,
	-27245, -27019, -26790, -26556, -26319, -26077, -25832, -25582,
	-25329, -25072, -24811, -24547, -24279, -24007, -23731, -23452,
	-23170, -22884, -22594, -22301, -22005, -21705, -21403, -21096,
	-20787, -20475, -20159, -19841, -19519, -19195, -18868, -18537,
	-18204, -17869, -17530, -17189, -16846, -16499, -16151, -15800,
	-15446, -15090, -14732, -14372, -14010, -13645, -13279, -12910,
	-12539, -12167, -11793, -11417, -11039, -10659, -10278, -9896,
	-9512, -9126, -8739, -8351, -7962, -7571, -7179, -6786,
	-6393, -5998, -5602, -5205, -4808, -4410, -4011, -3612,
	-3212, -2811, -2410, -2009, -1608, -1206, -804, -402,
};

#define SND_WAVE_LEN		512
#define SND_HARMONICS		8

// How a timbre produces its sample stream. The wavetable
// modes cover the melodic presets; the percussion presets
// need their own generators (a noise source, and a sine
// whose pitch sweeps down for the kick).
#define SND_MODE_WAVE		0	// wavetable from the recipe
#define SND_MODE_NOISE_LP	1	// low-passed noise
#define SND_MODE_NOISE_HP	2	// high-passed noise (hi-hat)
#define SND_MODE_KICK		3	// sine, fixed pitch envelope
#define SND_MODE_DRUM		4	// noise attack + sine body

// One timbre: a harmonic recipe plus its ADSR shape. The
// wave is re-summed whenever the timbre is (re)selected.
// Stage 15 fills the table with the instrument presets
// the MML '@' extension selects by letter.
struct snd_timbre {
	const char* name;
	char key;			// '@' letter, 0 = not selectable
	uint8 mode;			// SND_MODE_*
	uint8 harm[SND_HARMONICS];	// harmonics 1..8, 0..255
	uint16 attack_ms;		// 0 -> peak
	uint16 decay_ms;		// peak -> sustain level
	uint8 sustain_pct;		// sustain level, % of peak
	uint16 release_ms;		// note off -> silence
	uint8 vib_rate;			// vibrato rate, 0.1 Hz, 0 = off
	uint8 vib_depth;		// vibrato depth, 0.1 % of pitch
	uint16 vib_delay_ms;		// vibrato starts after this
	uint8 noise_bright;		// noise modes: filter coeff base
	uint16 kick_ms;			// drum mode: body sweep time
	// Stage 17: brightness trajectory and breath noise.
	uint16 bright_ms;		// bright -> mellow time, 0 = static
	uint8 bright_floor;		// % of bright left at the end
	uint8 breath_pct;		// breath noise mix, % of full scale
};

static const struct snd_timbre snd_timbres[] = {
	// Default (power-on / reset selection, not reachable
	// by '@'): a warm, present tone - strong fundamental
	// with a falling harmonic series, so low notes still
	// radiate their 2nd/3rd harmonics (262/392 Hz for a
	// 131 Hz note) through the small speaker. Short
	// attack, a gentle settle to 70% and a short tail.
	{ "DEFAULT", 0, SND_MODE_WAVE,
	  { 255, 150, 90, 56, 36, 24, 16, 11 },
	  4, 130, 70, 90, 0, 0, 0, 0, 0, 0, 100, 0 },
	// @V violin: a rich harmonic series with the top
	// harmonics strengthened in stage 20 (the stage 17
	// recipe read as a stuffy organ on the hardware),
	// a slow bow-like swell (85 ms), a deeper vibrato
	// that fades in after a quarter second (5.8 Hz,
	// +-1.6%) and a faint bow-noise mix (2%) - the
	// organ below has none of these, which is what
	// separates the two sustained tones. The brightness
	// stays constant while it sustains.
	{ "VIOLIN", 'V', SND_MODE_WAVE,
	  { 255, 185, 155, 135, 120, 105, 92, 80 },
	  85, 250, 90, 140, 58, 16, 250, 0, 0, 0, 100, 2 },
	// @F flute: nearly a pure fundamental with a breath
	// of 2nd harmonic, a slow breathy attack (90 ms
	// since stage 17), a shallow, late vibrato (4.5 Hz,
	// +-0.4%) and a thin breath-noise mix. Stage 20
	// cuts the breath from 7% to 3%: on the hardware
	// the stage 17 mix was plainly too noisy.
	{ "FLUTE", 'F', SND_MODE_WAVE,
	  { 255, 70, 18, 6, 0, 0, 0, 0 },
	  90, 160, 92, 120, 45, 4, 350, 0, 0, 0, 100, 3 },
	// @P piano: bright at the strike, then a long decay
	// toward a low sustain - the plucked/struck shape.
	// Stage 17 added the falling brightness; stage 20
	// thickens the strike's harmonic stack and makes
	// the brightness fall faster (to the 8% floor over
	// 380 ms), so the high harmonics die well before
	// the level does - the stage 17 balance read as a
	// cheap electronic piano on the hardware.
	{ "PIANO", 'P', SND_MODE_WAVE,
	  { 255, 200, 150, 115, 88, 66, 48, 34 },
	  2, 1100, 18, 160, 0, 0, 0, 0, 0, 380, 8, 0 },
	// @O organ: a strong 3rd harmonic (drawbar flavour),
	// full sustain, no vibrato, and - since stage 17 -
	// an instant attack to full level (3 ms, no decay
	// segment: the sustain is 100%). Brightness stays
	// constant.
	{ "ORGAN", 'O', SND_MODE_WAVE,
	  { 255, 95, 205, 95, 50, 35, 22, 14 },
	  3, 10, 100, 70, 0, 0, 0, 0, 0, 0, 100, 0 },
	// @S square: odd harmonics only (1, 1/3, 1/5, 1/7) -
	// the chiptune wave, full sustain, snappy edges.
	{ "SQUARE", 'S', SND_MODE_WAVE,
	  { 255, 0, 85, 0, 51, 0, 36, 0 },
	  1, 40, 100, 35, 0, 0, 0, 0, 0, 0, 100, 0 },
	// @G guitar: a pluck - instant attack, harmonics
	// present, and a medium-fast decay to a low sustain.
	// Since stage 17 the brightness falls with the
	// level (to the 15% floor over 450 ms), like the
	// piano's but quicker and less complete.
	{ "GUITAR", 'G', SND_MODE_WAVE,
	  { 255, 165, 105, 70, 48, 32, 22, 14 },
	  2, 650, 22, 110, 0, 0, 0, 0, 0, 450, 15, 0 },
	// @D drum: since stage 20 a sine body under the
	// noise (SND_MODE_DRUM) - the stage 15/17 noise-only
	// burst read as a hi-hat on the hardware, with no
	// low core to it. The body sweeps 170 -> 85 Hz over
	// kick_ms while the low-passed noise, still tilted
	// a little by the note's pitch, fades back to an
	// attack-only role over the first 70 ms.
	{ "DRUM", 'D', SND_MODE_DRUM,
	  { 0, 0, 0, 0, 0, 0, 0, 0 },
	  1, 190, 0, 40, 0, 0, 0, 90, 90, 0, 100, 0 },
	// @K kick: since stage 20 a proper kick, not the
	// stage 15 note-tracking sweep (which read as an
	// electronic blip): a sine under a fixed pitch
	// envelope, 150 Hz falling geometrically to 45 Hz,
	// a 320 ms level decay and a 2 ms noise click at
	// the head. The note's pitch no longer sets
	// anything (see snd_voice_trigger()).
	{ "KICK", 'K', SND_MODE_KICK,
	  { 255, 0, 0, 0, 0, 0, 0, 0 },
	  1, 320, 0, 30, 0, 0, 0, 0, 0, 0, 100, 0 },
	// @H hi-hat: high-passed white noise, a bright
	// sizzle; the pitch tilts the brightness. The base
	// coefficient is small on purpose: the residue is
	// large only while the filter tracks slowly (see
	// snd_voice_trigger()). Stage 20 lengthens the
	// decay from 45 ms to the old drum's 140 ms: on
	// the hardware the stage 15/17 tick was over
	// before it registered as a hi-hat.
	{ "HIHAT", 'H', SND_MODE_NOISE_HP,
	  { 0, 0, 0, 0, 0, 0, 0, 0 },
	  1, 140, 0, 30, 0, 0, 0, 48, 0, 0, 100, 0 },
};

#define SND_N_TIMBRES	((int)(sizeof(snd_timbres) / sizeof(snd_timbres[0])))

// The playing timbre, switched by sound_set_timbre()
// from the extended MML parser when it meets an @ letter.
static int snd_timbre_index = 0;

// Master volume: the level the MML 'V' extension sets
// (V0-V15) and the gain it maps to. SND_GAIN_MAX = the
// stage 8-14 loudness; see sound_set_volume().
#define SND_VOLUME_MAX		15
#define SND_VOLUME_DEFAULT	10	// == stage 8-14 loudness
static int snd_volume_level = SND_VOLUME_DEFAULT;
static int snd_master_vol = SND_GAIN_MAX;	// == V10

// The playing waves, summed from the current timbre's
// recipe and peak-normalized to Q15 full scale, so every
// recipe reaches the same output peak (SND_PEAK). Since
// stage 17 there are two: snd_wave is the bright wave (the
// recipe as written) and snd_wave_mellow is the same
// recipe under a progressive harmonic rolloff; the voice
// crossfades between them over the timbre's bright_ms, so
// struck/plucked presets round out as they decay while
// sustained presets (bright_ms = 0) simply stay on the
// bright table.
static short snd_wave[SND_WAVE_LEN];
static short snd_wave_mellow[SND_WAVE_LEN];

// Per-harmonic scale (0..256) for the mellow table: the
// fundamental passes whole, each higher harmonic is cut
// harder than the one below.
static const uint8 snd_mellow_scale[SND_HARMONICS] = {
	255, 160, 96, 56, 34, 20, 12, 8
};

static void snd_sum_wave(const struct snd_timbre* t,
			 const uint8* scale, short* out) {
	static int32 acc[SND_WAVE_LEN];
	int32 peak = 0;
	for (int i = 0; i < SND_WAVE_LEN; i++) {
		int32 sum = 0;
		for (int k = 0; k < SND_HARMONICS; k++) {
			int h = t->harm[k];
			if (scale)
				h = h * scale[k] / 256;
			if (h)
				sum += (int32)h
				     * snd_sine_table[(i * (k + 1)) & 511];
		}
		acc[i] = sum;
		if (sum > peak)
			peak = sum;
		else if (-sum > peak)
			peak = -sum;
	}
	if (peak == 0) {
		for (int i = 0; i < SND_WAVE_LEN; i++)
			out[i] = 0;
		return;
	}
	// The scaling multiply needs 64 bits: |acc| reaches
	// about 2.1e7 and 2.1e7 * 32767 overflows int32.
	for (int i = 0; i < SND_WAVE_LEN; i++)
		out[i] = (short)((long long)acc[i] * 32767 / peak);
}

static void snd_build_wave(const struct snd_timbre* t) {
	snd_sum_wave(t, 0, snd_wave);
	snd_sum_wave(t, snd_mellow_scale, snd_wave_mellow);
}

// MML 'V' hook (stage 15): set the master volume level,
// V0-V15, clamped. The gain is square-law in the level,
// gain = (level/10)^2 x unity, so the default V10 is
// exactly the stage 8-14 loudness (SND_PEAK at unity),
// V15 reaches 2.25x that amplitude (peak 22500, about
// -3.3 dBFS - the PCM ceiling and the codec's -6 dB DAC
// setting leave headroom there), and the low steps are
// fine-grained where the ear is most sensitive to steps.
// The level persists across PLAY calls and applies to
// BEEP too, because both feed the one voice whose final
// gain stage multiplies by snd_master_vol.
static void sound_set_volume(int v) {
	if (v < 0)
		v = 0;
	if (v > SND_VOLUME_MAX)
		v = SND_VOLUME_MAX;
	snd_volume_level = v;
	snd_master_vol = (SND_GAIN_MAX * v * v) / 100;
}

// MML '@' hook (stage 15): select the timbre by its key
// letter and re-sum the playing wave from its recipe. An
// unknown letter (or the default entry's 0) leaves the
// current selection untouched, so a stray '@' in an MML
// string never stops playback. The selection persists
// until the next '@' or a reset (sound_init()).
static void sound_set_timbre(int c) {
	for (int i = 0; i < SND_N_TIMBRES; i++) {
		if (snd_timbres[i].key && snd_timbres[i].key == (char)c) {
			snd_timbre_index = i;
			snd_build_wave(&snd_timbres[i]);
			return;
		}
	}
}

static void sound_init() {
	_g.psgratio = 1;
	// A reset returns the stage 15 selections to their
	// defaults, like the core's own defaults in
	// psg_playMML().
	snd_timbre_index = 0;
	sound_set_volume(SND_VOLUME_DEFAULT);
	snd_build_wave(&snd_timbres[snd_timbre_index]);
}

// ----------------------------------------------------------------
// Voice with ADSR envelope (stage 14: one voice; stage 15
// adds the per-timbre generators - vibrato, noise, kick -
// whose state lives in the voice next to the envelope's)
// ----------------------------------------------------------------

// Envelope level in 16.16 fixed point: SND_ENV_FULL is
// the peak (gain SND_GAIN_MAX). Segment times come from
// the timbre and are converted to per-sample steps when a
// note starts (attack/decay) or ends (release, from the
// level at that moment, so the release time is constant
// at any level). The wide fixed point keeps the steps
// accurate for the long stage 15 decays (seconds): at
// 8.8 the guitar's 650 ms decay step truncated from 1.63
// to 1 and stretched the segment by about 1.6x (found by
// the stage 15 host test).
#define SND_ENV_FULL		(SND_GAIN_MAX << 16)

// Stage 17 dezipper: after a retrigger that was not from
// true silence, the raw generator output crossfades from
// the previous raw sample over this many samples (1 ms),
// so any residual step (a generator-mode change at a
// mid-sound '@', the kick sweep restart) is spread into a
// slope far below audibility instead of a one-sample jump.
#define SND_FADE_SAMPLES	48

enum snd_env_state {
	SND_ENV_IDLE = 0,	// silent (also the static init value)
	SND_ENV_ATTACK,
	SND_ENV_DECAY,
	SND_ENV_SUSTAIN,
	SND_ENV_RELEASE
};

struct snd_voice {
	uint32 phase;	// 32-bit phase accumulator
	uint32 inc;	// phase step per sample
	int tone;	// last psgtone seen (0 = rest / off)
	int env_state;
	int env_fp;	// envelope level, 16.16 fixed point
	int atk_step;	// per-sample envelope steps (fixed point)
	int dec_step;
	int rel_step;
	int sus_fp;	// sustain level (fixed point)
	// Stage 15: the timbre mode and its generator state,
	// captured at trigger time so a mid-note '@' switch
	// never tears the sounding note's generator apart.
	int mode;	// SND_MODE_* of the sounding note
	uint32 rng;	// noise generator state (xorshift32)
	int lp_state;	// noise one-pole filter state
	int noise_coef;	// noise filter coefficient, 0..255
	uint32 vib_phase;	// vibrato LFO phase accumulator
	uint32 vib_inc;		// vibrato LFO phase step (0 = off)
	int vib_amp;	// vibrato max inc deviation (samples)
	int vib_age;	// samples since trigger (delay/fade)
	int vib_delay;	// samples before vibrato starts
	int vib_fade;	// samples vibrato fades in over
	int kick_mul;	// pitch multiplier, 16.16 fixed
	int kick_step;	// drum body multiplier approach per sample
	uint32 body_inc;	// drum body base phase step (85 Hz)
	int age;	// samples since the trigger (stage 20)
	// Stage 17: the click fix's dezipper state and the
	// brightness / breath state, captured at trigger time
	// like the rest of the generator parameters.
	int last_raw;	// previous raw generator sample (pre-gain)
	int fade_left;	// dezipper crossfade samples remaining
	int fade_from;	// raw value the crossfade starts from
	int bright_fp;	// bright fraction, 16.16 (1<<16 = bright)
	int bright_step;	// bright approach per sample (0 = static)
	int bright_floor_fp;	// bright fraction floor, 16.16
	int breath;	// breath noise mix, % of full scale (0 = off)
	int breath_lp;	// breath noise one-pole filter state
};

// Stage 14 runs one voice; stage 4 of the sound work grows
// this table to three voices fed by the extended PSG.
static struct snd_voice snd_voices[1];

static int snd_ms_samples(int ms) {
	int n = SND_SAMPLE_RATE * ms / 1000;
	return n > 0 ? n : 1;
}

// Phase step for a fixed frequency in Hz (stage 20: the
// kick's and the drum body's pitches are fixed, not taken
// from the note).
static uint32 snd_freq_inc(int hz) {
	return (uint32)(((uint64)hz * 4294967296ULL)
			/ (uint64)SND_SAMPLE_RATE);
}

// Note on: (re)start the ADSR for a new note. The envelope
// re-articulates from the current level, as before. What
// stage 17 changed is the waveform side (the click fix):
// up to stage 16 the phase was reset to 0 here on every
// trigger, so a note change - or a retrigger out of a
// release that had not finished - stepped the output from
// the sounding wave value straight to the wave's zero
// point in one sample, up to a full-scale jump: the click
// at every onset. Now the phase (and the noise filter
// state) is only reset when the voice starts from true
// silence (fresh: the envelope is idle, so the output is
// 0 and phase 0 is continuous by construction); while the
// voice is still sounding, the phase runs on and only the
// frequency changes, which cannot step the output. The
// dezipper is armed for those non-fresh triggers (see
// snd_voice_next()). The timbre's generator parameters
// are captured here as well.
static void snd_voice_trigger(struct snd_voice* v,
			      const struct snd_timbre* t, int fresh) {
	if (fresh) {
		v->phase = 0;
		v->fade_left = 0;
	} else {
		v->fade_from = v->last_raw;
		v->fade_left = SND_FADE_SAMPLES;
	}
	v->sus_fp = SND_ENV_FULL * t->sustain_pct / 100;
	v->atk_step = SND_ENV_FULL / snd_ms_samples(t->attack_ms);
	v->dec_step = (SND_ENV_FULL - v->sus_fp)
		    / snd_ms_samples(t->decay_ms);
	if (v->dec_step < 1 && v->sus_fp < SND_ENV_FULL)
		v->dec_step = 1;
	v->env_state = SND_ENV_ATTACK;

	// Stage 15 generators.
	v->mode = t->mode;
	// Vibrato: LFO step and max pitch deviation from the
	// preset; the depth fades in over 300 ms once the
	// delay has passed (see snd_voice_next()).
	v->vib_phase = 0;
	v->vib_age = 0;
	if (t->vib_rate) {
		v->vib_inc = (uint32)(((uint64)t->vib_rate
				       * 4294967296ULL) / 480000ULL);
		v->vib_amp = (int)(((uint64)v->inc * t->vib_depth)
				   / 1000);
		v->vib_delay = snd_ms_samples(t->vib_delay_ms);
		v->vib_fade = snd_ms_samples(300);
	} else {
		v->vib_inc = 0;
		v->vib_amp = 0;
		v->vib_delay = 0;
		v->vib_fade = 1;
	}
	// Noise: seed the generator (xorshift32 dies at 0)
	// and set the one-pole filter coefficient. The note
	// pitch tilts the brightness a little around the
	// preset's base, clamped to a sane band. The tilt
	// direction differs by mode: for the low-passed
	// drum a higher note (smaller psgtone) raises the
	// coefficient (a brighter, louder body); for the
	// high-passed hi-hat the residue n - lp_state is
	// what sounds, and it grows as the coefficient
	// shrinks (the filter then only tracks the slow
	// drift), so a higher note lowers it instead.
	if (v->rng == 0)
		v->rng = 0x9E3779B9u;
	if (fresh)
		v->lp_state = 0;
	{
		int coef = t->noise_bright;
		if (v->tone > 0) {
			if (t->mode == SND_MODE_NOISE_HP)
				coef = coef * v->tone / 60;
			else
				coef = coef * 60 / v->tone;
		}
		if (coef < 8)
			coef = 8;
		if (coef > 255)
			coef = 255;
		v->noise_coef = coef;
	}
	// Stage 20 percussion pitches. The kick's pitch
	// envelope is fixed (150 -> 45 Hz, see the preset
	// comment): the base step is overridden to 45 Hz
	// here - after snd_voice_set_tone() computed it
	// from the note - and the multiplier starts at
	// 150/45 and approaches 1.0 geometrically in
	// snd_voice_next() (kick_step unused, kept 0). The
	// drum body is set up the same way around its own
	// base step: 170 -> 85 Hz, a linear approach over
	// kick_ms (16.16 fixed point so the per-sample
	// step survives).
	v->age = 0;
	if (t->mode == SND_MODE_KICK) {
		v->inc = snd_freq_inc(45);
		v->kick_mul = (150 << 16) / 45;
		v->kick_step = 0;
	}
	if (t->mode == SND_MODE_DRUM) {
		v->body_inc = snd_freq_inc(85);
		v->kick_mul = 2 << 16;
		v->kick_step = (1 << 16) / snd_ms_samples(t->kick_ms);
		if (v->kick_step < 1)
			v->kick_step = 1;
	}
	// Stage 17 brightness trajectory: start fully bright
	// and approach the timbre's floor over bright_ms
	// (16.16 fixed point, like the envelope steps, so a
	// several-hundred-ms approach does not truncate).
	// bright_ms = 0 (the sustained presets) keeps the
	// fraction at 1.0 - the bright table throughout.
	v->bright_fp = 1 << 16;
	v->bright_floor_fp = (1 << 16) * t->bright_floor / 100;
	if (t->bright_ms > 0) {
		v->bright_step = ((1 << 16) - v->bright_floor_fp)
			       / snd_ms_samples(t->bright_ms);
		if (v->bright_step < 1)
			v->bright_step = 1;
	} else {
		v->bright_step = 0;
	}
	// Stage 17 breath noise (flute): the mix is captured
	// here; the filter state only resets from silence,
	// like lp_state above.
	v->breath = t->breath_pct;
	if (fresh)
		v->breath_lp = 0;
}

// Note off: release from the current level over the
// timbre's release time. The pitch (inc) is left as it was,
// so the tail keeps the note's pitch while it fades.
static void snd_voice_release(struct snd_voice* v,
			      const struct snd_timbre* t) {
	if (v->env_state == SND_ENV_IDLE)
		return;
	v->rel_step = v->env_fp / snd_ms_samples(t->release_ms);
	if (v->rel_step < 1)
		v->rel_step = 1;
	v->env_state = SND_ENV_RELEASE;
}

static void snd_voice_set_tone(struct snd_voice* v, int tone) {
	if (tone == v->tone)
		return;
	const struct snd_timbre* t = &snd_timbres[snd_timbre_index];
	v->tone = tone;
	if (tone > 0) {
		// Pico port's conversion: freq = 60*261/2/psgtone
		// = 7830/psgtone Hz. The phase step is
		// freq * 2^32 / sample rate.
		v->inc = (uint32)(((uint64)7830 * 4294967296ULL) /
				  ((uint64)SND_SAMPLE_RATE * (uint64)tone));
		// "Fresh" = the envelope has fully released to
		// idle, so the output is exactly 0: only then
		// may the trigger reset the phase (stage 17
		// click fix - see snd_voice_trigger()).
		snd_voice_trigger(v, t,
				  v->env_state == SND_ENV_IDLE);
	} else {
		snd_voice_release(v, t);
	}
}

static int snd_voice_next(struct snd_voice* v) {
	switch (v->env_state) {
	case SND_ENV_ATTACK:
		v->env_fp += v->atk_step;
		if (v->env_fp >= SND_ENV_FULL) {
			v->env_fp = SND_ENV_FULL;
			v->env_state = SND_ENV_DECAY;
		}
		break;
	case SND_ENV_DECAY:
		v->env_fp -= v->dec_step;
		if (v->env_fp <= v->sus_fp) {
			v->env_fp = v->sus_fp;
			v->env_state = SND_ENV_SUSTAIN;
		}
		break;
	case SND_ENV_RELEASE:
		v->env_fp -= v->rel_step;
		if (v->env_fp <= 0) {
			v->env_fp = 0;
			v->env_state = SND_ENV_IDLE;
		}
		break;
	default:	// IDLE and SUSTAIN hold their level
		break;
	}
	if (v->env_fp <= 0) {
		v->last_raw = 0;
		return 0;
	}
	v->age++;

	int s;
	if (v->mode == SND_MODE_DRUM) {
		// Stage 20 drum: low-passed noise as the
		// attack component over a sine body. The
		// noise's share falls from full to a quarter
		// over the first 70 ms, so after the hit only
		// the body rings; the body itself sweeps
		// 170 -> 85 Hz over the preset's kick_ms
		// (the multiplier setup is in the trigger).
		v->rng ^= v->rng << 13;
		v->rng ^= v->rng >> 17;
		v->rng ^= v->rng << 5;
		int n = (int)((v->rng >> 9) & 0x7FFF) - 16384;
		v->lp_state += (v->noise_coef * (n - v->lp_state)) >> 8;
		int noise = v->lp_state * 2;
		if (noise > 32767)
			noise = 32767;
		else if (noise < -32767)
			noise = -32767;
		int nsc = v->age >= 3360 ? 64
			: 256 - (v->age * 192 / 3360);
		noise = (noise * nsc) >> 8;
		uint32 binc = (uint32)(((uint64)v->body_inc
					* (uint32)v->kick_mul) >> 16);
		if (v->kick_mul > (1 << 16)) {
			v->kick_mul -= v->kick_step;
			if (v->kick_mul < (1 << 16))
				v->kick_mul = 1 << 16;
		}
		v->phase += binc;
		int bi = (v->phase >> 23) & 511;
		int bfrac = (v->phase >> 15) & 255;
		int bs0 = snd_sine_table[bi];
		int bs1 = snd_sine_table[(bi + 1) & 511];
		int body = bs0 + (((bs1 - bs0) * bfrac) >> 8);
		s = (body * 3 + noise * 2) / 5;
		if (s > 32767)
			s = 32767;
		else if (s < -32767)
			s = -32767;
	} else if (v->mode == SND_MODE_NOISE_LP
		   || v->mode == SND_MODE_NOISE_HP) {
		// Percussion noise: one xorshift32 step per
		// sample, then the one-pole filter the trigger
		// set up. The drum keeps the low-passed part
		// (body), the hi-hat the residue (sizzle). The
		// raw noise is +-16384, so x2 reaches the Q15
		// range the gain stage below expects; clamped
		// because the high-pass residue can overshoot.
		v->rng ^= v->rng << 13;
		v->rng ^= v->rng >> 17;
		v->rng ^= v->rng << 5;
		int n = (int)((v->rng >> 9) & 0x7FFF) - 16384;
		v->lp_state += (v->noise_coef * (n - v->lp_state)) >> 8;
		s = ((v->mode == SND_MODE_NOISE_HP)
		     ? n - v->lp_state : v->lp_state) * 2;
		if (s > 32767)
			s = 32767;
		else if (s < -32767)
			s = -32767;
	} else {
		// Pitched modes: the phase step is the note's,
		// bent by the kick's fixed pitch envelope
		// (multiplier falling geometrically from
		// 150/45 to 1.0 over the overridden 45 Hz
		// base) or by the vibrato LFO (depth fading
		// in after its delay).
		uint32 inc = v->inc;
		if (v->mode == SND_MODE_KICK) {
			inc = (uint32)(((uint64)v->inc
					* (uint32)v->kick_mul) >> 16);
			// Stage 20: the multiplier approaches
			// 1.0 geometrically (each sample closes
			// 1/512 of the remaining distance, a
			// ~11 ms time constant), so the pitch
			// falls fast at the head and settles
			// onto 45 Hz - the exponential shape of
			// a real kick's pitch envelope.
			int diff = v->kick_mul - (1 << 16);
			if (diff > 0) {
				int step = diff >> 9;
				v->kick_mul -= step > 0 ? step : 1;
			}
		} else if (v->vib_inc) {
			int fade = 0;
			if (v->vib_age >= v->vib_delay) {
				int over = v->vib_age - v->vib_delay;
				fade = over >= v->vib_fade ? 256
				     : over * 256 / v->vib_fade;
			}
			if (fade) {
				v->vib_phase += v->vib_inc;
				int lfo = snd_sine_table[
					(v->vib_phase >> 23) & 511];
				// vib_amp x lfo overflows int32
				// (about 1.4e5 x 32767), hence
				// the 64-bit multiply.
				int dev = (int)(((long long)v->vib_amp
						 * lfo) >> 15);
				inc = (uint32)((int32)inc +
					(int)((dev * fade) >> 8));
			}
			v->vib_age++;
		}
		v->phase += inc;
		int i = (v->phase >> 23) & 511;		// table index
		int frac = (v->phase >> 15) & 255;	// fraction
		if (v->mode == SND_MODE_KICK) {
			int s0 = snd_sine_table[i];
			int s1 = snd_sine_table[(i + 1) & 511];
			s = s0 + (((s1 - s0) * frac) >> 8);
			// Stage 20: the beater click - 2 ms
			// of raw noise at the head, fading
			// linearly, on top of the sine.
			if (v->age < 96) {
				v->rng ^= v->rng << 13;
				v->rng ^= v->rng >> 17;
				v->rng ^= v->rng << 5;
				int cn = (int)((v->rng >> 9) & 0x7FFF)
				       - 16384;
				s += cn * (96 - v->age) / 96;
				if (s > 32767)
					s = 32767;
				else if (s < -32767)
					s = -32767;
			}
		} else {
			int s0 = snd_wave[i];
			int s1 = snd_wave[(i + 1) & 511];
			s = s0 + (((s1 - s0) * frac) >> 8);
			// Stage 17 brightness trajectory: once
			// the bright fraction has started to
			// fall, crossfade toward the mellow
			// table (same phase, second interpola-
			// tion), then let the fraction approach
			// its floor for the next sample.
			if (v->bright_fp < (1 << 16)) {
				int m0 = snd_wave_mellow[i];
				int m1 = snd_wave_mellow[(i + 1) & 511];
				int sm = m0 + (((m1 - m0) * frac) >> 8);
				s = (int)(((long long)s * v->bright_fp
					 + (long long)sm
					   * ((1 << 16) - v->bright_fp))
					  >> 16);
			}
			if (v->bright_step) {
				v->bright_fp -= v->bright_step;
				if (v->bright_fp < v->bright_floor_fp)
					v->bright_fp = v->bright_floor_fp;
			}
			// Stage 17 breath noise (flute): a thin
			// layer of hiss under the tone - the
			// high-pass residue of one-pole-tracked
			// noise, so it reads as breath rather
			// than rumble. It runs through the
			// envelope and gain stages below, so it
			// breathes with the note; breath_pct of
			// the wave's full scale at most.
			if (v->breath) {
				v->rng ^= v->rng << 13;
				v->rng ^= v->rng >> 17;
				v->rng ^= v->rng << 5;
				int n = (int)((v->rng >> 9) & 0x7FFF)
				      - 16384;
				v->breath_lp += (80 * (n - v->breath_lp))
					      >> 8;
				s += ((n - v->breath_lp) * 2 * v->breath)
				   / 100;
				if (s > 32767)
					s = 32767;
				else if (s < -32767)
					s = -32767;
			}
		}
	}

	// Stage 17 dezipper: for SND_FADE_SAMPLES after a
	// non-fresh trigger, crossfade the raw output from the
	// value it had when the trigger landed. With the phase
	// continuous this is a no-op for plain pitch changes
	// (the two values are neighbours); it exists for the
	// steps phase continuity cannot remove - a generator
	// mode change at a mid-sound '@', the kick sweep
	// restarting against a sounding tail, a noise filter
	// state carried across a timbre switch.
	if (v->fade_left > 0) {
		int p = SND_FADE_SAMPLES - v->fade_left + 1;
		s = (v->fade_from * (SND_FADE_SAMPLES - p) + s * p)
		  / SND_FADE_SAMPLES;
		v->fade_left--;
	}
	v->last_raw = s;

	int gain = v->env_fp >> 16;		// 0..SND_GAIN_MAX
	return ((s * gain) >> 8) * SND_PEAK / 32767
	     * snd_master_vol / SND_GAIN_MAX;
}

// Fill nFrames stereo frames with the mixed synth output.
// The mix is mono in this stage and goes to both channels
// (the internal speaker is mono anyway; headphones hear the
// same signal on both ears). Called at task level from the
// kernel's PCM pump via ijb_sound_fill(); must stay cheap
// and non-blocking.
//
// Both PLAY (MML notes, rests included) and BEEP feed this
// one voice through _g.psgtone, so both get the timbre and
// the ADSR: a note change (including to 0 for a rest or at
// the end of a BEEP) is the envelope's trigger/release
// edge. Since stage 17 the trigger keeps the waveform
// phase continuous across such changes (the click fix -
// see snd_voice_trigger()). Two limits come from the core and are unchanged
// from stage 8: _g.psgtone is sampled once per fill block
// (128 frames, about 2.7 ms), and repeated notes of the
// same pitch merge into one, because the core moves
// psgtone directly from one note to the next.
static unsigned snd_fill_pcm(short* buf, unsigned nFrames) {
	snd_voice_set_tone(&snd_voices[0], _g.psgtone);
	for (unsigned i = 0; i < nFrames; i++) {
		int s = snd_voice_next(&snd_voices[0]);
		buf[2 * i] = (short)s;
		buf[2 * i + 1] = (short)s;
	}
	return nFrames;
}

#endif
