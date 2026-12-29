#!/usr/bin/env python3
"""Install the ESPlay 3.0 launcher firmware to an ESP32 board over USB serial.

Usage:
  python install_launcher.py --port COM8
  python install_launcher.py --port /dev/ttyUSB0
  python install_launcher.py --port COM8 --app-only
  python install_launcher.py --port COM8 --file esplay-launcher-full.bin

By default this downloads the latest release asset `esplay-launcher-full.bin`
(or uses a local copy next to this script) and flashes the complete firmware
(bootloader + partition table + launcher) at offset 0x0.

Use --app-only to flash only `launcher.bin` at offset 0x20000, which requires a
compatible bootloader/partition table already present on the device.

Requirements:
  pip install esptool pyserial
"""

import argparse
import json
import os
import subprocess
import sys
import tempfile
import urllib.request

REPO = "pebri86/esplay-retro-emulation"
FULL_ASSET = "esplay-launcher-full.bin"
APP_ASSET = "launcher.bin"


def die(msg, code=1):
    print(f"error: {msg}", file=sys.stderr)
    sys.exit(code)


def find_local(name):
    candidates = [
        os.path.join(os.path.dirname(os.path.abspath(__file__)), name),
        os.path.join(os.getcwd(), name),
    ]
    for c in candidates:
        if os.path.isfile(c):
            return c
    return None


def release_info(tag):
    if tag and tag != "latest":
        url = f"https://api.github.com/repos/{REPO}/releases/tags/{tag}"
    else:
        url = f"https://api.github.com/repos/{REPO}/releases/latest"
    req = urllib.request.Request(url, headers={"User-Agent": "esplay-installer"})
    try:
        with urllib.request.urlopen(req, timeout=30) as r:
            return json.load(r)
    except Exception as e:
        die(f"cannot query GitHub release: {e}")


def download_asset(name, tag, out_dir):
    info = release_info(tag)
    asset = None
    for a in info.get("assets", []):
        if a.get("name") == name:
            asset = a
            break
    if not asset:
        die(f"asset '{name}' not found in release {info.get('tag_name', '?')}")
    dest = os.path.join(out_dir, name)
    print(f"Downloading {name} from release {info.get('tag_name', '?')}...")
    req = urllib.request.Request(
        asset["browser_download_url"], headers={"User-Agent": "esplay-installer"}
    )
    with urllib.request.urlopen(req, timeout=120) as r, open(dest, "wb") as f:
        while True:
            chunk = r.read(65536)
            if not chunk:
                break
            f.write(chunk)
    return dest


def detect_port():
    try:
        from serial.tools import list_ports

        ports = [p.device for p in list_ports.comports()]
        if len(ports) == 1:
            return ports[0]
        if ports:
            print("Available serial ports: " + ", ".join(ports))
    except Exception:
        pass
    return None


def flash(port, baud, image, offset, chip="esp32"):
    cmd = [
        sys.executable,
        "-m",
        "esptool",
        "--chip",
        chip,
        "--port",
        port,
        "--baud",
        str(baud),
        "--before",
        "default-reset",
        "--after",
        "hard-reset",
        "write-flash",
        offset,
        image,
    ]
    print("Running:", " ".join(cmd))
    try:
        subprocess.run(cmd, check=True)
    except subprocess.CalledProcessError as e:
        die(
            f"esptool failed ({e}). Make sure esptool is installed: "
            "pip install esptool pyserial"
        )


def main():
    ap = argparse.ArgumentParser(description="Flash ESPlay 3.0 launcher firmware")
    ap.add_argument("--port", help="serial port, e.g. COM8 or /dev/ttyUSB0")
    ap.add_argument("--baud", type=int, default=460800)
    ap.add_argument(
        "--app-only",
        action="store_true",
        help="flash only launcher.bin at 0x20000 instead of full merged image",
    )
    ap.add_argument("--file", help="local firmware file to flash instead of download")
    ap.add_argument(
        "--tag",
        default="latest",
        help="GitHub release tag to download from (default: latest)",
    )
    ap.add_argument("--chip", default="esp32")
    args = ap.parse_args()

    port = args.port or detect_port()
    if not port:
        die("serial port not specified; pass --port COM8 (or /dev/ttyUSB0)")

    asset_name = APP_ASSET if args.app_only else FULL_ASSET
    offset = "0x20000" if args.app_only else "0x0"
    image = args.file or find_local(asset_name)
    tmpdir = None

    if not image:
        tmpdir = tempfile.mkdtemp(prefix="esplay_launcher_")
        image = download_asset(asset_name, args.tag, tmpdir)

    print(f"Flashing {image} at {offset} on {port} ...")
    flash(port, args.baud, image, offset, args.chip)
    print("Done. Launcher flashed.")


if __name__ == "__main__":
    main()
