# Changelog

All notable changes to Mr.Switcher are documented in this file.
The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and the project uses [Semantic Versioning](https://semver.org/).

## [1.1.2] - 2026-12-09

### Added

- **`make install` and `make uninstall`** (Linux, macOS): install the programs in `$(PREFIX)/bin` (`PREFIX=/usr/local` by default, `DESTDIR` for packaging); on Linux also the udev rule (`/etc/udev/rules.d/`, reloaded automatically), an application menu entry (`mrswitcher.desktop`) and its icon.
- **Application menu entry and icon for Linux** (`dist/linux/mrswitcher.desktop`, `dist/linux/mrswitcher.png`), also included in the Linux package.
- **Continuous integration** (`.github/workflows/ci.yml`): every push and pull request is built and tested on Windows, Linux and macOS, and `make install` is checked on Linux.
- **Release folders**: `scripts/make.ps1` also extracts each package next to it, so the programs of every system are available as is.

### Changed

- **Project layout**, following common conventions:
  - the build scripts moved from `bin/` to `scripts/` (`scripts/make.ps1`, `make.sh`, `test.ps1`, `version.ps1`, `deploy.ps1`);
  - everything generated goes to `build/`: programs, object files, generated header and test program in `build/windows/`, `build/linux/` or `build/macos/` (so Windows and WSL builds of the same folder do not mix), and release packages in `build/release/`. The source folders only hold sources.
- **Makefile**: honours the usual `CFLAGS`, `CXXFLAGS`, `CPPFLAGS` and `LDFLAGS` from the command line or the environment (defaults: `-O2`).
- **udev rule**: also gives access to members of the `plugdev` group (`MODE="0660", GROUP="plugdev"`), which works where `uaccess` does not, such as WSL with usbipd-win or SSH sessions.
- **Line endings**: `.gitattributes` normalizes every text file (`* text=auto`), keeps LF for shell scripts and CRLF for PowerShell scripts, and marks images and archives as binary.

### Fixed

- **Switching an adapter from its normal mode failed under WSL** with "Adapter did not respond to HIDboot request": with usbipd-win, the HIDBoot device reaches WSL up to ~12 seconds after the switch request, and Mr.Switcher waited 5 seconds. It now waits up to 20 seconds and shows the elapsed time ("Requesting HIDboot... 3 s"). HIDBoot still appears within a second on Windows and native Linux; only a real failure takes longer to report.
- **The device list was not up to date after a switch** when the adapter took more than a second to restart with its new function, as under WSL with usbipd-win, where it takes 7 to 8 seconds: the list could stay empty, or still show the HIDBoot device that had just been flashed, and a second **SWITCH!** on it failed. Both graphical tools now scan again every half-second, for up to 15 seconds, until the HIDBoot device is gone and the adapter is back ("Done! Waiting for the adapter..."). **SWITCH!** is disabled meanwhile, the rest of the window stays usable, and **ReScan...** stops the waiting.

## [1.1.1] - 2026-12-09

### Added

- **macOS package**: `MrSwitcher.app` and `mrswitcher-cli` in one universal download for Apple silicon and Intel Macs (macOS 11 or later), built on GitHub Actions (`.github/workflows/macos.yml`) with FLTK linked statically.
- **Release scripts**:
  - `bin/make.ps1` builds and tests every program and the Windows, Linux (through WSL) and macOS (through GitHub Actions) packages in `bin/release/`;
  - `bin/test.ps1` runs the unit tests on Windows and on Linux through WSL;
  - `bin/version.ps1` shows the version or starts a new one (`-Bump patch|minor|major`, `-Set X.Y.Z`);
  - `bin/deploy.ps1` dates the release, builds everything, commits, tags, pushes and publishes the GitHub release with the CHANGELOG notes (`-DryRun` to try it without publishing);
  - `bin/make.sh --release` builds the package of the Linux or macOS system it runs on.
- **Release date in the About boxes and `mrswitcher-cli version`**, as in 1.0 ("Version 1.1.1 (YYYY-MM-DD)"), or "unreleased" for development builds.

### Changed

- **One place for the version**: `src/version.h` holds the version, release date and copyright, used by every program and by the Windows version information (previously repeated in `src/mrswitcher.h` and `res/MrSwitcher.rc`).
- The README links to the latest release instead of the 1.0 download.

### Fixed

- **Adapters misbehaved after a switch on Windows** (regression in 1.1.0).
  After flashing, the list could stay empty, and the adapter could stay in
  HIDBoot and refuse to be reprogrammed. 1.1.0 sent the final "leave the
  boot loader" request through hidapi, which pads it to 132 bytes on Windows;
  1.0 sent it with `HidD_SetFeature` at its exact length of 7 bytes. 1.1.1
  sends it exactly as 1.0 did again, so the adapter restarts with its new
  function, ready to play. Linux and macOS already sent the exact length.

## [1.1.0] - 2026-12-09

Mr.Switcher now builds on Windows, Linux and macOS, and has a command line tool.
On Windows, the graphical tool looks and works as before.

### Added

- **Graphical tool for Linux and macOS, `mrswitcher`** (`src/gui_fltk.cxx`, FLTK 1.4). It has the same window, texts, icons and behaviour as the Windows tool:
  - device list (with VID:PID), **ReScan...**, **Select...** (the system's file dialog, filtered on `.hex`), **SWITCH!**, **Cancel**, **Help/About**;
  - a progress bar that shows the status ("Requesting HIDboot...", "Switching...", "Done!" or "Failed!");
  - the window cannot be closed while an adapter is being flashed.

  The icons from `res/` are embedded in the program at build time.
- **Program names**, following each system's conventions: the graphical tool is `MrSwitcher.exe` on Windows and `mrswitcher` on Linux and macOS (a `MrSwitcher.app` bundle is planned for macOS); the command line tool is `mrswitcher-cli` everywhere.
- **Command line tool `mrswitcher-cli`** for Windows, Linux and macOS (`src/cli.c`):
  - `mrswitcher-cli list` lists connected adapters with their number, VID:PID, mode (`adapter`, `HIDboot` or `unknown`), product and manufacturer.
  - `mrswitcher-cli switch FILE.hex [-d N]` flashes `FILE.hex` to adapter `N`. `-d` can be omitted when exactly one adapter is connected.
  - `mrswitcher-cli version` shows the version, copyright and licence.
  - Exit codes: `0` on success, `1` on error, `2` on invalid usage.
- **Unit tests** (`tests/test_mrswitcher.c`, `make test`): 21 tests of the core, run with a simulated adapter and HIDBoot bootloader in place of hidapi, so no hardware is needed. They cover the Intel HEX parser (valid files, checksum warnings, ignored records, truncated, empty and missing files), device detection, and switching and flashing: the switch command, flashed content and addresses, page rounding, progress and status messages, and every error case (unsupported device, bad file, timeout, open failure, firmware too big, upload error, short info report).
- **Portable core** (`src/mrswitcher.c`, `src/mrswitcher.h`) with no user interface code. It lists adapters, loads Intel HEX files, puts adapters in HIDBoot mode and flashes them. It reports status, progress and warnings through callbacks, so the Windows GUI and the command line tool share the same logic.
- **hidapi 0.16.0** in `third_party/hidapi/`: the cross-platform USB HID library (Windows, Linux through hidraw, macOS through IOKit), used under the GNU GPL v3. Only the source files needed for the three platforms are included, with hidapi's licence and authors files.
- **Linux udev rule** (`dist/linux/60-mrswitcher.rules`), so logged-in users can access the adapters and HIDBoot without root.
- **Cross-platform Makefile**: it detects Windows, Linux or macOS.
  - Windows (MinGW-w64, `mingw32-make`) builds `bin/MrSwitcher.exe` and `bin/mrswitcher-cli.exe`.
  - Linux and macOS (`make`) build `bin/mrswitcher` (graphical tool) when FLTK 1.4 is installed, and `bin/mrswitcher-cli`. `make cli` builds only the command line tool.
  - New targets: `cli`, `gui`, `test`, `strip`, `clean`.
  - `make FLTK_STATIC=1` links FLTK into the Linux / macOS graphical tool, so users do not need FLTK installed.
- **Build scripts** `bin/make.ps1` (Windows) and `bin/make.sh` (Linux, macOS). They run `clean` and then the build from the project root, from any folder, and stop on the first error. `make.sh` also says which packages to install when the compiler or FLTK is missing.
- **Release packages** in `bin/release/` (not in git): `mrswitcher-1.1.0-windows-x64.zip` (`MrSwitcher.exe`, `mrswitcher-cli.exe`) and `mrswitcher-1.1.0-linux-x86_64.tar.gz` (`mrswitcher`, `mrswitcher-cli`, udev rule), each with `LICENSE.txt` and `README.md`.
- **`.gitattributes`**, so shell scripts keep LF line endings even when checked out on Windows.
- **Version information in `MrSwitcher.exe`** (`VERSIONINFO`): company, product, description, version and copyright, visible in the file's Properties → Details in Windows.
- **Licence notices**: a GPL v3 header and `SPDX-License-Identifier: GPL-3.0-only` in every Retronic Design file (sources, resources, Makefile), and a "no warranty / GNU GPL v3" notice in the About box.
- **README sections**: programs, usage, how to build on each platform, licence, and third-party code.
- **`.gitignore`** for build outputs (`*.exe`, `*.o`), Windows files (`Thumbs.db`, `desktop.ini`) and editor files (`.vscode/`, `*.swp`).
- **This changelog.**

### Changed

- **Licence: GNU GPL v3** (`GPL-3.0-only`). `LICENSE.txt` contains the unmodified text from gnu.org. Before this, the source headers said "Proprietary, free under certain conditions" and the README said "GPLv3" without a licence file.
- **Copyright notices: "Copyright (C) 2021-2026 Retronic Design"** in the README, the source headers, the About boxes, `mrswitcher-cli version` and the `.exe` properties (1.0 showed "(C) 2022").
- **Version 1.1.0**, shown in the About box (it now uses `MSW_VERSION`) and in the `.exe` properties.
- **Project layout**:
  - `src/`: C sources
  - `res/`: Windows resources (`MrSwitcher.rc`, `resource.h`, icons)
  - `bin/`: build outputs and `make.ps1`
  - `third_party/`: bundled libraries
  - `dist/`: platform files
- **The Windows GUI (`src/main.c`) uses the portable core.** The dialog, buttons, texts and icons are unchanged. The device list shows the product name of each adapter, as before.
- **Build**:
  - The Makefile builds to `bin/` instead of the project root.
  - On Windows it runs its commands through `cmd.exe` and cleans with `del`, so `mingw32-make clean` works from PowerShell and cmd.
- **HIDBoot waiting time**: after the switch command, the adapter is given up to 5 seconds to restart in HIDBoot mode (it was 4 seconds).

### Fixed

- **A bad HEX file no longer leaves the adapter stuck in HIDBoot mode.** The file is now loaded and checked *before* the adapter is switched to HIDBoot (it used to be read after).
- **Errors are reported.** Problems while reading the file or flashing now show an error message and "Failed!". Before, they were ignored and the tool showed "Done!".
- **Safer HEX parsing**:
  - Records that would write outside the 64 KB buffer are rejected.
  - Truncated files, empty files and files with no data are rejected with a clear message.
  - The end-of-file record is recognized.
  - A checksum error is still only a warning, as before.
- **Safer flashing**:
  - Firmware larger than the device's flash minus the 2 KB HIDBoot area is refused, as before.
  - Rounding to an unusual page size can no longer read past the end of the buffer.
- **The "leave bootloader" request is padded to the device's report size.** hidapi does this automatically. Before, the short request could be rejected on Windows. Errors from this request are still ignored, because the adapter may restart before it answers.
- **USB handles are closed** after the switch command. One handle used to stay open.
- **64-bit Windows**: the dialog procedure now returns `INT_PTR` instead of `BOOL`.
- **Build with current MinGW-w64**:
  - The `ddk/` header paths are no longer needed.
  - The hard-coded `D:\libusb-win32-bin-1.2.7.1` path was removed.
  - The build has no compiler warnings (`-Wall -Wextra`).

### Removed

- **Objective Development's *usbcalls* library** (`usbcalls.c`, `usbcalls.h`, `usb-windows.c`, `usb-libusb.c`, `hidsdi.h`, Copyright (C) 2006), replaced by hidapi.
  - Its Windows part only worked on Windows, and its Linux/macOS part used the obsolete libusb 0.1 and did not support device listing.
  - The Intel HEX parser and the HIDBoot upload protocol are still derived from Objective Development's bootloadHID, and are credited in `src/mrswitcher.c` and the README.
- **`src/compat/`**: the temporary MinGW header shims, no longer needed with hidapi.
- **The libusb dependency** in the Makefile.

### Known limitations

- **Not yet tested with a real adapter** on any platform. All programs build with no warnings on Windows (MinGW-w64 GCC 16.2) and Linux (Ubuntu 26.04, GCC 15.2, FLTK 1.4.4). `mrswitcher-cli` runs on both. `mrswitcher` was run on Linux (window, About box, error messages, file dialog). The HEX parser was checked with test files.
- **Linux packages** need glibc 2.38 or newer (Ubuntu 24.04+, Debian 13+, Fedora 39+), because they are built on Ubuntu 26.04.
- **macOS**: not compiled yet. A GitHub Actions build is planned. There is no `MrSwitcher.app` bundle yet.
- **Linux**: no desktop launcher (`.desktop` file) yet; start `mrswitcher` from a terminal or file manager.
- **Devices with several HID collections** may appear more than once in the list (as in 1.0).

## [1.0] - 2022-01-01

First release by Retronic Design. The sources were published on GitHub on 2022-12-21. The `MrSwitcher.exe` attached to the [v1.0 release](https://github.com/retronicdesign/Mr.Switcher/releases/tag/v1.0) was built on 2023-03-28.

### Added

- Windows graphical tool (Win32 dialog) to change the function of Retronic Design USB adapters by flashing new firmware:
  1. Select the connected adapter (**ReScan...** refreshes the list).
  2. Select the new function: an Intel HEX file (**Select...**).
  3. Click **SWITCH!**. A progress bar and status text show "Requesting HIDboot...", "Switching..." and "Done!".
- Supported USB devices (VID:PID):
  - `16c0:05df`: HIDBoot bootloader (manufacturer "obdev.at", product "HIDBoot")
  - `16c0:27dc`, `0810:e501`: joystick adapters (manufacturer "retronicdesign.com")
  - `16c0:27da`: mouse adapter (manufacturer "retronicdesign.com")
- Switching an adapter: Mr.Switcher sends the feature report `0x5A`, waits for the adapter to restart as HIDBoot, flashes the firmware 128 bytes at a time, then restarts the adapter.
- Manual HIDBoot mode: if an adapter is not listed or not responding, disconnect it and reconnect it while holding button 1. It is then shown as "HIDboot" and can be flashed directly.
- **Help/About** box with the copyright, version and the manual HIDBoot instructions.
- USB HID communication through Objective Development's *usbcalls* library (2006), and HEX parsing and flashing based on their bootloadHID tool.
- Makefile for MinGW (2021-01-04). The dialog resources were made with ResEdit.

### Repository history

- 2022-12-21: sources uploaded to GitHub ("Add files via upload") and README created.
- 2022-12-22: README updated with the download link for `MrSwitcher.exe`.

[1.1.2]: https://github.com/retronicdesign/Mr.Switcher/compare/v1.1.1...v1.1.2
[1.1.1]: https://github.com/retronicdesign/Mr.Switcher/compare/v1.1.0...v1.1.1
[1.1.0]: https://github.com/retronicdesign/Mr.Switcher/compare/ebb3c53...v1.1.0
[1.0]: https://github.com/retronicdesign/Mr.Switcher/releases/tag/v1.0
