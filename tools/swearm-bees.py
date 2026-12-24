# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#
# Draws the picture behind Swearm's panel: a skep and seven bees, cut the way
# a linoprint is cut by hand: every edge a run of short straight cuts, none
# quite where it was meant, lines that start blunt and end in a point, and
# ink that did not take everywhere. Pale bone on clear, as the prints behind
# the other panels are prepared.
#
#   python3 tools/swearm-bees.py res/swearm-bees.png [proof-on-black.png]
import math, random, struct, sys, zlib

W, H, SS = 1440, 800, 3
BW, BH = W * SS, H * SS
rows = [bytearray(BW) for _ in range(BH)]
ONE, ZERO = b'\xff' * BW, bytes(BW)
rnd = random.Random(11)
U = rnd.uniform

_grid = [random.Random(5).uniform(-1, 1) for _ in range(4096)]
def cloud(x, y, seed):
    ix, iy = math.floor(x), math.floor(y)
    fx, fy = x - ix, y - iy
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    def g(a, b):
        return _grid[((a * 73856093) ^ (b * 19349663) ^ (seed * 83492791)) & 4095]
    top = g(ix, iy) + (g(ix + 1, iy) - g(ix, iy)) * fx
    low = g(ix, iy + 1) + (g(ix + 1, iy + 1) - g(ix, iy + 1)) * fx
    return top + (low - top) * fy

# ---- the knife (all in picture pixels; the grid is SS times finer)
def drift(x, y):
    # nothing lands quite where it was drawn: the whole block is a little out
    return (x + 7.0 * cloud(x / 150.0, y / 150.0, 21) + 2.5 * cloud(x / 41.0, y / 41.0, 22),
            y + 7.0 * cloud(x / 150.0, y / 150.0, 23) + 2.5 * cloud(x / 41.0, y / 41.0, 24))

def fill(pts, on=True, true=False):
    src = ONE if on else ZERO
    p = [(x * SS, y * SS) for x, y in (pts if true else [drift(x, y) for x, y in pts])]
    y0 = max(0, int(min(y for _, y in p)))
    y1 = min(BH - 1, int(max(y for _, y in p)) + 1)
    n = len(p)
    for y in range(y0, y1 + 1):
        yc = y + 0.5
        xs = []
        for i in range(n):
            (ax, ay), (bx, by) = p[i], p[(i + 1) % n]
            if (ay <= yc) != (by <= yc):
                xs.append(ax + (yc - ay) * (bx - ax) / (by - ay))
        xs.sort()
        for i in range(0, len(xs) - 1, 2):
            x0, x1 = max(0, int(xs[i] + 0.5)), min(BW, int(xs[i + 1] + 0.5))
            if x1 > x0:
                rows[y][x0:x1] = src[:x1 - x0]

def facets(pts, seg):
    # the same path as a run of short straight cuts, none the same length
    out = [pts[0]]
    for i in range(len(pts) - 1):
        (ax, ay), (bx, by) = pts[i], pts[i + 1]
        k = max(1, int(round(math.dist(pts[i], pts[i + 1]) / seg)))
        for j in range(1, k):
            u = (j + U(-0.3, 0.3)) / k
            out.append((ax + (bx - ax) * u, ay + (by - ay) * u))
        out.append((bx, by))
    return out

