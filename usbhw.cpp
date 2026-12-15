// The board half of the USB link watchdog: raw USB-Serial-JTAG registers.
// The emulator never compiles this file (tools/emu/build.sh lists its sources);
// host_impl.cpp has the stand-ins.
#include <Arduino.h>
#include "HWCDC.h"
#include "usbhw.h"
#include "soc/usb_serial_jtag_reg.h"
#include "esp_private/periph_ctrl.h"
#pragma GCC diagnostic ignored "-Wvolatile"
#include "hal/usb_serial_jtag_ll.h"
#pragma GCC diagnostic warning "-Wvolatile"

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

void usbHwPullOff(bool full) {
  if (full) {
    // The block's reset clears its interrupt enables; put back exactly what
    // HWCDC had, or the serial would stay deaf after the host comes back.
    uint32_t ena = REG_READ(USB_SERIAL_JTAG_INT_ENA_REG);
    REG_WRITE(USB_SERIAL_JTAG_INT_ENA_REG, 0);
    PERIPH_RCC_ATOMIC() {
      usb_serial_jtag_ll_reset_register();
    }
    REG_WRITE(USB_SERIAL_JTAG_INT_CLR_REG, ena);
    REG_WRITE(USB_SERIAL_JTAG_INT_ENA_REG, ena);
  }
  // Every pull off, under software control: with the host's own 15k pull-downs
  // the lines sit at SE0, which is what a host reads as "unplugged".
  uint32_t c = REG_READ(USB_SERIAL_JTAG_CONF0_REG);
  c &= ~(USB_SERIAL_JTAG_DP_PULLUP | USB_SERIAL_JTAG_DP_PULLDOWN |
         USB_SERIAL_JTAG_DM_PULLUP | USB_SERIAL_JTAG_DM_PULLDOWN);
  c |= USB_SERIAL_JTAG_PAD_PULL_OVERRIDE;
  REG_WRITE(USB_SERIAL_JTAG_CONF0_REG, c);
}

void usbHwPullOn() {
  // HWCDC::begin(): internal PHY, no pull override, D+ pull-up on, pads on.
  uint32_t c = REG_READ(USB_SERIAL_JTAG_CONF0_REG);
  c &= ~(USB_SERIAL_JTAG_PAD_PULL_OVERRIDE | USB_SERIAL_JTAG_DP_PULLDOWN |
         USB_SERIAL_JTAG_DM_PULLUP | USB_SERIAL_JTAG_DM_PULLDOWN | USB_SERIAL_JTAG_PHY_SEL);
  c |= USB_SERIAL_JTAG_DP_PULLUP | USB_SERIAL_JTAG_USB_PAD_ENABLE;
  REG_WRITE(USB_SERIAL_JTAG_CONF0_REG, c);
}
