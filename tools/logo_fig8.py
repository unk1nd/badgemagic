#!/usr/bin/env python3
"""XECAZ logo at twice the display size (88 x 22), with the 44 x 11 display flying a figure 8 over it.

  logo_fig8.py OUT.gif [--fps 15] [--period 6.0] [--solid] [--preview SHEET.png]

The letters are the block letters of logo_explode.py doubled, drawn as outlines to echo the wireframe original
(--solid fills them). One period is one full figure 8; the film loops without a jump.
"""
import argparse
import math
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from logo_explode import LETTERS  # noqa: E402

W, H = 44, 11


def big_logo(solid, scale=2.0):
    """The block letters enlarged by scale (2 or 1.5), as outlines unless solid. Returns an L image."""
    lw, lh = round(8 * scale), int(11 * scale + 0.5)
    gap = max(1, round(scale))
    bw, bh = 5 * lw + 4 * gap, lh
    mask = [[False] * bw for _ in range(bh)]
    for i, ch in enumerate("XECAZ"):
        small = Image.new("L", (8, 11), 0)
        sp = small.load()
        for r, row in enumerate(LETTERS[ch]):
            for c, v in enumerate(row):
                if v == "#":
                    sp[c, r] = 255
        # enlarge 6 times without blur, then average down: clean strokes also at 1.5 times
        big = small.resize((48, 66), Image.NEAREST).resize((lw, lh), Image.BOX)
        bp = big.load()
        for y in range(lh):
            for x in range(lw):
                if bp[x, y] >= 128:
                    mask[y][i * (lw + gap) + x] = True
    im = Image.new("L", (bw, bh), 0)
    px = im.load()
    for y in range(bh):
        for x in range(bw):
            if not mask[y][x]:
                continue
            edge = any(not (0 <= y + dy < bh and 0 <= x + dx < bw and mask[y + dy][x + dx])
                       for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)))
            if solid or edge:
                px[x, y] = 255
    return im


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("out")
    p.add_argument("--fps", type=float, default=15.0)
    p.add_argument("--period", type=float, default=6.0, help="seconds for one figure 8")
    p.add_argument("--solid", action="store_true")
    p.add_argument("--scale", type=float, default=2.0, help="logo size relative to the display: 2 or 1.5")
    p.add_argument("--preview")
    p.add_argument("--big-out", metavar="PNG", help="also save the enlarged logo itself (for tools/fxscene.py)")
    p.add_argument("--rotate", type=float, default=0.0, metavar="DEG",
                   help="rock the logo by up to this angle, twice per figure 8 (grey output, for our firmware)")
    p.add_argument("--gain", type=float, default=1.8, help="brightness boost for the thin rotated lines")
    a = p.parse_args()

    big = big_logo(a.solid, a.scale)
    BW, BH = big.size
    if a.big_out:
        big.save(a.big_out)
    n = max(8, round(a.period * a.fps))
    n += n % 2  # an even number of 44-column frames fills whole 8-column blocks
    frames, path = [], []
    for i in range(n):
        t = 2 * math.pi * i / n
        x = round((BW - W) / 2 * (1 - math.cos(t)))   # left -> right -> left
        y = round((BH - H) / 2 * (1 + math.sin(2 * t)))  # twice up and down: a lying 8
        path.append((x, y))
        if a.rotate:
            # 4 times oversampled: turn the logo about the middle of the display, cut out the display, average down
            ss = 4
            if i == 0:
                hi = big.resize((BW * ss, BH * ss), Image.NEAREST)
            ang = a.rotate * math.cos(2 * t)
            cx, cy = (x + W / 2) * ss, (y + H / 2) * ss
            rot = hi.rotate(ang, resample=Image.BICUBIC, center=(cx, cy))
            cut = rot.crop((round(cx - W * ss / 2), round(cy - H * ss / 2),
                            round(cx - W * ss / 2) + W * ss, round(cy - H * ss / 2) + H * ss))
            frames.append(cut.resize((W, H), Image.BOX).point(lambda v: min(255, round(v * a.gain))))
        else:
            frames.append(big.crop((x, y, x + W, y + H)))
    frames[0].save(a.out, save_all=True, append_images=frames[1:], duration=100, loop=0)
    print(f"{a.out}: {n} frames at {a.fps:g} fps = {n / a.fps:.1f} s per figure 8")
    if a.preview:
        s = 6
        sheet = Image.new("L", (BW * s, BH * s + 10 + 4 * (H * s + 6)), 70)
        sheet.paste(big.resize((BW * s, BH * s), Image.NEAREST), (0, 0))
        pick = [0, n // 8, n // 4, 3 * n // 8, n // 2, 5 * n // 8, 3 * n // 4, 7 * n // 8]
        for k, i in enumerate(pick):
            sheet.paste(frames[i].resize((W * s, H * s), Image.NEAREST),
                        ((k % 2) * (W * s + 6), BH * s + 10 + (k // 2) * (H * s + 6)))
        sheet.save(a.preview)
        print("viewport path (x, y) at eighths:", [path[i] for i in pick])


if __name__ == "__main__":
    main()
