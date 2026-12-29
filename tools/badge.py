#!/usr/bin/env python3
"""Build a "wang" frame for an LSLED / Badge Magic LED badge and optionally send it over USB HID or BLE.

Frame layout (same bytes over BLE and USB; BLE cuts it in 16-byte writes, USB in 64-byte reports):
  0x00  5    "wang\\0"
  0x05  1    brightness: 0x00 = 100 %, 0x10 = 75 %, 0x20 = 50 %, 0x40 = 25 %
  0x06  1    flash bits, bit n = message n
  0x07  1    marquee (border) bits
  0x08  8    per message: speed (0-7, shown as 1-8 in the app) << 4 | mode (0-8)
  0x10  16   per message: width in 8-pixel columns, big-endian 16-bit
  0x20  6    zeros
  0x26  6    year % 256, month, day, hour, minute, second
  0x2C  20   zeros
  0x40  11*N bitmap: 11 bytes per 8-pixel column block, top row first, MSB = left pixel

A message is either text or a picture file (png, gif, bmp, ...). Lit pixels are the bright ones.
An animated file becomes film frames side by side for mode "animation". The factory firmware takes 48 columns
per frame and shows the first 44 (seen 2026-12-28: 44-column frames drift 4 columns a frame); the open firmware 44.

Usage:
  badge.py "Name"                        show the frame, send nothing
  badge.py "Name" --send /dev/hidraw0    send it over USB
  badge.py "One" "Two" --mode fixed --speed 4
  badge.py horse.gif --send /dev/hidraw0 animated file: mode "animation" unless --mode is given
  badge.py "Name" logo.png --ble         two messages over BLE
"""
import argparse
import asyncio
import datetime
import json
import os
import sys
import time

MODES = ["left", "right", "up", "down", "fixed", "animation", "snowflake", "picture", "laser"]
ROWS = 11
DISPLAY_COLS = 44
MAX_FRAME = 8192  # led-name-badge-ls32: the badge's memory holds 8192 bytes; more "damages the display"
FONT_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "font.json")
IMAGE_EXT = (".png", ".gif", ".bmp", ".webp", ".jpg", ".jpeg", ".pbm")


def text_bitmap(text):
    font = json.load(open(FONT_FILE, encoding="utf-8"))
    missing = [c for c in text if c not in font]
    if missing:
        sys.exit(f"no glyph for: {''.join(missing)}")
    return b"".join(bytes.fromhex(font[c]) for c in text)


def _lit(im, invert):
    """One picture frame -> mode "L" image where 255 = LED on. Transparent pixels are off."""
    from PIL import Image
    rgba = im.convert("RGBA")
    back = Image.new("RGBA", rgba.size, (255, 255, 255, 255) if invert else (0, 0, 0, 255))
    grey = Image.alpha_composite(back, rgba).convert("L")
    return grey.point(lambda v: 255 if ((v <= 127) if invert else (v > 127)) else 0)


def _fit(im, max_w, threshold=127):
    """Scale down to 11 rows (and max_w columns, if given), keeping the proportions. A pixel is lit when the
    lit share of the area it covers is above threshold/255: lower keeps thin lines, higher keeps shapes slim."""
    from PIL import Image
    w, h = im.size
    scale = min(1.0, ROWS / h, (max_w / w) if max_w else 1.0)
    if scale < 1.0:
        im = im.resize((max(1, round(w * scale)), max(1, round(h * scale))), Image.BOX).point(
            lambda v: 255 if v > threshold else 0)
    return im


