#!/usr/bin/env python3
"""Stream pictures with 16 brightness levels per pixel to the badge. OUR firmware only (fw/, command "xgry").

  greystream.py FILE.gif [--send /dev/hidrawN] [--fps 15] [--loops 0] [--gamma 2.2]
  greystream.py --test  [--send /dev/hidrawN]     built-in gradient, dark on the left to full on the right
  greystream.py --leave [--send /dev/hidrawN]     back to normal operation (any button does the same)
  greystream.py FILE.gif --store [--send ...]     keep the animation ON the badge: it plays without the laptop
  greystream.py --erase-stored [--send ...]       remove the stored animation

Without --send it only prints what would go out. The picture lives in the badge's memory, not in its flash:
it is gone when the stream stops and the badge is told to leave, and nothing is worn by sending.
--store writes the badge's data flash (at most 80 different pictures; a picture that stays is stored once with
its time, up to 5.1 s). The stored animation plays in the badge's "animation" mode until a button is pressed.
The factory firmware does not know this command and ignores it.

One picture is 5 USB reports of 64 bytes: "xgry", flags, first column, number of column pairs, then 11 bytes
per pair (22 levels of 4 bits: column c top to bottom, then column c + 1). The last report carries "commit".
"""
import argparse
import sys
import time

W, H = 44, 11
COMMIT, LEAVE, TEST, CLEAR = 1, 2, 4, 8
PAIRS_PER_REPORT = 5


# Light of the levels 0..15 on the badge, full = 255 (the firmware shows level l as l * 21 / 5 of its 64)
LIGHT = [0, 5, 10, 18, 27, 38, 51, 66, 83, 102, 123, 145, 170, 196, 225, 255]


