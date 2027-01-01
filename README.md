![OpenBee Custom VRx Firmware](./logo/openbee-logo.svg)

  # OpenBee - Speedybee VRx Custom Firmware
An Open Source rebuild of the Speedybee VRx Firmware, allowing for custom changes, new features, and bugfixes that may never of been in the original firmware.

## A Quick Overview

| Screen Name    	| Image                                                    	|
|----------------	|----------------------------------------------------------	|
| Startup Screen 	| <img src="https://raw.githubusercontent.com/Caboosh/OpenBee/refs/heads/main/screenshots/start-up.png" width="350"/>                   	|
| Home Screen    	| <img src="https://raw.githubusercontent.com/Caboosh/OpenBee/refs/heads/main/screenshots/home.png" width="350"/>                   	|
| Menu System    	| <img src="https://raw.githubusercontent.com/Caboosh/OpenBee/refs/heads/main/screenshots/menu-4-audio.png" width="350"/>         	|
| Band Scanner   	| <img src="https://raw.githubusercontent.com/Caboosh/OpenBee/refs/heads/main/screenshots/band-scan-2-strongest.png" width="350"/>	|
| Quad Finder    	| <img src="https://raw.githubusercontent.com/Caboosh/OpenBee/refs/heads/main/screenshots/finder.png" width="350"/>                	|

An In-Depth look can be found on the wiki.


# Installation
## Via the Updater

Download the latest version from the Releases Page, currently it only works on Windows, i don't have access to a Mac or any macOS developer tools, and Linux i will have to test at a later date.

It may work under WINE, but i cannot guarantee this, and it may cause unexpected issues with flashing, so go about this route with caution!

Open the Updater, choose the latest version (with each new release of the firmware, the updater will come bundled with all the firmware up to the latest release), put the SpeedyBee VRx into update mode by holding down the joystick while plugging in a MicroUSB cable, then hit flash.

## Building from source (for contributing)

### Firmware

You need the Arm GNU toolchain (`arm-none-eabi-gcc`). There are no other libraries or SDKs to install.

- **Ubuntu/Debian:** `sudo apt install gcc-arm-none-eabi`
- **Windows:** use WSL with the command above, or install the [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads), add it to your PATH and use Git Bash.

```sh
cd openbee-vrx
sh build.sh
```

This creates `openbee-vrx.hex`, the file you flash. The firmware code is in `main.c`, the font is in `font.h`, and `link.ld` sets where it goes in the chip's memory. To change the font, edit `tools/font.py` and run `python3 tools/font.py`, which rebuilds `font.h`.

### Testing without a receiver

The emulator needs Python 3 on Linux or WSL. From `openbee-vrx`, after building:

```sh
python3 -m venv .venv
. .venv/bin/activate
pip install unicorn pillow
python3 emulator/menu05.py openbee-vrx.bin menu
```

Swap `menu` for `chan`, `scan`, `lock` or `bars1` to `bars6` to run the other checks. Each prints PASS or FAIL lines and takes up to a minute or so. The emulator only imitates the hardware, so test on a real receiver too.

### Flashing

1. Copy `openbee-vrx.hex` next to `VRX-Updater.exe`.
2. Hold the receiver's joystick button while plugging it into USB.
3. Open VRX-Updater, pick the file and press **Flash**.

To go back to stock, download the receiver updater from SpeedyBee's ZenDesk page, hold the receiver's joystick button while plugging it into USB, then press **Download** in their updater. The stock firmware is built in, so you don't need a separate file.

**Don't change the memory addresses in `link.ld`.** The first 20 KB of flash (below `0x08005000`) holds SpeedyBee's bootloader, which provides update mode. There is no backup of it. Saved settings start at `0x08018000`.

Flash at your own risk. Recovery from firmware that won't start, or from an interrupted flash, hasn't been tested on real hardware.

### Updater

You need the [.NET SDK](https://dotnet.microsoft.com/download) (tested with version 8). It builds on Windows or Linux, but the app only runs on Windows.

```sh
cd updater
dotnet build -c Release -o out
```

The result is `out/VRX-Updater.exe`.
  
# License

The Project is Licensed under the [GNU General Public License V3](https://www.gnu.org/licenses/gpl-3.0.en.html)