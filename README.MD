# ESPlay Retro Emulation
![retro-emulation](https://raw.githubusercontent.com/pebri86/esplay-retro-emulation/master/docs/retro_emulation.png)
----
![GitHub Repo stars](https://shields.moondinx.my.id/github/stars/pebri86/esplay-retro-emulation)

[![GitHub release](https://img.shields.io/github/release/pebri86/esplay-retro-emulation.svg)](https://GitHub.com/pebri86/esplay-retro-emulation/releases/)

![Github All Releases](https://img.shields.io/github/downloads/pebri86/esplay-retro-emulation/total.svg) ![Github Last Commit](https://img.shields.io/github/last-commit/pebri86/esplay-retro-emulation)


Description and Video Review
----------------------------
<a href="http://www.youtube.com/watch?feature=player_embedded&v=NfbxcjU85Ac" target="_blank"><img src="https://i.ytimg.com/vi/NfbxcjU85Ac/hqdefault.jpg" alt="Youtube Video" width="480" height="320" border="10" /></a>

This project contains the ESPlay 3.0 launcher and shared hardware SDK for [esplay-micro-hardware], an ESP32 WROVER device (with PSRAM) that is also commercially available from the [Makerfabs] Online Store. See the [hackaday] page for hardware details.

Repository layout
-----------------
- `launcher/` - ESPlay 3.0 launcher built with ESP-IDF v5.5.x and LVGL 9.4.0.
- `esplay-gnuboy/` - Game Boy / Game Boy Color emulator ported from `v2.1-esplay-micro`, updated as an AppFS-installable `.emu` emulator core with a built-in ROM selection menu and redesigned in-game menu.
- `esplay-nofrendo/` - NES emulator (NoFrendo) ported from `v2.1-esplay-micro`, updated with the same AppFS `.emu` workflow, ROM selection menu, redesigned in-game menu and performance optimizations.
- `esplay-sdk/` - Shared components: `hal-drivers` (LCD, gamepad, power/battery, SD card, settings, I2S audio) updated for ESP-IDF 5.5.x and `ugui`.
- `launcher/components/file_server/` - Embedded HTTP file manager and AppFS application installer.

Main features
-------------
- ESPlay Launcher 3.0 with a redesigned LVGL 9 UI: home cards, Applications, Games, Settings, Storage, Battery, and About pages.
- Keypad-driven navigation using the ESPlay gamepad (D-pad, A, B, MENU, L/R).
- Built-in Wi-Fi hotspot and responsive web file manager:
  - Upload, browse, and delete files on the microSD card.
  - Install and uninstall `.app` applications, `.emu` emulator cores and `.game` packages directly into AppFS flash storage.
  - Modern web UI with embedded CSS/JS assets (no SD card dependency for the UI).
- Settings for brightness (10-100), audio volume (0-100), and Wi-Fi hotspot, persisted across reboots.
- Battery status/charging display, SD card and AppFS storage information, and deep-sleep power-off.
- Updated partition layout for 16 MB flash: `launcher` factory app (0x1F0000), `appfs` (0xDD0000), and `coredump`.
- Updated hardware drivers for ESP-IDF v5.5.x (ESP-IDF 5.5.1 tested) and LVGL 9.4.0.

Place your audio files (mp3, flac, wav, ogg) in the `audio` folder on the root of the SD card. If the folder does not exist, create it and place the files there.

![esplay-audio1](https://raw.githubusercontent.com/pebri86/esplay-retro-emulation/staging/docs/esplay_audio1.jpg)

![esplay-audio2](https://raw.githubusercontent.com/pebri86/esplay-retro-emulation/staging/docs/esplay_audio2.jpg)

Launcher and Web File Manager
-----------------------------
ESPlay Launcher starts its own Wi-Fi access point:

- SSID: `ESPLAY`
- Password: `esplay123!`
- Channel: `6`
- Max clients: `2`
- Web UI: `http://192.168.4.1`

The Wi-Fi hotspot is enabled by default and can be toggled in **Settings > Wi-Fi Hotspot**. From the web UI you can:

- Upload files to the SD card (up to 128 MB per upload) under any folder path, e.g. `roms/game.nes`.
- Delete individual files on the SD card.
- Install `.app` packages into AppFS and uninstall installed applications.
- View SD card and AppFS free space.

The launcher lists `.app` entries under **Applications** and `.emu` / `.game` entries under **Games**.

ESPlay GNUBoy
-------------
`esplay-gnuboy/` provides a Game Boy / Game Boy Color emulator as an AppFS-installable core:

```sh
cd esplay-gnuboy
idf.py build
```

Install `esplay-gnuboy/build/esplay-gnuboy.emu` from the web UI **Installed Apps** page (it appears under **Games**). On launch the emulator shows a built-in ROM browser for `/sd/roms/gb` and `/sd/roms/gbc` (L/R switches folders, A starts, B exits to the launcher). The in-game MENU opens state save/load, reset, volume, brightness and exit options; saves are stored under `/sd/esplay/data/gb` or `/sd/esplay/data/gbc`. See `esplay-gnuboy/README.md` for details.

ESPlay NoFrendo (NES)
----------------------
`esplay-nofrendo/` provides the NES emulator as an AppFS-installable core:

```sh
cd esplay-nofrendo
idf.py build
```

Install `esplay-nofrendo/build/esplay-nofrendo.emu` from the web UI **Installed Apps** page (it appears under **Games**). On launch the emulator shows a built-in ROM browser for `/sd/roms/nes` (A starts, B exits to the launcher). The in-game MENU opens Continue, Save State, Load State, Reset Console, Volume, Brightness, Save & ROM Menu and Exit to Launcher. Saves/states are stored under `/sd/esplay/data/nes` and settings in `/sd/esplay/nofrendo.cfg`. See `esplay-nofrendo/README.MD` for details.

Controls
--------
- Home: Left/Right moves between cards, A opens, MENU opens Settings.
- Lists: Up/Down scrolls, A launches, B goes back, MENU opens Settings.
- Settings: Up/Down moves, Left/Right adjusts brightness/volume or toggles Wi-Fi, A opens Storage, Battery, About, or Power Off.

Launcher Option
---------------
The project provides ESPlay Launcher (by me) alongside the Retro-ESP32 launcher by [32teeth]. ESPlay Launcher includes the Wi-Fi AP and web interface described above for uploading ROMs and installing apps from a phone or computer.

Here is the Retro-ESP32 launcher running on [esplay-micro-hardware]:
![esplay-micro-hardware](https://raw.githubusercontent.com/pebri86/esplay-retro-emulation/master/docs/esplay-retro-esp32.png)

Compiling
---------
The launcher is an ESP-IDF project. It has been migrated to **ESP-IDF v5.5.x** (tested with ESP-IDF 5.5.1) and **LVGL 9.4.0**.

Prerequisites:
- ESP-IDF v5.5.x installed and exported in your shell (`IDF_PATH` set and `idf.py` on `PATH`).
- An ESP32 target configured for the ESPlay Micro hardware (16 MB flash partition table is used by default).

Build and flash the launcher:

```sh
cd launcher
idf.py set-target esp32
idf.py build
idf.py -p <PORT> flash monitor
```

Notes:
- `launcher/CMakeLists.txt` adds `../esplay-sdk/` via `EXTRA_COMPONENT_DIRS`, so the updated `hal-drivers` and `ugui` components are picked up automatically.
- Managed components (LVGL 9.4.0, `espressif/esp_lcd_ili9341` 2.0.2, and `espressif/cmake_utilities`) are fetched automatically into `launcher/managed_components/` via the ESP Component Registry.
- `launcher/sdkconfig.defaults` enables performance optimization and the Montserrat fonts used by the UI.
- The launcher partition table is defined in `launcher/partitions.csv` (16 MB flash layout).
- The old `mkrelease.sh` / ESP-IDF v3.3 workflow is no longer used by this code base.

Base firmware is a modified bootloader fork from odroid-go. If you use the legacy `.fw` flashing workflow, place the `.fw` file in the `esplay/firmware` folder on the SD card, power on the device while holding B until the bootloader screen appears, select the `.fw`, then A -> Start.

ROM and App Storage
-------------------
Format a microSD card as FAT32 and insert it into the device. The launcher mounts it at `/sd` and serves it through the web file manager. Place ROM files in the appropriate folders (or upload them via `http://192.168.4.1`) and install `.app` / `.emu` / `.game` packages through **Installed Apps** in the web UI. ESPlay GNUBoy expects GB/GBC ROMs in `/sd/roms/gb` and `/sd/roms/gbc` and saves SRAM/states under `/sd/esplay/data/gb` and `/sd/esplay/data/gbc`. ESPlay NoFrendo expects NES ROMs in `/sd/roms/nes` and saves under `/sd/esplay/data/nes`. ROMs and copyrighted games are not included; provide your own.

DONATION
--------
The software is free to use, but small donations are welcome to keep the project alive and under continued development.
<a href="https://www.paypal.me/pebri86/1.99USD" target="_blank"><img src="https://raw.githubusercontent.com/pebri86/esplay-retro-emulation/staging/docs/donate.jpeg" alt="Donate" /></a>

Source Author and Special Thanks
--------------------------------
- Audio Player based on [ogo-shell] projects by [Paspartout], thank you very much for sharing awesome code.
- All emulators based on [Go-Play] for Odroid-go by [OtherCrashOverride].
- UI based on [LVGL].

All Contributors
----------------
Thanks to contribute your work for this project.
- [32teeth]


[32teeth]:https://github.com/32teeth
[ogo-shell]:https://github.com/Paspartout/ogo-shell
[Paspartout]:https://github.com/Paspartout
[OtherCrashOverride]:https://github.com/OtherCrashOverride
[Go-Play]:https://github.com/OtherCrashOverride/go-play
[LVGL]:https://github.com/lvgl/lvgl
[esplay-micro-hardware]: https://github.com/pebri86/esplay_micro_hardware
[Makerfabs]: https://www.makerfabs.com/esplay-micro.html
[hackaday]: https://hackaday.io/project/166707-esplay-micro
