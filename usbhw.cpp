// The board half of the USB link monitor: raw USB-Serial-JTAG registers, read
// only. The one write is INT_CLR for the latch bits this file owns (below).
// The emulator never compiles this file (tools/emu/build.sh lists its sources);
// host_impl.cpp has the stand-ins.
#include <Arduino.h>
#include "HWCDC.h"
#include "usbhw.h"
#include "soc/usb_serial_jtag_reg.h"

// The latched bits this file owns. HWCDC's ISR owns IN_EMPTY, OUT_RECV_PKT and
// BUS_RESET (enabled, so they interrupt); the IDF connection monitor behind
// isPlugged() reads and clears SOF from a tick hook. Clearing either of those
// here would steal their events, so only these are read-and-cleared.
#define USBHW_TOKEN USB_SERIAL_JTAG_IN_TOKEN_REC_IN_EP1_INT_RAW
#define USBHW_ERRS (USB_SERIAL_JTAG_STUFF_ERR_INT_RAW | USB_SERIAL_JTAG_CRC16_ERR_INT_RAW | \
                    USB_SERIAL_JTAG_CRC5_ERR_INT_RAW | USB_SERIAL_JTAG_PID_ERR_INT_RAW)

static uint32_t gUsbErr = 0;

void usbHwSample(UsbLinkSample &s, bool vbus) {
  s.vbus = vbus;
  s.plug = HWCDC::isPlugged();
  s.frame = (uint16_t)(REG_READ(USB_SERIAL_JTAG_FRAM_NUM_REG) & USB_SERIAL_JTAG_SOF_FRAME_INDEX_V);
  uint32_t raw = REG_READ(USB_SERIAL_JTAG_INT_RAW_REG);
  uint32_t mine = raw & (USBHW_TOKEN | USBHW_ERRS);
  // INT_CLR is write-one-to-clear: the zero bits leave the ISR's events alone
  if (mine) REG_WRITE(USB_SERIAL_JTAG_INT_CLR_REG, mine);
  s.inToken = (raw & USBHW_TOKEN) != 0;
  if (raw & USBHW_ERRS) gUsbErr++;
  uint32_t ep = REG_READ(USB_SERIAL_JTAG_IN_EP1_ST_REG);
  s.ep1Wr = (uint8_t)((ep >> USB_SERIAL_JTAG_IN_EP1_WR_ADDR_S) & USB_SERIAL_JTAG_IN_EP1_WR_ADDR_V);
  s.ep1Rd = (uint8_t)((ep >> USB_SERIAL_JTAG_IN_EP1_RD_ADDR_S) & USB_SERIAL_JTAG_IN_EP1_RD_ADDR_V);
}

uint32_t usbHwErrors() { return gUsbErr; }

bool usbHwPlugged() { return HWCDC::isPlugged(); }
