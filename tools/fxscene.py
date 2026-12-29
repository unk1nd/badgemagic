#!/usr/bin/env python3
"""Build a scene for the badge's effects engine (fw/src/fx.c) from a small script, preview it with the engine's
own code on this PC, and send it to the badge over USB. The badge then draws the effects itself, as it goes.

  fxscene.py SCRIPT.fx                       check and show the size (touches nothing)
  fxscene.py SCRIPT.fx --preview OUT.gif     run the real engine code on this PC and save what it draws
  fxscene.py SCRIPT.fx --send /dev/hidrawN   store it on the badge (replaces the scene there)
  fxscene.py SCRIPT.fx --send usb            the same on macOS, which has no /dev/hidraw: finds the badge itself
  fxscene.py --erase --send /dev/hidrawN     remove the scene: the badge goes back to its stored pictures

Script lines (# starts a comment; times in ms):
  rate N                              pictures a second the badge should draw (default 40; firmware c0f364de
                                      and older always draw 40)
  image NAME FILE.png                 a picture, at most 255 x 255, used by the steps below (at most 8)
  show NAME MS [glitch=0..3]          the picture as it is
  burst NAME MS                       its pixels fly apart and fade
  dark MS
  fig8 NAME MS laps=N [rock=DEG] [zoom=1] [gain=G] [glitch=0..3]
                                      the display flies a lying figure 8 over a picture larger than itself
  zoom NAME MS from=F to=T [turns=N] [gain=G] [glitch=0..3]
                                      zoom from F to T times life size, turning clockwise; upright at life size
  view NAME MS zoom=A,B angle=A,B [glitch=0..3]     the general form: zoom and angle (degrees) from A to B
  text NAME The words to show         a picture of text in the badge's 8 x 11 font, with a dark edge (for over=)
  plasma MS [level=6] [speed=1] [size=1] [over=NAME] [scroll=1 wait=MS tail=MS]
                                      slow waves of light. With scroll=1 the picture on top runs through from
                                      right to left: it enters after wait ms and has left tail ms before the end
  wormhole MS [squares=12] [speed=1] [twist=1] [level=15] [laps=1] [depth=8] [curve=1] [over=NAME]
                                      a flight into a tunnel with chequered walls whose far end wanders about
                                      (squares around: an even number up to 16; twist: how fast the walls turn;
                                      depth: LEDs from the far end at which the walls reach full light;
                                      curve=2: the light grows with the square of the distance, so the middle
                                      is darker and the outside brighter than with the straight ramp of 1; curve=3: steeper still)
  cubes MS [count=2] [size=2.4] [bounces=4] [spin=1] [level=15] [over=NAME]
                                      two turning cubes of wire fly at each other, meet and bounce back
                                      (size: half an edge in LEDs; count=3: a third one stands in the middle;
                                      count=4: four in a row pass the push on, the outer two fly half out)
  checkwave MS [cell=4] [stretch=0.6] [speed=1] [level=4] [over=NAME] [scroll=1 wait=MS tail=MS]
                                      a chequered board (squares of cell LEDs) whose squares are stretched up
                                      and down by a wave that runs along it (stretch 0..0.99)
  hinge NAME MS [axis=v] [angle=50] [swings=2] [zoom=0.75] [dist=60] [gain=1] [over=NAME]
                                      the picture swings like a door about the upright line through its middle,
                                      in perspective: first the left side comes towards the viewer, then the
                                      right (angle: furthest, degrees; dist: the viewer's distance in LEDs);
                                      axis=h: about the level line through its middle: the top comes
                                      towards the viewer, then the bottom (dist is 12 if not given)
  sine NAME MS [zoom=0.7] [amp=1.6] [length=22] [speed=1] [gain=1] [over=NAME]
                                      the picture (a line of text) runs through from right to left once,
                                      riding on a wave (amp: its height, length: its length, both in LEDs)
  cross NAME MS [gain=0.75] [zoom=1]  two of the picture fly in from the left and from the right, through
                                      each other and out on the other side
  moire MS [width=3] [level=5] [laps=1] [over=NAME]
                                      two sets of rings (width in LEDs, brightness 0..15) drift over each other
  land MS [hills=1] [speed=1] [level=15] [over=NAME]
                                      a low flight through a valley between mountains made of lines
  erupt NAME MS crater=X,Y [stones=40]
                                      glowing stones are thrown out of the picture at LED column X, row Y
  snow NAME MS [flakes=24] [wind=0.3] snow falls behind the picture and in front of it (wind: below 0 = to the left)
  draw NAME MS [part=0.5] [glitch=0..3]
                                      a spark draws the picture from left to right in that part of the time
  walk NAME MS width=W [frames=8] [stop=0] [flakes=0] [wind=0.3]
                                      a figure walks through from right to left, one frame per LED. NAME is a strip of
                                      frames W wide: those of the walk, one standing, one with its eyes shut; it
                                      stands still for stop ms half way and blinks. flakes: snow behind it
  stage NAME MS bg=warp|vortex|storm|fire|blobs|rays|rain|shock [front=still|wave|gather|pop|slam|neon|slice]
        [level=8] [speed=1] [glitch=0..3]
                                      the picture in front of a wild background, which goes dark right beside it.
                                      gather: it comes together out of flying points; pop: a head (a strip of
                                      four: looking ahead, eyes shut, looking left, looking right) pops up from the
                                      bottom and, with eyes=X,Y,X,Y, shoots beams out of them. For a word with an
                                      empty column between its letters: slam (they crash down one by one), neon (a
                                      failing sign), slice (cut in two by a beam; needs 5 s or more)
  act wolf|hammer|pong|snake|alien|bomb|shark|paw|aurora|eclipse|twister|boing|donut|helix|
        equalizer|kefrens|shadebobs|hyperspace|galaxy|ripples|tetris|pacman|
        fractal|blackhole|maze|saturn|life|trench|d20|fourier|temp|
        logo_signal|logo_valley|logo_volcano|logo_lights|logo_aurora|logo_door|logo_zoom|logo_rings|
        logo_snow|logo_cross|logo_wave|logo_spark|logo_signal2|logo_3d_turn|logo_3d_build|logo_3d_storm|logo_3d_orbit|logo_3d_clean|link|40c3_... MS [add=N] [name=PICTURE]
                                      a scene that needs no picture (fw/src/fx_scenes.h); temp shows
                                      the temperature of the badge's chip, plus N degrees
  stage, act and story take [lift=0..3]: raises the middle levels, black and full light stay
  story drawn|dot|skull|pulse|cloth|eye|sabers|dragon|ship|
        gears|poles|closeup|blocks|stroll NAME MS
                                      a little story: a pen of light draws the picture, which then comes alive; a cat
                                      hunts the dot of a laser pointer; a skull laughs and comes at you; a heart
                                      stops and is brought back; the picture is a cloth in the wind, seen from above;
                                      an eye sees the picture; two sabers of light (the picture: their hilt); a dragon
                                      breathes fire; a longship rides out a storm; and three for
                                      the logo of hackeriet.no (gfx/hackeriet_make.py);
                                      blocks: the picture is stacked up, one block to each LED (pictures: gfx/story_make.py)
                                      (land, erupt, snow, draw, walk, stage and story need firmware of 2026-12-29 17:00 or later)
Any step with a picture also takes:
  tile=1       the picture repeats in every direction (its sides must be powers of two: 8, 16, 32 ...)
  start=X,Y    (view) the view starts X, Y pixels off the picture's middle (up to 63) and comes to the
               middle as it zooms out, so that the starting point stays in sight
  twin=1       the picture is drawn twice, the second one turning the other way, and the two are added
  through=1    with over: the top picture is dimmer where the step left an LED dark, so the pattern underneath
               runs on across it
  over=NAME    a second picture on top, still and in the middle; its lit pixels replace what is underneath
               (needs firmware of 2026-12-29 01:50 or later; older ones ignore both)
gain=G makes a step brighter (thin lines lose light when turned or shrunk); 1 = as drawn
"""
import argparse
import math
import os
import subprocess
import sys
import tempfile
import time