def cut(pts, width, on=True, wob=0.34, jit=0.2, taper=(0.0, 0.0), closed=False, seg=None, skew=0.5, gaps=0.0):
    # a line left standing (or cut away): straight pieces, the width and the
    # path both unsteady, the ends chopped at a slant or run out to a point
    nd = facets(pts, seg or max(8.0, 1.7 * width))
    if closed:
        nd = nd[:-1]
    n = len(nd)
    if n < 2:
        return
    lens = [0.0]
    for i in range(1, n):
        lens.append(lens[-1] + math.dist(nd[i - 1], nd[i]))
    total = lens[-1] or 1.0
    left, right = [], []
    for i in range(n):
        a = nd[i - 1] if closed else nd[max(0, i - 1)]
        b = nd[(i + 1) % n] if closed else nd[min(n - 1, i + 1)]
        d = math.dist(a, b) or 1.0
        nx, ny = -(b[1] - a[1]) / d, (b[0] - a[0]) / d
        t = lens[i] / total
        w = width * (1 + U(-wob, wob))
        if rnd.random() < 0.13:
            w *= U(0.4, 0.75)  # the tool slipped
        if not closed:
            if taper[0] > 0 and t < taper[0]:
                w *= max(0.05, (t / taper[0]) ** 0.8)
            if taper[1] > 0 and t > 1 - taper[1]:
                w *= max(0.05, ((1 - t) / taper[1]) ** 0.8)
        off = U(-jit, jit) * width
        left.append((nd[i][0] + nx * (off + w / 2), nd[i][1] + ny * (off + w / 2)))
        right.append((nd[i][0] + nx * (off - w / 2), nd[i][1] + ny * (off - w / 2)))
    if not closed:
        for end, other, tap in ((0, 1, taper[0]), (n - 1, n - 2, taper[1])):
            if tap > 0:
                continue
            d = math.dist(nd[end], nd[other]) or 1.0
            tx, ty = (nd[end][0] - nd[other][0]) / d, (nd[end][1] - nd[other][1]) / d
            k = U(-skew, skew) * width
            left[end] = (left[end][0] + tx * k, left[end][1] + ty * k)
            right[end] = (right[end][0] - tx * k, right[end][1] - ty * k)
    for i in range(n if closed else n - 1):
        j = (i + 1) % n
        if rnd.random() >= gaps:
            fill([left[i], left[j], right[j], right[i]], on)

def wedge(a, b, w0, w1, on=True):
    # one push of the gouge: blunt where it went in, a point where it came out
    d = math.dist(a, b) or 1.0
    nx, ny = -(b[1] - a[1]) / d, (b[0] - a[0]) / d
    m = U(0.25, 0.65)
    mx, my = a[0] + (b[0] - a[0]) * m + nx * U(-0.3, 0.3) * w0, a[1] + (b[1] - a[1]) * m + ny * U(-0.3, 0.3) * w0
    wm = (w0 + (w1 - w0) * m) * U(0.7, 1.4)
    k = U(-0.4, 0.4) * w0
    tx, ty = (b[0] - a[0]) / d, (b[1] - a[1]) / d
    fill([(a[0] + nx * w0 / 2 + tx * k, a[1] + ny * w0 / 2 + ty * k), (mx + nx * wm / 2, my + ny * wm / 2), (b[0] + nx * w1 / 2, b[1] + ny * w1 / 2),
          (b[0] - nx * w1 / 2, b[1] - ny * w1 / 2), (mx - nx * wm / 2, my - ny * wm / 2), (a[0] - nx * w0 / 2 - tx * k, a[1] - ny * w0 / 2 - ty * k)], on)

def hack(pts, amp, seg):
    # an edge cut by hand: short straight pieces, each a little in or out,
    # and now and then a bite
    nd = facets(list(pts) + [pts[0]], seg)[:-1]
    n = len(nd)
    out = []
    for i in range(n):
        ax, ay = nd[i - 1]
        bx, by = nd[(i + 1) % n]
        d = math.hypot(bx - ax, by - ay) or 1.0
        nx, ny = -(by - ay) / d, (bx - ax) / d
        k = U(-1.5 * amp, 1.5 * amp)
        if rnd.random() < 0.13:
            k = U(1.8, 3.2) * amp
        out.append((nd[i][0] + nx * k, nd[i][1] + ny * k))
    return out

def lump(cx, cy, rx, ry, turn, n):
    # a shape with corners: n of them, none evenly placed
    c, s = math.cos(turn), math.sin(turn)
    out = []
    for i in range(n):
        a = 2 * math.pi * (i + U(-0.22, 0.22)) / n
        r = U(0.8, 1.16)
        out.append((cx + r * (rx * math.cos(a) * c - ry * math.sin(a) * s), cy + r * (rx * math.cos(a) * s + ry * math.sin(a) * c)))
    return out

