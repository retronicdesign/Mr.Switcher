# Mr.Switcher

[![CI](https://github.com/retronicdesign/Mr.Switcher/actions/workflows/ci.yml/badge.svg)](https://github.com/retronicdesign/Mr.Switcher/actions/workflows/ci.yml)

This repository contains sources of the Mr.Switcher utility to flash USB Joystick Adapters from Retronic Design. This code is provided under the GNU General Public License version 3 (GPL-3.0-only, see [LICENSE.txt](LICENSE.txt)) and does not offer any warranty whatsoever. This is for development and testing purposes.

Download the [latest release](https://github.com/retronicdesign/Mr.Switcher/releases/latest) for Windows, Linux or macOS to flash your adapters.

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

## Screenshots

| | Windows (`MrSwitcher.exe`) | Linux (`mrswitcher`) |
|---|---|---|
| Main window | ![Mr.Switcher main window on Windows](docs/windows-main.png) | ![Mr.Switcher main window on Linux](docs/linux-main.png) |
| About | ![Mr.Switcher About box on Windows](docs/windows-about.png) | ![Mr.Switcher About box on Linux](docs/linux-about.png) |

## Building

Everything generated goes to `build/` (not in git): the programs and their intermediate files in `build/windows/`, `build/linux/` or `build/macos/`, and the release packages in `build/release/` (see below). Deleting `build/` brings the project back to its sources.

- **Windows**: install [MinGW-w64](https://winlibs.com/) (e.g. `winget install BrechtSanders.WinLibs.POSIX.UCRT`), then run `.\scripts\make.ps1` or `mingw32-make`.
- **Linux**: `sudo apt install build-essential libudev-dev libfltk1.4-dev`, then run `make` (or `./scripts/make.sh`), and `sudo make install` to install:
  - the programs in `/usr/local/bin` (`PREFIX=` to change it, `DESTDIR=` for packaging);
  - the udev rule in `/etc/udev/rules.d/`, so the adapters can be used without root (members of the `plugdev` group, or the logged-in user); reconnect the adapter afterwards;
  - the application menu entry and its icon.

  `sudo make uninstall` removes them. Without FLTK (`libfltk1.4-dev`), `make` builds only the command line tool.
- **macOS**: `xcode-select --install` and `brew install fltk`, then run `make` (or `./scripts/make.sh`), and `sudo make install` to install the programs in `/usr/local/bin`.

The Makefile takes the usual `CFLAGS`, `CXXFLAGS`, `CPPFLAGS` and `LDFLAGS` from the command line or the environment.

### Continuous integration

On every push and pull request, GitHub Actions (`.github/workflows/ci.yml`) builds every program and runs the unit tests on Windows, Linux and macOS, and checks `make install` on Linux.

### Release packages

`.\scripts\make.ps1` (Windows) builds every program and the release packages in `build/release/`:

- **Windows**: `mrswitcher-VERSION-windows-x64.zip`, built with MinGW-w64, after the unit tests.
- **Linux**: `mrswitcher-VERSION-linux-x86_64.tar.gz`, built in [WSL](https://learn.microsoft.com/windows/wsl/) (Ubuntu) with `./scripts/make.sh --release`, FLTK linked statically, with the udev rule, the application menu entry and its icon.
- **macOS**: `mrswitcher-VERSION-macos-universal.zip` (`MrSwitcher.app` and `mrswitcher-cli`, for Apple silicon and Intel), built on GitHub Actions (`.github/workflows/macos.yml`) from the branch as pushed to GitHub, because a Mac build needs macOS.

Each package is also extracted next to it (`build/release/mrswitcher-VERSION-windows-x64/`, `...-linux-x86_64/`, `...-macos-universal/`), so the graphical and command line programs of every system are available as is.

`.\scripts\make.ps1 -Windows` (or `-Linux`, `-MacOS`) builds only those. On Linux or macOS, `./scripts/make.sh --release` builds the package of that system.

### Versions and releases

The version, release date and copyright are in `src/version.h`; every program and the Windows version information use them. Changes are described in [CHANGELOG.md](CHANGELOG.md), under `## [X.Y.Z] - Unreleased` until they are published.

- `.\scripts\version.ps1` shows the version; `.\scripts\version.ps1 -Bump patch` (or `minor`, `major`, or `-Set X.Y.Z`) starts a new one in `src/version.h` and `CHANGELOG.md`.
- `.\scripts\deploy.ps1 -DryRun` checks, dates and builds the release without publishing anything.
- `.\scripts\deploy.ps1` publishes it: dates it today in `src/version.h` and `CHANGELOG.md` (and updates the copyright year), builds and tests every package, commits and tags `vX.Y.Z`, pushes, and creates the GitHub release with the packages and the CHANGELOG notes. It needs the [GitHub CLI](https://cli.github.com/) (`gh auth login`).

### Tests

Run the unit tests with `.\scripts\test.ps1` (Windows and Linux through WSL; `-Windows` or `-Linux` for one of them), `mingw32-make test` (Windows) or `make test` (Linux, macOS). Every package build also runs them, including the macOS build on GitHub Actions. They check the core (`src/mrswitcher.c`): the Intel HEX parser, device detection, and the whole switch and flash sequence, including its error cases. A simulated adapter and HIDBoot bootloader replace the USB library, so no adapter is needed.

## License

Copyright (C) 2021-2026 Retronic Design.

Mr.Switcher is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License version 3 as published by the Free Software Foundation. It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See [LICENSE.txt](LICENSE.txt) for the full text.

SPDX-License-Identifier: `GPL-3.0-only`

## Third-party code

- **hidapi** 0.16.0 (`third_party/hidapi/`), the cross-platform USB HID library, Copyright (C) Alan Ott, Signal 11 Software and the hidapi contributors (see `third_party/hidapi/AUTHORS.txt`). hidapi may be used under the GNU GPL version 3, a BSD-style license or the original HIDAPI license; it is used here under the GNU GPL version 3. See `third_party/hidapi/LICENSE*.txt`.
- The Intel HEX parser and the HIDBoot upload protocol in `src/mrswitcher.c` are derived from the **bootloadHID** command line tool by Christian Starkjohann, Copyright (C) OBJECTIVE DEVELOPMENT Software GmbH. Objective Development distributes bootloadHID under the GNU GPL version 2 or version 3, at the user's choice; it is used here under version 3. Versions up to 1.0 also included Objective Development's *usbcalls* library (Copyright (C) 2006), which has been replaced by hidapi.
- `res/MrSwitcher.rc` was generated with ResEdit (Copyright (C) 2006-2015, http://www.resedit.net).

## Technologies

### Languages and build tools

- [C](https://en.wikipedia.org/wiki/C_(programming_language)): core, command line tool and Windows GUI
- [C++](https://en.wikipedia.org/wiki/C%2B%2B): Linux / macOS GUI
- [Makefile](https://en.wikipedia.org/wiki/Make_(software)) with [GNU Make](https://www.gnu.org/software/make/) (`mingw32-make` on Windows)
- [PowerShell](https://learn.microsoft.com/powershell/): build, version and release scripts (`scripts/make.ps1`, `scripts/test.ps1`, `scripts/version.ps1`, `scripts/deploy.ps1`)
- [POSIX shell](https://en.wikipedia.org/wiki/Unix_shell): Linux / macOS build script (`scripts/make.sh`)
- [Git](https://git-scm.com/): version control
- [GitHub Actions](https://docs.github.com/actions) and [GitHub CLI](https://cli.github.com/): macOS build and releases

### Build prerequisites

| Platform | Compiler and tools | Libraries | Install with |
|---|---|---|---|
| Windows | [MinGW-w64](https://www.mingw-w64.org/) from [WinLibs](https://winlibs.com/): [GCC](https://gcc.gnu.org/), `mingw32-make`, `windres` ([GNU Binutils](https://www.gnu.org/software/binutils/)) | none (Windows HID API) | [winget](https://learn.microsoft.com/windows/package-manager/winget/) |
| Linux | [GCC](https://gcc.gnu.org/) and [GNU Make](https://www.gnu.org/software/make/) (`build-essential`) | [libudev](https://www.freedesktop.org/software/systemd/man/latest/libudev.html), [FLTK](https://www.fltk.org/) 1.4 (GUI only) | [APT](https://en.wikipedia.org/wiki/APT_(software)) |
| macOS | [Xcode Command Line Tools](https://developer.apple.com/xcode/resources/) ([Clang](https://clang.llvm.org/), Make) | [FLTK](https://www.fltk.org/) 1.4 (GUI only) | [Homebrew](https://brew.sh/) |

### Libraries and system APIs

- [hidapi](https://github.com/libusb/hidapi) 0.16.0: cross-platform USB HID access (included in `third_party/hidapi/`)
- [FLTK](https://www.fltk.org/) 1.4: Linux / macOS graphical interface
- [Win32 API](https://learn.microsoft.com/windows/win32/): Windows graphical interface and HID access
- [udev](https://en.wikipedia.org/wiki/Udev) / [hidraw](https://docs.kernel.org/hid/hidraw.html): Linux device access (`dist/linux/60-mrswitcher.rules`)
- [IOKit](https://developer.apple.com/documentation/iokit): macOS HID access

### Standards and protocols

- [USB HID](https://en.wikipedia.org/wiki/USB_human_interface_device_class): adapters and bootloader communication (feature reports)
- [Intel HEX](https://en.wikipedia.org/wiki/Intel_HEX): firmware file format
- [bootloadHID](https://www.obdev.at/products/vusb/bootloadhid.html) / [V-USB](https://www.obdev.at/products/vusb/): the adapters' HIDBoot bootloader

### Development environment

- [Visual Studio Code](https://code.visualstudio.com/)
- [Claude](https://www.anthropic.com/claude) ([Claude Code](https://claude.com/product/claude-code))
- [WSL](https://learn.microsoft.com/windows/wsl/) (Windows Subsystem for Linux): Linux builds and tests on Windows
- [ResEdit](http://www.resedit.net/): editor used for the Windows dialog (`res/MrSwitcher.rc`)

## Acknowledgements

- **Francis-Olivier Gradel, B.ing.** ([Retronic Design](https://www.retronicdesign.com/)): original author of Mr.Switcher and of the Retronic Design USB adapters it flashes.
- **Simon Charest** ([SLCTI](https://www.slcti.ca/)): ported Mr.Switcher to Linux and macOS (2026).
- **Christian Starkjohann** and [OBJECTIVE DEVELOPMENT Software GmbH](https://www.obdev.at/): [V-USB](https://www.obdev.at/products/vusb/) and the [bootloadHID](https://www.obdev.at/products/vusb/bootloadhid.html) bootloader used by the adapters. Mr.Switcher's HEX parser and upload protocol come from bootloadHID, and versions up to 1.0 used their *usbcalls* library.
- **Alan Ott** (Signal 11 Software) and the [hidapi contributors](https://github.com/libusb/hidapi): the cross-platform USB HID library that lets Mr.Switcher run on Windows, Linux and macOS.
- **Bill Spitzak** and the [FLTK team](https://www.fltk.org/): the toolkit behind the Linux and macOS graphical tool.
- The [MinGW-w64](https://www.mingw-w64.org/) project and **Brecht Sanders** ([WinLibs](https://winlibs.com/)): the Windows compiler toolchain.
- The [Free Software Foundation](https://www.fsf.org/): the GNU General Public License, GCC and GNU Make.
- [Claude Code](https://claude.com/product/claude-code) (Anthropic): assisted with the 2026 port to hidapi, the portable core, the command line tool, the FLTK interface and the documentation.
