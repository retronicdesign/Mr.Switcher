/* Compatibility shim: older MinGW shipped this header as <ddk/hidusage.h>,
 * current MinGW-w64 ships it as <hidusage.h>. Used by src/hidsdi.h and
 * src/usb-windows.c, which are kept unmodified.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include <hidusage.h>