# ---- a bee, seen from above, head towards -y before it is turned
def bee(cx, cy, s, turn, trail=5):
    ca, sa = math.cos(turn), math.sin(turn)
    def T(x, y):
        return (cx + s * (x * ca - y * sa), cy + s * (x * sa + y * ca))
    line = max(6.5, 0.125 * s)

    # where it has been: pushes of the gouge behind it, curling, getting smaller
    bend = rnd.choice((-1, 1)) * U(0.12, 0.3)
    path = []
    x, y, heading = 0.0, 1.75, math.pi / 2
    for i in range(60):
        path.append(T(x, y))
        heading += bend * 0.07 * (1 + i / 30.0)
        x += 0.09 * math.cos(heading)
        y += 0.09 * math.sin(heading)
    i, n = 2, 0
    while i + 5 < len(path) and n < trail:
        wedge(path[i + 4], path[i], line * (1.05 - 0.1 * n) * U(0.8, 1.15), 0.8)
        i += 9
        n += 1

    # wings: an outline of straight cuts, and a vein. No two the same.
    for side in (-1, 1):
        for (bx, by), length, wide, slant in (((0.17, -0.14), 1.28, 0.34, -14.0), ((0.15, 0.05), 0.92, 0.27, 30.0)):
            length *= U(0.84, 1.14)
            wide *= U(0.82, 1.2)
            d = math.radians(slant + U(-11, 11))
            def at(u, v):
                return T(side * (bx + u * length * math.cos(d) - v * math.sin(d)), by + u * length * math.sin(d) + v * math.cos(d))
            edge = []
            for i in range(9):
                t = 2 * math.pi * (i + (U(-0.3, 0.3) if i else 0.0)) / 9
                u = (1 - math.cos(t)) / 2
                edge.append(at(u, wide * math.sin(t) * math.sqrt(u) * U(0.8, 1.2)))
            edge.append(edge[0])
            cut(edge, line * 1.1, wob=0.36, jit=0.17, closed=True, seg=max(10.0, 0.36 * s), gaps=0.03)
            wedge(at(0.1, 0.0), at(U(0.7, 0.85), U(-0.05, 0.05)), line * 0.75, 0.8)

    # feelers and legs: two straight cuts each, with an elbow
    for side in (-1, 1):
        cut([T(side * 0.09, -0.74), T(side * U(0.2, 0.27), -U(0.94, 1.02)), T(side * U(0.36, 0.44), -U(1.06, 1.16))], line * 0.62, taper=(0.0, 0.5), seg=99)
        cut([T(side * 0.3, 0.42), T(side * U(0.52, 0.6), U(0.56, 0.66)), T(side * U(0.54, 0.64), U(0.82, 0.92))], line * 0.62, taper=(0.0, 0.5), seg=99)
        cut([T(side * 0.24, -0.4), T(side * U(0.42, 0.5), -U(0.5, 0.6)), T(side * U(0.48, 0.58), -U(0.68, 0.78))], line * 0.58, taper=(0.0, 0.5), seg=99)

    # the body: three solid pieces, with corners
    tail = []
    for i in range(11):
        t = 2 * math.pi * (i + U(-0.25, 0.25)) / 11
        pinch = 1 - 0.36 * ((1 - math.cos(t)) / 2) ** 2
        tail.append(T(0.43 * math.sin(t) * pinch * U(0.86, 1.12), 0.74 - 0.70 * math.cos(t)))
    fill(hack(tail, 0.03 * s, 0.3 * s))
    fill(hack(lump(*T(0, -0.2), 0.36 * s, 0.34 * s, turn, 9), 0.035 * s, 0.2 * s))
    fill(hack(lump(*T(0, -0.64), 0.25 * s, 0.19 * s, turn, 7), 0.02 * s, 0.2 * s))
    # cut between the pieces, and the bands across the tail: straight, and
    # not quite square to it
    wedge(T(-0.34, 0.1 + U(-0.03, 0.03)), T(0.34, 0.11 + U(-0.03, 0.03)), 0.06 * s, 0.03 * s, on=False)
    wedge(T(0.24, -0.5 + U(-0.02, 0.02)), T(-0.24, -0.49 + U(-0.02, 0.02)), 0.05 * s, 0.02 * s, on=False)
    for k, y in enumerate((0.42, 0.74, 1.04)):
        a, b = T(-0.52, y + U(-0.09, 0.09)), T(0.52, y + U(-0.09, 0.09))
        if (k + (turn > 0)) % 2:
            a, b = b, a
        wedge(a, b, 0.1 * s * U(0.85, 1.15), 0.045 * s, on=False)
    # fur: a few nicks in the middle piece
    for i in range(5):
        a = U(0, 2 * math.pi)
        r0, r1 = U(0.04, 0.1), U(0.2, 0.28)
        wedge(T(r1 * math.cos(a), -0.2 + r1 * math.sin(a)), T(r0 * math.cos(a), -0.2 + r0 * math.sin(a)), 0.05 * s, 0.6, on=False)

