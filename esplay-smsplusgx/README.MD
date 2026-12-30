# ESPlay SMS Plus GX (Sega Master System / Game Gear)

Sega Master System and Game Gear emulator for ESPlay Micro (ESP32 WROVER with PSRAM), ported from the ESPlay `v2.1-esplay-micro` source tree (SMS Plus GX) and updated for ESP-IDF 5.5+/6.x, the current `esplay-sdk` HAL and the AppFS launcher workflow.

## Features

- Built as an AppFS-installable emulator core (`build/esplay-smsplusgx.emu`).
- ROM browser with SMS (`/sd/roms/sms`, `.sms`) and Game Gear (`/sd/roms/gg`, `.gg`) tabs (L/R switches console).
- Redesigned in-game menu: Continue, Save State, Load State, Reset Console, Volume, Brightness, Save & ROM Menu, Exit to Launcher.
- Save states and battery SRAM under `/sd/esplay/data/sms` and `/sd/esplay/data/gg`; settings in `/sd/esplay/smsplusgx.cfg` (no NVS writes, safe from AppFS).
- Optimized for ESPlay hardware: 80 MHz flash/PSRAM, 60 MHz LCD SPI, direct DMA strip rendering, non-blocking video frame dropping, I2S audio with expanded DMA buffering and automatic frameskip.
- Serial/UART screenshot support (same protocol as launcher/GNUBoy/NoFrendo) and L+R hold hotkey where applicable.

## SD card layout

```
/sd/
├── roms/
│   ├── sms/      # .sms Master System ROMs
│   └── gg/       # .gg Game Gear ROMs
└── esplay/
    ├── smsplusgx.cfg
    └── data/
        ├── sms/  # .sav battery and .state files
        └── gg/   # .sav battery and .state files
```

Upload ROMs through the launcher web file manager (`http://192.168.4.1`).

## Building

Requires ESP-IDF v5.5.x or newer (verified with ESP-IDF v6.1). From the repository root:

```sh
cd esplay-smsplusgx
idf.py set-target esp32
idf.py build
```

Outputs:

- `build/esplay-smsplusgx.bin`
- `build/esplay-smsplusgx.emu` (copy for AppFS installation)

Uses the shared `../esplay-sdk` components and the same custom `partitions.csv` layout / partition table offset (`0x9000`, MD5 disabled) as the launcher.

## Installing into AppFS

1. Build and flash the launcher.
2. Connect to `ESPLAY` Wi-Fi (`esplay123!`) and open `http://192.168.4.1`.
3. Go to **Installed Apps**, select `esplay-smsplusgx/build/esplay-smsplusgx.emu`, and install it as `esplay-smsplusgx.emu` (listed under **Games**).
4. Launch from the launcher and choose a ROM.

## Controls

### ROM selection menu

- **Up / Down**: select a ROM
- **Left / Right**: switch SMS / Game Gear folder
- **A**: start ROM (or rescan when empty)
- **B**: exit to the launcher

### In game

- **D-pad**: direction
- **A / B**: buttons 2 / 1
- **START / SELECT**: Start / Pause
- **MENU**: open the in-game menu; hold for about 2 seconds to power off

Provide your own ROM files; no ROMs are included.
