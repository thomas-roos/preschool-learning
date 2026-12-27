#!/usr/bin/env python3
"""Makes the puzzles of data/dots.txt (join the dots) and data/paint (paint by numbers)
from the pictures of data/de/items.txt. Needs numpy and opencv-python.

    tools/puzzles.py [SHEETS]    SHEETS: a folder for overviews, to check them by eye

dots.txt:  level|picture|x,y x,y ...  the dots in order, in 1/1000 of the picture
paint.txt: level|picture|file|colours|c,x,y c,x,y ...  for each field its colour and the place
           of its number. The grey value of a pixel in paint/<file>.png is its field, 0 is none.
"""
import multiprocessing
import pathlib
import sys
import urllib.request

import cv2
import numpy as np

cv2.setNumThreads(1)

DATA = pathlib.Path(__file__).resolve().parent.parent / "data"
URL = "https://raw.githubusercontent.com/googlefonts/noto-emoji/v2026-09-24-unicode18_0/2D/png/512/emoji_u{}.png"
CACHE = pathlib.Path(__file__).resolve().parent.parent / ".home/noto"
DOTS = (6, 8, 10, 15, 20)   # for each level
GAP = {6: .115, 8: .115, 10: .115, 15: .085, 20: .08}  # smallest distance, a number has to fit between
SMALL = 21                  # smallest radius of a field in pixels of 512, for its number
# The ones that still look like the thing, chosen by eye
GOOD = {
    6: "haus boot schuh fisch birne rakete",
    8: "haus boot fisch apfel schuh auto birne socken",
    10: "stern hut pilz auto haus boot baum apfel rakete schluessel",
    15: "haus hase mond hut zahn pilz apfel auto schuessel vase pinguin loeffel boot",
    20: "ente katze baum pilz mond zahn hut schmetterling schluessel zug elefant igel frosch",
}
UGLY = {("haus", 2), ("zug", 2), ("traktor", 2), ("krokodil", 2), ("apfel", 3), ("hut", 3), ("hut", 4)}
CROSS = np.array([[0, 1, 0], [1, 1, 1], [0, 1, 0]], np.uint8)  # a diagonal neighbour can have the same colour


def picture(name, code):
    file = CACHE / f"{name}.png"
    if not file.exists():
        CACHE.mkdir(parents=True, exist_ok=True)
        file.write_bytes(urllib.request.urlopen(URL.format(code)).read())
    return cv2.imread(str(file), cv2.IMREAD_UNCHANGED)


def square(mask):
    """The place of the picture in a square with a margin: offset and size"""
    y, x = np.nonzero(mask)
    size = max(np.ptp(x), np.ptp(y)) * 1.12
    return (x.max() + x.min() - size) / 2, (y.max() + y.min() - size) / 2, size


