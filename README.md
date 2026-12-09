# Mr.Switcher
This repository contains sources of the Mr.Switcher utility to flash USB Joystick Adapters from Retronic Design. This code is provided under the GNU General Public License version 3 (GPL-3.0-only, see [LICENSE.txt](LICENSE.txt)) and does not offer any warranty whatsoever. This is for development and testing purposes.

Please download [Mr.Switcher.exe](https://github.com/retronicdesign/Mr.Switcher/releases/download/v1.0/MrSwitcher.exe) to flash your adapters.

## License

Copyright (C) 2021-2022 Retronic Design.

Mr.Switcher is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License version 3 as published by the Free Software Foundation. It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See [LICENSE.txt](LICENSE.txt) for the full text.

SPDX-License-Identifier: `GPL-3.0-only`

## Third-party code

The USB/HID layer (`src/usbcalls.c`, `src/usbcalls.h`, `src/usb-windows.c`, `src/usb-libusb.c`, `src/hidsdi.h`) is the *usbcalls* library by Christian Starkjohann, Copyright (C) 2006 OBJECTIVE DEVELOPMENT Software GmbH, taken from bootloadHID. Its original notices are kept unchanged in each file. Objective Development distributes this software under the GNU GPL version 2 or version 3, at the user's choice; it is used here under version 3.

`res/MrSwitcher.rc` was generated with ResEdit (Copyright (C) 2006-2015, http://www.resedit.net).