# ---- the skep: coils of straw, one on another, none quite level
def skep(cx, base, half, tall, coils=8):
    band = tall / coils
    def reach(y):
        h = min(1.0, max(0.0, (base - y) / (tall * 1.03)))
        return half * (1 - h ** 2.7) ** (1 / 2.1)
    for i in range(coils):
        y = base - (i + 0.5) * band + U(-4, 4)
        mid = cx + 0.04 * (base - y) + U(-9, 9)  # it leans
        hw = reach(y) + (4 if i == 0 else 0) + U(-12, 10)
        tilt = U(-0.035, 0.035)
        thick = band * 0.8 * U(0.82, 1.12)
        def at(u):
            return y + 8 * (1 - u * u) + tilt * hw * u
        top, bottom = [], []
        for k in range(9):
            u = k / 4 - 1
            top.append((mid + hw * u, at(u) - thick / 2 * U(0.74, 1.16)))
            bottom.append((mid + hw * u, at(u) + thick / 2 * U(0.74, 1.16)))
        ends = [(mid + hw + thick * U(0.12, 0.34), at(1) + U(-5, 5))], [(mid - hw - thick * U(0.12, 0.34), at(-1) + U(-5, 5))]
        fill(hack(top + ends[0] + bottom[::-1] + ends[1], 2.6, 19.0))
        # the binding: slanting nicks, set like bricks
        gap = 40
        x = -hw + (gap / 2 if i % 2 else gap) + U(-6, 6)
        while x < hw - 12:
            u = x / hw
            lean = 5 + 4 * u + U(-3, 3)
            a, b = (mid + x - lean, at(u) - thick * U(0.3, 0.42)), (mid + x + lean, at(u) + thick * U(0.3, 0.42))
            if rnd.random() < 0.5:
                a, b = b, a
            wedge(a, b, U(5.0, 10.5), 0.8, on=False)
            x += gap + U(-15, 15)
    # the loop at the top
    top = base - tall
    mid = cx + 0.03 * tall
    cut([(mid - 10, top + 8), (mid - 17, top - 12), (mid - 3, top - 31), (mid + 14, top - 20), (mid + 11, top + 8)], 9.5, seg=99)
    # the way in
    fill(hack([(cx - 36, base + 8), (cx - 38, base - 34), (cx - 22, base - 68), (cx + 5, base - 80), (cx + 28, base - 64), (cx + 37, base - 30), (cx + 35, base + 8)], 2.4, 16.0), on=False)

def blade(x, y, tall, lean, width=9.5):
    cut([(x, y), (x + lean * U(0.15, 0.4), y - tall * U(0.4, 0.6)), (x + lean, y - tall)], width, taper=(0.0, 0.95), seg=99, wob=0.15)

