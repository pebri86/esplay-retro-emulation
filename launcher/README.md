# ESPlay 3.0 Launcher

ESP-IDF v5.5.x launcher for ESPlay Micro, built with LVGL 9.4.0. It manages AppFS applications/games, system settings, storage/battery info, and an embedded Wi-Fi web file manager.

## Features

- LVGL 9 UI with Home, Applications, Games, Settings, Storage, Battery, and About pages.
- Gamepad navigation (D-pad, A, B, MENU, L/R).
- Wi-Fi AP `ESPLAY` / `esplay123!` with web UI at `http://192.168.4.1`.
- Upload/delete files on the SD card and install/uninstall `.app` / `.emu` / `.game` packages in AppFS.
- Brightness, volume, and Wi-Fi settings persisted across reboots.
- Power-off via deep sleep and battery/charging monitoring.

## Project structure

```
launcher/
├── CMakeLists.txt          # Adds ../esplay-sdk via EXTRA_COMPONENT_DIRS
├── partitions.csv          # 16 MB flash layout (launcher, appfs, coredump)
├── sdkconfig.defaults      # Performance optimization + Montserrat fonts
├── components/
│   ├── appfs/              # AppFS filesystem component
│   └── file_server/        # HTTP server, embedded web_style.css/web_app.js
├── main/
│   ├── launcher_main.c     # System init, LVGL display/input, Wi-Fi, main loop
│   ├── ui.c / ui.h         # LVGL screens and event handling
│   ├── apps.c / games.c    # UI image assets
│   ├── settings.c          # Settings persistence helpers
│   └── fnmatch.c           # Glob filtering for app/game lists
└── managed_components/     # Fetched by the component manager (LVGL 9.4.0, etc.)
```

## Build

Requires ESP-IDF v5.5.x (tested with 5.5.1).

```sh
idf.py set-target esp32
idf.py build
idf.py -p <PORT> flash monitor
```

The ESP Component Manager fetches LVGL 9.4.0 and `espressif/esp_lcd_ili9341` automatically. `sdkconfig.defaults` enables `CONFIG_COMPILER_OPTIMIZATION_PERF` and the Montserrat fonts used by the UI.

## Web file manager

Enable **Settings > Wi-Fi Hotspot**, connect to `ESPLAY` (password `esplay123!`), then open `http://192.168.4.1`.

Routes supported by the embedded server:

- `GET /` and directory browsing under `/sd`
- `POST /upload/<path>` - upload a file to the SD card (max 128 MB)
- `POST /delete/<path>` - delete a file from the SD card
- `POST /install/<name>` - install an application/emulator core into AppFS (e.g. `esplay-gnuboy.emu`)
- `POST /uninstall/<id>` - remove an application from AppFS
- `GET /appfs` - installed applications page
