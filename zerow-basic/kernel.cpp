// kernel.cpp - Circle kernel for the CPZ BASIC port on the
// original Raspberry Pi Zero W (BCM2835, ARMv6 - 32-bit/RASPPI=1). See kernel.h. Adapted from the
// CardputerZero port's kernel: the board-specific devices
// (M5IOE1, TCA8418, ST7789v3, ES8389, Grove/PbHub, BQ27220) are
// gone; HDMI sound replaces the I2S/codec path and the BASIC
// GPIO commands now drive the 40-pin header directly.
#include "kernel.h"
#include "plat_bridge.h"
#include <circle/util.h>
#include <assert.h>

static const char FromKernel[] = "kernel";

// BASIC ports 1-16 are the header GPIOs below (BCM numbering),
// created as inputs with pull-up in the constructor:
//   1=4, 2=7, 3=8, 4=9, 5=10, 6=11, 7=12, 8=13,
//   9=16, 10=17, 11=18, 12=19, 13=22, 14=23, 15=26, 16=27
// GPIO0/1 (ID EEPROM), GPIO2/3 (I2C1) and GPIO14/15 (UART) are
// not mapped; see kernel.h.

// HDMI sound DMA chunk: must be a multiple of 384 words (one
// IEC958 block, see CSoundBaseDevice::GetChunkInternal).
#define SOUND_CHUNK_WORDS	1920	// 960 stereo frames = 20 ms
#define SOUND_QUEUE_MSECS	60

// ----------------------------------------------------------------
// Boot-screen diagnostics
//
// The firmware's rainbow splash stays on the HDMI screen until
// something paints over it. This port has no boot logo of its
// own: between the frame buffer coming up and the first BASIC
// render tick, every screenful the user sees is still the
// splash, and a crash in that window (or an assert, whose
// message normally goes to the serial console only) is invisible
// - the machine just "stays on the rainbow".
//
// CBootLogDevice closes that gap. It is the CLogger target:
// every log line is mirrored to the serial console (as before)
// and, while the boot screen is ours, also drawn into the frame
// buffer with the small ASCII font below. The first line clears
// the splash to black, so the user immediately sees the kernel
// is alive and how far it got. The BASIC side hides the boot
// screen via plat_bootlog_hide() when it takes the display over
// (its first render repaints the whole screen anyway).
// ----------------------------------------------------------------

