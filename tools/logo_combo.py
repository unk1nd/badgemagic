#!/usr/bin/env python3
"""Join the XECAZ effects into the one grey animation the badge stores (at most 80 pictures). In order:
clean logo, CRT glitches, burst into particles, rocking figure 8 twice, then the logo zooms in from one pixel,
turning clockwise, through full size and on into the dark. Then the loop starts again with the clean logo.

  logo_combo.py OUT.gif [--fig8-ms 160] [--burst-ms 80] [--burst-n 16]
  then: greystream.py OUT.gif --store --file-timing [--send /dev/hidrawN]
Inputs (make them first): gfx/xecaz_glitch_grey.gif (logo_glitch.py), gfx/xecaz_explode_grey.gif
(logo_explode.py --grey, 15 a second, 3 s of still logo first), gfx/xecaz_fig8_combo.gif (logo_fig8.py),
gfx/xecaz_zoom_grey.gif (logo_zoom.py --through)."""
import argparse
from PIL import Image

p = argparse.ArgumentParser()
p.add_argument("out")
p.add_argument("--fig8-ms", type=int, default=160, help="time per figure-8 picture (GIF files only keep 10 ms steps)")
p.add_argument("--burst-ms", type=int, default=80, help="time per burst picture")
p.add_argument("--burst-n", type=int, default=16, help="how many of the burst's pictures to keep")
a = p.parse_args()


def pairs(path):
    """[(picture, ms)] as stored in the file (PIL has merged equal neighbours into one longer frame)."""
    im = Image.open(path)
    out = []
    for i in range(im.n_frames):
        im.seek(i)
        out.append((im.convert("L").copy(), im.info.get("duration") or 0))
    return out


glitch = pairs("gfx/xecaz_glitch_grey.gif")
# the burst: the file's moving pictures (without the still logo at its start and the dark end), thinned out evenly
ex = [f for f, _ in pairs("gfx/xecaz_explode_grey.gif")[1:] if f.getbbox()]
n = min(a.burst_n, len(ex))
burst = [(ex[round(i * (len(ex) - 1) / (n - 1))], a.burst_ms) for i in range(n)]
f8 = [(f, a.fig8_ms) for f, _ in pairs("gfx/xecaz_fig8_combo.gif")]
zoom = pairs("gfx/xecaz_zoom_grey.gif")
dark = Image.new("L", glitch[0][0].size, 0)
seq = glitch + burst + [(dark, 400)] + f8 + f8 + [(dark, 300)] + zoom + [(dark, 400)]
seq[0][0].save(a.out, save_all=True, append_images=[f for f, _ in seq[1:]], duration=[d for _, d in seq], loop=0)
print(f"{a.out}: {len(seq)} frames, {sum(d for _, d in seq) / 1000:.1f} s (glitch {len(glitch)}, burst {len(burst)} "
      f"at {a.burst_ms} ms, figure 8 2 x {len(f8)} at {a.fig8_ms} ms, zoom {len(zoom)})")
