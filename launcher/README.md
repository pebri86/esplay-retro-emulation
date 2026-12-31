# ESPlay 3.0 Launcher

ESP-IDF v5.5.x launcher for ESPlay Micro, built with LVGL 9.4.0. It manages AppFS applications/games, system settings, storage/battery info, and an embedded Wi-Fi web file manager.

## Features

- LVGL 9 UI with Home, Applications, Games, Settings, Wi-Fi, Wi-Fi Networks, Storage, Battery, and About pages.
- Gamepad navigation (D-pad, A, B, MENU, L/R).
- Wi-Fi modes selectable in **Settings > Wi-Fi**:
  - **Hotspot (AP)** with SSID `ESPLAY` and a configurable password (default `esplay123!`); open hotspot when the password is left empty.
  - **Connect (STA)** with network scanning, secured-network password entry, and automatic connection to the selected access point.
  - **Off** to disable Wi-Fi.
- On-screen keyboard navigated with D-pad/A/B for editing the hotspot password and STA network password (letters, digits, symbols, Shift, Space, Delete, Clear).
- File server can be enabled/disabled from **Settings > Wi-Fi > File Server**.
- Connection info card on the Wi-Fi page shows status, SSID, IP address, and web UI URL. In STA mode the assigned IP and `http://<ip>` are displayed when connected; in AP mode `http://192.168.4.1` is shown.
- Upload/delete files on the SD card and install/uninstall `.app` / `.emu` / `.game` packages in AppFS.
- Brightness, volume, Wi-Fi mode, hotspot password, STA credentials, and file server state persisted across reboots.
- Power-off via deep sleep and battery/charging monitoring.

## Project structure

```
launcher/
├── CMakeLists.txt          # Adds ../esplay-sdk via EXTRA_COMPONENT_DIRS
├── partitions.csv          # 16 MB flash layout (launcher, appfs, coredump)
├── sdkconfig.defaults      # Performance optimization, Montserrat fonts, 64 KB LVGL pool
├── components/
│   ├── appfs/              # AppFS filesystem component
│   └── file_server/        # HTTP server, embedded web_style.css/web_app.js
├── main/
│   ├── launcher_main.c     # System init, LVGL display/input, Wi-Fi AP/STA, file server, main loop
│   ├── ui.c / ui.h         # LVGL screens, on-screen keyboard, event handling
│   ├── apps.c / games.c    # UI image assets
│   ├── settings.c          # Settings UI image asset
│   └── fnmatch.c           # Glob filtering for app/game lists
└── managed_components/     # Fetched by the component manager (LVGL 9.4.0, etc.)
```

## Build

Requires ESP-IDF v5.5.x or newer (tested with 5.5.1 and 6.1).

```sh
idf.py set-target esp32
idf.py build
idf.py -p <PORT> flash monitor
```

The ESP Component Manager fetches LVGL 9.4.0 and `espressif/esp_lcd_ili9341` automatically. `sdkconfig.defaults` enables `CONFIG_COMPILER_OPTIMIZATION_PERF`, the Montserrat fonts used by the UI, and a 64 KB LVGL memory pool (`CONFIG_LV_MEM_SIZE_KILOBYTES=64`) required by the on-screen keyboard and scan list.

## Web file manager

Open **Settings > Wi-Fi** and make sure **File Server** is ON. Then either:

- Select **Hotspot** mode and connect a phone/computer to Wi-Fi SSID `ESPLAY` using the configured hotspot password (default `esplay123!`), then open `http://192.168.4.1`.
- Select **Connect** mode and choose a network under **Wi-Fi Networks**. Once connected, the Wi-Fi page shows the device IP and web UI URL (`http://<ip>`).

The Wi-Fi page connection card always shows the current status, SSID, IP address, and web UI URL.

Routes supported by the embedded server:

- `GET /` and directory browsing under `/sd`
- `POST /upload/<path>` - upload a file to the SD card (max 128 MB)
- `POST /delete/<path>` - delete a file from the SD card
- `POST /install/<name>` - install an application/emulator core into AppFS (e.g. `esplay-gnuboy.emu`)
- `POST /uninstall/<id>` - remove an application from AppFS
- `GET /appfs` - installed applications page
