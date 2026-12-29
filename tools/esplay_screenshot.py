#!/usr/bin/env python3
"""Capture a screenshot from ESPlay Launcher / GNUBoy / NoFrendo over UART.

The firmware streams screenshots over UART0 using framed ASCII lines:

  SHOT_BEGIN <w> <h> RLE16
  SHOT_RECT <x> <y> <w> <h>
  SHOT_DATA <base64>
  SHOT_END

Each rectangle contains RGB565 pixels compressed as 3-byte RLE runs:
(count, pixel_low, pixel_high).

Usage:
  python tools/esplay_screenshot.py --port COM8 --out screenshot.png
  python tools/esplay_screenshot.py --port COM8 --out screenshot.png --hotkey

Default mode sends the serial command "screenshot" after opening the port.
Use --hotkey to wait for the device's L+R hold hotkey instead (useful if
opening the port resets the board; keep the script running, launch the app,
then hold L+R for about 1 second).
"""

import argparse
import base64
import binascii
import struct
import sys
import time
import zlib


def png_chunk(tag, data):
    return (
        struct.pack(">I", len(data))
        + tag
        + data
        + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    )


def write_png(path, width, height, pixels):
    raw = bytearray()
    for y in range(height):
        raw.append(0)  # filter type 0
        row = pixels[y * width:(y + 1) * width]
        for p in row:
            r5 = (p >> 11) & 0x1F
            g6 = (p >> 5) & 0x3F
            b5 = p & 0x1F
            r = (r5 << 3) | (r5 >> 2)
            g = (g6 << 2) | (g6 >> 4)
            b = (b5 << 3) | (b5 >> 2)
            raw.extend((r, g, b))

    data = b"\x89PNG\r\n\x1a\n"
    data += png_chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    data += png_chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    data += png_chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(data)


def decode_rect(raw_rle, width, height):
    """Decode RLE runs into row-major RGB565 pixels."""
    runs = len(raw_rle) // 3
    out = []
    for i in range(runs):
        count = raw_rle[i * 3]
        lo = raw_rle[i * 3 + 1]
        hi = raw_rle[i * 3 + 2]
        if count == 0:
            continue
        out.extend([(hi << 8) | lo] * count)
    expected = width * height
    if len(out) < expected:
        out.extend([0] * (expected - len(out)))
    return out[:expected]


def main():
    ap = argparse.ArgumentParser(description="ESPlay UART screenshot capture")
    ap.add_argument("--port", default="COM8", help="serial port (default COM8)")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--out", default="esplay_screenshot.png")
    ap.add_argument("--timeout", type=float, default=90.0)
    ap.add_argument(
        "--delay",
        type=float,
        default=0.3,
        help="seconds to wait after opening the port before sending 'screenshot'",
    )
    ap.add_argument(
        "--hotkey",
        action="store_true",
        help="do not send the 'screenshot' command; wait for L+R hotkey on device",
    )
    ap.add_argument(
        "--width", type=int, default=320, help="fallback width if header missing"
    )
    ap.add_argument(
        "--height", type=int, default=240, help="fallback height if header missing"
    )
    args = ap.parse_args()

    import serial  # pyserial

    ser = serial.Serial(args.port, args.baud, timeout=0.2)
    try:
        try:
            ser.dtr = False
            ser.rts = False
        except Exception:
            pass
        time.sleep(0.1)
        ser.reset_input_buffer()
        next_cmd = time.time() + args.delay
        cmd_sent = args.hotkey
        if args.hotkey:
            print("waiting for L+R screenshot hotkey on device...")
        else:
            print("sending screenshot command (retrying until device/app responds)...")

        width = args.width
        height = args.height
        canvas = [0] * (width * height)
        covered = bytearray(width * height)
        rects = 0
        started = False
        ended = False
        cur_rect = None
        cur_data = bytearray()
        deadline = time.time() + args.timeout

        def finish_rect():
            nonlocal cur_rect, cur_data, rects
            if cur_rect is None:
                return
            x, y, w, h = cur_rect
            raw = bytes(cur_data)
            # base64 chunks are decoded per-line on receipt; cur_data is bytes.
            pixels = decode_rect(raw, w, h)
            for ry in range(h):
                cy = y + ry
                if cy < 0 or cy >= height:
                    continue
                base = cy * width + x
                pbase = ry * w
                for rx in range(w):
                    cx = x + rx
                    if cx < 0 or cx >= width:
                        continue
                    canvas[base + rx] = pixels[pbase + rx]
                    covered[base + rx] = 1
            rects += 1
            cur_rect = None
            cur_data = bytearray()

        while time.time() < deadline and not ended:
            if not cmd_sent and time.time() >= next_cmd:
                ser.write(b"screenshot\n")
                ser.flush()
                next_cmd = time.time() + 1.0
                cmd_sent = True
            raw_line = ser.readline()
            if not raw_line:
                if not started and not args.hotkey:
                    # First command may have been sent before the app finished booting.
                    cmd_sent = False
                continue
            try:
                line = raw_line.decode("ascii", "ignore").strip()
            except Exception:
                continue
            if line.startswith("SHOT_REQUESTED"):
                print("device acknowledged screenshot request")
            elif line.startswith("SHOT_BEGIN"):
                parts = line.split()
                if len(parts) >= 3:
                    try:
                        width = int(parts[1])
                        height = int(parts[2])
                        canvas = [0] * (width * height)
                        covered = bytearray(width * height)
                    except ValueError:
                        pass
                started = True
                print(f"capture started: {width}x{height}")
            elif line.startswith("SHOT_RECT"):
                finish_rect()
                parts = line.split()
                if len(parts) == 5:
                    try:
                        cur_rect = tuple(int(v) for v in parts[1:5])
                        cur_data = bytearray()
                    except ValueError:
                        cur_rect = None
            elif line.startswith("SHOT_DATA"):
                payload = line[len("SHOT_DATA"):].strip()
                if cur_rect is not None and payload:
                    try:
                        cur_data.extend(base64.b64decode(payload, validate=False))
                    except (binascii.Error, ValueError):
                        pass
            elif line.startswith("SHOT_END"):
                finish_rect()
                ended = True
                break
            elif started and ("SHOT_" in line or "screenshot" in line.lower()):
                print("ignored:", line[:80])

        finish_rect()

        have = sum(covered)
        total = width * height
        if not started or rects == 0:
            print("No screenshot received. Is the screenshot-enabled firmware running?")
            return 1
        print(f"received {rects} rectangles, coverage {have}/{total} pixels")
        write_png(args.out, width, height, canvas)
        print(f"saved {args.out}")
        return 0 if ended else 2
    finally:
        ser.close()


if __name__ == "__main__":
    sys.exit(main())