// Boot-screen font: ASCII 0x20-0x7E copied from the IchigoJam core
// font (ichigojam-jp.fnt.h, CHAR_PATTERN_JP, MIT license by the
// IchigoJam authors). Used only by the boot diagnostics printer
// below; the BASIC screen uses the core font directly.
static const u8 s_BootFont[0x5F][8] =
{
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,	// 0x20 ' '
	0x10, 0x10, 0x10, 0x10, 0x10, 0x00, 0x10, 0x00,	// 0x21 '!'
	0x28, 0x28, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,	// 0x22 '"'
	0x28, 0x28, 0x7C, 0x28, 0x7C, 0x28, 0x28, 0x00,	// 0x23 '#'
	0x10, 0x3C, 0x50, 0x38, 0x14, 0x78, 0x10, 0x00,	// 0x24 '$'
	0x60, 0x64, 0x08, 0x10, 0x20, 0x4C, 0x0C, 0x00,	// 0x25 '%'
	0x20, 0x50, 0x50, 0x20, 0x54, 0x48, 0x34, 0x00,	// 0x26 '&'
	0x08, 0x10, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00,	// 0x27 "'"
	0x08, 0x10, 0x10, 0x10, 0x10, 0x10, 0x08, 0x00,	// 0x28 '('
	0x20, 0x10, 0x10, 0x10, 0x10, 0x10, 0x20, 0x00,	// 0x29 ')'
	0x10, 0x54, 0x38, 0x10, 0x38, 0x54, 0x10, 0x00,	// 0x2A '*'
	0x00, 0x10, 0x10, 0x7C, 0x10, 0x10, 0x00, 0x00,	// 0x2B '+'
	0x00, 0x00, 0x00, 0x00, 0x10, 0x10, 0x20, 0x00,	// 0x2C ','
	0x00, 0x00, 0x00, 0x7C, 0x00, 0x00, 0x00, 0x00,	// 0x2D '-'
	0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x30, 0x00,	// 0x2E '.'
	0x00, 0x00, 0x04, 0x08, 0x10, 0x20, 0x40, 0x00,	// 0x2F '/'
	0x38, 0x44, 0x4C, 0x54, 0x64, 0x44, 0x38, 0x00,	// 0x30 '0'
	0x10, 0x30, 0x50, 0x10, 0x10, 0x10, 0x7C, 0x00,	// 0x31 '1'
	0x38, 0x44, 0x04, 0x04, 0x18, 0x60, 0x7C, 0x00,	// 0x32 '2'
	0x38, 0x44, 0x04, 0x18, 0x04, 0x44, 0x38, 0x00,	// 0x33 '3'
	0x18, 0x28, 0x48, 0x48, 0x48, 0x7C, 0x08, 0x00,	// 0x34 '4'
	0x7C, 0x40, 0x78, 0x04, 0x04, 0x44, 0x38, 0x00,	// 0x35 '5'
	0x38, 0x40, 0x78, 0x44, 0x44, 0x44, 0x38, 0x00,	// 0x36 '6'
	0x7C, 0x44, 0x04, 0x08, 0x08, 0x10, 0x10, 0x00,	// 0x37 '7'
	0x38, 0x44, 0x44, 0x38, 0x44, 0x44, 0x38, 0x00,	// 0x38 '8'
	0x38, 0x44, 0x44, 0x44, 0x3C, 0x04, 0x38, 0x00,	// 0x39 '9'
	0x00, 0x00, 0x10, 0x00, 0x00, 0x10, 0x00, 0x00,	// 0x3A ':'
	0x00, 0x00, 0x10, 0x00, 0x10, 0x10, 0x20, 0x00,	// 0x3B ';'
	0x00, 0x08, 0x10, 0x20, 0x10, 0x08, 0x00, 0x00,	// 0x3C '<'
	0x00, 0x00, 0x7C, 0x00, 0x7C, 0x00, 0x00, 0x00,	// 0x3D '='
	0x00, 0x20, 0x10, 0x08, 0x10, 0x20, 0x00, 0x00,	// 0x3E '>'
	0x38, 0x44, 0x44, 0x08, 0x10, 0x00, 0x10, 0x00,	// 0x3F '?'
	0x38, 0x44, 0x04, 0x34, 0x54, 0x54, 0x38, 0x00,	// 0x40 '@'
	0x38, 0x44, 0x44, 0x44, 0x7C, 0x44, 0x44, 0x00,	// 0x41 'A'
	0x78, 0x24, 0x24, 0x38, 0x24, 0x24, 0x78, 0x00,	// 0x42 'B'
	0x38, 0x44, 0x40, 0x40, 0x40, 0x44, 0x38, 0x00,	// 0x43 'C'
	0x78, 0x24, 0x24, 0x24, 0x24, 0x24, 0x78, 0x00,	// 0x44 'D'
	0x7C, 0x40, 0x40, 0x7C, 0x40, 0x40, 0x7C, 0x00,	// 0x45 'E'
	0x7C, 0x40, 0x40, 0x7C, 0x40, 0x40, 0x40, 0x00,	// 0x46 'F'
	0x38, 0x44, 0x40, 0x40, 0x4C, 0x44, 0x3C, 0x00,	// 0x47 'G'
	0x44, 0x44, 0x44, 0x7C, 0x44, 0x44, 0x44, 0x00,	// 0x48 'H'
	0x38, 0x10, 0x10, 0x10, 0x10, 0x10, 0x38, 0x00,	// 0x49 'I'
	0x1C, 0x08, 0x08, 0x08, 0x08, 0x48, 0x30, 0x00,	// 0x4A 'J'
	0x44, 0x48, 0x50, 0x60, 0x50, 0x48, 0x44, 0x00,	// 0x4B 'K'
	0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x7C, 0x00,	// 0x4C 'L'
	0x44, 0x6C, 0x6C, 0x54, 0x54, 0x54, 0x44, 0x00,	// 0x4D 'M'
	0x44, 0x64, 0x64, 0x54, 0x4C, 0x4C, 0x44, 0x00,	// 0x4E 'N'
	0x38, 0x44, 0x44, 0x44, 0x44, 0x44, 0x38, 0x00,	// 0x4F 'O'
	0x78, 0x44, 0x44, 0x44, 0x78, 0x40, 0x40, 0x00,	// 0x50 'P'
	0x38, 0x44, 0x44, 0x44, 0x54, 0x48, 0x34, 0x00,	// 0x51 'Q'
	0x78, 0x44, 0x44, 0x44, 0x78, 0x48, 0x44, 0x00,	// 0x52 'R'
	0x38, 0x44, 0x40, 0x38, 0x04, 0x44, 0x38, 0x00,	// 0x53 'S'
	0x7C, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x00,	// 0x54 'T'
	0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x38, 0x00,	// 0x55 'U'
	0x44, 0x44, 0x28, 0x28, 0x28, 0x10, 0x10, 0x00,	// 0x56 'V'
	0x44, 0x44, 0x54, 0x54, 0x54, 0x28, 0x28, 0x00,	// 0x57 'W'
	0x44, 0x44, 0x28, 0x10, 0x28, 0x44, 0x44, 0x00,	// 0x58 'X'
	0x44, 0x44, 0x28, 0x10, 0x10, 0x10, 0x10, 0x00,	// 0x59 'Y'
	0x7C, 0x04, 0x08, 0x10, 0x20, 0x40, 0x7C, 0x00,	// 0x5A 'Z'
	0x38, 0x20, 0x20, 0x20, 0x20, 0x20, 0x38, 0x00,	// 0x5B '['
	0x00, 0x00, 0x40, 0x20, 0x10, 0x08, 0x04, 0x00,	// 0x5C '\\'
	0x38, 0x08, 0x08, 0x08, 0x08, 0x08, 0x38, 0x00,	// 0x5D ']'
	0x10, 0x28, 0x44, 0x00, 0x00, 0x00, 0x00, 0x00,	// 0x5E '^'
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7C, 0x00,	// 0x5F '_'
	0x20, 0x10, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00,	// 0x60 '`'
	0x00, 0x00, 0x38, 0x04, 0x3C, 0x44, 0x3A, 0x00,	// 0x61 'a'
	0x40, 0x40, 0x58, 0x64, 0x44, 0x44, 0x78, 0x00,	// 0x62 'b'
	0x00, 0x00, 0x38, 0x40, 0x40, 0x40, 0x38, 0x00,	// 0x63 'c'
	0x04, 0x04, 0x34, 0x4C, 0x44, 0x44, 0x3C, 0x00,	// 0x64 'd'
	0x00, 0x00, 0x38, 0x44, 0x7C, 0x40, 0x38, 0x00,	// 0x65 'e'
	0x18, 0x20, 0x20, 0x7C, 0x20, 0x20, 0x20, 0x00,	// 0x66 'f'
	0x00, 0x00, 0x3A, 0x44, 0x44, 0x3C, 0x04, 0x38,	// 0x67 'g'
	0x40, 0x40, 0x58, 0x64, 0x44, 0x44, 0x44, 0x00,	// 0x68 'h'
	0x10, 0x00, 0x30, 0x10, 0x10, 0x10, 0x10, 0x00,	// 0x69 'i'
	0x08, 0x00, 0x18, 0x08, 0x08, 0x08, 0x08, 0x30,	// 0x6A 'j'
	0x20, 0x20, 0x24, 0x28, 0x30, 0x28, 0x24, 0x00,	// 0x6B 'k'
	0x30, 0x10, 0x10, 0x10, 0x10, 0x10, 0x18, 0x00,	// 0x6C 'l'
	0x00, 0x00, 0x78, 0x54, 0x54, 0x54, 0x54, 0x00,	// 0x6D 'm'
	0x00, 0x00, 0x78, 0x44, 0x44, 0x44, 0x44, 0x00,	// 0x6E 'n'
	0x00, 0x00, 0x38, 0x44, 0x44, 0x44, 0x38, 0x00,	// 0x6F 'o'
	0x00, 0x00, 0x38, 0x44, 0x44, 0x78, 0x40, 0x40,	// 0x70 'p'
	0x00, 0x00, 0x38, 0x44, 0x44, 0x3C, 0x04, 0x04,	// 0x71 'q'
	0x00, 0x00, 0x58, 0x64, 0x40, 0x40, 0x40, 0x00,	// 0x72 'r'
	0x00, 0x00, 0x3C, 0x40, 0x38, 0x04, 0x78, 0x00,	// 0x73 's'
	0x20, 0x20, 0x7C, 0x20, 0x20, 0x20, 0x18, 0x00,	// 0x74 't'
	0x00, 0x00, 0x48, 0x48, 0x48, 0x48, 0x34, 0x00,	// 0x75 'u'
	0x00, 0x00, 0x44, 0x44, 0x28, 0x28, 0x10, 0x00,	// 0x76 'v'
	0x00, 0x00, 0x44, 0x54, 0x54, 0x28, 0x28, 0x00,	// 0x77 'w'
	0x00, 0x00, 0x44, 0x28, 0x10, 0x28, 0x44, 0x00,	// 0x78 'x'
	0x00, 0x00, 0x44, 0x44, 0x28, 0x28, 0x10, 0x60,	// 0x79 'y'
	0x00, 0x00, 0x7C, 0x08, 0x10, 0x20, 0x7C, 0x00,	// 0x7A 'z'
	0x0C, 0x10, 0x10, 0x70, 0x10, 0x10, 0x0C, 0x00,	// 0x7B '{'
	0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x00,	// 0x7C '|'
	0x60, 0x10, 0x10, 0x1C, 0x10, 0x10, 0x60, 0x00,	// 0x7D '}'
	0x00, 0x00, 0x20, 0x54, 0x08, 0x00, 0x00, 0x00	// 0x7E '~'
};

