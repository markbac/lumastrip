"""Trace a car's side profile from a photo into src/car_shapes.h.

The photos are not in the repo; pass their paths. For each car it follows the
roof, bonnet and tail edge column by column (the strongest colour edge near a
rough hand-placed outline, then smoothed), rounds off the side windows, and
writes run-length rows on the strip's car canvas:

    python tools/trace_car.py enyaq.png elroq.webp q8.webp

Needs Pillow. The numbers in CARS place each photo: x of the front bumper,
pixels per grid unit (the car is 100 units long), y of the wheel centres
(= grid y 32), wheel centres and radius in grid units, and the sill line.
"""

import sys
from pathlib import Path

from PIL import Image

OUT_SCALE = 1.5          # canvas pixels per grid unit (car 150 px long)
OUT_H = 44               # grid units from the roof (0) to the ground

# name, x0 (front bumper), k (px per unit), yc (wheel centre y), wheels, radius, sill,
# rough outline (to search near), side windows (rounded off when drawn), paint colour.
CARS = [
    ("enyaq", 75, 5.3, 328, (19, 80), 9.0, 34.0,
     [(2, 34), (1, 27), (2, 20), (26, 14), (46, 6), (61, 5), (82, 6), (93, 8), (97, 15), (99, 23), (99, 31), (97, 34)],
     [[(30, 16), (48, 7), (55, 7), (55, 16)], [(57, 16), (57, 7), (75, 7), (90, 10), (88, 15)]], 0x5f6b45),
    ("elroq", 122, 16.83, 732, (17, 84), 8.6, 34.5,
     [(0, 35), (0, 30), (1, 20), (7, 17), (24, 14), (46, 4), (58, 3), (85, 4), (93, 6), (97, 14), (100, 25), (99, 34)],
     [[(32, 14), (50, 5), (56, 5), (57, 13)], [(59, 13), (59, 5), (78, 5), (85, 10), (82, 12)]], 0x6e767c),
    ("q8", 108, 11.84, 432, (17, 80), 8.0, 33.5,
     [(0, 34), (1, 23), (4, 21), (26, 16), (31, 15), (45, 7), (64, 6), (78, 8), (92, 13), (97, 14), (99, 21), (99, 33)],
     [[(35, 16), (52, 8), (54, 8), (54, 16)], [(56, 16), (56, 8), (72, 9), (84, 13), (78, 15)]], 0xc3c8cd),
]


def dist(a, b):
    return sum((x - y) ** 2 for x, y in zip(a[:3], b[:3])) ** 0.5


def poly_top(poly, gx):
    """Highest point of the outline above grid x (None outside it)."""
    best = None
    for (x1, y1), (x2, y2) in zip(poly, poly[1:] + poly[:1]):
        if min(x1, x2) <= gx <= max(x1, x2) and x1 != x2:
            y = y1 + (gx - x1) * (y2 - y1) / (x2 - x1)
            best = y if best is None else min(best, y)
    return best


def inside(poly, x, y):
    c = False
    for (x1, y1), (x2, y2) in zip(poly, poly[1:] + poly[:1]):
        if (y1 > y) != (y2 > y) and x < x1 + (y - y1) * (x2 - x1) / (y2 - y1):
            c = not c
    return c


def chaikin(poly, n=2, a=0.12):
    """Round the corners of a closed polygon a little (cut a fraction @a off each corner)."""
    for _ in range(n):
        out = []
        for (x1, y1), (x2, y2) in zip(poly, poly[1:] + poly[:1]):
            out += [((1 - a) * x1 + a * x2, (1 - a) * y1 + a * y2), (a * x1 + (1 - a) * x2, a * y1 + (1 - a) * y2)]
        poly = out
    return poly


