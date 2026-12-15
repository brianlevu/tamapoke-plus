// The USB-Serial-JTAG controller's registers, for the link watchdog (usblink.h).
// usbhw.cpp is the board; tools/emu/host_impl.cpp stands in for it.
#pragma once
#include <stdint.h>
#include "usblink.h"

// Reads the frame number, the IN endpoint's FIFO addresses and the latched
// IN-token bit (cleared after reading, so each sample sees only new tokens).
// Never touches the SOF bit: ESP-IDF's connection monitor (isPlugged()) owns it.
void usbHwSample(UsbLinkSample &s, bool vbus);
// Bus errors the controller latched (CRC5, CRC16, PID, bit stuffing), counted
// by usbHwSample: a bad cable or hub shows up here first.
uint32_t usbHwErrors();
// What HWCDC's isPlugged() says right now (SOF seen in the last few ms).
bool usbHwPlugged();
// Drop every D+/D- pull (the host sees an unplug). full: reset the controller
// block first, keeping the interrupts HWCDC enabled.
void usbHwPullOff(bool full);
// Hand the pulls back to the controller, as HWCDC::begin() sets them.
void usbHwPullOn();
