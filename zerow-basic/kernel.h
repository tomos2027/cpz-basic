// kernel.h - Circle kernel for the CPZ BASIC port on the
// original Raspberry Pi Zero W (BCM2835, ARMv6 - 32-bit/RASPPI=1). Based on the CardputerZero port's kernel
// with the board-specific hardware (M5IOE1, TCA8418 matrix
// keyboard, ST7789v3 internal LCD, ES8389 codec, Grove/PbHub,
// battery gauge, external SPI LCD) removed, and the 40-pin header
// GPIOs added in their place. The BASIC itself lives in ijb.cpp;
// this file owns the hardware (HDMI frame buffer, USB host, I2C1,
// header GPIOs, HDMI sound, microSD) and the services the BASIC
// side pumps cooperatively through plat_bridge.h.
#ifndef _kernel_h
#define _kernel_h

#include <circle/actled.h>
#include <circle/koptions.h>
#include <circle/devicenameservice.h>
#include <circle/bcmframebuffer.h>
#include <circle/serial.h>
#include <circle/exceptionhandler.h>
#include <circle/interrupt.h>
#include <circle/timer.h>
#include <circle/logger.h>
#include <circle/i2cmaster.h>
#include <circle/gpiopin.h>
#include <circle/pwmoutput.h>
#include <circle/sound/hdmisoundbasedevice.h>
#include <circle/usb/usbhcidevice.h>
#include <circle/usb/usbkeyboard.h>
#include <SDCard/emmc.h>
#include <fatfs/ff.h>
#include <circle/types.h>

enum TShutdownMode
{
	ShutdownNone,
	ShutdownHalt,
	ShutdownReboot
};

class CKernel
{
public:
	CKernel (void);
	~CKernel (void);

	boolean Initialize (void);

	TShutdownMode Run (void);

	// Called from the BASIC side via plat_service() (task level):
	// USB PnP update, keyboard report dispatch, 60 Hz tick dispatch,
	// keyboard LED update. Returns TRUE when a reboot was requested.
	boolean Service (void);

	void RequestReboot (void);

	// Selected main display: 1 = HDMI (the only display on this
	// machine; the SWITCH/LCD command numbering keeps 0 = internal
	// LCD / 2 = external LCD for compatibility, both always
	// unavailable here).
	int DisplayTarget (void) const
	{
		return m_nDisplayTarget;
	}

	// Select the main display (the BASIC SWITCH/LCD commands).
	// Only target 1 (HDMI) succeeds. Returns TRUE when the
	// requested display is available and is now selected; on
	// FALSE the previous selection stays in effect and the BASIC
	// side raises an Illegal argument error.
	boolean DisplaySetTarget (int nTarget);

	// 40-pin header GPIO (BASIC ports 1-16, BCM numbering in
	// GPIO_PORT_PINS). Ports 7/8 (GPIO12/13) can also run the
	// SoC's hardware PWM at a fixed 50 Hz; GpioPwm() keeps the
	// requested plen/period duty ratio. GpioIn() returns the
	// input bitmap with bit n-1 = port n (an output port reports
	// its driven state); GpioReset() returns all ports to inputs
	// and disconnects the PWM outputs (the CLO command).
	boolean GpioOut (int nPort, int nState);
	boolean GpioOutAll (int nBits);
	int GpioIn (void);
	void GpioPwm (int nPort, int nPlen, int nLen);
	void GpioReset (void);

	// On-board activity LED (the LED command). Circle's CActLED
// knows the Zero W's GPIO47, active low.
	void LedSet (int nOn);

	// I2C1 on GPIO2/3 (the header's hardware I2C bus, the
	// I2CR()/I2CW() commands and the BPS I2C argument).
	void I2cSetClock (unsigned nHz);
	int I2cWrite (u8 ucAddress, const u8 *pBuffer, unsigned nCount);
	int I2cRead (u8 ucAddress, u8 *pBuffer, unsigned nCount);
	int I2cWriteRead (u8 ucAddress, const u8 *pWriteBuffer,
			  unsigned nWriteCount, u8 *pReadBuffer,
			  unsigned nReadCount);

	// UART0 on GPIO14/15 (the PL011 the kernel log shares; the
	// BASIC UART command).
	void UartSetBaud (unsigned nBaudRate);
	int UartRead (void);
	void UartWrite (u8 ucChar);

	// microSD storage for BASIC SAVE/LOAD: the boot card,
	// accessed through the Circle SDCard addon's EMMC driver
	// and the ChaN FatFs addon. Slot n lives in the file
	// CPZB/CPZBnn.TXT inside the dedicated folder "CPZB" on the
	// card, created automatically when missing - the same
	// layout as the CardputerZero port, so program files are
	// directly interchangeable. Every failure is logged and
	// reported to the caller; BASIC startup never depends on
	// the card being usable for storage.
	boolean SdEnsureMounted (void);
	int SdReadSlot (int nSlot, void *pBuffer, unsigned nMaxSize);
	boolean SdWriteSlot (int nSlot, const void *pBuffer, unsigned nSize);