def head(x, y, tall, lean):
    # a seed head on a stalk, nicked as an ear of corn is
    knee = (x + lean * 0.25 + U(-5, 5), y - tall * 0.5)
    tip = (x + lean, y - tall)
    cut([(x, y), knee, tip], 8.5, seg=45, wob=0.25)
    turn = math.atan2(tip[1] - knee[1], tip[0] - knee[0]) + math.pi / 2
    c, s = math.cos(turn), math.sin(turn)
    cx, cy = tip[0] + 30 * s, tip[1] - 30 * c
    def at(a, b):
        return (cx + a * c - b * s, cy + a * s + b * c)
    fill(hack([at(-4, 40), at(-14, 20), at(-16, -6), at(-9, -30), at(2, -45), at(12, -24), at(15, 4), at(4, 40)], 2.0, 17.0))
    for k in range(-2, 3):
        for side in (-1, 1):
            wedge(at(side * 18, k * 14.0 - 10 + U(-2, 2)), at(side * 1.5, k * 14.0 + U(-2, 2)), U(4.5, 6.5), 0.7, on=False)
    a = (x + lean * 0.12, y - tall * 0.3)
    cut([a, (a[0] + 24, a[1] - 20), (a[0] + 46, a[1] - 12)], 8.5, taper=(0.0, 0.8), seg=99)

# ================================================================ the picture
CX, BASE = 262, 692

# the ground: long cuts, broken, as in the hills
for y, x0, x1 in ((740, 30, 950), (758, 90, 900), (774, 20, 820), (790, 60, 640)):
    x = x0
    while x < x1:
        end = min(x1, x + U(60, 230))
        if end - x > 24:
            pts = [(x + (end - x) * k / 4, y + U(-3.5, 3.5)) for k in range(5)]
            cut(pts, U(8, 15), wob=0.4, jit=0.22, taper=(U(0.1, 0.4), U(0.2, 0.5)), seg=26)
        x = end + U(14, 46)

# grass and seed heads
for x in (34, 58, 86):
    blade(x, 744, U(60, 120), U(-30, 14))
for x in (486, 508, 534):
    blade(x, 746, U(40, 78), U(-14, 30))
head(560, 748, 150, 30)
head(690, 752, 120, -20)
head(836, 748, 165, 36)
for x in (640, 664, 800, 866, 900, 936):
    blade(x, 750, U(40, 105), U(-26, 26))

# the board the skep stands on, and its legs
cut([(CX - 215, BASE + 24), (CX - 70, BASE + 20), (CX + 80, BASE + 25), (CX + 218, BASE + 20)], 22, wob=0.16, jit=0.07, seg=34)
for side in (-1, 1):
    wedge((CX + side * 150 + U(-6, 6), BASE + 28), (CX + side * 160, BASE + 66), 18, 11)
skep(CX, BASE + 8, 172, 352)

# seven bees: one in the middle, three pairs round it
for x, y, s, deg, trail in (
        (742, 352, 84, -22, 5),      # the middle one
        (548, 214, 58, 62, 4), (590, 440, 52, -118, 3),
        (930, 196, 64, -58, 5), (968, 498, 56, 24, 4),
        (1168, 330, 70, -96, 3), (1322, 150, 50, -34, 2),
        ):
    bee(x, y, s, math.radians(deg), trail)
# two more, small, at the door
bee(CX + 226, BASE - 150, 30, math.radians(-64), 0)
bee(CX + 150, BASE - 372, 34, math.radians(38), 2)

# what the tool left standing in the cleared ground: short ridges, in runs
def clear(x, y, r):
    for yy in range(int((y - r) * SS), int((y + r) * SS), 6):
        if 0 <= yy < BH and any(rows[yy][max(0, int((x - r) * SS)):int((x + r) * SS)]):
            return False
    return True
made, tries = 0, 0
while made < 30 and tries < 6000:
    tries += 1
    x, y = U(30, W - 30), U(20, H - 120)
    if x > 1000 and y > 560:
        continue
    if not clear(x, y, 44):
        continue
    made += 1
    lean = U(-0.5, 0.5) + (0.0 if rnd.random() < 0.7 else 1.3)
    c, s_ = math.cos(lean), math.sin(lean)
    for k in range(rnd.randint(2, 6)):
        off = (k - 2) * U(8, 12)
        long = U(10, 58)
        mx, my = x - s_ * off + U(-7, 7) * c, y + c * off + U(-7, 7) * s_
        a, b = (mx - c * long / 2, my - s_ * long / 2), (mx + c * long / 2, my + s_ * long / 2)
        if rnd.random() < 0.3:
            a, b = b, a
        wedge(a, b, U(3.5, 8.5), 0.6)

