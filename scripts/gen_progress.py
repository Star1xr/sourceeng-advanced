#!/usr/bin/env python3
"""Generates docs/progress.svg: a treemap with one box per work item (green = done, grey = open).

Usage: python3 scripts/gen_progress.py > docs/progress.svg
Edit CATEGORIES (name, boxes done, boxes total) to change the picture.
"""
import math

# (name, done, total). Box counts are the old counts scaled by 2.5 (20th Anniversary: 20 -> 50).
CATEGORIES = [
    ("20th Anniversary", 48, 50),
    ("Merged Episodes",  20, 20),
    ("GamepadUI",        13, 13),
    ("MangoHud",         10, 10),
    ("Video",            10, 10),
    ("Android / CI",      8, 10),
    ("dxvk-native",       3,  8),
]

W, H, TOP = 1000, 460, 34
BG, DONE, OPEN = "#0d1117", "#2ea043", "#6e7681"


def worst(row, side, scale):
    s = sum(a for _, a in row) * scale
    return max(max(side * side * a * scale / (s * s), (s * s) / (side * side * a * scale)) for _, a in row)


def squarify(items, x, y, w, h):
    """items: [(idx, area)] sorted desc, areas sum to w*h. Returns {idx: (x, y, w, h)}."""
    out = {}
    items = list(items)
    while items:
        side = min(w, h)
        row = [items[0]]
        i = 1
        while i < len(items) and worst(row + [items[i]], side, 1) <= worst(row, side, 1):
            row.append(items[i])
            i += 1
        items = items[i:]
        tot = sum(a for _, a in row)
        if w >= h:  # column on the left
            cw = tot / h
            cy = y
            for idx, a in row:
                ch = a / cw
                out[idx] = (x, cy, cw, ch)
                cy += ch
            x += cw
            w -= cw
        else:  # row on top
            rh = tot / w
            cx = x
            for idx, a in row:
                cw = a / rh
                out[idx] = (cx, y, cw, rh)
                cx += cw
            y += rh
            h -= rh
    return out


def grid(n, w, h):
    best = None
    for cols in range(1, n + 1):
        rows = math.ceil(n / cols)
        cell_w, cell_h = w / cols, h / rows
        waste = (cols * rows - n) / (cols * rows)
        score = abs(math.log(cell_w / cell_h)) + 3 * waste
        if best is None or score < best[0]:
            best = (score, cols, rows)
    return best[1], best[2]


def main():
    total = sum(t for _, _, t in CATEGORIES)
    done = sum(d for _, d, _ in CATEGORIES)
    area = W * (H - TOP)
    order = sorted(range(len(CATEGORIES)), key=lambda i: -CATEGORIES[i][2])
    items = [(i, CATEGORIES[i][2] / total * area) for i in order]
    rects = squarify(items, 0, TOP, W, H - TOP)

    o = []
    o.append(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}">')
    o.append(f'<rect x="0" y="0" width="{W}" height="{H}" fill="{BG}"/>')
    o.append(f'<text x="4" y="22" font-family="sans-serif" font-size="16" fill="#fff" stroke="{BG}" stroke-width="3" paint-order="stroke">'
             f'Source Engine Android: {done / total * 100:.1f}% ({done}/{total})</text>')
    for i, (name, d, t) in enumerate(CATEGORIES):
        x, y, w, h = rects[i]
        cols, rows = grid(t, w - 2, h - 2)
        rows = max(1, math.ceil(t / cols))
        ch = (h - 2) / rows
        pct = round(d / t * 100)
        o.append(f'<g><title>{name}: {d}/{t} ({pct}%)</title>')
        # rows with an (almost) equal number of boxes, so no space stays empty and no box looks bigger
        counts = [t // rows + (1 if r < t % rows else 0) for r in range(rows)]
        k = 0
        for r, in_row in enumerate(counts):
            cw = (w - 2) / in_row
            for c in range(in_row):
                fill = DONE if k < d else OPEN
                o.append(f'<rect x="{x + 1 + c * cw:.2f}" y="{y + 1 + r * ch:.2f}" width="{cw:.2f}" height="{ch:.2f}" fill="{fill}" stroke="{BG}" stroke-width="0.5"/>')
                k += 1
        o.append(f'<rect x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="{h:.2f}" fill="none" stroke="{BG}" stroke-width="2"/>')
        o.append(f'<text x="{x + 5:.2f}" y="{y + 16:.2f}" font-family="sans-serif" font-size="12" fill="#fff" stroke="{BG}" stroke-width="3" paint-order="stroke">{name} {pct}%</text></g>')
    o.append('</svg>')
    print("\n".join(o))


if __name__ == "__main__":
    main()