#define BOOT_COLS	80	// 640 / 8
#define BOOT_ROWS	60	// 480 / 8

class CBootLogDevice : public CDevice
{
public:
	CBootLogDevice (void)
	:	m_pSerial (0),
		m_nFbAddress (0),
		m_nFbWidth (0),
		m_nFbHeight (0),
		m_nFbPitch (0),
		m_nCol (0),
		m_nRow (0)
	{
	}

	// Serial device to mirror the log lines to (set from
	// CKernel::Initialize, before the logger starts).
	void AttachSerial (CSerialDevice *pSerial)
	{
		m_pSerial = pSerial;
	}

	// Hand the boot screen over: remember the frame buffer and
	// clear it (the first visible sign of kernel life - the
	// firmware's rainbow splash goes away here).
	void SetFrameBuffer (unsigned nAddress, unsigned nWidth,
			     unsigned nHeight, unsigned nPitch)
	{
		m_nFbAddress = nAddress;
		m_nFbWidth = nWidth;
		m_nFbHeight = nHeight;
		m_nFbPitch = nPitch;
		m_nCol = 0;
		m_nRow = 0;

		ClearScreen ();
	}

	// Called by the BASIC side before it takes the display
	// over: later log lines go to the serial console only.
	void StopScreenLog (void)
	{
		m_nFbAddress = 0;
	}

	int Write (const void *pBuffer, size_t nCount) override
	{
		if (m_pSerial != 0)
		{
			m_pSerial->Write (pBuffer, nCount);
		}

		const char *pChar = (const char *) pBuffer;
		for (size_t i = 0; i < nCount; i++)
		{
			char ch = pChar[i];
			if (ch == '\n')
			{
				m_nCol = 0;
				m_nRow++;
				continue;
			}
			if (ch == '\r')
			{
				continue;
			}
			if (ch < 0x20 || ch > 0x7E)
			{
				ch = '?';
			}
			DrawChar (m_nCol, m_nRow, ch);
			if (++m_nCol >= BOOT_COLS)
			{
				m_nCol = 0;
				m_nRow++;
			}
		}

		return (int) nCount;
	}

private:
	void ClearScreen (void)
	{
		if (m_nFbAddress == 0)
		{
			return;
		}

		for (unsigned y = 0; y < m_nFbHeight; y++)
		{
			u32 *pLine =
				(u32 *) (m_nFbAddress + y * m_nFbPitch);
			for (unsigned x = 0; x < m_nFbWidth; x++)
			{
				pLine[x] = 0xFF000000u;
			}
		}
	}

	void DrawChar (unsigned nCol, unsigned nRow, char ch)
	{
		if (   m_nFbAddress == 0
		    || nCol >= BOOT_COLS || nRow >= BOOT_ROWS)
		{
			return;
		}

		const u8 *pGlyph = s_BootFont[(u8) ch - 0x20];
		for (unsigned gy = 0; gy < 8; gy++)
		{
			u32 *pLine = (u32 *) (m_nFbAddress
					      + (nRow * 8 + gy) * m_nFbPitch);
			u8 ucBits = pGlyph[gy];
			for (unsigned gx = 0; gx < 8; gx++)
			{
				pLine[nCol * 8 + gx] =
					(ucBits & (0x80 >> gx))
						? 0xFFFFFFFFu : 0xFF000000u;
			}
		}
	}

	CSerialDevice *m_pSerial;
	unsigned m_nFbAddress;
	unsigned m_nFbWidth;
	unsigned m_nFbHeight;
	unsigned m_nFbPitch;
	unsigned m_nCol;
	unsigned m_nRow;
};

// The boot log device is a file-static global (not a CKernel
// member): it must exist before the logger starts and stays
// addressable from the plat_bootlog_hide() bridge below.
static CBootLogDevice s_BootLog;

CKernel *CKernel::s_pThis = 0;

// Separate pointer for the plat_bridge.h free functions below
// (CKernel::s_pThis is private to the class).
static CKernel *s_pBridgeKernel = 0;

CKernel::CKernel (void)
:	m_FrameBuffer (640, 480, 32),
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_I2C (1, FALSE),		// I2C1, 100 kHz standard mode
	m_USBHCI (&m_Interrupt, &m_Timer, TRUE),	// plug-and-play
	m_GpioPin
	{
		CGPIOPin (4, GPIOModeInputPullUp),
		CGPIOPin (7, GPIOModeInputPullUp),
		CGPIOPin (8, GPIOModeInputPullUp),
		CGPIOPin (9, GPIOModeInputPullUp),
		CGPIOPin (10, GPIOModeInputPullUp),
		CGPIOPin (11, GPIOModeInputPullUp),
		CGPIOPin (12, GPIOModeInputPullUp),
		CGPIOPin (13, GPIOModeInputPullUp),
		CGPIOPin (16, GPIOModeInputPullUp),
		CGPIOPin (17, GPIOModeInputPullUp),
		CGPIOPin (18, GPIOModeInputPullUp),
		CGPIOPin (19, GPIOModeInputPullUp),
		CGPIOPin (22, GPIOModeInputPullUp),
		CGPIOPin (23, GPIOModeInputPullUp),
		CGPIOPin (26, GPIOModeInputPullUp),
		CGPIOPin (27, GPIOModeInputPullUp)
	},
	m_pPwm (0),
	m_bPwmStarted (FALSE),
	m_bGpioOutput {FALSE},
	m_bGpioValue {FALSE},
	m_nPwmDuty {0, 0},
	m_EMMC (&m_Interrupt, &m_Timer, &m_ActLED),
	m_bEmmcReady (FALSE),
	m_bSdMounted (FALSE),
	m_pKeyboard (0),
	m_bRebootRequest (FALSE),
	m_ucReportModifiers (0),
	m_bReportPending (FALSE),
	m_nNextTick (0),
	m_bTickStarted (FALSE),
	m_nLastLEDStatus (-1),
	m_pSound (0),
	m_bSoundReady (FALSE),
	m_nDisplayTarget (1)	// HDMI is the only display here
{
	s_pThis = this;
	s_pBridgeKernel = this;

	m_ActLED.Blink (5);	// show we are alive
}