def dots(mask, n):
    """The n most important corners of the outline, and how well they show it"""
    outline = max(cv2.findContours(mask, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_NONE)[0], key=cv2.contourArea)[:, 0]
    left, top, size = square(mask)
    p = (outline[::max(1, len(outline) // 240)] - (left, top)) / size

    def area():
        a, b = np.roll(p, 1, 0) - p, np.roll(p, -1, 0) - p
        return abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0])
    while len(p) > 3:
        far = np.linalg.norm(p - np.roll(p, -1, 0), axis=1)
        if far.min() >= GAP[n] and len(p) <= n:
            break
        s = area()
        i = int(far.argmin())
        j = (i + 1) % len(p)
        # As long as there are plenty, only the flattest go
        p = np.delete(p, int(s.argmin()) if len(p) > 2 * n or far.min() >= GAP[n] else (i if s[i] < s[j] else j), 0)
    d = np.linalg.norm(p[:, None] - p[None], axis=2) + np.eye(len(p))
    if len(p) != n or d.min() < GAP[n] * 0.95:
        return None, 0
    shape = np.zeros_like(mask)
    cv2.fillPoly(shape, [(p * size + (left, top)).astype(np.int32)], 255)
    whole = np.zeros_like(mask)
    cv2.fillPoly(whole, [outline], 255)
    p = np.roll(p, -int(p[:, 1].argmin()), 0)   # number 1 is on top
    return p, np.count_nonzero(shape & whole) / np.count_nonzero(shape | whole)


def fields(img, colours):
    mask = (img[:, :, 3] > 128).astype(np.uint8)
    lab = cv2.cvtColor(cv2.medianBlur(img[:, :, :3], 9), cv2.COLOR_BGR2LAB)
    inside = lab[mask > 0].astype(np.float32)
    cv2.setRNGSeed(1)
    _, label, centre = cv2.kmeans(inside, colours, None, (3, 60, 0.2), 6, cv2.KMEANS_PP_CENTERS)
    if min(np.linalg.norm(a - b) for i, a in enumerate(centre) for b in centre[:i]) < 26:
        return None
    of = np.full(mask.shape, -1, np.int32)
    of[mask > 0] = label[:, 0]
    # Specks go all at once: each pixel gets the most frequent colour around it
    around = np.stack([cv2.blur((of == c).astype(np.float32), (15, 15)) for c in range(colours)])
    of = np.where(mask > 0, around.argmax(0), -1).astype(np.int32)
    # Fields that are too small for a number go to the neighbour they touch most
    while True:
        small = None
        parts = []
        for c in range(colours):
            m = (of == c).astype(np.uint8)
            n, part, stats, _ = cv2.connectedComponentsWithStats(m, connectivity=4)
            near = cv2.distanceTransform(cv2.copyMakeBorder(m, 1, 1, 1, 1, cv2.BORDER_CONSTANT), cv2.DIST_L2, 5)[1:-1, 1:-1]
            for i in range(1, n):
                if stats[i][4] >= 3 * SMALL * SMALL and near[part == i].max() >= SMALL:
                    parts.append((c, part == i, near))
                elif small is None or stats[i][4] < small[0]:
                    small = stats[i][4], part == i
        if small is None:
            break
        small = small[1]
        ring = of[(cv2.dilate(small.astype(np.uint8), CROSS) > 0) & ~small & (of >= 0)]
        of[small] = np.bincount(ring).argmax() if len(ring) else -1
    seen = sorted({c for c, _, _ in parts})
    if len(seen) != colours:
        return None
    # The darkest colour gets the last number
    seen.sort(key=lambda c: -centre[c][0])
    rgb = cv2.cvtColor(centre.astype(np.uint8)[None], cv2.COLOR_LAB2RGB)[0]
    number = np.zeros(mask.shape, np.uint8)
    places = []
    for nr, (c, m, far) in enumerate(sorted(parts, key=lambda q: seen.index(q[0])), 1):
        number[m] = nr
        y, x = np.unravel_index((far * m).argmax(), far.shape)
        places.append((seen.index(c) + 1, int(x), int(y)))
    return number, ["%02x%02x%02x" % tuple(rgb[c]) for c in seen], places


def puzzles(row):
    name, code = row
    img = picture(name, code)
    mask = (img[:, :, 3] > 128).astype(np.uint8) * 255
    joined = [(n, *dots(mask, n)) for n in DOTS]
    return name, square(mask), joined, [(c, fields(img, c)) for c in (2, 3, 4, 5, 6)]


def main():
    rows = [l.split("|")[:2] for l in (DATA / "de/items.txt").read_text().splitlines() if l and l[0] != "#"]
    sheets = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else None
    out, tiles, paint, ptiles = [], [], [], []
    with multiprocessing.Pool(12) as pool:
        made = pool.map(puzzles, rows, 1)
    for name, place, joined, painted in made:
        for n, p, good in joined:
            if name not in GOOD[n].split():
                continue
            assert p is not None, (name, n)
            left, top, size = place
            out.append((DOTS.index(n) + 1, name, " ".join(
                f"{round((x * size + left) / 0.512)},{round((y * size + top) / 0.512)}" for x, y in p)))
            t = np.full((200, 200, 3), 255, np.uint8)
            cv2.polylines(t, [(p * 200).astype(np.int32)], True, (200, 120, 0), 2)
            for i, (x, y) in enumerate(p, 1):
                cv2.putText(t, str(i), (int(x * 200) - 5, int(y * 200) + 4), 0, 0.4, (0, 0, 0), 1)
            cv2.putText(t, f"{name} {n}", (2, 197), 0, 0.4, (0, 0, 255), 1)
            tiles.append(t)
        done = set()
        for colours, f in painted:
            if (name, colours) in UGLY or not f or len(f[2]) in done or not 3 <= len(f[2]) <= 16:
                continue
            done.add(len(f[2]))
            paint.append((name, colours, *f))
            t = np.full((512, 512, 3), 255, np.uint8)
            for i, (c, x, y) in enumerate(f[2], 1):
                h = f[1][c - 1]
                t[f[0] == i] = (int(h[4:], 16), int(h[2:4], 16), int(h[:2], 16))
            for c, x, y in f[2]:
                cv2.putText(t, str(c), (x - 14, y + 14), 0, 1.3, (0, 255, 0), 4)
            t = cv2.resize(t, (200, 200), interpolation=cv2.INTER_AREA)
            cv2.putText(t, f"{name} {colours}c {len(f[2])}f", (2, 197), 0, 0.4, (0, 0, 255), 1)
            ptiles.append(t)
    (DATA / "dots.txt").write_text("".join(f"{l}|{name}|{p}\n" for l, name, p in sorted(out)))
    (DATA / "paint").mkdir(exist_ok=True)
    # Many colours and fields are harder. Each level gets a fifth of the pictures.
    paint.sort(key=lambda q: (2 * q[1] + len(q[4]), q[0]))
    with open(DATA / "paint.txt", "w") as f:
        for i, (name, colours, number, rgb, places) in enumerate(paint):
            f.write(f"{i * 5 // len(paint) + 1}|{name}|{name}-{colours}|{' '.join(rgb)}|"
                    + " ".join(f"{c},{x},{y}" for c, x, y in places) + "\n")
            cv2.imwrite(str(DATA / f"paint/{name}-{colours}.png"), number, [cv2.IMWRITE_PNG_COMPRESSION, 9])
    print(len(out), "dots", len(paint), "paint")
    if sheets:
        for kind, ts in (("dots", tiles), ("paint", ptiles)):
            for s in range(0, len(ts), 60):
                part = ts[s:s + 60] + [np.full((200, 200, 3), 255, np.uint8)] * (-len(ts[s:s + 60]) % 10)
                cv2.imwrite(str(sheets / f"{kind}-{s // 60}.png"),
                            np.vstack([np.hstack(part[i:i + 10]) for i in range(0, len(part), 10)]))


if __name__ == "__main__":
    main()