def top_edge(px, size, x0, k, yc, rough, step):
    """Grid-y of the car's top edge at grid x = 0, step, 2*step, ..., 100 (None off the car)."""
    w, h = size
    gy_to_y = lambda gy: yc + (gy - 32) * k
    out = []
    gx = 0.0
    while gx <= 100:
        t = poly_top(rough, gx)
        x = int(x0 + gx * k)
        if t is None or not 0 <= x < w:
            out.append(None)
        else:
            # Strongest change of colour within 3 units of the rough line, averaged over a few columns.
            lo, hi = int(gy_to_y(t - 3)), int(gy_to_y(t + 3))
            d = max(2, int(k / 4))
            grads = []
            for y in range(max(d, lo), min(h - d, hi)):
                g = 0
                for xx in (x - 2, x, x + 2):
                    xx = min(w - 1, max(0, xx))
                    g += dist(px[xx, y - d], px[xx, y + d])
                grads.append((y, g))
            # The first strong edge coming down from the sky is the outline; lines lower down are
            # creases, rails and reflections on the body.
            top_g = max(g for _, g in grads)
            by = next(y for y, g in grads if g >= 0.45 * top_g)
            # Move to the local peak of that edge.
            while True:
                nxt = [(y, g) for y, g in grads if y == by + 1]
                cur = [g for y, g in grads if y == by][0]
                if nxt and nxt[0][1] > cur:
                    by += 1
                else:
                    break
            out.append((by - yc) / k + 32)
        gx += step
    # Smooth: median of 9, then mean of 5.
    vals = out[:]
    for i in range(len(out)):
        win = [v for v in out[max(0, i - 4):i + 5] if v is not None]
        vals[i] = sorted(win)[len(win) // 2] if win and out[i] is not None else None
    sm = vals[:]
    for i in range(len(vals)):
        win = [v for v in vals[max(0, i - 2):i + 3] if v is not None]
        sm[i] = sum(win) / len(win) if win and vals[i] is not None else None
    return sm


def main(paths):
    out = ["/**", " * @file car_shapes.h", " * @brief Car side profiles traced from photos by tools/trace_car.py (do not edit).",
           " *", " * Each row is y, then runs of x0, x1, kind (1 body, 2 glass) on a",
           f" * {int(100 * OUT_SCALE)} x {int(OUT_H * OUT_SCALE)} canvas; wheels are drawn on top.", " */",
           "#pragma once", "#include <stdint.h>", ""]
    previews = []
    for (name, x0, k, yc, wheels, rad, sill, rough, windows, colour), path in zip(CARS, paths):
        im = Image.open(path).convert("RGB")
        px = im.load()
        step = 1 / OUT_SCALE
        tops = top_edge(px, im.size, x0, k, yc, rough, step)
        glass = [chaikin(w) for w in windows]
        W, H = int(100 * OUT_SCALE) + 1, int(OUT_H * OUT_SCALE)
        grid = []
        for oy in range(H):
            row = []
            gy = (oy + 0.5) / OUT_SCALE
            for ox in range(W):
                gx = ox / OUT_SCALE
                t = tops[ox] if ox < len(tops) else None
                bottom = min(sill, max(y for _, y in rough))
                if t is None or gy < t or gy > bottom:
                    row.append(0)
                elif any(inside(g, gx, gy) for g in glass):
                    row.append(2)
                else:
                    row.append(1)
            grid.append(row)
        runs = []
        for oy, row in enumerate(grid):
            x = 0
            while x < W:
                c = row[x]
                x1 = x
                while x1 + 1 < W and row[x1 + 1] == c:
                    x1 += 1
                if c:
                    runs.append((oy, x, x1, c))
                x = x1 + 1
        out.append(f"/// {name}: {len(runs)} runs (y, x0, x1, kind).")
        out.append(f"static const uint8_t CAR_{name.upper()}[][4] = {{")
        for i in range(0, len(runs), 8):
            out.append("    " + " ".join("{%d, %d, %d, %d}," % r for r in runs[i:i + 8]))
        out.append("};")
        out.append("")
        previews.append((name, grid, wheels, rad, colour))
    Path(__file__).resolve().parent.parent.joinpath("src", "car_shapes.h").write_text("\n".join(out), encoding="utf-8", newline="\n")

    # A preview of all three, as drawn on the strip (wheels included).
    S = 4
    sheet = Image.new("RGB", ((152 * S) * len(previews), 70 * S), (5, 8, 12))
    for n, (name, grid, wheels, rad, colour) in enumerate(previews):
        body = ((colour >> 16) & 255, (colour >> 8) & 255, colour & 255)
        for oy, row in enumerate(grid):
            for ox, c in enumerate(row):
                if c:
                    sheet.paste(body if c == 1 else (26, 33, 40), (n * 152 * S + ox * S, oy * S, n * 152 * S + ox * S + S, oy * S + S))
        from PIL import ImageDraw
        d = ImageDraw.Draw(sheet)
        for wx in wheels:
            cx, cy = n * 152 * S + wx * OUT_SCALE * S, 32 * OUT_SCALE * S
            for r, col in ((rad + 1, (5, 8, 12)), (rad, (20, 22, 25)), (rad * 0.62, (150, 156, 162)), (rad * 0.2, (60, 64, 70))):
                rr = r * OUT_SCALE * S
                d.ellipse((cx - rr, cy - rr, cx + rr, cy + rr), fill=col)
    sheet.save(Path(sys.argv[0]).resolve().parent / "car_preview.png")


if __name__ == "__main__":
    main(sys.argv[1:4])