CKernel::~CKernel (void)
{
	s_pThis = 0;
}

boolean CKernel::Initialize (void)
{
	boolean bOK = TRUE;

	s_BootLog.AttachSerial (&m_Serial);

	if (bOK)
	{
		bOK = m_Serial.Initialize (115200);
	}

	if (bOK)
	{
		// The log goes to the serial port (GPIO14/15) and,
		// until the BASIC side takes the display over, also
		// to the HDMI screen (CBootLogDevice): boot problems
		// are visible there even without a serial console.
		bOK = m_Logger.Initialize (&s_BootLog);
	}

	if (bOK)
	{
		bOK = m_Interrupt.Initialize ();
	}

	if (bOK)
	{
		bOK = m_Timer.Initialize ();
	}

	if (bOK)
	{
		bOK = m_FrameBuffer.Initialize ();
		if (bOK)
		{
			// First sign of life on the HDMI screen: the
			// firmware's rainbow splash is cleared away
			// and the boot log becomes visible there.
			s_BootLog.SetFrameBuffer (
				m_FrameBuffer.GetBuffer (),
				m_FrameBuffer.GetWidth (),
				m_FrameBuffer.GetHeight (),
				m_FrameBuffer.GetPitch ());
			m_Logger.Write (FromKernel, LogNotice,
					"frame buffer ready (%ux%u)",
					m_FrameBuffer.GetWidth (),
					m_FrameBuffer.GetHeight ());
		}
	}

	{
		// Failure here must not block BASIC: the I2C calls
		// check the result of each transfer and give up.
		if (m_I2C.Initialize ())
		{
			m_Logger.Write (FromKernel, LogNotice,
					"I2C1 ready (GPIO2/3)");
		}
		else
		{
			m_Logger.Write (FromKernel, LogWarning,
					"I2C1 initialize failed, I2CR/I2CW disabled");
		}
	}

	{
		// Same policy as the I2C device: a USB problem must
		// not block BASIC (the machine then just runs without
		// keyboard), it is reported on screen and serial.
		if (m_USBHCI.Initialize ())
		{
			m_Logger.Write (FromKernel, LogNotice,
					"USB host ready (OTG)");
		}
		else
		{
			m_Logger.Write (FromKernel, LogWarning,
					"USBHCI initialize failed, keyboard disabled");
		}
	}

	{
		// microSD: re-initializing the boot card through the
		// EMMC driver must not block BASIC either. The FAT
		// partition is mounted lazily on the first storage
		// access (SdEnsureMounted()).
		m_bEmmcReady = m_EMMC.Initialize ();
		if (m_bEmmcReady)
		{
			m_Logger.Write (FromKernel, LogNotice,
					"microSD controller ready");
		}
		else
		{
			m_Logger.Write (FromKernel, LogWarning,
					"EMMC initialize failed, microSD storage disabled");
		}
	}

	return bOK;
}

TShutdownMode CKernel::Run (void)
{
	m_Logger.Write (FromKernel, LogNotice,
			"CPZ BASIC ZeroW (Raspberry Pi Zero W)");

	// Sound (HDMI audio). Any failure is logged inside and
	// BASIC runs on, silent.
	SoundInit ();

	m_Logger.Write (FromKernel, LogNotice, "starting BASIC");

	plat_set_fb (m_FrameBuffer.GetBuffer (), m_FrameBuffer.GetWidth (),
		     m_FrameBuffer.GetHeight (), m_FrameBuffer.GetPitch ());

	ijb_run ();	// returns only when a reboot was requested

	return ShutdownReboot;
}

boolean CKernel::Service (void)
{
	// This must be called from TASK_LEVEL to update the tree of
	// connected USB devices.
	boolean bUpdated = m_USBHCI.UpdatePlugAndPlay ();

	if (bUpdated && m_pKeyboard == 0)
	{
		m_pKeyboard = (CUSBKeyboardDevice *) m_DeviceNameService.GetDevice ("ukbd1", FALSE);
		if (m_pKeyboard != 0)
		{
			m_pKeyboard->RegisterRemovedHandler (KeyboardRemovedHandler);
			// Raw mode: this side only records reports; the
			// BASIC key conversion (Pico-port tables,
			// function keys, caps/kana semantics, auto-repeat)
			// happens on the BASIC side at task level.
			m_pKeyboard->RegisterKeyStatusHandlerRaw (KeyStatusHandlerRaw,
								  FALSE, this);
			m_nLastLEDStatus = -1;
			m_Logger.Write (FromKernel, LogNotice, "USB keyboard attached");
		}
	}

	if (m_bReportPending)
	{
		unsigned char ucModifiers = m_ucReportModifiers;
		unsigned char ucKeys[6];
		for (int i = 0; i < 6; i++)
		{
			ucKeys[i] = m_ucReportKeys[i];
		}
		m_bReportPending = FALSE;

		ijb_key_report (ucModifiers, ucKeys);
	}

	// Sound PCM pump: keep the HDMI sound queue topped up with
	// the BASIC side's synth output. No-op when the sound init
	// failed.
	SoundService ();

	// 60 Hz tick dispatch (frames, psg_tick, key repeat, render
	// on the BASIC side). Catch-up is capped so a long stall
	// cannot spiral.
	unsigned nNow = CTimer::GetClockTicks ();
	if (!m_bTickStarted)
	{
		m_nNextTick = nNow + 16667;
		m_bTickStarted = TRUE;
	}
	else
	{
		for (int nCount = 0; (int) (nNow - m_nNextTick) >= 0; nCount++)
		{
			if (nCount >= 4)
			{
				m_nNextTick = nNow + 16667;
				break;
			}
			ijb_tick_60hz ();
			m_nNextTick += 16667;
		}
	}

	if (m_pKeyboard != 0)
	{
		int nLEDStatus = ijb_led_status ();
		if (nLEDStatus != m_nLastLEDStatus)
		{
			// SetLEDs() must not be called in interrupt context;
			// Service() runs at task level.
			if (m_pKeyboard->SetLEDs ((u8) nLEDStatus))
			{
				m_nLastLEDStatus = nLEDStatus;
			}
		}
	}

	return m_bRebootRequest;
}

