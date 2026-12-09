# Mr.Switcher

This repository contains sources of the Mr.Switcher utility to flash USB Joystick Adapters from Retronic Design. This code is provided under the GNU General Public License version 3 (GPL-3.0-only, see [LICENSE.txt](LICENSE.txt)) and does not offer any warranty whatsoever. This is for development and testing purposes.

Please download [Mr.Switcher.exe](https://github.com/retronicdesign/Mr.Switcher/releases/download/v1.0/MrSwitcher.exe) to flash your adapters.

## Programs

| Program | Platforms | Description |
|---|---|---|
| `MrSwitcher.exe` | Windows | Graphical tool |
| `mrswitcher` | Linux, macOS | Graphical tool |
| `mrswitcher-cli` | Windows, Linux, macOS | Command line tool |

```
mrswitcher-cli list                      List connected adapters
mrswitcher-cli switch FILE.hex [-d N]    Flash FILE.hex to adapter N (from 'list')
mrswitcher-cli version                   Show version and license
```

If an adapter is not listed or not responding, disconnect it and reconnect it while holding button 1: it will then be shown as "HIDboot".

## Building

Programs are built in `bin/`.

- **Windows**: install [MinGW-w64](https://winlibs.com/) (e.g. `winget install BrechtSanders.WinLibs.POSIX.UCRT`), then run `.\bin\make.ps1` or `mingw32-make`.
- **Linux**: `sudo apt install build-essential libudev-dev libfltk1.4-dev`, then run `./bin/make.sh` or `make`.
  Without FLTK (`libfltk1.4-dev`), `make` builds only the command line tool.
  To use the adapters without root, install the udev rule:
  `sudo cp dist/linux/60-mrswitcher.rules /etc/udev/rules.d/ && sudo udevadm control --reload-rules && sudo udevadm trigger`, then reconnect the adapter.
- **macOS**: `xcode-select --install` and `brew install fltk`, then run `./bin/make.sh` or `make`.

## License

Copyright (C) 2021-2026 Retronic Design.

Mr.Switcher is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License version 3 as published by the Free Software Foundation. It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See [LICENSE.txt](LICENSE.txt) for the full text.

SPDX-License-Identifier: `GPL-3.0-only`

## Third-party code

- **hidapi** 0.16.0 (`third_party/hidapi/`), the cross-platform USB HID library, Copyright (C) Alan Ott, Signal 11 Software and the hidapi contributors (see `third_party/hidapi/AUTHORS.txt`). hidapi may be used under the GNU GPL version 3, a BSD-style license or the original HIDAPI license; it is used here under the GNU GPL version 3. See `third_party/hidapi/LICENSE*.txt`.
- The Intel HEX parser and the HIDBoot upload protocol in `src/mrswitcher.c` are derived from the **bootloadHID** command line tool by Christian Starkjohann, Copyright (C) OBJECTIVE DEVELOPMENT Software GmbH. Objective Development distributes bootloadHID under the GNU GPL version 2 or version 3, at the user's choice; it is used here under version 3. Versions up to 1.0 also included Objective Development's *usbcalls* library (Copyright (C) 2006), which has been replaced by hidapi.
- `res/MrSwitcher.rc` was generated with ResEdit (Copyright (C) 2006-2015, http://www.resedit.net).
