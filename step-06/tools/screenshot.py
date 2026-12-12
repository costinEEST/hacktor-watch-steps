#!/usr/bin/env python3
"""Take screenshots of the watch over its USB console.

The firmware must be built with CONFIG_HACKTOR_SCREENSHOT=y, which adds the
"shot" shell command. Steps are run in order, in one serial session:

    @shot FILE.png     save what is on the screen now
    @sleep SECONDS     wait
    anything else      is typed into the watch shell

    python3 tools/screenshot.py /dev/cu.usbmodem2101 \\
        @shot face.png "notify Pizza is here" @sleep 1 @shot notify.png

Opening the serial port restarts the watch on most computers, so the script
first waits for it to boot (--boot).
"""

from __future__ import annotations

import argparse
import re
import struct
import sys
import time
import zlib

import serial

ANSI = re.compile(rb"\x1b\[[0-9;?]*[A-Za-z]")
ROW = re.compile(rb"=([0-9a-f]+)\s*$")

class Console:
    def __init__(self, port_name: str):
        self.port = serial.Serial()
        self.port.port = port_name
        self.port.baudrate = 115200
        self.port.timeout = 0.05
        self.port.dtr = False
        self.port.rts = False
        self.port.open()
        self.pending = b""

    def lines(self, seconds: float):
        """Yield complete lines as they arrive, for up to `seconds`."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            self.pending += self.port.read(8192)
            while b"\n" in self.pending:
                line, self.pending = self.pending.split(b"\n", 1)
                yield ANSI.sub(b"", line).rstrip(b"\r")

    def drain(self, seconds: float) -> None:
        for _ in self.lines(seconds):
            pass

    def send(self, command: str) -> None:
        self.port.write(b"\r\n")
        self.drain(0.15)
        self.port.write(command.encode("ascii") + b"\r\n")

def capture(console: Console, timeout: float) -> tuple[int, int, bytearray]:
    """Run 'shot' and return (width, height, RGB888 pixels)."""
    console.send("shot")
    width = height = 0
    pixels = bytearray()
    area = None
    row_y = 0
    for line in console.lines(timeout):
        if line.endswith(b"@END"):
            if width == 0:
                break
            return width, height, pixels
        marker = line.find(b"@SHOT ")
        if marker >= 0:
            width, height = (int(part) for part in line[marker + 6:].split()[:2])
            pixels = bytearray(width * height * 3)
            continue
        marker = line.find(b"@A ")
        if marker >= 0 and width:
            area = [int(part) for part in line[marker + 3:].split()[:4]]
            row_y = area[1]
            continue
        match = ROW.search(line)
        if match and area is not None:
            raw = bytes.fromhex(match.group(1).decode("ascii"))
            x = area[0]
            for i in range(0, len(raw) - 1, 2):
                value = raw[i] | (raw[i + 1] << 8)          # RGB565, low byte first
                red, green, blue = value >> 11, (value >> 5) & 0x3F, value & 0x1F
                if 0 <= x < width and 0 <= row_y < height:
                    offset = (row_y * width + x) * 3
                    pixels[offset] = (red << 3) | (red >> 2)
                    pixels[offset + 1] = (green << 2) | (green >> 4)
                    pixels[offset + 2] = (blue << 3) | (blue >> 2)
                x += 1
            row_y += 1
    raise RuntimeError("no screenshot received: is the firmware built with "
                       "CONFIG_HACKTOR_SCREENSHOT=y?")

def write_png(path: str, width: int, height: int, rgb: bytes, scale: int, round_mask: bool,
              bezel: int = 0) -> None:
    """Write an RGBA PNG. With a bezel, a dark ring is drawn around the round screen."""
    screen = width * scale
    size = screen + 2 * bezel
    radius = screen / 2.0
    centre = size / 2.0
    case_colour = bytes((0x23, 0x27, 0x2E, 255))
    rim_colour = bytes((0x4A, 0x50, 0x59, 255))
    clear = bytes(4)

    rows = bytearray()
    for y in range(size):
        rows.append(0)  # PNG filter type: none
        dy = y + 0.5 - centre
        for x in range(size):
            dx = x + 0.5 - centre
            distance2 = dx * dx + dy * dy
            inside_square = bezel <= x < bezel + screen and bezel <= y < bezel + screen
            if inside_square and (not round_mask or distance2 <= radius * radius):
                src = (((y - bezel) // scale) * width + (x - bezel) // scale) * 3
                rows += rgb[src:src + 3]
                rows.append(255)
            elif bezel and distance2 <= (radius + bezel) ** 2:
                rows += rim_colour if distance2 > (radius + bezel - 2) ** 2 else case_colour
            else:
                rows += clear

    def chunk(kind: bytes, data: bytes) -> bytes:
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    with open(path, "wb") as png:
        png.write(b"\x89PNG\r\n\x1a\n")
        png.write(chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)))
        png.write(chunk(b"IDAT", zlib.compress(bytes(rows), 9)))
        png.write(chunk(b"IEND", b""))

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("port", help="serial port of the watch")
    parser.add_argument("steps", nargs="+", help="@shot FILE.png, @sleep SECONDS, or a shell command")
    parser.add_argument("--boot", type=float, default=5.0,
                        help="seconds to wait after opening the port (default 5)")
    parser.add_argument("--scale", type=int, default=2, help="enlarge the image (default 2)")
    parser.add_argument("--square", action="store_true",
                        help="keep the corners instead of masking to the round screen")
    parser.add_argument("--bezel", type=int, default=0, metavar="PIXELS",
                        help="draw a dark watch case of this width around the screen")
    args = parser.parse_args()

    console = Console(args.port)
    console.drain(args.boot)

    steps = iter(args.steps)
    for step in steps:
        if step == "@shot":
            path = next(steps)
            width, height, rgb = capture(console, timeout=60)
            write_png(path, width, height, rgb, args.scale, not args.square, args.bezel)
            size = width * args.scale + 2 * args.bezel
            print(f"saved {path} ({size}x{size})")
        elif step == "@sleep":
            console.drain(float(next(steps)))
        else:
            console.send(step)
            console.drain(0.5)
    return 0

if __name__ == "__main__":
    try:
        sys.exit(main())
    except (RuntimeError, StopIteration, serial.SerialException) as error:
        print(f"error: {error}", file=sys.stderr)
        sys.exit(1)