void CKernel::RequestReboot (void)
{
	m_bRebootRequest = TRUE;
}

void CKernel::KeyStatusHandlerRaw (unsigned char ucModifiers,
				   const unsigned char RawKeys[6],
				   void *pArg)
{
	CKernel *pThis = (CKernel *) pArg;
	assert (pThis != 0);

	// Ctrl+Alt+Del requests a reboot (as in Circle sample 08's
	// cooked-mode shutdown handler).
	if ((ucModifiers & 0x11) != 0 && (ucModifiers & 0x44) != 0)
	{
		for (int i = 0; i < 6; i++)
		{
			if (RawKeys[i] == 0x4C)	// Delete (forward)
			{
				pThis->m_bRebootRequest = TRUE;
			}
		}
	}

	pThis->m_ucReportModifiers = ucModifiers;
	for (int i = 0; i < 6; i++)
	{
		pThis->m_ucReportKeys[i] = RawKeys[i];
	}
	pThis->m_bReportPending = TRUE;
}

void CKernel::KeyboardRemovedHandler (CDevice *pDevice, void *pContext)
{
	assert (s_pThis != 0);
	s_pThis->m_pKeyboard = 0;
}

// ----------------------------------------------------------------
// 40-pin header GPIO (BASIC ports 1-16)
// ----------------------------------------------------------------

void CKernel::GpioSetInput (int nIndex)
{
	assert (0 <= nIndex && nIndex < GPIO_PORT_COUNT);

	// A pin that was PWM-muxed (ALT0) returns to plain GPIO
	// input here; the PWM peripheral keeps running but the pin
	// is disconnected, and the next PWM command re-muxes it.
	m_GpioPin[nIndex].SetMode (GPIOModeInputPullUp);
	m_bGpioOutput[nIndex] = FALSE;
	if (nIndex == GPIO_PWM1_INDEX)
	{
		m_bPwmOutput[0] = FALSE;
	}
	else if (nIndex == GPIO_PWM2_INDEX)
	{
		m_bPwmOutput[1] = FALSE;
	}
}

void CKernel::GpioSetOutput (int nIndex, int nState)
{
	assert (0 <= nIndex && nIndex < GPIO_PORT_COUNT);

	CGPIOPin *pPin = &m_GpioPin[nIndex];

	// A PWM-muxed pin (ALT0) must leave that mode before its
	// level can be preset (CGPIOPin::Write asserts non-ALT
	// modes); plain input mode is where both Write() and the
	// switch to output are legal.
	if (   (nIndex == GPIO_PWM1_INDEX && m_bPwmOutput[0])
	    || (nIndex == GPIO_PWM2_INDEX && m_bPwmOutput[1]))
	{
		pPin->SetMode (GPIOModeInput);
	}

	// Preset the level while still an input, then switch to
	// output without Circle's default low pulse (SetMode with
	// bInitPin FALSE keeps the preset); write the level again
	// to be sure.
	pPin->Write (nState ? HIGH : LOW);
	pPin->SetMode (GPIOModeOutput, FALSE);
	pPin->Write (nState ? HIGH : LOW);
	m_bGpioOutput[nIndex] = TRUE;
	m_bGpioValue[nIndex] = nState ? TRUE : FALSE;
	if (nIndex == GPIO_PWM1_INDEX)
	{
		m_bPwmOutput[0] = FALSE;
	}
	else if (nIndex == GPIO_PWM2_INDEX)
	{
		m_bPwmOutput[1] = FALSE;
	}
}

boolean CKernel::GpioOut (int nPort, int nState)
{
	if (nPort < 1 || nPort > GPIO_PORT_COUNT)
	{
		return FALSE;
	}

	GpioSetOutput (nPort - 1, nState);
	return TRUE;
}

boolean CKernel::GpioOutAll (int nBits)
{
	for (int i = 0; i < GPIO_PORT_COUNT; i++)
	{
		GpioSetOutput (i, (nBits >> i) & 1);
	}
	return TRUE;
}

int CKernel::GpioIn (void)
{
	int nResult = 0;
	for (int i = 0; i < GPIO_PORT_COUNT; i++)
	{
		// An output port reports its driven state
		// (CGPIOPin::Read asserts input mode).
		boolean bLevel = m_bGpioOutput[i]
			? m_bGpioValue[i]
			: (m_GpioPin[i].Read () == HIGH);
		if (bLevel)
		{
			nResult |= 1 << i;
		}
	}
	return nResult;
}

void CKernel::GpioPwm (int nPort, int nPlen, int nLen)
{
	// Hardware PWM only on ports 7/8 (GPIO12 = PWM channel 1,
	// GPIO13 = PWM channel 2). The PWM clock runs at 100 kHz
	// (19.2 MHz oscillator / 192) with the range fixed at 2000,
	// so the output frequency is a fixed 50 Hz and the duty is
	// simply the plen/period ratio scaled to 0..2000. The PWM
	// command's arguments are in 0.01 ms units, so with the
	// default period 2000 (20 ms) a plen of 150 gives exactly a
	// 1.5 ms servo pulse. A requested period other than the
	// default only rescales the duty, like on the PbHub backend
	// of the CardputerZero port (fixed frequency, duty ratio
	// kept).
	if (nPort != GPIO_PWM1_INDEX + 1 && nPort != GPIO_PWM2_INDEX + 1)
	{
		return;
	}

	int nIndex = (nPort == GPIO_PWM1_INDEX + 1)
		   ? GPIO_PWM1_INDEX : GPIO_PWM2_INDEX;

	int nPeriod = nLen < 0 ? -nLen : nLen;
	if (nPeriod == 0)
	{
		nPeriod = 2000;	// PWM command default (20 ms)
	}

	int nDuty = 0;
	if (nPlen > 0)
	{
		nDuty = (int) ((long) nPlen * GPIO_PWM_RANGE / nPeriod);
		if (nDuty > GPIO_PWM_RANGE)
		{
			nDuty = GPIO_PWM_RANGE;
		}
	}

	// Start the shared PWM device lazily (it programs both
	// channels' range registers and enables them; an idle
	// channel with duty 0 just outputs low).
	if (!m_bPwmStarted)
	{
		assert (m_pPwm == 0);
		m_pPwm = new CPWMOutput (GPIOClockSourceOscillator, 192,
					 GPIO_PWM_RANGE, TRUE);
		if (!m_pPwm->Start ())
		{
			delete m_pPwm;
			m_pPwm = 0;
			m_Logger.Write (FromKernel, LogWarning,
					"PWM start failed");
			return;
		}
		m_bPwmStarted = TRUE;
	}

	// Mux the pin to its PWM alternate function (GPIO12/13:
	// ALT0 = PWM0/PWM1 on the BCM2835/2837, pull-off) and drive
	// the channel.
	m_GpioPin[nIndex].SetMode (GPIOModeAlternateFunction0);
	unsigned nChannel = (nIndex == GPIO_PWM1_INDEX) ? PWM_CHANNEL1
							: PWM_CHANNEL2;
	m_pPwm->Write (nChannel, (unsigned) nDuty);

	m_nPwmDuty[nIndex - GPIO_PWM1_INDEX] = nDuty;
	m_bPwmOutput[nIndex - GPIO_PWM1_INDEX] = TRUE;
	m_bGpioOutput[nIndex] = TRUE;
	m_bGpioValue[nIndex] = FALSE;	// PWM mode: treat as driven, 0
}

