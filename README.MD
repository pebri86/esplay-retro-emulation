# ESPlay Retro Emulation

![ESPlay Launcher 3.0](docs/launcher.png)

----

[![GitHub Repo stars](https://img.shields.io/github/stars/pebri86/esplay-retro-emulation)](https://github.com/pebri86/esplay-retro-emulation/stargazers)

[![GitHub release](https://img.shields.io/github/release/pebri86/esplay-retro-emulation.svg)](https://GitHub.com/pebri86/esplay-retro-emulation/releases/)

![Github All Releases](https://img.shields.io/github/downloads/pebri86/esplay-retro-emulation/total.svg)
![Github Last Commit](https://img.shields.io/github/last-commit/pebri86/esplay-retro-emulation)


## Description

ESPlay Retro Emulation is the software stack for [esplay-micro-hardware], an ESP32 WROVER board with PSRAM and 16 MB flash that is also commercially available from the [Makerfabs] Online Store. See the [hackaday] page for hardware details.

The repository contains the ESPlay 3.0 launcher, the shared hardware SDK, and AppFS-installable emulator cores for Game Boy / Game Boy Color and NES.

The screenshot above is captured from the ESPlay Launcher 3.0 running on the device (see [Screenshot Utility (UART)](#screenshot-utility-uart) to capture your own).

### Repository layout

| Path | Description |
| --- | --- |
| `launcher/` | ESPlay 3.0 launcher with LVGL 9.4 UI, Wi-Fi hotspot/STA modes, embedded web file manager and AppFS installer |
| `esplay-gnuboy/` | Game Boy / Game Boy Color emulator (GNUBoy) as an AppFS `.emu` core |
| `esplay-nofrendo/` | NES emulator (NoFrendo) as an AppFS `.emu` core |
| `esplay-smsplusgx/` | Sega Master System / Game Gear emulator (SMS Plus GX) as an AppFS `.emu` core |
| `esplay-sdk/` | Shared components: `hal-drivers` (LCD, gamepad, power/battery, SD card, settings, I2S audio) and `ugui` |
| `launcher/components/appfs/` | AppFS filesystem component, bootloader wrapper and PC tools |
| `launcher/components/file_server/` | Embedded HTTP file manager / web UI and AppFS upload handler |
| `tools/` | Host utilities (`esplay_screenshot.py` for UART screenshot capture) |
| `docs/` | README images / captured screenshots |

## Features

### ESPlay Launcher 3.0

- Redesigned LVGL 9.4 UI with Home, Applications, Games, Settings, Wi-Fi, Wi-Fi Networks, Storage, Battery and About pages.
- Gamepad navigation: D-pad, A, B, MENU, L/R.
- Wi-Fi configuration in **Settings > Wi-Fi**:
  - **Hotspot (AP)** mode with SSID `ESPLAY` and a configurable password (default `esplay123!`); leave the password empty for an open hotspot.
  - **Connect (STA)** mode with network scanning, signal strength display, and password entry for secured networks.
  - **Off** mode to disable Wi-Fi.
  - On-screen keyboard navigated with the gamepad (D-pad, A select, B cancel) for editing the hotspot password and STA password; supports letters, digits, symbols, Shift, Space, Delete and Clear.
  - Connection info card showing status, SSID, IP address and web UI URL (STA IP / `http://<ip>` when connected, or `http://192.168.4.1` in hotspot mode).
  - Top bar status indicators for Wi-Fi (Off/Hotspot/connecting/connected) and file server on/off next to the battery percentage.
- Built-in responsive web file manager (can be toggled on/off from **Settings > Wi-Fi > File Server**):
  - Hotspot mode: connect to `ESPLAY` (default password `esplay123!`) and open `http://192.168.4.1`.
  - STA mode: connect to an available network and open the displayed `http://<ip>` URL.
  - Upload, browse and delete files on the microSD card.
  - Install/uninstall `.app`, `.emu` and `.game` packages into AppFS flash storage.
  - Embedded CSS/JS web UI (no SD card files required for the web UI).
- Settings persisted in NVS: brightness (10-100), volume (0-100), Wi-Fi mode, hotspot password, STA SSID/password, file server on/off, scale mode.
- Battery/charging status, SD card and AppFS free space, deep-sleep power-off.
- Robust AppFS installer: erases the complete reserved AppFS range before writing so non-4K-aligned HTTP chunks cannot corrupt uploaded binaries.

#### Launcher screenshots

| Home | Applications | Games |
| --- | --- | --- |
| <img src="docs/launcher.png" width="260" alt="Launcher Home"> | <img src="docs/apps.png" width="260" alt="Applications"> | <img src="docs/games.png" width="260" alt="Games"> |

| Settings | Battery |
| --- | --- |
| <img src="docs/settings.png" width="260" alt="Settings"> | <img src="docs/bat.png" width="260" alt="Battery"> |

#### Wi-Fi settings, network scan and on-screen keyboard

The new Wi-Fi menu adds configurable hotspot/STA modes, a connection info card, a file server toggle, network scanning and a gamepad-driven on-screen keyboard:

| Wi-Fi settings | Wi-Fi network scan | Password keyboard |
| --- | --- | --- |
| <img src="docs/wifi.png" width="260" alt="Wi-Fi settings with connection info"> | <img src="docs/wifi-list.png" width="260" alt="Wi-Fi network scan list"> | <img src="docs/wifi-password.png" width="260" alt="On-screen Wi-Fi password keyboard"> |

- **Wi-Fi settings** (`docs/wifi.png`): shows the live connection card (Status, SSID, IP Address, Web UI URL) at the top, followed by **Wi-Fi Mode** (Off / Hotspot / Connect), **Hotspot Password** (default `esplay123!`, editable, empty for open), **Wi-Fi Networks** (opens the scan list), and **File Server** on/off. The top bar also shows Wi-Fi and file server status indicators next to the battery percentage.
- **Wi-Fi network scan** (`docs/wifi-list.png`): lists nearby access points with security icon and signal strength (`dBm`). **A** connects to the selected network (opens the password keyboard for secured networks), **B** goes back, and **Refresh** rescans.
- **Password keyboard** (`docs/wifi-password.png`): navigated with the gamepad — D-pad moves between keys, **A** selects, **B** cancels, **OK** confirms, **Shift** toggles case, `123#` switches to symbols, **Del** deletes, **Clear** empties the field, and **Space** inserts a space.

#### Web File Manager / AppFS installer

<img src="docs/webapps.png" width="760" alt="ESPlay 3 Web File Manager - Installed Apps">

### Emulator cores (AppFS installable)

Both emulator cores:

- Are packaged as `build/<name>.emu` and installed into AppFS through the launcher web UI.
- Have a built-in ROM selection menu (no ROM path argument required from the launcher).
- Have a redesigned UGUI in-game menu: Continue, Save State, Load State, Reset Console, Volume, Brightness, Save & ROM Menu, Exit to Launcher.
- Store their own configuration on the SD card instead of writing NVS, so they run safely from AppFS.
- Support long-press MENU for deep-sleep power off.
- Exit cleanly to the launcher, or reboot back into the emulator's ROM chooser via the AppFS RTC boot flag (`Save & ROM Menu`).
- Use optimized hardware settings: 80 MHz flash/PSRAM, 60 MHz LCD SPI, direct DMA strip rendering, non-blocking video frame dropping, I2S audio with expanded DMA buffering and real-time pacing.

#### ESPlay GNUBoy

- Game Boy (`.gb`) and Game Boy Color (`.gbc`) ROMs.
- ROM browser: `/sd/roms/gb` (GB tab) and `/sd/roms/gbc` (GBC tab); L/R switches folders.
- Loads the selected ROM into PSRAM; SRAM saves, save states and RTC data are stored under `/sd/esplay/data/gb` or `/sd/esplay/data/gbc`.
- Settings in `/sd/esplay/gnuboy.cfg` (last ROM, volume, brightness, scale).
- In-game MENU opens the GNUBoy menu; **Save & ROM Menu** saves state and returns to the ROM selector.

| GNUBoy ROM browser | GNUBoy in-game menu |
| --- | --- |
| <img src="docs/gnuboy.png" width="260" alt="GNUBoy ROM browser"> | <img src="docs/gb-menu.png" width="260" alt="GNUBoy in-game menu"> |

#### ESPlay NoFrendo (NES)

- NES (`.nes` / iNES) ROMs.
- ROM browser for `/sd/roms/nes`.
- Save states and battery SRAM data under `/sd/esplay/data/nes`.
- Settings in `/sd/esplay/nofrendo.cfg` (last ROM, volume, brightness, scale).
- Automatic frameskip keeps the 60 Hz emulation/audio timeline stable when PPU rendering is heavy.
- In-game MENU opens the NES menu; **Save & ROM Menu** saves state and returns to the ROM selector.

#### ESPlay SMS Plus GX (Sega Master System / Game Gear)

- Master System (`.sms`) and Game Gear (`.gg`) ROMs.
- ROM browser: `/sd/roms/sms` (SMS tab) and `/sd/roms/gg` (GG tab); L/R switches folders.
- Save states and battery SRAM under `/sd/esplay/data/sms` or `/sd/esplay/data/gg`.
- Settings in `/sd/esplay/smsplusgx.cfg` (last ROM, volume, brightness, scale).
- Automatic frameskip keeps the 60 Hz emulation/audio timeline stable; direct DMA strip rendering.
- In-game MENU opens the SMS Plus GX menu; **Save & ROM Menu** saves state and returns to the ROM selector.

### ESPlay Music (Audio Player)

The audio player is maintained in its own repository: [pebri86/esplay-audio-player](https://github.com/pebri86/esplay-audio-player). It is packaged as an AppFS application (`audio-player.app`, listed under **Applications**).

<img src="docs/audio-player.png" width="320" alt="ESPlay Music audio player">

- Redesigned UI matching the ESPlay Launcher 3.0 theme (header, cards, accent colors, footer hints).
- Playlist screen with track selection (Up/Down, A play, B back).
- Real-time 16-band audio spectrum analyzer.
- Album art from MP3 ID3 `APIC` frames and sidecar images (`cover.jpg/png/bmp`, `folder.*`, `<track>.*`) using LVGL JPEG/PNG/BMP decoders.
- Playback from `/sd/audio`; supports the codecs provided by `acodecs` (MP3, FLAC, OGG, WAV, etc.).
- Controls: A play/pause, B playlist, Left/Right previous/next, SELECT loop mode, L/R volume, MENU exit to launcher.

### Shared SDK / HAL

- `hal-drivers`: LCD (ILI9341, 60 MHz SPI, DMA async flush), I2C gamepad, battery/power, SD card/FATFS, settings, and I2S audio amplifier driver.
- `ugui`: lightweight bitmap UI used by the emulator menus.

## SD card layout

Format a microSD card as FAT32 and insert it into the device. The launcher mounts it at `/sd`.

```
/sd/
├── roms/
│   ├── gb/        # .gb ROMs
│   ├── gbc/       # .gbc ROMs
│   ├── nes/       # .nes ROMs
│   ├── sms/       # .sms ROMs
│   └── gg/        # .gg ROMs
└── esplay/
    ├── gnuboy.cfg
    ├── nofrendo.cfg
    ├── smsplusgx.cfg
    └── data/
        ├── gb/    # .sav, .state, .rtc for GB ROMs
        ├── gbc/   # .sav, .state, .rtc for GBC ROMs
        ├── nes/   # .sav, .nes.sav state/battery files for NES ROMs
        ├── sms/   # .sav battery and .state files for SMS ROMs
        └── gg/    # .sav battery and .state files for Game Gear ROMs
```

Missing save folders are created by the emulators when possible. ROMs can be uploaded through the launcher web file manager into `roms/gb`, `roms/gbc`, `roms/nes`, `roms/sms` or `roms/gg`.

## Building

### Prerequisites

- ESP-IDF **v5.5.x or newer**. The projects in this workspace were verified building with **ESP-IDF v6.1** and use the ESP Component Registry.
- An ESP32 target (ESP32 WROVER with PSRAM; 16 MB flash layout).
- Python/ESP-IDF environment exported in the shell (`IDF_PATH` set, `idf.py` on `PATH`).

All projects include their own `sdkconfig.defaults` with the required ESPlay configuration:
- `CONFIG_IDF_TARGET="esp32"`, 16 MB flash
- 80 MHz flash frequency, 80 MHz PSRAM (VSPI host)
- `FREERTOS_HZ=1000`, CPU 240 MHz, performance optimization
- Custom partition table: `CONFIG_PARTITION_TABLE_CUSTOM=y`, offset `0x9000`, MD5 disabled

### Launcher

```sh
cd launcher
idf.py set-target esp32
idf.py build
idf.py -p <PORT> flash monitor
```

Managed components (LVGL 9.4.0, `espressif/esp_lcd_ili9341` 2.0.2 and `espressif/cmake_utilities`) are fetched automatically into `launcher/managed_components/` through the ESP Component Registry. `launcher/CMakeLists.txt` adds `../esplay-sdk/` via `EXTRA_COMPONENT_DIRS`. `launcher/sdkconfig.defaults` sets a 64 KB LVGL memory pool (`CONFIG_LV_MEM_SIZE_KILOBYTES=64`) for the Wi-Fi list and on-screen keyboard.

The launcher partition table (`launcher/partitions.csv`) uses a 16 MB flash layout:

- `launcher` factory app at `0x20000` (size `0x1F0000`)
- `appfs` at `0x210000` (size `0xDD0000`)
- `coredump` at `0xFE0000`

The old `mkrelease.sh` / ESP-IDF v3.3 workflow is no longer used by this code base.

### ESPlay GNUBoy

```sh
cd esplay-gnuboy
idf.py set-target esp32
idf.py build
```

Outputs:
- `build/esplay-gnuboy.bin`
- `build/esplay-gnuboy.emu` (AppFS package)

### ESPlay NoFrendo (NES)

```sh
cd esplay-nofrendo
idf.py set-target esp32
idf.py build
```

Outputs:
- `build/esplay-nofrendo.bin`
- `build/esplay-nofrendo.emu` (AppFS package)

### ESPlay SMS Plus GX (Sega Master System / Game Gear)

```sh
cd esplay-smsplusgx
idf.py set-target esp32
idf.py build
```

Outputs:
- `build/esplay-smsplusgx.bin`
- `build/esplay-smsplusgx.emu` (AppFS package)

All emulator projects use `../esplay-sdk/` shared components and the same `partitions.csv` layout and partition table offset (`0x9000`, MD5 disabled) as the launcher. This is required so settings, NVS and SD paths work when the binary is launched from AppFS.

## Installing Launcher from GitHub Release

Each GitHub release provides:

- `esplay-launcher-full.bin` — complete merged firmware image (bootloader + partition table + OTA data + launcher), flash at `0x0`
- `launcher.bin` — launcher application only, flash at `0x20000` (requires a compatible bootloader/partition table on the device)
- `esplay-gnuboy.emu` and `esplay-nofrendo.emu` — AppFS emulator cores
- `install_launcher.py` — cross-platform installer script
- `esplay-3.0-release-pack.zip` — convenience bundle with all binaries, installer and `INSTALL.txt`

Install the latest launcher firmware with the script (Python 3 required):

```sh
pip install esptool pyserial
python tools/install_launcher.py --port COM8
```

On Linux/macOS use e.g. `--port /dev/ttyUSB0`. The script uses a local `esplay-launcher-full.bin` if present, otherwise downloads the latest release asset and flashes it at offset `0x0`.

To flash only the launcher application image:

```sh
python tools/install_launcher.py --port COM8 --app-only
```

If you downloaded the release pack, run the included `install_launcher.py` from the extracted folder. After flashing, install the `.emu` emulator cores through the web UI **Installed Apps** page.

## Installing and Using Emulator Cores

1. Build and flash the launcher to the device.
2. Power on the ESPlay Micro, open **Settings > Wi-Fi**, ensure **File Server** is ON, and either:
   - Use **Hotspot** mode and connect a phone/computer to Wi-Fi SSID `ESPLAY` with the configured hotspot password (default `esplay123!`), then open `http://192.168.4.1`; or
   - Use **Connect** mode, select a network under **Wi-Fi Networks**, enter its password if secured, and open the `http://<ip>` URL shown on the Wi-Fi page.
3. Open the web UI in a browser.
4. Upload ROMs to the SD card (for example `roms/gb/`, `roms/gbc/`, `roms/nes/`).
5. Open **Installed Apps**, choose the emulator package (`esplay-gnuboy/build/esplay-gnuboy.emu`, `esplay-nofrendo/build/esplay-nofrendo.emu`, or `esplay-smsplusgx/build/esplay-smsplusgx.emu`) and install it as `esplay-gnuboy.emu`, `esplay-nofrendo.emu` or `esplay-smsplusgx.emu`.
   - `.emu` / `.game` entries appear under **Games** in the launcher.
   - `.app` entries appear under **Applications**.
6. Launch the emulator from the launcher, choose a ROM in the built-in ROM browser, and play.

> If you use an older launcher build, re-upload emulator packages after updating the launcher: earlier versions could corrupt AppFS payloads after the first 4 KB. The launcher in this repository includes the complete-range erase fix.

## Controls

### Launcher

- Home: Left/Right moves between cards, A opens, MENU opens Settings.
- Lists: Up/Down scrolls, A launches, B goes back, MENU opens Settings.
- Settings: Up/Down moves, Left/Right adjusts brightness/volume, cycles Wi-Fi mode (Off/Hotspot/Connect), or toggles File Server, A opens Wi-Fi, Storage, Battery, About, or Power Off.
- Wi-Fi page: Up/Down moves through the list, Left/Right changes mode/toggles file server, A opens the password keyboard or network scanner. Wi-Fi Networks: Up/Down selects a network, A connects (opens password keyboard for secured networks), B goes back.
- On-screen keyboard: D-pad moves between keys, A selects a key, B cancels; Shift toggles case, `123#` switches to symbols, Del deletes the last character, Clear empties the field, and OK confirms.

### GNUBoy

- ROM menu: Up/Down select, Left/Right switch GB/GBC folder, A start/rescan, B exit to launcher.
- In game: D-pad, A/B/START/SELECT, MENU opens in-game menu, hold MENU ~2 seconds to power off.

### NoFrendo (NES)

- ROM menu: Up/Down select, A start/rescan, B exit to launcher.
- In game: D-pad, A/B, START/SELECT, MENU opens in-game menu, hold MENU ~2 seconds to power off.

### SMS Plus GX (Sega Master System / Game Gear)

- ROM menu: Up/Down select, Left/Right switch SMS/GG folder, A start/rescan, B exit to launcher.
- In game: D-pad, A/B (buttons 2/1), START/SELECT (Start/Pause), MENU opens in-game menu, hold MENU ~2 seconds to power off.

## Screenshot Utility (UART)

The launcher and all emulator cores include a UART screenshot utility in `hal-drivers` (`screenshot.c`). It captures the next full LCD frame (320x240 RGB565, RLE-compressed and streamed as base64 lines) and decodes it to a PNG on the host.

Triggers:
- **Serial command**: send the text line `screenshot`, `shot` or `scr` over UART0 at 115200 baud.
- **Hotkey**: hold **L + R** for about 1 second on the device (works in the launcher and emulators).

Capture to PNG with the bundled host tool:

```sh
pip install pyserial
python tools/esplay_screenshot.py --port COM8 --out screenshot.png
```

By default the tool sends the `screenshot` command and retries until the device responds. If opening the serial port resets your board, use hotkey mode instead: keep the tool running, launch the app/emulator on the device, then hold **L + R** for about 1 second:

```sh
python tools/esplay_screenshot.py --port COM8 --out game.png --hotkey
```

The emulator cores must be rebuilt/uploaded with the screenshot support (the binaries in this repository already include it).

## Legacy Base Firmware / `.fw` Workflow

Base firmware is a modified bootloader fork from odroid-go. If you still use the legacy `.fw` flashing workflow, place the `.fw` file in `esplay/firmware` on the SD card, power on while holding B until the bootloader screen appears, select the `.fw`, then A -> Start. The current repository uses direct ESP-IDF flashing and AppFS installation instead.

## Notes and Troubleshooting

- Use ESP-IDF **v5.5.x or newer**; the emulator projects were verified with ESP-IDF v6.1. Keep the launcher and emulator projects on a compatible IDF version.
- Both emulator cores avoid NVS writes while running from AppFS. Their settings and last-ROM path are stored under `/sd/esplay/*.cfg`.
- If an AppFS emulator crashes immediately when launched, verify it was built from this source tree (matching partition table offset `0x9000`) and was uploaded with the fixed launcher.
- If no ROMs appear, check the SD card is FAT32 and mounted, and verify the folder names (`/sd/roms/gb`, `/sd/roms/gbc`, `/sd/roms/nes`, `/sd/roms/sms`, `/sd/roms/gg`).
- Provide your own ROMs; no copyrighted ROMs are included.

## Donation

The software is free to use, but small donations are welcome to keep the project alive and under continued development.

<a href="https://www.paypal.me/pebri86/1.99USD" target="_blank"><img src="https://raw.githubusercontent.com/pebri86/esplay-retro-emulation/staging/docs/donate.jpeg" alt="Donate" /></a>

## Credits and Special Thanks

- Audio Player based on [ogo-shell] projects by [Paspartout], thank you for sharing the code.
- Emulator core heritage: [Go-Play] for Odroid-go by [OtherCrashOverride], GNUBoy and NoFrendo by their original authors and contributors.
- UI based on [LVGL] and UGUI.
- Contributors: [32teeth].
- Hardware design and community: [esplay-micro-hardware], [Makerfabs], [hackaday].

[32teeth]: https://github.com/32teeth
[ogo-shell]: https://github.com/Paspartout/ogo-shell
[Paspartout]: https://github.com/Paspartout
[OtherCrashOverride]: https://github.com/OtherCrashOverride
[Go-Play]: https://github.com/OtherCrashOverride/go-play
[LVGL]: https://github.com/lvgl/lvgl
[esplay-micro-hardware]: https://github.com/pebri86/esplay_micro_hardware
[Makerfabs]: https://www.makerfabs.com/esplay-micro.html
[hackaday]: https://hackaday.io/project/166707-esplay-micro