# chips out of the ink
inked = [(x, y) for y in range(0, BH, 7) for x in range(0, BW, 7) if rows[y][x]]
for x, y in rnd.sample(inked, len(inked) // 90):
    x, y, r = x / SS, y / SS, U(1.2, 3.4)
    a = U(0, 6.28)
    fill([(x + r * U(0.6, 1.3) * math.cos(a + k * 2.1), y + r * U(0.6, 1.3) * math.sin(a + k * 2.1)) for k in range(3)], on=False, true=True)

# and every edge worried at: bites out of it, and burrs left standing on it
edges = []
for y in range(2, BH, 5):
    row, x, want = rows[y], 0, b'\xff'
    while True:
        x = row.find(want, x)
        if x < 0:
            break
        edges.append((x, y))
        want = b'\x00' if want == b'\xff' else b'\xff'
for x, y in rnd.sample(edges, len(edges) // 6):
    x, y = x / SS + U(-1.5, 1.5), y / SS + U(-1.5, 1.5)
    bite = rnd.random() < 0.62
    r = U(1.6, 4.4) if bite else U(1.5, 4.0)
    a = U(0, 6.28)
    fill([(x + r * U(0.5, 1.4) * math.cos(a + k * 2.1), y + r * U(0.5, 1.4) * math.sin(a + k * 2.1)) for k in range(3)], on=not bite, true=True)

# ---- how the ink took: thin in patches, where it breaks up into grain, and
# dragged in streaks the way the roller went
grain = random.Random(3)
def ink(x, y):
    thin = cloud(x / 75.0, y / 75.0, 1) + 0.5 * cloud(x / 24.0, y / 24.0, 2)
    thin = min(1.0, max(0.0, (thin - 0.18) / 0.6))
    k = 1.0 - 0.4 * thin
    if grain.random() < 0.03 + 0.34 * thin * thin:
        k *= grain.random() * 0.45
    if cloud(x / 34.0, y / 34.0, 7) + 0.4 * cloud(x / 9.0, y / 9.0, 8) > 0.86:
        k *= 0.12  # a bald spot
    streak = cloud(x / 130.0, y / 3.2, 3) + 0.6 * cloud(x / 60.0, y / 1.7, 4)
    if streak > 0.6:
        k *= 0.4
    return k

# ---- to a PNG: bone, with the cover of each pixel as how solid it is
out = bytearray()
R, G, B, FULL = 242, 238, 226, 231
blank = bytes([0]) + bytes([R, G, B, 0]) * W
for y in range(H):
    a, b, c = rows[y * SS], rows[y * SS + 1], rows[y * SS + 2]
    if not (any(a) or any(b) or any(c)):
        out += blank
        continue
    line = bytearray(blank)
    cols = [p + q for p, q in zip(map(sum, zip(a[0::3], a[1::3], a[2::3])), map(sum, zip(b[0::3], b[1::3], b[2::3], c[0::3], c[1::3], c[2::3])))]
    for x, v in enumerate(cols):
        if v:
            line[4 + 4 * x] = int(v * FULL / 2295 * ink(x, y))
    out += line
def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(bytes(out), 9)) + chunk(b'IEND', b'')
open(sys.argv[1], 'wb').write(png)

# a proof on black, to look at
if len(sys.argv) > 2:
    proof = bytearray()
    for y in range(H):
        proof.append(0)
        row = out[y * (1 + 4 * W) + 1:(y + 1) * (1 + 4 * W)]
        for x in range(W):
            k = row[4 * x + 3]
            proof += bytes((11 + (R - 11) * k // 255, 11 + (G - 11) * k // 255, 11 + (B - 11) * k // 255))
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(bytes(proof), 6)) + chunk(b'IEND', b'')
    open(sys.argv[2], 'wb').write(png)