void CKernel::GpioReset (void)
{
	for (int i = 0; i < GPIO_PORT_COUNT; i++)
	{
		GpioSetInput (i);
	}
}

void CKernel::LedSet (int nOn)
{
	if (nOn)
	{
		m_ActLED.On ();
	}
	else
	{
		m_ActLED.Off ();
	}
}

// ----------------------------------------------------------------
// I2C1 on GPIO2/3
// ----------------------------------------------------------------

void CKernel::I2cSetClock (unsigned nHz)
{
	m_I2C.SetClock (nHz);
}

int CKernel::I2cWrite (u8 ucAddress, const u8 *pBuffer, unsigned nCount)
{
	return m_I2C.Write (ucAddress, pBuffer, nCount);
}

int CKernel::I2cRead (u8 ucAddress, u8 *pBuffer, unsigned nCount)
{
	return m_I2C.Read (ucAddress, pBuffer, nCount);
}

int CKernel::I2cWriteRead (u8 ucAddress, const u8 *pWriteBuffer,
			   unsigned nWriteCount, u8 *pReadBuffer,
			   unsigned nReadCount)
{
	return m_I2C.WriteReadRepeatedStart (ucAddress, pWriteBuffer,
					     nWriteCount, pReadBuffer,
					     nReadCount);
}

// ----------------------------------------------------------------
// UART0 on GPIO14/15
// ----------------------------------------------------------------

void CKernel::UartSetBaud (unsigned nBaudRate)
{
	// CSerialDevice has no baud-rate setter in this Circle
	// version; re-running Initialize() reprograms the PL011.
	// The kernel logger shares the device, so its output
	// changes baud rate together with the BASIC UART.
	if (m_Serial.Initialize ((int) nBaudRate))
	{
		m_Logger.Write (FromKernel, LogNotice,
				"UART baud rate set to %u", nBaudRate);
	}
	else
	{
		m_Logger.Write (FromKernel, LogWarning,
				"UART baud rate change to %u failed", nBaudRate);
	}
}

int CKernel::UartRead (void)
{
	u8 ucChar;
	if (m_Serial.Read (&ucChar, 1) == 1)
	{
		return ucChar;
	}

	return -1;
}

void CKernel::UartWrite (u8 ucChar)
{
	// The raw single-byte Write() is private in this Circle
	// version, and the public buffer Write() appends a CR
	// after every NL (ONLCR, on by default) - wrong for BASIC
	// UART data, whose line-ending handling is the core's own
	// business. Clear the option just for this byte and put
	// it back; everything here runs cooperatively at task
	// level, so the logger never writes in between.
	unsigned nOptions = m_Serial.GetOptions ();
	m_Serial.SetOptions (0);
	m_Serial.Write (&ucChar, 1);
	m_Serial.SetOptions (nOptions);
}

// ----------------------------------------------------------------
// microSD storage
//
// SAVE/LOAD files live in the dedicated folder "CPZB" on the
// boot card: slot n -> "SD:/CPZB/CPZBnn.TXT" (8.3 names, no
// clash with the boot files in the root), exactly like the
// CardputerZero port. The folder is created automatically when
// missing. The file system is the ChaN FatFs addon
// (addon/fatfs), because Circle's own CFATFileSystem only
// supports the root directory. The volume is mounted lazily on
// first use and the mount is retried on later accesses until it
// succeeds, so a storage problem can never block BASIC startup.
// ----------------------------------------------------------------

#define SD_DRIVE	"SD:"
#define SD_FOLDER	SD_DRIVE "/CPZB"

// Keyboard layout config: CPZB/KBD.TXT holds the KBD command's
// USB-side layout as one text digit ("0" = US, "1" = JA). It sits
// in the SAVE/LOAD folder but is not a slot file: the FILES
// command only ever opens CPZBnn.TXT through SdSlotPath(), so it
// never sees this file.
#define SD_KBD_CONFIG_PATH	SD_FOLDER "/KBD.TXT"

static void SdSlotPath (int nSlot, char *pPath)
{
	// "SD:/CPZB/CPZB00.TXT" .. "SD:/CPZB/CPZB99.TXT"
	static const char Prefix[] = SD_FOLDER "/CPZB";
	unsigned i = 0;
	while (Prefix[i] != '\0')
	{
		pPath[i] = Prefix[i];
		i++;
	}
	pPath[i++] = (char) ('0' + (nSlot / 10) % 10);
	pPath[i++] = (char) ('0' + nSlot % 10);
	pPath[i++] = '.';
	pPath[i++] = 'T';
	pPath[i++] = 'X';
	pPath[i++] = 'T';
	pPath[i] = '\0';
}

boolean CKernel::SdEnsureMounted (void)
{
	if (m_bSdMounted)
	{
		return TRUE;
	}

	if (!m_bEmmcReady)
	{
		return FALSE;
	}

	FRESULT Result = f_mount (&m_FileSystem, SD_DRIVE, 1);
	if (Result != FR_OK)
	{
		m_Logger.Write (FromKernel, LogWarning,
				"microSD mount failed (%d)", (int) Result);
		return FALSE;
	}

	// Create the SAVE/LOAD folder when it is missing. FR_EXIST
	// is the normal case from the second boot on.
	Result = f_mkdir (SD_FOLDER);
	if (Result != FR_OK && Result != FR_EXIST)
	{
		m_Logger.Write (FromKernel, LogWarning,
				"microSD mkdir " SD_FOLDER " failed (%d)",
				(int) Result);
		f_mount (0, SD_DRIVE, 0);
		return FALSE;
	}

	m_bSdMounted = TRUE;
	m_Logger.Write (FromKernel, LogNotice,
			"microSD mounted, SAVE/LOAD folder " SD_FOLDER);
	return TRUE;
}