import macbadge

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H = 44, 11
SCENE_MAX = 0x4000 - 8  # FX_OFFS..FX_END in fw/src/main.c


# the order in fw/src/fx_scenes.h
ACTS = ["wolf", "hammer", "pong", "snake", "alien", "bomb", "shark", "paw", "aurora", "eclipse", "twister", "boing",
         "donut", "helix", "equalizer", "kefrens", "shadebobs", "hyperspace", "galaxy", "ripples", "temp",
        "tetris", "pacman", "fractal", "blackhole", "maze", "saturn", "life", "trench", "d20", "fourier",
        "logo_signal", "logo_valley", "logo_volcano", "logo_lights", "logo_aurora", "logo_door", "logo_zoom", "logo_rings",
        "logo_snow", "logo_cross", "logo_wave", "logo_spark"]
ACTS += ["40c3_" + n for n in ("cube eye kit rocket flip fire dust citizens bump"
                              " knot metaballs city morph balls glenz spheres sierpinski mandelbrot rule30 kaleido shadow"
                              " lorenz pendulum sorting plasmaball tesseract surface domino sunflower truchet").split()]
ACTS += ["logo_signal2", "logo_3d_turn", "logo_3d_build", "logo_3d_storm", "logo_3d_orbit", "logo_3d_clean", "link"]


