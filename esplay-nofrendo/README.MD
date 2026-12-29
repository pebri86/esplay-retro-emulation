# ESPlay NoFrendo (NES)

NES emulator for ESPlay Micro (ESP32 WROVER with PSRAM), ported from the ESPlay `v2.1-esplay-micro` source tree and updated for ESP-IDF 5.5+/6.x, the current `esplay-sdk` HAL and AppFS launcher workflow.

## Features

- Built as an AppFS-installable emulator core (`build/esplay-nofrendo.emu`).
- Loads `.nes` (iNES) ROMs from `/sd/roms/nes`.
- Built-in ROM selection menu on startup.
- Redesigned in-game menu: Continue, Save State, Load State, Reset Console, Volume, Brightness, Save & ROM Menu, Exit to Launcher.
- Save states/RTC data under `/sd/esplay/data/nes`; emulator settings under `/sd/esplay/nofrendo.cfg` (no NVS writes, safe from AppFS).
- Optimized for the ESPlay hardware: 80 MHz flash/PSRAM, 60 MHz LCD SPI, direct DMA strip rendering, I2S audio with expanded DMA buffering and automatic frameskip to keep 60 Hz audio timing.

## SD card layout

```
/sd/
├── roms/
│   └── nes/      # .nes ROM files
└── esplay/
    ├── nofrendo.cfg
    └── data/nes/ # .sav / .nes.sav state and battery files
```

Upload ROMs through the launcher web file manager (`http://192.168.4.1`) into `roms/nes`.

## Building

Requires ESP-IDF v5.5.x or newer (verified with ESP-IDF v6.1). From the repository root:

```sh
cd esplay-nofrendo
idf.py set-target esp32
idf.py build
```

Outputs:

- `build/esplay-nofrendo.bin`
- `build/esplay-nofrendo.emu` (copy for AppFS installation)

The project uses the shared `../esplay-sdk` components and the same custom `partitions.csv` layout / partition table offset (`0x9000`, MD5 disabled) as the launcher.

## Installing into AppFS

1. Build and flash the launcher.
2. Connect to `ESPLAY` Wi-Fi (`esplay123!`) and open `http://192.168.4.1`.
3. Go to **Installed Apps**, select `esplay-nofrendo/build/esplay-nofrendo.emu`, and install it as `esplay-nofrendo.emu` (listed under **Games**).
4. Launch from the launcher and choose a `.nes` ROM.

## Controls

### ROM selection menu

- **Up / Down**: select a ROM
- **A**: start ROM (or rescan when the folder is empty)
- **B**: exit to the launcher

### In game

- **D-pad**: NES D-pad
- **A / B**: NES A / B
- **START / SELECT**: NES Start / Select
- **MENU**: open the in-game menu; hold for about 2 seconds to power off

Provide your own ROM files; no ROMs are included.