int CKernel::SdReadSlot (int nSlot, void *pBuffer, unsigned nMaxSize)
{
	if (nSlot < 0 || nSlot > 99 || !SdEnsureMounted ())
	{
		return -1;
	}

	char chPath[24];
	SdSlotPath (nSlot, chPath);

	FIL File;
	FRESULT Result = f_open (&File, chPath, FA_READ | FA_OPEN_EXISTING);
	if (Result != FR_OK)
	{
		if (Result != FR_NO_FILE && Result != FR_NO_PATH)
		{
			m_Logger.Write (FromKernel, LogWarning,
					"microSD open failed (%s, %d)",
					chPath, (int) Result);
		}
		return -1;	// no such file: empty slot
	}

	UINT nRead = 0;
	Result = f_read (&File, pBuffer, nMaxSize, &nRead);
	f_close (&File);

	if (Result != FR_OK)
	{
		m_Logger.Write (FromKernel, LogWarning,
				"microSD read failed (%s, %d)",
				chPath, (int) Result);
		return -1;
	}

	return (int) nRead;
}

boolean CKernel::SdWriteSlot (int nSlot, const void *pBuffer, unsigned nSize)
{
	if (nSlot < 0 || nSlot > 99 || !SdEnsureMounted ())
	{
		return FALSE;
	}

	char chPath[24];
	SdSlotPath (nSlot, chPath);

	FIL File;
	FRESULT Result = f_open (&File, chPath, FA_WRITE | FA_CREATE_ALWAYS);
	if (Result != FR_OK)
	{
		m_Logger.Write (FromKernel, LogWarning,
				"microSD create failed (%s, %d)",
				chPath, (int) Result);
		return FALSE;
	}

	boolean bOK = TRUE;
	const u8 *pData = (const u8 *) pBuffer;
	unsigned nRemaining = nSize;
	while (nRemaining > 0)
	{
		UINT nWritten = 0;
		Result = f_write (&File, pData, nRemaining, &nWritten);
		if (Result != FR_OK || nWritten == 0)
		{
			bOK = FALSE;
			break;
		}
		pData += nWritten;
		nRemaining -= nWritten;
	}

	// Flush so the file survives an immediate power-off
	// after SAVE, then close.
	if (bOK && f_sync (&File) != FR_OK)
	{
		bOK = FALSE;
	}

	if (f_close (&File) != FR_OK)
	{
		bOK = FALSE;
	}

	if (!bOK)
	{
		m_Logger.Write (FromKernel, LogWarning,
				"microSD write failed (%s)", chPath);
	}

	return bOK;
}

int CKernel::SdReadKbdConfig (void)
{
	if (!SdEnsureMounted ())
	{
		return -1;	// card not ready: caller retries
	}

	FIL File;
	FRESULT Result = f_open (&File, SD_KBD_CONFIG_PATH,
				 FA_READ | FA_OPEN_EXISTING);
	if (Result != FR_OK)
	{
		// No config file yet (the normal case until the
		// first KBD command): the US default applies.
		return 0;
	}

	char Buffer[8];
	UINT nRead = 0;
	Result = f_read (&File, Buffer, sizeof (Buffer), &nRead);
	f_close (&File);

	if (Result != FR_OK)
	{
		m_Logger.Write (FromKernel, LogWarning,
				"microSD kbd config read failed (%d)",
				(int) Result);
		return 0;
	}

	// The first non-blank character decides ("0" = US,
	// "1" = JA); anything else is invalid and falls back
	// to US, so a hand-edited or corrupted file is safe.
	for (unsigned i = 0; i < nRead; i++)
	{
		char c = Buffer[i];
		if (c == '0')
		{
			return 0;
		}
		if (c == '1')
		{
			return 1;
		}
		if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
		{
			return 0;
		}
	}

	return 0;
}

boolean CKernel::SdWriteKbdConfig (int nMode)
{
	if (!SdEnsureMounted ())
	{
		return FALSE;
	}

	// One digit plus CRLF, so the file stays readable and
	// editable as text on a PC.
	const char Data[3] = { (char) (nMode ? '1' : '0'), '\r', '\n' };

	FIL File;
	FRESULT Result = f_open (&File, SD_KBD_CONFIG_PATH,
				 FA_WRITE | FA_CREATE_ALWAYS);
	if (Result != FR_OK)
	{
		m_Logger.Write (FromKernel, LogWarning,
				"microSD kbd config create failed (%d)",
				(int) Result);
		return FALSE;
	}

	UINT nWritten = 0;
	Result = f_write (&File, Data, 3, &nWritten);
	boolean bOK = Result == FR_OK && nWritten == 3;

	// Flush so the choice survives an immediate power-off,
	// then close (same policy as SdWriteSlot).
	if (bOK && f_sync (&File) != FR_OK)
	{
		bOK = FALSE;
	}

	if (f_close (&File) != FR_OK)
	{
		bOK = FALSE;
	}

	if (!bOK)
	{
		m_Logger.Write (FromKernel, LogWarning,
				"microSD kbd config write failed");
	}

	return bOK;
}

// ----------------------------------------------------------------
// Sound: HDMI audio
//
// The SoC feeds the HDMI transmitter's audio FIFO with DMA
// (Circle's CHDMISoundBaseDevice); the monitor or TV reproduces
// it. No codec, no amp, nothing to configure over I2C. The PCM
// pump contract is the same as the CardputerZero port's I2S
// path: Service() tops the queue up with ijb_sound_fill() output
// (interleaved signed 16-bit stereo at 48 kHz); the queue
// underrun is silence, never a hang.
// ----------------------------------------------------------------

void CKernel::SoundInit (void)
{
	// DMA mode. The chunk size must be a multiple of 384 words
	// (one IEC958 block, see CSoundBaseDevice); 1920 words =
	// 960 stereo frames = 20 ms.
	m_pSound = new CHDMISoundBaseDevice (&m_Interrupt,
					     48000, SOUND_CHUNK_WORDS);
	if (!m_pSound->AllocateQueue (SOUND_QUEUE_MSECS))
	{
		m_Logger.Write (FromKernel, LogWarning,
				"Sound queue allocation failed, sound disabled");
		delete m_pSound;
		m_pSound = 0;
		return;
	}
	m_pSound->SetWriteFormat (SoundFormatSigned16, 2);
	if (!m_pSound->Start ())
	{
		m_Logger.Write (FromKernel, LogWarning,
				"HDMI sound start failed, sound disabled");
		return;
	}
	m_bSoundReady = TRUE;
	m_Logger.Write (FromKernel, LogNotice,
			"HDMI sound started (48000 Hz)");
}