# Light of the levels 0..63 on the badge, full = 1020 (grey_light in fw/src/greycal.h): for previews
LIGHT = [0, 5, 10, 14, 19, 24, 29, 34, 39, 46, 52, 59, 66, 74, 82, 91,
         100, 110, 120, 130, 141, 152, 164, 176, 189, 202, 215, 229, 244, 258, 274, 289,
         305, 322, 339, 356, 374, 392, 411, 430, 450, 470, 490, 511, 532, 554, 576, 599,
         622, 646, 669, 694, 719, 744, 769, 796, 822, 849, 876, 904, 933, 961, 990, 1020]


def lz(z):
    v = round(math.log2(z) * 256)
    if not -32768 <= v <= 32767:
        sys.exit(f"zoom {z} out of range")
    return v


def turn(deg):
    return round(deg * 1024 / 360)


def build(path):
    from PIL import Image
    images, steps, ticks = {}, [], 0
    base = os.path.dirname(os.path.abspath(path))
    for ln, line in enumerate(open(path), 1):
        w = line.split("#")[0].split()
        if not w:
            continue
        opt = dict(x.split("=", 1) for x in w[1:] if "=" in x)
        lift = min(3, max(0, int(opt.get("lift", 0))))  # stage, story, act
        pos = [x for x in w[1:] if "=" not in x]

        def bad(msg):
            sys.exit(f"{path}:{ln}: {msg}")
        if w[0] == "rate":
            ticks = round(1600 / float(pos[0]))  # units of 0.625 ms
            if not 16 <= ticks <= 255:
                bad("rate must be between 7 and 100")
            continue
        if w[0] == "image":
            im = Image.open(os.path.join(base, pos[1])).convert("L")
            if im.width > 1023 or im.height > 63: # as many as the engine has bits for
                bad("picture too large")
            px = im.load()
            nib = [min(15, max(1, round(15 * (px[x, y] / 255) ** 2.2))) if px[x, y] else 0
                   for y in range(im.height) for x in range(im.width)]
            nib += [0] * (len(nib) & 1)
            images[pos[0]] = (len(images), im.width, im.height,
                              bytes((nib[i] << 4) | nib[i + 1] for i in range(0, len(nib), 2)))
            continue
        if w[0] == "dark":
            steps.append([0, 0, int(pos[0]), 0, 0, 0, 0, 0, 0, 0, 0, 0, 16, 0, 0])
            continue
        if w[0] == "text":
            import json
            font = json.load(open(os.path.join(ROOT, "tools/font.json")))
            words = line.split("#")[0].split(None, 2)[2].strip()
            tw = 8 * len(words) + 2
            if tw > 1023:
                bad(f"text too long: {len(words)} letters, at most 127")
            lit = set()
            for k, ch in enumerate(words):
                if ch not in font:
                    bad(f"no letter {ch!r} in the font")
                rows = bytes.fromhex(font[ch])
                lit |= {(1 + 8 * k + b, y) for y in range(11) for b in range(8) if rows[y] & (0x80 >> b)}
            nib = [15 if (x, y) in lit else
                   1 if any((x + dx, y + dy) in lit for dx in (-1, 0, 1) for dy in (-1, 0, 1)) else 0
                   for y in range(11) for x in range(tw)]
            nib += [0] * (len(nib) & 1)
            images[pos[0]] = (len(images), tw, 11, bytes((nib[i] << 4) | nib[i + 1] for i in range(0, len(nib), 2)))
            continue
        if w[0] == "plasma":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            ms = int(pos[0])
            wait, tail = int(opt.get("wait", 0)), int(opt.get("tail", 0))
            scroll = int(opt.get("scroll", 0))
            if scroll and ("over" not in opt or wait + tail >= ms):
                bad("scroll=1 needs over=NAME, and wait + tail must be shorter than the step")
            steps.append([4, 0, ms, wait, tail, 0, 0, max(1, round(float(opt.get("size", 1)) * 8)),
                          min(15, int(opt.get("level", 6))), max(1, round(float(opt.get("speed", 1)) * 8)), 0, 0, 16,
                          4 if scroll else 0, images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "wormhole":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            sq = int(opt.get("squares", 12))
            if sq % 2 or not 2 <= sq <= 16:
                bad("squares must be an even number from 2 to 16")
            tw = round(float(opt.get("twist", 1)) * 8)
            if not -128 <= tw <= 127:
                bad("twist out of range")
            steps.append([5, int(opt.get("curve", 1)) if int(opt.get("curve", 1)) in (2, 3) else 0, int(pos[0]), 0, 0, 0, 0, sq // 2, min(15, int(opt.get("level", 15))),
                          max(1, min(255, round(float(opt.get("speed", 1)) * 8))), tw & 255,
                          int(opt.get("laps", 1)), max(2, min(120, round(float(opt.get("depth", 8)) * 2))), 0,
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "cubes":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            steps.append([6, 0, int(pos[0]), 0, 0, 0, 0, max(8, min(80, round(float(opt.get("size", 2.4)) * 16))),
                          min(15, int(opt.get("level", 15))), max(1, min(40, int(opt.get("bounces", 4)))),
                          max(1, min(255, round(float(opt.get("spin", 1)) * 8))),
                          int(opt.get("count", 2)) if int(opt.get("count", 2)) in (3, 4) else 0, 16, 0,
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "checkwave":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            ms = int(pos[0])
            wait, tail = int(opt.get("wait", 0)), int(opt.get("tail", 0))
            scroll = int(opt.get("scroll", 0))
            if scroll and ("over" not in opt or wait + tail >= ms):
                bad("scroll=1 needs over=NAME, and wait + tail must be shorter than the step")
            steps.append([7, 0, ms, wait, tail, 0, 0, max(2, min(64, round(float(opt.get("cell", 4)) * 2))),
                          min(15, int(opt.get("level", 4))), max(1, min(255, round(float(opt.get("speed", 1)) * 8))),
                          max(0, min(255, round(float(opt.get("stretch", 0.6)) * 256))), 0, 16,
                          4 if scroll else 0, images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "moire":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            steps.append([3, 0, int(pos[0]), 0, 0, 0, 0, max(1, round(float(opt.get("width", 3)) * 2)),
                          min(15, int(opt.get("level", 5))), int(opt.get("laps", 1)), 0, 0, 16,
                          2 if int(opt.get("through", 0)) else 0,
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "land":
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            steps.append([10, 0, int(pos[0]), 0, 0, 0, 0, max(1, min(255, round(float(opt.get("hills", 1)) * 64))),
                          min(15, int(opt.get("level", 15))), max(1, min(255, round(float(opt.get("speed", 1)) * 8))),
                          0, 0, 16, 0, images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "act":
            if pos[0] not in ACTS:
                bad(f"act is one of {', '.join(ACTS)}")
            if pos[0] in ("logo_wave", "logo_spark") and opt.get("name") not in images:
                bad("this one needs name=PICTURE")
            steps.append([17, images[opt["name"]][0] if "name" in opt else 0, int(pos[1]), 0, 0, lift, 0, ACTS.index(pos[0]), int(opt.get("add", 0)) & 255, 0, 0, 0, 16, 0, 0])
            continue
        if w[0] == "story":
            tales = ["drawn", "dot", "skull", "pulse", "cloth", "eye", "sabers", "dragon", "ship", "gears", "poles", "closeup", "blocks", "stroll"]
            if pos[0] not in tales:
                bad(f"story is one of {', '.join(tales)}")
            if pos[1] not in images:
                bad(f"no image called {pos[1]}")
            steps.append([16, images[pos[1]][0], int(pos[2]), 0, 0, lift, 0, tales.index(pos[0]), 0, 0, 0, 0, 16, 0, 0])
            continue
        if w[0] == "stage":
            if pos[0] not in images:
                bad(f"no image called {pos[0]}")
            bgs = ["warp", "vortex", "storm", "fire", "blobs", "rays", "rain", "shock"]
            fronts = ["still", "wave", "gather", "pop", "slam", "neon", "slice"]
            if opt.get("bg") not in bgs or opt.get("front", "still") not in fronts:
                bad(f"bg is one of {', '.join(bgs)}; front one of {', '.join(fronts)}")
            front, turns, e = opt.get("front", "still"), 0, [0] * 4
            if front == "pop":
                turns = 1 if "eyes" in opt else 0
                if "eyes" in opt:
                    e = [int(x) for x in opt["eyes"].split(",")]
                if images[pos[0]][1] % 4 or len(e) != 4 or not all(0 <= x < W for x in e):
                    bad("pop needs a strip of four heads, and eyes=X,Y,X,Y on the display")
            steps.append([15, images[pos[0]][0], int(pos[1]), e[0] | e[1] << 8, e[2] | e[3] << 8, lift, 0, bgs.index(opt["bg"]), min(15, int(opt.get("level", 8))),
                          max(1, min(255, round(float(opt.get("speed", 1)) * 8))), turns,
                          int(opt.get("glitch", 0)), fronts.index(opt.get("front", "still")), 0, 0])
            continue
        if w[0] == "walk":
            if pos[0] not in images:
                bad(f"no image called {pos[0]}")
            fw, n, ms, stop = int(opt["width"]), int(opt.get("frames", 8)), int(pos[1]), int(opt.get("stop", 0))
            if not 0 < fw < 256 or not 0 < n < 254 or (n + 2) * fw > images[pos[0]][1]:
                bad("the picture must hold the frames of the walk and two more")
            if not 0 <= stop < ms:
                bad("stop must be shorter than the step")
            steps.append([14, images[pos[0]][0], ms, stop, 0, 0, 0, fw, n, min(40, int(opt.get("flakes", 0))),
                          round(float(opt.get("wind", 0.3)) * 8) & 255, 0, 16, 0, 0])
            continue
        if w[0] in ("erupt", "snow", "draw"):
            if pos[0] not in images:
                bad(f"no image called {pos[0]}")
            if w[0] == "erupt":
                cx, cy = (int(x) for x in opt["crater"].split(","))
                if not (0 <= cx < W and 0 <= cy < H):
                    bad("the crater must be on the display")
                kind, p = 11, (cx, cy, max(1, min(60, int(opt.get("stones", 40)))))
            elif w[0] == "snow":
                wind = round(float(opt.get("wind", 0.3)) * 8)
                if not -128 <= wind <= 127:
                    bad("wind out of range")
                kind, p = 12, (max(1, min(40, int(opt.get("flakes", 24)))), wind & 255, 0)
            else:
                kind, p = 13, (max(1, min(255, round(float(opt.get("part", 0.5)) * 256))), 0, 0)
            steps.append([kind, images[pos[0]][0], int(pos[1]), 0, 0, 0, 0, *p, 0, int(opt.get("glitch", 0)), 16, 0, 0])
            continue
        if w[0] == "sine":
            if pos[0] not in images:
                bad(f"no image called {pos[0]}")
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            steps.append([9, images[pos[0]][0], int(pos[1]), 0, 0, 0, 0,
                          max(0, min(255, round(float(opt.get("amp", 1.6)) * 16))),
                          max(4, min(255, int(opt.get("length", 22)))),
                          max(1, min(255, round(float(opt.get("speed", 1)) * 8))),
                          max(8, min(255, round(float(opt.get("zoom", 0.7)) * 64))), 0,
                          max(1, min(255, round(float(opt.get("gain", 1)) * 16))), 0,
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] == "hinge":
            if pos[0] not in images:
                bad(f"no image called {pos[0]}")
            if "over" in opt and opt["over"] not in images:
                bad(f"no image called {opt['over']}")
            steps.append([8, images[pos[0]][0], int(pos[1]), 0, 0, 0, 0,
                          max(1, min(255, round(float(opt.get("angle", 50)) * 1024 / 360))),
                          max(8, min(255, int(opt.get("dist", 12 if opt.get("axis") == "h" else 60)))),
                          max(1, min(40, int(opt.get("swings", 2)))),
                          max(8, min(255, round(float(opt.get("zoom", 0.75)) * 64))), 1 if opt.get("axis") == "h" else 0,
                          max(1, min(255, round(float(opt.get("gain", 1)) * 16))), 0,
                          images[opt["over"]][0] + 1 if "over" in opt else 0])
            continue
        if w[0] not in ("show", "burst", "fig8", "zoom", "view", "cross"):
            bad(f"unknown word {w[0]}")
        if pos[0] not in images:
            bad(f"no image called {pos[0]}")
        idx, iw, ih, _ = images[pos[0]]
        ms = int(pos[1])
        if not 0 < ms < 65536:
            bad("time must be 1..65535 ms")
        g = int(opt.get("glitch", 0))
        gain = round(float(opt.get("gain", 1)) * 16)
        if w[0] == "show":
            steps.append([1, idx, ms, 0, 0, 0, 0, 0, 0, 0, 0, g, gain])
        elif w[0] == "burst":
            steps.append([2, idx, ms, 0, 0, 0, 0, 0, 0, 0, 0, 0, 16])
        elif w[0] == "fig8":
            z = float(opt.get("zoom", 1))
            ax, ay = max(0, (iw - W / z) / 2), max(0, (ih - H / z) / 2)  # the display stays inside the picture
            steps.append([1, idx, ms, lz(z), lz(z), 0, 0, min(255, round(ax * 4)), min(255, round(ay * 4)),
                          int(opt["laps"]), round(float(opt.get("rock", 0)) * 256 / 360), g, gain])
        elif w[0] == "cross":
            z = float(opt.get("zoom", 1))
            if "gain" not in opt:
                gain = 12
            # from just outside the display on one side to just outside on the other
            steps.append([1, idx, ms, lz(z), lz(z), 0, 0, min(255, round((iw / 2 + W / z / 2 + 1) * 4)), 0, 0, 0, g, gain])
        elif w[0] == "zoom":
            f, t, turns = float(opt["from"]), float(opt["to"]), float(opt.get("turns", 0))
            l0, l1 = lz(f), lz(t)
            a0 = -round(1024 * turns)
            # the angle runs evenly with time, like log(zoom): upright (0) at the moment of life size
            a1 = a0 - round(a0 * (l1 - l0) / (0 - l0)) if l0 < 0 < l1 else 0
            steps.append([1, idx, ms, l0, l1, a0, a1, 0, 0, 0, 0, g, gain])
        else:
            z0, z1 = (float(x) for x in opt["zoom"].split(","))
            a0, a1 = (float(x) for x in opt.get("angle", "0,0").split(","))
            sx, sy = (float(x) for x in opt.get("start", "0,0").split(","))
            if max(abs(sx), abs(sy)) > 63:
                bad("start= can be 63 pixels off the middle at most")
            steps.append([1, idx, ms, lz(z0), lz(z1), turn(a0), turn(a1), round(sx * 2) & 255, round(sy * 2) & 255,
                          0, 0, g, gain])
        tile = int(opt.get("tile", 0))
        if tile and ((iw & (iw - 1)) or (ih & (ih - 1))):
            bad(f"tile=1 needs a picture whose sides are powers of two, {pos[0]} is {iw} x {ih}")
        if "over" in opt and opt["over"] not in images:
            bad(f"no image called {opt['over']}")
        steps[-1] += [(1 if tile else 0) | (2 if int(opt.get("through", 0)) else 0) | (8 if int(opt.get("twin", 0)) or w[0] == "cross" else 0) | (16 if w[0] == "cross" else 0) | (32 if "start" in opt else 0), images[opt["over"]][0] + 1 if "over" in opt else 0]
    if not steps:
        sys.exit("a scene needs at least one step")
    if len(images) > 16 or len(steps) > 255:
        sys.exit("too many images (16) or steps (255)")
    off = 4 + 4 * len(images) + 20 * len(steps)
    table, data = b"", b""
    for idx, iw, ih, d in images.values():
        if iw > 1023 or ih > 63:
            sys.exit("a picture can be 1023 wide and 63 high at most")
        table += bytes([iw & 255, ih | (iw >> 8 << 6), (off + len(data)) & 255, (off + len(data)) >> 8])
        data += d
    body = b""
    for k, i, ms, l0, l1, a0, a1, ax, ay, laps, rock, g, gain, flags, over in steps:
        body += bytes([k, i]) + ms.to_bytes(2, "little") + b"".join(
            v.to_bytes(2, "little", signed=True) for v in (l0, l1, a0, a1)) + bytes(
            [ax, ay, laps, flags, rock, g, min(255, gain), over])
    blob = bytes([len(images), len(steps), ticks, 0]) + table + body + data
    if ticks:
        print(f"asks for a picture every {ticks * 0.625:g} ms = {1600 / ticks:.1f} a second")
    if len(blob) > SCENE_MAX:
        sys.exit(f"scene is {len(blob)} bytes, the badge has room for {SCENE_MAX}")
    return blob, sum(s[2] for s in steps)


def simulate(blob, fps, seconds, temp=24):
    """Compile fw/src/fx.c for this PC and let it draw: the same code the badge runs."""
    with tempfile.TemporaryDirectory() as d:
        exe, scene = os.path.join(d, "fxsim"), os.path.join(d, "scene.bin")
        subprocess.run(["gcc", "-O1", "-Wall", "-I", os.path.join(ROOT, "fw/src"), "-o", exe,
                        os.path.join(ROOT, "tools/fxsim.c"), os.path.join(ROOT, "fw/src/fx.c")], check=True)
        open(scene, "wb").write(blob)
        raw = subprocess.run([exe, scene, str(fps), str(seconds), str(temp)], check=True, capture_output=True).stdout
    return [raw[i:i + W * H] for i in range(0, len(raw), W * H)]


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("script", nargs="?")
    p.add_argument("--preview", metavar="GIF")
    p.add_argument("--zoom", type=int, default=8, help="size of an LED in the preview, in pixels (8)")
    p.add_argument("--temp", type=int, default=24, help="what the temperature sensor says in the preview (24)")
    p.add_argument("--sheet", metavar="PNG", help="every Nth picture of the preview under each other")
    p.add_argument("--every", type=int, default=5)
    p.add_argument("--fps", type=int, default=25)
    p.add_argument("--send", metavar="HIDRAW", help="/dev/hidrawN, or usb on macOS")
    p.add_argument("--erase", action="store_true")
    a = p.parse_args()

    if a.erase:
        out = [(b"xgrs" + bytes([11])).ljust(64, b"\0")]
    else:
        if not a.script:
            p.error("give a script")
        blob, total = build(a.script)
        print(f"{a.script}: scene of {len(blob)} bytes, {100 * len(blob) // SCENE_MAX} % of the room for it ({SCENE_MAX}), one loop takes {total / 1000:.1f} s")
        if a.preview or a.sheet:
            from PIL import Image
            pics = simulate(blob, a.fps, total / 1000, a.temp)
            ims = [Image.frombytes("L", (W, H), bytes(round(255 * (LIGHT[v] / 1020) ** (1 / 2.2)) for v in f)) for f in pics]
            if a.preview:
                z = a.zoom
                big = [i.resize((W * z, H * z), Image.NEAREST) for i in ims]
                big[0].save(a.preview, save_all=True, append_images=big[1:], duration=1000 // a.fps, loop=0)
                print(f"{a.preview}: {len(ims)} pictures drawn by the engine's code at {a.fps} a second")
            if a.sheet:
                z, sel = 4, ims[::a.every]
                rows = -(-len(sel) // 4)
                sheet = Image.new("L", (4 * (W * z + 4), rows * (H * z + 4)), 60)
                for k, i in enumerate(sel):
                    sheet.paste(i.resize((W * z, H * z), Image.NEAREST), ((k % 4) * (W * z + 4) + 2, (k // 4) * (H * z + 4) + 2))
                sheet.save(a.sheet)
        blob += b"\0" * (-len(blob) % 4)
        out = [(b"xgrs" + bytes([8])).ljust(64, b"\0")]
        for off in range(0, len(blob), 52):
            part = blob[off:off + 52]
            out.append((b"xgrs" + bytes([9, off & 255, (off >> 8) & 255, off >> 16, len(part)]) + part).ljust(64, b"\0"))
        out.append((b"xgrs" + bytes([10, len(blob) & 255, len(blob) >> 8])).ljust(64, b"\0"))
    if not a.send:
        return
    try:
        with macbadge.MacBadge() if macbadge.check_name(a.send) else open(a.send, "wb", buffering=0) as dev:
            for r in out:
                dev.write(b"\0" + r)
                time.sleep(0.03)
    except OSError as e:
        sys.exit(str(e))
    print("scene erased" if a.erase else f"scene sent in {len(out)} reports (no confirmation from the badge; look at it)")


if __name__ == "__main__":
    main()
