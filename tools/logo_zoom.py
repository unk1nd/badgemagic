#!/usr/bin/env python3
"""XECAZ logo zooming in from one pixel while turning clockwise (grey GIF, 44x11). It ends upright at full size,
or with --through goes on past full size (upright at that moment) into the hollow of the C until almost dark.

  logo_zoom.py OUT.gif [--frames 13] [--ms 100] [--turns 1.0] [--still gfx/xecaz_still.png] [--preview PNG]
"""
import argparse
import math
from PIL import Image

W, H, SS = 44, 11, 8


def main():
    p = argparse.ArgumentParser()
    p.add_argument("out")
    p.add_argument("--frames", type=int, default=13)
    p.add_argument("--ms", type=int, default=100, help="time per frame (the badge stores multiples of 20 ms)")
    p.add_argument("--turns", type=float, default=1.0, help="clockwise turns during the zoom")
    p.add_argument("--still", default="gfx/xecaz_still.png")
    p.add_argument("--gain", type=float, default=1.6, help="brightness boost while the logo is small")
    p.add_argument("--through", type=float, default=0, metavar="X",
                   help="keep zooming to X times full size (try 9); 0 = stop at full size")
    p.add_argument("--preview")
    a = p.parse_args()

    logo = Image.open(a.still).convert("L").resize((W, H))
    # square canvas big enough for the logo at any angle, 8 times oversampled
    side = (W + 4) * SS
    canvas = Image.new("L", (side, side), 0)
    canvas.paste(logo.resize((W * SS, H * SS), Image.NEAREST), ((side - W * SS) // 2, (side - H * SS) // 2))
    c = side / 2
    frames = []
    n = a.frames
    for i in range(n):
        u = i / (n - 1)
        if i == 0:
            f = Image.new("L", (W, H), 0)
            f.putpixel((W // 2, H // 2), 255)  # the single pixel it starts from
        elif i == n - 1 and not a.through:
            f = logo.copy()  # ends exactly on the still logo
        else:
            s0 = 1.5 / W
            if a.through:
                scale = s0 * (a.through / s0) ** u  # grows by the same factor every frame
                u1 = math.log(1 / s0) / math.log(a.through / s0)  # the moment of full size
                angle = 360 * a.turns * (u1 - u) / u1  # upright at full size, then on clockwise
            else:
                scale = s0 ** (1 - u)
                angle = 360 * a.turns * (1 - u) ** 1.5  # degrees still to go; shrinking = turning clockwise on screen
            r = canvas.rotate(angle, resample=Image.BICUBIC, center=(c, c))
            size = max(1, round(side * scale / SS))  # canvas size in display pixels at this scale
            small = r.resize((size, size), Image.BOX)
            g = a.gain if scale < 0.8 else 1.0
            small = small.point(lambda v: min(255, round(v * g)))
            f = Image.new("L", (W, H), 0)
            if size <= 4 * W:
                f.paste(small, (round(W / 2 - size / 2), round(H / 2 - size / 2)))
            else:  # far in: cut the display's part out of the turned canvas and enlarge only that
                hw, hh = W / 2 / scale * SS, H / 2 / scale * SS
                f = r.resize((W, H), Image.BOX, box=(c - hw, c - hh, c + hw, c + hh))
        frames.append(f)
    frames[0].save(a.out, save_all=True, append_images=frames[1:], duration=a.ms, loop=0)
    print(f"{a.out}: {n} frames of {a.ms} ms = {n * a.ms / 1000:.1f} s, {a.turns:g} turn(s) clockwise")
    if a.preview:
        z = 8
        sheet = Image.new("L", (W * z + 4, (H * z + 4) * n), 60)
        for i, f in enumerate(frames):
            sheet.paste(f.resize((W * z, H * z), Image.NEAREST), (2, 2 + i * (H * z + 4)))
        sheet.save(a.preview)


if __name__ == "__main__":
    main()
