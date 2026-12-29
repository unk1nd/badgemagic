#!/usr/bin/env python3
"""XECAZ logo with picture disturbances like a bad CRT signal: whole pixel rows jump sideways, tear in bands,
dim, or fill with noise, in short bursts between clean moments (grey GIF, 44x11, own time per frame).

  logo_glitch.py OUT.gif [--seed N] [--hold MS] [--still gfx/xecaz_still.png] [--preview PNG]
"""
import argparse
import random
from PIL import Image

W, H = 44, 11
# (kind, ms): "clean" = the logo untouched, 1..3 = how hard the disturbance is
PLAN = [("clean", None), (1, 60), (2, 80), (1, 60), ("clean", 260), (2, 60), (3, 100), ("clean", 160),
        (1, 60), (3, 80), (2, 60), (3, 100), (1, 60)]


def glitch(logo, rnd, strength):
    src = logo.load()
    f = Image.new("L", (W, H), 0)
    px = f.load()
    shift = [0] * H
    dim = [1.0] * H
    noise = [False] * H
    for _ in range(strength):  # tear bands: 1 to 3 neighbouring rows jump sideways together
        top = rnd.randrange(H)
        dx = rnd.choice([-1, 1]) * rnd.randint(2, 3 + 2 * strength)
        for y in range(top, min(H, top + rnd.randint(1, 2))):
            shift[y] = dx
    for y in range(H):
        if rnd.random() < 0.04 * strength:
            shift[y] += rnd.choice([-1, 1])  # jitter
        if rnd.random() < 0.05 * strength:
            dim[y] = rnd.choice([0.25, 0.5])  # a weak line
    if strength >= 2:
        noise[rnd.randrange(H)] = True  # a line of static
    roll = rnd.choice([-1, 1]) if strength == 3 and rnd.random() < 0.5 else 0  # the picture slips a line
    for y in range(H):
        sy = (y + roll) % H
        for x in range(W):
            sx = x - shift[y]
            v = src[sx, sy] if 0 <= sx < W else 0
            if noise[y]:
                v = rnd.choice([0, 0, 70, 140, 255])
            px[x, y] = round(v * dim[y])
    return f


def main():
    p = argparse.ArgumentParser()
    p.add_argument("out")
    p.add_argument("--seed", type=int, default=7)
    p.add_argument("--hold", type=int, default=2000, help="ms of clean logo before the first disturbance")
    p.add_argument("--still", default="gfx/xecaz_still.png")
    p.add_argument("--preview")
    a = p.parse_args()
    rnd = random.Random(a.seed)
    logo = Image.open(a.still).convert("L").resize((W, H))
    frames, durs = [], []
    for kind, ms in PLAN:
        frames.append(logo.copy() if kind == "clean" else glitch(logo, rnd, kind))
        durs.append(ms or a.hold)
    frames[0].save(a.out, save_all=True, append_images=frames[1:], duration=durs, loop=0)
    print(f"{a.out}: {len(frames)} frames, {sum(durs) / 1000:.1f} s (clean hold {a.hold} ms first)")
    if a.preview:
        z = 8
        sheet = Image.new("L", (W * z + 4, (H * z + 4) * len(frames)), 60)
        for i, f in enumerate(frames):
            sheet.paste(f.resize((W * z, H * z), Image.NEAREST), (2, 2 + i * (H * z + 4)))
        sheet.save(a.preview)


if __name__ == "__main__":
    main()