def strip_bitmap(strip):
    """Mode "L" image, 11 rows high -> badge bitmap (width padded to a multiple of 8)."""
    w = strip.width
    px = strip.load()
    out = bytearray()
    for b in range(-(-w // 8)):
        for r in range(ROWS):
            v = 0
            for bit in range(8):
                x = b * 8 + bit
                if x < w and px[x, r]:
                    v |= 0x80 >> bit
            out.append(v)
    return bytes(out)


def image_bitmap(path, frame_width, invert=False, crop=False, threshold=127, loops=1):
    """Returns (bitmap, animated). An animated file is laid out as frames of frame_width columns.
    crop: cut away the unlit border first (the same cut for every frame), so the subject fills the 11 rows."""
    from PIL import Image
    im = Image.open(path)
    n = getattr(im, "n_frames", 1)
    lit, durations = [], []
    for i in range(n):
        im.seek(i)
        lit.append(_lit(im, invert))
        durations.append(im.info.get("duration") or 0)
    if n > 1 and min(durations) > 0:
        # a frame shown longer than the shortest one is stored several times (PIL also merges identical
        # neighbouring frames into one long frame when it writes a GIF: this undoes that)
        base = min(durations)
        lit = [f for f, d in zip(lit, durations) for _ in range(max(1, round(d / base)))]
    if crop:
        boxes = [b for b in (f.getbbox() for f in lit) if b]
        if boxes:
            box = (min(b[0] for b in boxes), min(b[1] for b in boxes),
                   max(b[2] for b in boxes), max(b[3] for b in boxes))
            lit = [f.crop(box) for f in lit]
    if n == 1:
        one = _fit(lit[0], None, threshold)
        strip = Image.new("L", (one.width, ROWS))
        strip.paste(one, (0, (ROWS - one.height) // 2))
        return strip_bitmap(strip), False
    frames = []
    for f in lit:
        one = _fit(f, min(frame_width, DISPLAY_COLS), threshold)
        frame = Image.new("L", (frame_width, ROWS))
        # centre it on the columns the display really has: a 48-column frame shows its first 44 columns
        frame.paste(one, (max(0, (min(frame_width, DISPLAY_COLS) - one.width) // 2), (ROWS - one.height) // 2))
        frames.append(frame)
    frames = frames * loops
    if len(frames) * frame_width % 8:
        # the data comes in blocks of 8 columns and padding would show as an extra empty frame: if the film
        # already ends on an empty frame, hold that one frame longer; otherwise play the whole film twice
        frames = frames + [frames[-1]] if frames[-1].getbbox() is None else frames * 2
    strip = Image.new("L", (len(frames) * frame_width, ROWS))
    for i, frame in enumerate(frames):
        strip.paste(frame, (i * frame_width, 0))
    return strip_bitmap(strip), True


def build(bitmaps, modes, speed, flash, marquee, now=None, brightness=100):
    """bitmaps: 1 to 8 badge bitmaps (bytes, 11 per 8-pixel block). modes: one mode name per bitmap,
    or one name for all. speed is the wire value 0-7, one for all or one per bitmap."""
    if isinstance(modes, str):
        modes = [modes] * len(bitmaps)
    speeds = [speed] * len(bitmaps) if isinstance(speed, int) else list(speed)
    speeds += [speeds[-1]] * (len(bitmaps) - len(speeds))
    if not 1 <= len(bitmaps) <= 8:
        sys.exit("1 to 8 messages")
    n = len(bitmaps)
    now = now or datetime.datetime.now()
    head = bytearray(64)
    head[0:6] = b"wang\0\0"
    head[5] = {100: 0x00, 75: 0x10, 50: 0x20, 25: 0x40}[brightness]
    head[6] = (1 << n) - 1 if flash else 0
    head[7] = (1 << n) - 1 if marquee else 0
    for i in range(n):
        head[8 + i] = (speeds[i] << 4) | MODES.index(modes[i])
        head[16 + 2 * i:18 + 2 * i] = (len(bitmaps[i]) // ROWS).to_bytes(2, "big")
    head[0x26:0x2C] = bytes([now.year % 256, now.month, now.day, now.hour, now.minute, now.second])
    frame = bytes(head) + b"".join(bitmaps)
    if len(frame) > MAX_FRAME:
        sys.exit(f"frame is {len(frame)} bytes, the badge holds {MAX_FRAME}: nothing sent")
    return frame


def pad(frame, width):
    return frame + bytes(-len(frame) % width)


def show(frame, labels, frame_width, max_cols=180):
    print(f"frame: {len(frame)} bytes, {len(labels)} message(s)")
    for off in range(0, min(len(frame), 96), 16):
        print(f"  {off:04x}  {frame[off:off + 16].hex(' ')}")
    if len(frame) > 96:
        print(f"  ...   ({len(frame) - 96} more bytes of pixels)")
    off = 64
    for i, label in enumerate(labels):
        blocks = int.from_bytes(frame[16 + 2 * i:18 + 2 * i], "big")
        mode = MODES[frame[8 + i] & 0x0F]
        print(f"\n{label}: {blocks * 8} columns, mode {mode}, speed {(frame[8 + i] >> 4) + 1}")
        rows = [""] * ROWS
        for b in range(blocks):
            glyph = frame[off:off + ROWS]
            off += ROWS
            for r in range(ROWS):
                rows[r] += "".join("#" if glyph[r] & (0x80 >> bit) else "." for bit in range(8))
        if mode == "animation":
            rows = ["|".join(r[x:x + frame_width] for x in range(0, len(r), frame_width)) for r in rows]
        print("\n".join("  " + r[:max_cols] + (" ..." if len(r) > max_cols else "") for r in rows))


def send_hid(frame, dev):
    data = pad(frame, 64)
    fd = os.open(dev, os.O_RDWR)
    try:
        for off in range(0, len(data), 64):
            # hidraw: first byte is the report number (0 = the device uses no report numbers)
            os.write(fd, b"\0" + data[off:off + 64])
            time.sleep(0.1)
    finally:
        os.close(fd)
    print(f"sent {len(data)} bytes in {len(data) // 64} report(s) to {dev}")


FEE0 = "0000fee0-0000-1000-8000-00805f9b34fb"
FEE1 = "0000fee1-0000-1000-8000-00805f9b34fb"


async def ble_scan(seconds=10):
    from bleak import BleakScanner
    found = await BleakScanner.discover(timeout=seconds, return_adv=True)
    hits = [(d, adv) for d, adv in found.values() if FEE0 in [u.lower() for u in adv.service_uuids]]
    hits.sort(key=lambda h: -h[1].rssi)
    for d, adv in hits:
        print(f"  {d.address}  rssi {adv.rssi}  name {adv.local_name!r}  uuids {adv.service_uuids}"
              f"  mfr {dict((k, v.hex()) for k, v in adv.manufacturer_data.items())}")
    return hits


async def send_ble(frame, address=None):
    from bleak import BleakClient
    if not address:
        print("scanning 10 s for service fee0 ...")
        hits = await ble_scan()
        if not hits:
            sys.exit("no badge advertising fee0: is it in Bluetooth mode?")
        address = hits[0][0].address
    data = pad(frame, 16)
    total = len(data) // 16
    async with BleakClient(address, timeout=20) as c:
        print(f"connected to {address}")
        t0 = time.time()
        for i in range(total):
            try:
                await c.write_gatt_char(FEE1, data[i * 16:i * 16 + 16], response=True)
            except Exception as e:
                sys.exit(f"write {i + 1} of {total} failed ({type(e).__name__} {e}): "
                         "the badge now holds half a frame, send a complete one again")
            await asyncio.sleep(0.05)
        print(f"wrote {len(data)} bytes in {total} writes of 16, {time.time() - t0:.1f} s")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("message", nargs="*", help="text or a picture file, one message per argument, up to 8")
    p.add_argument("--mode", help='default: "left", or "animation" for an animated file. One name, or one per '
                   'message separated by commas ("-" = the default for that message): ' + ", ".join(MODES))
    p.add_argument("--speed", default="5",
                   help="1 (slowest) to 8 (fastest), as in the app; sent as 0-7. One value, or one per message "
                        "separated by commas (the last one is used for the rest)")
    p.add_argument("--flash", action="store_true")
    p.add_argument("--marquee", action="store_true")
    p.add_argument("--brightness", type=int, choices=[25, 50, 75, 100], default=100)
    p.add_argument("--invert", action="store_true", help="pictures: dark pixels are lit instead of bright ones")
    p.add_argument("--crop", action="store_true", help="pictures: cut away the empty border before scaling")
    p.add_argument("--threshold", type=int, default=127, metavar="0-254",
                   help="pictures: how much of a pixel's area must be lit, of 255 (default 127; lower keeps thin lines)")
    p.add_argument("--loops", type=int, default=1, help="animated files: store the frames this many times in a row")
    p.add_argument("--frame-width", type=int, default=48,
                   help="columns the firmware takes per film frame: 48 for the factory firmware (it shows the "
                        "first 44), 44 for FOSSASIA's open firmware")
    p.add_argument("--send", metavar="HIDRAW", help="send over USB HID, e.g. /dev/hidraw0")
    p.add_argument("--out", metavar="FILE", help="write the unpadded frame to a file")
    p.add_argument("--ble", nargs="?", const="", metavar="ADDR",
                   help="send over BLE (scan for fee0, or give the address)")
    p.add_argument("--scan", action="store_true", help="only list badges advertising fee0")
    a = p.parse_args()
    if a.scan:
        asyncio.run(ble_scan())
        return
    if not a.message:
        p.error("give at least one message")

    want = (a.mode or "-").split(",")
    want += [want[-1]] * (len(a.message) - len(want))
    for w in want:
        if w != "-" and w not in MODES:
            p.error(f"unknown mode {w!r}")
    bitmaps, modes, labels = [], [], []
    for m, w in zip(a.message, want):
        if m.lower().endswith(IMAGE_EXT) and os.path.isfile(m):
            bitmap, animated = image_bitmap(m, a.frame_width, a.invert, a.crop, a.threshold, a.loops)
            bitmaps.append(bitmap)
            modes.append(w if w != "-" else ("animation" if animated else "left"))
            labels.append(os.path.basename(m))
        else:
            bitmaps.append(text_bitmap(m))
            modes.append(w if w != "-" else "left")
            labels.append(repr(m))

    try:
        speeds = [int(v) for v in a.speed.split(",")]
        assert speeds and all(1 <= v <= 8 for v in speeds)
    except (ValueError, AssertionError):
        p.error("--speed takes values from 1 to 8")
    frame = build(bitmaps, modes, [v - 1 for v in speeds], a.flash, a.marquee, brightness=a.brightness)
    show(frame, labels, a.frame_width)
    if a.out:
        open(a.out, "wb").write(frame)
    if a.send:
        send_hid(frame, a.send)
    if a.ble is not None:
        asyncio.run(send_ble(frame, a.ble or None))


if __name__ == "__main__":
    main()
