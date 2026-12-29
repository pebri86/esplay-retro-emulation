# ESPlay GNUBoy

Game Boy / Game Boy Color emulator for ESPlay Micro (ESP32 WROVER with PSRAM), ported from the ESPlay `v2.1-esplay-micro` source and updated for ESP-IDF 5.5+/6.x, the current `esplay-sdk` HAL and the AppFS launcher workflow.

## Features

- Built as an AppFS-installable application/emulator core (`build/esplay-gnuboy.emu`).
- Loads Game Boy ROMs directly from the SD card and stores save data there.
- Built-in **ROM selection menu** on startup (no ROM path argument required from the launcher).
- Redesigned in-game menu with state save/load, reset, volume, brightness, save & exit and exit to launcher.
- Audio output through the ESPlay I2S amplifier, brightness/volume persisted in NVS, long-press MENU for deep-sleep power off.
- Returns to the factory launcher on exit (compatible with AppFS RTC-register boot selection).

## SD card layout

Create these folders on the SD card (the ROM selector and save logic also create missing save folders):

```
/sd/
├── roms/
│   ├── gb/      # .gb ROMs
│   └── gbc/     # .gbc ROMs
└── esplay/
    └── data/
        ├── gb/  # .sav, .state and .rtc files for .gb ROMs
        └── gbc/ # .sav, .state and .rtc files for .gbc ROMs
```

ROMs can be uploaded through the launcher web file manager (`http://192.168.4.1`) into `roms/gb` or `roms/gbc`.

## Building

Requires ESP-IDF v5.5.x or newer (the build in this workspace was verified with ESP-IDF v6.1). From the repository root:

```sh
cd esplay-gnuboy
idf.py set-target esp32
idf.py build
```

The build produces:

- `build/esplay-gnuboy.bin` - ESP-IDF application image
- `build/esplay-gnuboy.emu` - copy of the app image named for AppFS installation

The project uses the shared `../esplay-sdk` components (`hal-drivers` including the new ESP-IDF 5.5+/6.x I2S audio driver, plus `ugui`). It also uses the same custom `partitions.csv` layout and partition table offset (`0x9000`, MD5 disabled) as the launcher so NVS, settings and SD save paths work correctly when launched from AppFS.

## Installing into AppFS

1. Build the launcher and flash it to the device.
2. Connect to the launcher Wi-Fi AP (`ESPLAY`, password `esplay123!`) and open `http://192.168.4.1`.
3. Go to **Installed Apps**, choose `esplay-gnuboy/build/esplay-gnuboy.emu`, and install it with the name `esplay-gnuboy.emu` (the launch list shows `.emu`/`.game` files under **Games**; rename to `*.app` if you prefer it under **Applications**).
4. Launch it from the launcher. The emulator opens its own ROM selection menu.

To flash the emulator standalone during development: `idf.py -p PORT flash monitor`.

## Controls

### ROM selection menu

- **Up / Down**: select a ROM
- **Left / Right**: switch between GB (`/sd/roms/gb`) and GBC (`/sd/roms/gbc`)
- **A**: start ROM (or rescan when the folder is empty)
- **B**: exit to the launcher

### In game

- **D-pad**: Game Boy D-pad
- **A / B / START / SELECT**: Game Boy buttons
- **MENU**: open the in-game menu; hold for about 2 seconds to power off

In-game menu options: Continue, Save State, Load State, Reset Console, Volume (Left/Right), Brightness (Left/Right), Save & Exit, Exit to Launcher. The last selected ROM path is remembered in NVS, and the emulator automatically loads the matching `.state` file if one exists.

## ROMs

Provide your own ROM files; no ROMs are included.