	// Keyboard layout config: the KBD command's USB-side layout
	// choice persists in the small text file CPZB/KBD.TXT next
	// to the SAVE/LOAD slots (the FILES command is slot-driven,
	// so it never sees this file). SdReadKbdConfig() returns -1
	// while the card is not ready, else 0 = US / 1 = JA; a
	// missing or invalid file reads as US.
	int SdReadKbdConfig (void);
	boolean SdWriteKbdConfig (int nMode);

	// Sound: HDMI audio through Circle's CHDMISoundBaseDevice
	// (48 kHz, the same PCM pump contract as the CardputerZero
	// port's I2S/ES8389 path - the samples come from the BASIC
	// side's synth via ijb_sound_fill()). No codec or amp to
	// configure; the monitor's speakers are the output.
	// SoundInit() runs once from Run(); any failure is logged
	// and leaves m_bSoundReady FALSE, so BASIC never depends on
	// audio. SoundService() tops up the PCM queue from Service().
	void SoundInit (void);
	void SoundService (void);

private:
	// Header GPIO helpers. Index 0-15 is BASIC port 1-16.
	void GpioSetInput (int nIndex);
	void GpioSetOutput (int nIndex, int nState);

	static void KeyStatusHandlerRaw (unsigned char ucModifiers,
					 const unsigned char RawKeys[6],
					 void *pArg);

	static void KeyboardRemovedHandler (CDevice *pDevice, void *pContext);

private:
	// do not change this order
	CActLED			m_ActLED;
	CKernelOptions		m_Options;
	CDeviceNameService	m_DeviceNameService;
	CBcmFrameBuffer		m_FrameBuffer;
	CSerialDevice		m_Serial;
	CExceptionHandler	m_ExceptionHandler;
	CInterruptSystem	m_Interrupt;
	CTimer			m_Timer;
	CLogger			m_Logger;
	CI2CMaster		m_I2C;		// I2C1, GPIO2/3
	CUSBHCIDevice		m_USBHCI;

	// Header GPIO, BASIC ports 1-16 (BCM numbering):
	//   1=4, 2=7, 3=8, 4=9, 5=10, 6=11, 7=12, 8=13,
	//   9=16, 10=17, 11=18, 12=19, 13=22, 14=23, 15=26, 16=27
	// GPIO0/1 stay the ID EEPROM, GPIO2/3 the I2C1 bus
	// (I2CR/I2CW commands), GPIO14/15 the UART. The ports are
	// simply the remaining 16 free header GPIOs in ascending
	// order. Ports 7/8 are the hardware PWM channels 1/2
	// (ALT0); GpioPwm() drives them through one shared
	// CPWMOutput (fixed 50 Hz, range 2000 = the PWM command's
	// default period in 0.01 ms units).
#define GPIO_PORT_COUNT	16
#define GPIO_PWM1_INDEX	6		// port 7, GPIO12, PWM channel 1
#define GPIO_PWM2_INDEX	7		// port 8, GPIO13, PWM channel 2
#define GPIO_PWM_RANGE	2000
	CGPIOPin		m_GpioPin[GPIO_PORT_COUNT];

	CPWMOutput		*m_pPwm;
	boolean			m_bPwmStarted;
	boolean			m_bGpioOutput[GPIO_PORT_COUNT];	// port is driven?
	boolean			m_bGpioValue[GPIO_PORT_COUNT];	// last driven state
	boolean			m_bPwmOutput[2];	// port 7/8 in PWM mode?
	int			m_nPwmDuty[2];		// last written duty

	CEMMCDevice		m_EMMC;		// boot microSD
	FATFS			m_FileSystem;	// ChaN FatFs (addon/fatfs)
	boolean m_bEmmcReady;
	boolean m_bSdMounted;

	CUSBKeyboardDevice * volatile m_pKeyboard;

	volatile boolean m_bRebootRequest;

	// Latest keyboard report, written by the raw handler
	// (interrupt context), consumed by Service() (task level).
	volatile unsigned char m_ucReportModifiers;
	volatile unsigned char m_ucReportKeys[6];
	volatile boolean m_bReportPending;

	unsigned m_nNextTick;		// next 60 Hz tick time (us)
	boolean m_bTickStarted;
	int m_nLastLEDStatus;

	// Sound state. m_pSound is created in SoundInit() and
	// lives for the whole run.
	CHDMISoundBaseDevice *m_pSound;
	boolean m_bSoundReady;
#define SOUND_BLOCK_FRAMES	128	// PCM pump block, stereo frames
	short m_SoundTxBuf[SOUND_BLOCK_FRAMES * 2];

	int m_nDisplayTarget;	// 1 = HDMI (the only display)

	static CKernel *s_pThis;
};

#endif