def levels(im, gamma):
    """PIL image -> 44 columns of 11 levels (0-15). gamma turns the picture's grey values into light;
    each pixel gets the level whose light is nearest."""
    from PIL import Image
    g = im.convert("L")
    if g.size != (W, H):
        fit = g.copy()
        fit.thumbnail((W, H), Image.BOX)
        g = Image.new("L", (W, H), 0)
        g.paste(fit, ((W - fit.width) // 2, (H - fit.height) // 2))
    px = g.load()
    # a pixel that is not black keeps at least level 1, so a fade does not end early
    return [[max(1, min(range(16), key=lambda v: abs(LIGHT[v] - 255 * (px[x, y] / 255) ** gamma))) if px[x, y] else 0 for y in range(H)]
            for x in range(W)]


def reports(cols):
    """One picture (44 columns of 11 levels) -> list of 64-byte reports."""
    out = []
    for first in range(0, W, PAIRS_PER_REPORT * 2):
        pairs = min(PAIRS_PER_REPORT, (W - first) // 2)
        nib = [v for c in range(first, first + pairs * 2) for v in cols[c]]
        data = bytes((nib[i] << 4) | nib[i + 1] for i in range(0, len(nib), 2))
        flags = COMMIT if first + pairs * 2 >= W else 0
        out.append((b"xgry" + bytes([flags, first, pairs]) + data).ljust(64, b"\0"))
    return out


STORE_MAX, STORE_UNIT = 80, 0.02  # pictures; seconds per unit of a picture's time (GREY_PIC_MAX, 20 ms in fw/)


def pack(cols):
    nib = [v for col in cols for v in col]
    return bytes((nib[i] << 4) | nib[i + 1] for i in range(0, len(nib), 2))


def unpack(data):
    """What the firmware's grey_unpack() does; used to check pack() before anything is sent."""
    nib = [(b >> 4, b & 15)[k] for b in data for k in (0, 1)]
    return [nib[c * H:(c + 1) * H] for c in range(W)]


BIG_MAX = 943  # pictures in the big store (code flash 0x38000-0x70000, GREY_ROM_MAX in fw/), firmware of 2026-12-29 on


def store_reports(frames, fps, times=None, big=False):
    """frames -> (reports, number of stored pictures). Equal neighbours become one picture with a longer time.
    times: seconds per frame (the file's own timing); without it every frame lasts 1/fps."""
    pics = []  # [units, cols]
    t = 0.0
    for i, f in enumerate(frames):
        # times are rounded on the running total, so the whole animation keeps its length
        dt = times[i] if times else 1 / fps
        units = max(1, round((t + dt) / STORE_UNIT) - round(t / STORE_UNIT))
        t += dt
        while units > 255:  # a picture that stays longer than 5.1 s is stored again
            pics.append([255, f])
            units -= 255
        if pics and pics[-1][1] == f and pics[-1][0] + units <= 255:
            pics[-1][0] += units
        else:
            pics.append([units, f])
    limit = BIG_MAX if big else STORE_MAX
    if len(pics) > limit:
        sys.exit(f"{len(pics)} different pictures, the badge stores at most {limit}"
                 + ("" if big else " in the small store (--big: 943, needs the firmware of 2026-12-29 or later)"))
    for _, f in pics:
        assert unpack(pack(f)) == f
    blob = b"".join(bytes([u]) + pack(f) for u, f in pics)
    if big:  # ops 4..6, offsets of 24 bits, pieces of 52 bytes (multiples of 4), each answered by the badge
        blob += b"\0" * (-len(blob) % 4)
        out = [(b"xgrs" + bytes([4])).ljust(64, b"\0")]
        for off in range(0, len(blob), 52):
            part = blob[off:off + 52]
            out.append((b"xgrs" + bytes([5, off & 255, (off >> 8) & 255, off >> 16, len(part)]) + part).ljust(64, b"\0"))
        out.append((b"xgrs" + bytes([6, len(pics) & 255, len(pics) >> 8])).ljust(64, b"\0"))
        return out, len(pics), len(blob)
    out = [(b"xgrs" + bytes([0])).ljust(64, b"\0")]
    for off in range(0, len(blob), 56):
        part = blob[off:off + 56]
        out.append((b"xgrs" + bytes([1, off & 255, off >> 8, len(part)]) + part).ljust(64, b"\0"))
    out.append((b"xgrs" + bytes([2, len(pics) & 255, len(pics) >> 8])).ljust(64, b"\0"))
    print("  times of the stored pictures (s):", " ".join(f"{u * STORE_UNIT:.2f}" for u, _ in pics))
    return out, len(pics), len(blob)


def command(flags):
    return (b"xgry" + bytes([flags, 0, 0])).ljust(64, b"\0")


def show(cols):
    ramp = " .:-=+*#%@@@@@@@"
    for y in range(H):
        print("  " + "".join(ramp[cols[x][y]] for x in range(W)))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("file", nargs="?")
    p.add_argument("--send", metavar="HIDRAW")
    p.add_argument("--fps", type=float, default=15.0)
    p.add_argument("--loops", type=int, default=0, help="times to play; 0 = until Ctrl-C")
    p.add_argument("--gamma", type=float, default=2.2)
    p.add_argument("--test", action="store_true")
    p.add_argument("--leave", action="store_true")
    p.add_argument("--store", action="store_true", help="write the animation to the badge's flash")
    p.add_argument("--big", action="store_true",
                   help="with --store: the big store (943 pictures); the badge confirms every piece")
    p.add_argument("--blind", action="store_true", help="with --big: do not wait for the badge's confirmations")
    p.add_argument("--erase-stored", action="store_true")
    p.add_argument("--file-timing", action="store_true",
                   help="with --store: use each frame's own time from the file instead of --fps")
    a = p.parse_args()

    if a.erase_stored:
        frames, single = [], (b"xgrs" + bytes([3])).ljust(64, b"\0")
    elif a.test or a.leave:
        frames, single = [], command(TEST | COMMIT if a.test else LEAVE)
    elif a.file:
        from PIL import Image
        im = Image.open(a.file)
        frames, single, durations = [], None, []
        for i in range(getattr(im, "n_frames", 1)):
            im.seek(i)
            frames.append(levels(im, a.gamma))
            durations.append(im.info.get("duration") or 0)
        file_times = [d / 1000 for d in durations] if a.file_timing and min(durations) > 0 else None
        if file_times:
            pass  # keep the file's frames and times as they are
        elif len(frames) > 1 and min(durations) > 0:
            # PIL merges identical neighbouring frames into one long frame when it writes a GIF: undo that
            base = min(durations)
            frames = [f for f, d in zip(frames, durations) for _ in range(max(1, round(d / base)))]
    else:
        p.error("give a picture file, --test or --leave")

    if a.store and not single:
        out, npics, nbytes = store_reports(frames, a.fps, file_times, a.big)
        print(f"{a.file}: {len(frames)} frames, " + (f"{sum(file_times):.1f} s by the file's timing" if file_times
              else f"{a.fps:g} a second") + f" -> {npics} stored pictures, "
              f"{nbytes} bytes of {(BIG_MAX if a.big else STORE_MAX) * 243}, {len(out)} reports")
        if not a.send:
            return
        if a.big and a.blind:
            # the firmware of 2026-12-29 (a551fbf6) cannot answer: its USB code replaces the answer with an empty
            # packet when the receive handler returns. So send without reading, as for the small store.
            with open(a.send, "wb", buffering=0) as dev:
                for r in out:
                    dev.write(b"\0" + r)
                    time.sleep(0.03)
            print(f"sent {npics} pictures to the big store without confirmation; look at the badge")
            return
        if a.big:
            import os
            import select
            fd = os.open(a.send, os.O_RDWR)
            names = {1: "refused (bad piece or no upload begun)", 2: "erase failed", 3: "write failed",
                     4: "read back differs"}
            for i, r in enumerate(out):
                while select.select([fd], [], [], 0)[0]:
                    os.read(fd, 64)
                os.write(fd, b"\0" + r)
                if not select.select([fd], [], [], 3.0)[0]:
                    sys.exit("no answer from the badge" + (": this firmware has no big store; nothing was changed. "
                             "Store without --big." if i == 0 else f" at report {i} of {len(out)}; the old animation "
                             "is gone, send again"))
                ans = os.read(fd, 64)
                if ans[:4] != b"xgrs" or ans[4] != r[4] or ans[5]:
                    sys.exit(f"report {i} of {len(out)}: the badge answered {ans[:6].hex(' ')}: "
                             f"{names.get(ans[5], 'unexpected')}; stopped")
            os.close(fd)
            print(f"stored and confirmed by the badge: {npics} pictures")
            return
        with open(a.send, "wb", buffering=0) as dev:
            for r in out:
                dev.write(b"\0" + r)
                time.sleep(0.02)  # the badge erases and writes flash as the data arrives
        print("stored; USB gives no answer, so look at the badge (animation mode)")
        return

    if not a.send:
        if single:
            print("would send:", single[:8].hex(" "), "...")
        else:
            used = sorted({v for f in frames for col in f for v in col})
            print(f"{a.file}: {len(frames)} picture(s), levels used {used}, "
                  f"{len(reports(frames[0]))} reports each, {a.fps:g} a second")
            for i in sorted({0, len(frames) // 2, len(frames) * 2 // 3}):
                print(f"picture {i}:")
                show(frames[i])
        return

    with open(a.send, "wb", buffering=0) as dev:
        def put(r):
            dev.write(b"\0" + r)
        if single:
            put(single)
            print("sent", "erase stored" if a.erase_stored else "test gradient" if a.test else "leave")
            return
        packed = [reports(f) for f in frames]
        n, t = 0, time.monotonic()
        try:
            while a.loops == 0 or n < a.loops:
                for pic in packed:
                    for r in pic:
                        put(r)
                    t += 1 / a.fps
                    time.sleep(max(0, t - time.monotonic()))
                n += 1
        except KeyboardInterrupt:
            pass
        finally:
            put(command(LEAVE))
        print(f"played {n} time(s), then told the badge to leave")


if __name__ == "__main__":
    sys.exit(main())
