#!/usr/bin/env python3
"""XECAZ logo for the badge: hold, burst into particles, dark, repeat.

  logo_explode.py OUT.gif [--fps 15] [--hold 3.0] [--preview SHEET.png] [--seed 7]

The logo is redrawn by hand as five block letters of 8 x 11 (the wireframe original has no lines left at 44 x 11).
The badge has one brightness for the whole picture, so "dimmer" is faked in time: a fading particle is lit in
2 of 3 frames, then in 1 of 2, then gone. --fps is the badge's frame rate in mode "animation" at the speed used.
"""
import argparse
import math
import random

from PIL import Image

W, H = 44, 11

LETTERS = {
    "X": ["##....##", "##....##", ".##..##.", ".##..##.", "..####..", "...##...",
          "..####..", ".##..##.", ".##..##.", "##....##", "##....##"],
    "E": ["########", "########", "##......", "##......", "######..", "######..",
          "##......", "##......", "##......", "########", "########"],
    "C": ["########", "########", "##......", "##......", "##......", "##......",
          "##......", "##......", "##......", "########", "########"],
    "A": ["..####..", "..####..", ".##..##.", ".##..##.", ".##..##.", "##....##",
          "########", "########", "##....##", "##....##", "##....##"],
    "Z": ["########", "########", "......##", ".....##.", "....##..", "...##...",
          "..##....", ".##.....", "##......", "########", "########"],
}


def logo_pixels():
    pts = []
    for i, ch in enumerate("XECAZ"):
        for r, row in enumerate(LETTERS[ch]):
            for c, v in enumerate(row):
                if v == "#":
                    pts.append((i * 9 + c, r))
    return pts


def image(points):
    im = Image.new("L", (W, H), 0)
    px = im.load()
    for x, y, *v in points:
        if 0 <= x < W and 0 <= y < H:
            px[x, y] = max(px[x, y], v[0] if v else 255)  # optional third value: brightness 0-255
    return im


def explosion(pts, rng, max_frames, grey=False):
    cx, cy = (W - 1) / 2, (H - 1) / 2
    parts = []
    for x, y in pts:
        dx, dy = x - cx, (y - cy) * 2.2  # the display is wide and low: push harder up and down
        d = math.hypot(dx, dy) or 1.0
        ang = math.atan2(dy, dx) + rng.uniform(-0.5, 0.5)
        speed = rng.uniform(0.5, 1.9) * (0.6 + 0.4 * min(1.0, d / 12))
        parts.append({"x": float(x), "y": float(y), "vx": math.cos(ang) * speed, "vy": math.sin(ang) * speed * 0.6,
                      "life": rng.randint(9, max_frames - 2), "phase": rng.randint(0, 5)})
    frames = []
    for f in range(max_frames):
        lit = []
        for p in parts:
            if f >= p["life"]:
                continue
            p["x"] += p["vx"]
            p["y"] += p["vy"]
            p["vx"] *= 0.96
            p["vy"] = p["vy"] * 0.96 + 0.03
            age = f / p["life"]
            if age < 0.4:
                on = True                             # full
            elif age < 0.7:
                on = (f + p["phase"]) % 3 != 0        # 2 of 3 frames
            else:
                on = (f + p["phase"]) % 2 == 0        # 1 of 2 frames
            if grey:
                lit.append((round(p["x"]), round(p["y"]), max(20, round(255 * (1 - age) ** 1.3))))
            elif on:
                lit.append((round(p["x"]), round(p["y"])))
        frames.append(image(lit))
    return frames


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("out")
    p.add_argument("--fps", type=float, default=15.0)
    p.add_argument("--hold", type=float, default=3.0, help="seconds the logo stands still")
    p.add_argument("--burst", type=float, default=1.6, help="seconds the explosion lasts")
    p.add_argument("--dark", type=float, default=0.4, help="seconds of darkness before it repeats")
    p.add_argument("--seed", type=int, default=7)
    p.add_argument("--preview")
    p.add_argument("--still", metavar="PNG", help="also write the logo alone, to send as a separate still message")
    p.add_argument("--grey", action="store_true",
                   help="fade with real brightness levels, for greystream.py and our firmware")
    a = p.parse_args()

    pts = logo_pixels()
    logo = image(pts)
    if a.still:
        logo.save(a.still)
    hold = max(1, round(a.hold * a.fps))
    if a.grey:  # real brightness (our firmware): a glow around the logo instead of a white block, fading particles
        bloom = image([(x + dx, y + dy, 255 if (dx, dy) == (0, 0) else 110)
                       for x, y in pts for dx in (-1, 0, 1) for dy in (-1, 0, 1)])
    else:
        bloom = image([(x + dx, y + dy) for x, y in pts for dx in (-1, 0, 1) for dy in (-1, 0, 1)])
    burst = explosion(pts, random.Random(a.seed), max(8, round(a.burst * a.fps)), a.grey)
    dark = [image([])] * max(1, round(a.dark * a.fps))
    frames = [logo] * hold + [bloom] + burst + dark
    if len(frames) % 2:
        frames.append(image([]))  # an even number of 44-column frames fills whole 8-column blocks
    ms = round(1000 / a.fps)
    # disposal=1 and optimize off: keep every frame; identical neighbours are still merged by PIL into one frame
    # with a longer duration, which badge.py turns back into repeats
    frames[0].save(a.out, save_all=True, append_images=frames[1:], duration=100, loop=0)
    print(f"{a.out}: {len(frames)} frames at {a.fps:g} fps = {len(frames) / a.fps:.1f} s "
          f"(hold {hold}, bloom 1, burst {len(burst)}, dark {len(frames) - hold - 1 - len(burst)}), "
          f"{len(pts)} lit pixels in the logo")
    if a.preview:
        show = [logo, bloom] + burst
        scale, cols = 5, 4
        rows = -(-len(show) // cols)
        sheet = Image.new("L", (cols * (W * scale + 6), rows * (H * scale + 6)), 70)
        for i, f in enumerate(show):
            sheet.paste(f.resize((W * scale, H * scale), Image.NEAREST),
                        ((i % cols) * (W * scale + 6), (i // cols) * (H * scale + 6)))
        sheet.save(a.preview)


if __name__ == "__main__":
    main()