void CKernel::SoundService (void)
{
	if (!m_bSoundReady || m_pSound == 0)
	{
		return;
	}

	// Top up the queue with freshly synthesized PCM. The
	// synth runs here, at task level; when the queue is full
	// (or BASIC is busy for a while) the DMA side simply
	// plays silence, so an underrun is a pause, never a hang.
	for (int nGuard = 0; nGuard < 32; nGuard++)
	{
		unsigned nFree = m_pSound->GetQueueSizeFrames ()
			       - m_pSound->GetQueueFramesAvail ();
		if (nFree < SOUND_BLOCK_FRAMES)
		{
			break;
		}

		ijb_sound_fill (m_SoundTxBuf, SOUND_BLOCK_FRAMES);

		int nWritten = m_pSound->Write (m_SoundTxBuf,
						SOUND_BLOCK_FRAMES * 4);
		if (nWritten <= 0)
		{
			break;
		}
	}
}

// ----------------------------------------------------------------
// plat_bridge.h implementations (called from ijb.cpp)
// ----------------------------------------------------------------

int plat_service (void)
{
	assert (s_pBridgeKernel != 0);
	return s_pBridgeKernel->Service () ? 1 : 0;
}

unsigned long plat_time_us (void)
{
	return CTimer::GetClockTicks ();
}

void plat_bootlog_hide (void)
{
	s_BootLog.StopScreenLog ();
}

void plat_request_reboot (void)
{
	if (s_pBridgeKernel != 0)
	{
		s_pBridgeKernel->RequestReboot ();
	}
}

// Display: HDMI only. The CardputerZero port's numbering stays
// (0 = internal LCD, 1 = HDMI, 2 = external LCD); 0 and 2 are
// always unavailable here and the BASIC side turns an explicit
// request into an Illegal argument error. plat_lcd_* report "no
// panel" so the BASIC side never mirrors to an LCD.
int plat_display_set_target (int target)
{
	return target == 1 ? 1 : 0;
}

int plat_display_target (void)
{
	return s_pBridgeKernel != 0 ? s_pBridgeKernel->DisplayTarget () : 1;
}

int plat_lcd_ready (void)
{
	return 0;
}

void plat_lcd_blit (int x, int y, int w, int h,
		    const unsigned short *pixels)
{
	(void) x;
	(void) y;
	(void) w;
	(void) h;
	(void) pixels;
}

int plat_lcd_panel_w (void)
{
	return 320;	// former internal panel size; unused while no LCD exists
}

int plat_lcd_panel_h (void)
{
	return 170;
}

// ---- 40-pin header GPIO ----

int plat_gpio_out (int port, int st)
{
	return s_pBridgeKernel != 0
	    && s_pBridgeKernel->GpioOut (port, st) ? 1 : 0;
}

int plat_gpio_out_all (int bits)
{
	return s_pBridgeKernel != 0
	    && s_pBridgeKernel->GpioOutAll (bits) ? 1 : 0;
}

int plat_gpio_in (void)
{
	return s_pBridgeKernel != 0 ? s_pBridgeKernel->GpioIn () : 0;
}

void plat_gpio_pwm (int port, int plen, int len)
{
	if (s_pBridgeKernel != 0)
	{
		s_pBridgeKernel->GpioPwm (port, plen, len);
	}
}

void plat_gpio_reset (void)
{
	if (s_pBridgeKernel != 0)
	{
		s_pBridgeKernel->GpioReset ();
	}
}

void plat_led (int on)
{
	if (s_pBridgeKernel != 0)
	{
		s_pBridgeKernel->LedSet (on);
	}
}

// ---- I2C1 ----

void plat_i2c_set_clock (unsigned hz)
{
	if (s_pBridgeKernel != 0)
	{
		s_pBridgeKernel->I2cSetClock (hz);
	}
}

int plat_i2c_write (unsigned addr, const unsigned char *data,
		    unsigned len)
{
	if (s_pBridgeKernel == 0)
	{
		return -1;
	}

	int nResult = s_pBridgeKernel->I2cWrite ((u8) addr, data, len);
	return nResult == (int) len ? nResult : -1;
}

int plat_i2c_read (unsigned addr, unsigned char *data, unsigned len)
{
	if (s_pBridgeKernel == 0)
	{
		return -1;
	}

	int nResult = s_pBridgeKernel->I2cRead ((u8) addr, data, len);
	return nResult == (int) len ? nResult : -1;
}

int plat_i2c_write_read (unsigned addr, const unsigned char *wdata,
			 unsigned wlen, unsigned char *rdata,
			 unsigned rlen)
{
	if (s_pBridgeKernel == 0)
	{
		return -1;
	}

	int nResult = s_pBridgeKernel->I2cWriteRead ((u8) addr, wdata,
						     wlen, rdata, rlen);
	return nResult == (int) rlen ? 0 : -1;
}

// ---- UART0 ----

void plat_uart_set_baud (unsigned baud)
{
	if (s_pBridgeKernel != 0)
	{
		s_pBridgeKernel->UartSetBaud (baud);
	}
}

int plat_uart_read (void)
{
	if (s_pBridgeKernel == 0)
	{
		return -1;
	}

	return s_pBridgeKernel->UartRead ();
}

void plat_uart_write (unsigned char c)
{
	if (s_pBridgeKernel != 0)
	{
		s_pBridgeKernel->UartWrite (c);
	}
}

// ---- microSD storage ----

int plat_sd_prepare (void)
{
	return s_pBridgeKernel != 0 && s_pBridgeKernel->SdEnsureMounted () ? 1 : 0;
}

int plat_sd_load (int slot, void *data, unsigned maxsize)
{
	if (s_pBridgeKernel == 0)
	{
		return -1;
	}

	return s_pBridgeKernel->SdReadSlot (slot, data, maxsize);
}

int plat_sd_save (int slot, const void *data, unsigned size)
{
	if (s_pBridgeKernel == 0)
	{
		return 1;
	}

	return s_pBridgeKernel->SdWriteSlot (slot, data, size) ? 0 : 1;
}

// ---- keyboard layout config ----

int plat_kbd_config_load (void)
{
	if (s_pBridgeKernel == 0)
	{
		return -1;
	}

	return s_pBridgeKernel->SdReadKbdConfig ();
}

int plat_kbd_config_save (int mode)
{
	if (s_pBridgeKernel == 0)
	{
		return 1;
	}

	return s_pBridgeKernel->SdWriteKbdConfig (mode) ? 0 : 1;
}

// ---- battery gauge ----

int plat_battery_percent (void)
{
	return -1;	// no battery on the Pi Zero W
}
