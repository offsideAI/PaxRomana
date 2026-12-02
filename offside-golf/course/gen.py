"""Offside Island: the 18-hole course, as numbers.

Pure numpy, no Blender. Everything else (the Blender scene, the Godot game) is built from what this returns.

    python gen.py            # writes cache/course.npz, cache/course.json and cache/preview.png

Coordinates: x east, y north, z up, metres. The island sits in a 1280 m square centred on the origin.
Grids are indexed [j, i] with j growing to the north.
"""
import json
import math
import os
import struct
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
CACHE = os.path.join(HERE, 'cache')

N = 1025            # height samples per side
CELL = 1.25         # metres between height samples
HALF = 640.0
MN = 2048           # surface-type pixels per side (0.625 m each)
MCELL = 2 * HALF / MN

# surface types, as stored in surface.png and read by the game
OCEAN, BEACH, ROUGH, FAIRWAY, GREEN, TEE, BUNKER, JUNGLE, ROCK, FRINGE, WATER, NATIVE = range(12)
TYPE_NAMES = ['ocean', 'beach', 'rough', 'fairway', 'green', 'tee', 'bunker', 'jungle', 'rock', 'fringe',
              'water', 'native']

Z_LAGOON = 12.0
LAGOON = (6.0, 150.0, 47.0)                  # centre x, y, radius
MOUNTAIN = (40.0, 385.0, 195.0, 215.0)       # centre x, y, radius, height
SPUR = ((30.0, 300.0), (12.0, 222.0), 30.0)  # the shelf the waterfall drops from
Z_SPUR = Z_LAGOON + 38.0
POND = (26.0, -224.0, 15.0)
COVES = [(210.0, -478.0, 78.0), (-548.0, -195.0, 62.0), (556.0, -190.0, 48.0)]
STREAM = [(50, 140), (110, 112), (170, 95), (250, 82), (330, 45), (410, 0), (480, -25), (540, -38), (620, -50)]
CLUBHOUSE = (128.0, -474.0)

# par, then the line of play from tee to green
HOLES = [
    (5, [(60, -455), (-130, -445), (-290, -405), (-400, -300)]),
    (3, [(-430, -265), (-480, -120)]),
    (4, [(-487, -85), (-497, 105), (-437, 258)]),
    (3, [(-410, 300), (-290, 385)]),
    (5, [(-250, 372), (-315, 200), (-345, 20), (-325, -100)]),
    (4, [(-295, -62), (-105, -45), (85, -55)]),
    (4, [(110, 5), (-80, 28), (-250, 15)]),
    (4, [(-285, 45), (-250, 180), (-125, 165)]),
    (3, [(-78, 150), (108, 140)]),
    (4, [(135, 160), (250, 275), (360, 340)]),
    (5, [(405, 300), (480, 120), (490, -60), (455, -190)]),
    (3, [(420, -215), (335, -95)]),
    (4, [(300, -122), (115, -130), (-60, -118)]),
    (4, [(-90, -180), (95, -195), (280, -188)]),
    (4, [(330, -245), (150, -262), (0, -255)]),
    (4, [(-35, -262), (-190, -270), (-310, -258)]),
    (5, [(-235, -322), (-50, -335), (140, -328), (300, -335)]),
    (3, [(300, -390), (110, -440)]),
]
HOLE_NAMES = ['First Light', 'Reef', 'Trade Wind', 'Crow\'s Nest', 'Long Way Down', 'Plantation', 'Homeward',
              'The Elbow', 'Hidden Lagoon', 'Jungle Gate', 'Cascade', 'Lookout', 'Monsoon', 'Still Water',
              'Kingfisher', 'Sundown', 'Marathon', 'The Cove']


# ---------------------------------------------------------------- noise

def _hash2(ix, iy, seed):
    h = (ix.astype(np.int64) * 374761393 + iy.astype(np.int64) * 668265263 + seed * 1442695041) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFFFF) / float(0xFFFFFF)


def vnoise(x, y, seed=0):
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    ix = np.floor(x)
    iy = np.floor(y)
    fx = x - ix
    fy = y - iy
    fx = fx * fx * (3 - 2 * fx)
    fy = fy * fy * (3 - 2 * fy)
    a = _hash2(ix, iy, seed)
    b = _hash2(ix + 1, iy, seed)
    c = _hash2(ix, iy + 1, seed)
    d = _hash2(ix + 1, iy + 1, seed)
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy


def fbm(x, y, octaves=4, seed=0):
    """Fractal noise in about -1..1."""
    tot = 0.0
    amp = 1.0
    norm = 0.0
    for o in range(octaves):
        tot = tot + amp * (vnoise(x * 2 ** o, y * 2 ** o, seed + 17 * o) * 2 - 1)
        norm += amp
        amp *= 0.5
    return tot / norm


def ridged(x, y, octaves=4, seed=0):
    tot = 0.0
    amp = 1.0
    norm = 0.0
    for o in range(octaves):
        n = 1 - np.abs(vnoise(x * 2 ** o, y * 2 ** o, seed + 31 * o) * 2 - 1)
        tot = tot + amp * n * n
        norm += amp
        amp *= 0.5
    return tot / norm


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def lerp(a, b, t):
    return a + (b - a) * t


# ---------------------------------------------------------------- grid helpers

AX = np.linspace(-HALF, HALF, N)
X, Y = np.meshgrid(AX, AX)


def window(pts, pad):
    pts = np.atleast_2d(np.asarray(pts, dtype=np.float64))
    x0, y0 = pts.min(0) - pad
    x1, y1 = pts.max(0) + pad
    i0 = max(0, int((x0 + HALF) / CELL))
    i1 = min(N, int((x1 + HALF) / CELL) + 2)
    j0 = max(0, int((y0 + HALF) / CELL))
    j1 = min(N, int((y1 + HALF) / CELL) + 2)
    return (slice(j0, j1), slice(i0, i1))


def bilinear(A, x, y, cell=CELL):
    """Sample grid A (covering the whole square) at points x, y."""
    n = A.shape[0]
    u = np.clip((np.asarray(x, dtype=np.float64) + HALF) / cell, 0, n - 1.001)
    v = np.clip((np.asarray(y, dtype=np.float64) + HALF) / cell, 0, n - 1.001)
    i = np.floor(u).astype(np.int64)
    j = np.floor(v).astype(np.int64)
    fu = u - i
    fv = v - j
    return (A[j, i] * (1 - fu) * (1 - fv) + A[j, i + 1] * fu * (1 - fv) + A[j + 1, i] * (1 - fu) * fv
            + A[j + 1, i + 1] * fu * fv)


def tri_height(H, x, y):
    """Height on the triangulated surface, the way the game's collider and the terrain mesh cut each cell:
    along the diagonal from the south-west corner to the north-east one."""
    u = np.clip((np.asarray(x, dtype=np.float64) + HALF) / CELL, 0, N - 1.001)
    v = np.clip((np.asarray(y, dtype=np.float64) + HALF) / CELL, 0, N - 1.001)
    i = np.floor(u).astype(np.int64)
    j = np.floor(v).astype(np.int64)
    fu = u - i
    fv = v - j
    h00 = H[j, i]
    h10 = H[j, i + 1]
    h01 = H[j + 1, i]
    h11 = H[j + 1, i + 1]
    lower = h00 + (h10 - h00) * fu + (h11 - h10) * fv      # triangle under the diagonal (fu >= fv)
    upper = h00 + (h01 - h00) * fv + (h11 - h01) * fu
    return np.where(fu >= fv, lower, upper)


def upsample(A):
    """Grid A (N x N) resampled at the centres of the MN x MN surface pixels."""
    c = (np.arange(MN) + 0.5) * MCELL - HALF
    u = (c + HALF) / CELL
    i = np.clip(np.floor(u).astype(np.int64), 0, N - 2)
    f = (u - i).astype(np.float32)
    A = A.astype(np.float32)
    rows = A[:, i] * (1 - f) + A[:, i + 1] * f
    return rows[i, :] * (1 - f)[:, None] + rows[i + 1, :] * f[:, None]


def blur(A, sigma_m):
    """Gaussian blur by FFT (the square is wrapped, which is harmless: its edges are open sea)."""
    n = A.shape[0]
    f = np.fft.fftfreq(n, d=CELL)
    g = np.exp(-2 * (math.pi * sigma_m) ** 2 * f * f)
    return np.real(np.fft.ifft2(np.fft.fft2(A) * g[:, None] * g[None, :]))


def catmull(points, step=2.0):
    """A smooth curve through the points, resampled every `step` metres. Returns points and arc lengths."""
    p = [np.array(q, dtype=np.float64) for q in points]
    if len(p) == 2:
        dense = [p[0] + (p[1] - p[0]) * t for t in np.linspace(0, 1, 64)]
    else:
        ext = [2 * p[0] - p[1]] + p + [2 * p[-1] - p[-2]]
        dense = []
        for k in range(1, len(ext) - 2):
            p0, p1, p2, p3 = ext[k - 1], ext[k], ext[k + 1], ext[k + 2]
            for t in np.linspace(0, 1, 64, endpoint=False):
                dense.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t
                                    + (-p0 + 3 * p1 - 3 * p2 + p3) * t ** 3))
        dense.append(p[-1])
    dense = np.array(dense)
    seg = np.hypot(*np.diff(dense, axis=0).T)
    s = np.concatenate([[0], np.cumsum(seg)])
    n = max(2, int(round(s[-1] / step)) + 1)
    t = np.linspace(0, s[-1], n)
    return np.stack([np.interp(t, s, dense[:, 0]), np.interp(t, s, dense[:, 1])], axis=1), t


def path_dist(P, S, pad=80.0):
    """Distance from every grid point to the polyline P, and the arc length of the nearest point.
    Only a window round the path is worked out; elsewhere the distance is 1000."""
    d = np.full((N, N), 1e3, dtype=np.float32)
    sn = np.zeros((N, N), dtype=np.float32)
    w = window(P, pad)
    x = X[w]
    y = Y[w]
    dd = np.full(x.shape, 1e6)
    ss = np.zeros(x.shape)
    for k in range(len(P) - 1):
        ax_, ay_ = P[k]
        vx, vy = P[k + 1] - P[k]
        l2 = vx * vx + vy * vy
        if l2 < 1e-9:
            continue
        t = np.clip(((x - ax_) * vx + (y - ay_) * vy) / l2, 0, 1)
        q = np.hypot(x - (ax_ + t * vx), y - (ay_ + t * vy))
        m = q < dd
        dd = np.where(m, q, dd)
        ss = np.where(m, S[k] + t * (S[k + 1] - S[k]), ss)
    d[w] = dd
    sn[w] = ss
    return d, sn


def blob_window(cx, cy, r, seed, pad=14.0, k2=0.18, k3=0.09):
    """A wobbly disc: its window and signed distance (negative inside)."""
    w = window([(cx, cy)], r * 1.4 + pad)
    x = X[w] - cx
    y = Y[w] - cy
    th = np.arctan2(y, x)
    rng = np.random.default_rng(seed)
    p1, p2 = rng.uniform(0, 6.283, 2)
    rr = r * (1 + k2 * np.sin(2 * th + p1) + k3 * np.sin(3 * th + p2))
    return w, np.hypot(x, y) - rr


def acc_min(G, w, d):
    G[w] = np.minimum(G[w], d)


# ---------------------------------------------------------------- the course

def build(verbose=True):
    def log(*a):
        if verbose:
            print(*a, flush=True)

    rng = np.random.default_rng(20261201)

    # ---- lines of play
    holes = []
    for k, (par, ctrl) in enumerate(HOLES):
        P, S = catmull(ctrl, 2.0)
        L = float(S[-1])
        t0 = P[3] - P[0]
        t0 /= np.hypot(*t0)
        a = P[-1] - P[-6]
        a /= np.hypot(*a)
        holes.append(dict(n=k + 1, par=par, name=HOLE_NAMES[k], P=P, S=S, L=L, tee=P[0].copy(), green=P[-1].copy(),
                          t0=t0, a=a, ctrl=ctrl))
    log('course length %.0f m, par %d' % (sum(h['L'] for h in holes), sum(h['par'] for h in holes)))

    # ---- where land is guaranteed: round every tee, fairway and green (the 18th carries a cove)
    guard = np.full((N, N), 1e3, dtype=np.float32)
    DPA = np.full((N, N), 1e3, dtype=np.float32)      # distance to the nearest line of play
    for h in holes:
        d, sn = path_dist(h['P'], h['S'])
        h['d'], h['sn'] = d, sn
        DPA = np.minimum(DPA, d)
        if h['n'] == 18:
            g = np.where((sn < 26) | (sn > h['L'] - 24), d, 1e3)
        elif h['n'] == 9:
            g = np.where((sn < 20) | (sn > h['L'] - 30), d, 1e3)
        else:
            g = d
        guard = np.minimum(guard, g)

    # ---- the coast: distance inland from the shore (negative out at sea)
    ang = np.arctan2(Y, X)
    A_, B_ = 560.0, 520.0
    R = 1.0 / np.sqrt((np.cos(ang) / A_) ** 2 + (np.sin(ang) / B_) ** 2)
    DC = (1.0 - np.hypot(X / A_, Y / B_)) * R
    DC = DC + 26.0 * fbm(X / 260, Y / 260, 3, seed=11) + 7.0 * fbm(X / 70, Y / 70, 2, seed=12)
    for cx, cy, r in COVES:
        DC = np.minimum(DC, np.hypot(X - cx, Y - cy) - r)
    DC = np.maximum(DC, 46.0 - guard)
    DC = np.maximum(DC, 40.0 - np.hypot(X - CLUBHOUSE[0], Y - CLUBHOUSE[1]))

    # ---- the land before any golf: beach, a slow rise inland, rolling ground, the mountain
    land = smoothstep(40, 150, DC)
    Hb = np.where(DC < 0, np.maximum(DC * 0.045, -9.0), np.where(DC < 28, DC * 0.055, 1.54 + (DC - 28) * 0.032))
    Hb = Hb + land * (4.2 * fbm(X / 170, Y / 170, 3, seed=3) + 1.1 * fbm(X / 48, Y / 48, 2, seed=4))
    dl = np.hypot(X - LAGOON[0], Y - LAGOON[1])
    Hb = lerp(Hb, Z_LAGOON + 1.3, smoothstep(125, 62, dl))

    mx, my, mr, mh = MOUNTAIN
    wx = X + 30 * fbm(X / 140, Y / 140, 2, seed=21)
    wy = Y + 30 * fbm(X / 140, Y / 140, 2, seed=22)
    t = np.hypot(wx - mx, wy - my) / mr
    bump = np.clip(1 - t * t, 0, 1) ** 2
    mount = mh * bump * (0.62 + 0.62 * ridged(X / 150, Y / 150, 4, seed=23)) * smoothstep(-8, 30, DC)
    Hb = Hb + mount
    (sx0, sy0), (sx1, sy1), sw = SPUR
    vx, vy = sx1 - sx0, sy1 - sy0
    tt = np.clip(((X - sx0) * vx + (Y - sy0) * vy) / (vx * vx + vy * vy), 0, 1)
    d_spur = np.hypot(X - (sx0 + tt * vx), Y - (sy0 + tt * vy)) - sw * (1 + 0.12 * fbm(X / 22, Y / 22, 2, seed=25))
    shelf = (Z_SPUR + 1.5 * fbm(X / 30, Y / 30, 2, seed=26)) * smoothstep(5.0, -1.5, d_spur)
    Hb = np.where(d_spur < 5.0, np.maximum(Hb, shelf), Hb)

    # ---- golf: every hole's fairway, green, tee and bunkers as signed distances (negative inside)
    FW = np.full((N, N), 1e3, dtype=np.float32)
    GR = np.full((N, N), 1e3, dtype=np.float32)
    TE = np.full((N, N), 1e3, dtype=np.float32)
    BK = np.full((N, N), 1e3, dtype=np.float32)
    Hs = blur(Hb, 12.0)
    for h in holes:
        par, L, P, S = h['par'], h['L'], h['P'], h['S']
        hr = np.random.default_rng(100 + h['n'])
        # fairway
        if par == 3:
            s0, s1, w0 = L - 44, L - 11, 8.5
        else:
            s0, s1, w0 = 72.0, L - 13, 15.0
        m = (S >= s0) & (S <= s1)
        d, sn = path_dist(P[m], S[m])
        ph = hr.uniform(0, 6.28)
        wid = w0 + 2.2 * np.sin(sn / 37.0 + ph) + (3.5 * np.exp(-((sn - 225) / 45.0) ** 2) if par > 3 else 0)
        h['fw'] = d - wid
        h['fw_s'] = (s0, s1, w0)
        FW = np.minimum(FW, h['fw'])
        # green
        r0 = float(hr.uniform(12.0, 15.0))
        gw, gd = blob_window(h['green'][0], h['green'][1], r0, 300 + h['n'], k2=0.16, k3=0.08)
        h['r0'], h['gw'], h['gd'] = r0, gw, gd
        acc_min(GR, gw, gd)
        # tee: a 7 x 12 m box set along the first metres of play
        tw = window([h['tee']], 16)
        ux = (X[tw] - h['tee'][0]) * h['t0'][0] + (Y[tw] - h['tee'][1]) * h['t0'][1]
        uy = -(X[tw] - h['tee'][0]) * h['t0'][1] + (Y[tw] - h['tee'][1]) * h['t0'][0]
        qx = np.abs(ux) - 6.0
        qy = np.abs(uy) - 3.5
        td = np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0)
        h['tw'], h['td'] = tw, td
        acc_min(TE, tw, td)
        # the pin
        pa = hr.uniform(0, 6.28)
        pr = r0 * hr.uniform(0.12, 0.42)
        h['pin'] = h['green'] + pr * np.array([math.cos(pa), math.sin(pa)])

    # water, as distances, so bunkers can keep clear of it
    SP, SS = catmull(STREAM, 2.0)
    d_st, s_st = path_dist(SP, SS, pad=60)
    lw, ld = blob_window(LAGOON[0], LAGOON[1], LAGOON[2], 41, pad=30, k2=0.10, k3=0.07)
    LG = np.full((N, N), 1e3, dtype=np.float32)
    acc_min(LG, lw, ld)
    pw, pd = blob_window(POND[0], POND[1], POND[2], 43, pad=20, k2=0.2, k3=0.1)
    PD = np.full((N, N), 1e3, dtype=np.float32)
    acc_min(PD, pw, pd)

    def at(G, p):
        return float(bilinear(G, p[0], p[1]))

    for h in holes:
        par, L, P, S = h['par'], h['L'], h['P'], h['S']
        hr = np.random.default_rng(500 + h['n'])
        others = np.full((N, N), 1e3, dtype=np.float32)
        for o in holes:
            if o is not h:
                others = np.minimum(others, np.minimum(o['fw'], o['d'] - 12))
                acc_min(others, o['gw'], o['gd'])
                acc_min(others, o['tw'], o['td'])
        cands = []
        a = h['a']
        base = math.atan2(a[1], a[0])
        for off in hr.permutation([115, -115, 55, -55, 165])[:int(hr.integers(2, 4))]:
            th = base + math.radians(off + hr.uniform(-12, 12))
            rb = float(hr.uniform(4.6, 6.8))
            c = h['green'] + (h['r0'] * 1.12 + 3.2 + rb) * np.array([math.cos(th), math.sin(th)])
            cands.append((c, rb))
        if par > 3:
            spots = [(min(228.0, L - 120.0), 1.0)]
            if par == 5:
                spots.append((L - 105.0, -1.0))
            for sb, flip in spots:
                k = int(np.searchsorted(S, sb + hr.uniform(-12, 12)))
                k = min(max(k, 3), len(P) - 4)
                tg = P[k + 2] - P[k - 2]
                tg /= np.hypot(*tg)
                e1 = P[k] - P[max(k - 40, 0)]
                e2 = P[min(k + 40, len(P) - 1)] - P[k]
                turn = e1[0] * e2[1] - e1[1] * e2[0]
                side = (1.0 if turn > 0 else -1.0) * flip      # the inside of the bend
                nrm = np.array([-tg[1], tg[0]]) * side
                rb = float(hr.uniform(5.5, 8.0))
                cands.append((P[k] + nrm * (19.0 + rb), rb))
        h['bunkers'] = []
        for c, rb in cands:
            if at(DC, c) < 30 or at(LG, c) < rb + 5 or at(PD, c) < rb + 5 or at(d_st, c) < rb + 11:
                continue
            if at(others, c) < rb + 4 or at(h['fw'], c) < -2.0 or at(TE, c) < rb + 6:
                continue
            if any(np.hypot(*(c - b[0])) < rb + b[1] + 3 for b in h['bunkers']):
                continue
            bw, bd = blob_window(c[0], c[1], rb, 700 + 13 * h['n'] + len(h['bunkers']), k2=0.24, k3=0.12)
            if (np.minimum(bd, 0) * 0 + (bd < 0)).sum() == 0:
                continue
            h['bunkers'].append((c, rb, bw, bd))
            acc_min(BK, bw, bd)

    # ---- shape the ground for golf
    H = lerp(Hb, Hs, 0.8 * smoothstep(36, 18, DPA))
    Hs2 = blur(H, 9.0)
    for h in holes:
        g, a = h['green'], h['a']
        w, d = h['gw'], h['gd']
        zg = at(Hs2, g) + 0.45
        along = (X[w] - g[0]) * a[0] + (Y[w] - g[1]) * a[1]
        across = -(X[w] - g[0]) * a[1] + (Y[w] - g[1]) * a[0]
        hr = np.random.default_rng(900 + h['n'])
        tilt = hr.uniform(-0.008, 0.008)
        target = (zg + 0.014 * along + tilt * across
                  + 0.11 * fbm(X[w] / 11.0, Y[w] / 11.0, 2, seed=60 + h['n']))
        H[w] = lerp(H[w], target, smoothstep(9.0, 0.0, d))
        w, d = h['tw'], h['td']
        H[w] = lerp(H[w], at(Hs2, h['tee']) + 0.35, smoothstep(4.5, 0.0, d))
    for h in holes:
        for c, rb, w, d in h['bunkers']:
            bowl = smoothstep(1.2, -rb * 0.55, d)
            rim = 0.22 * np.exp(-((d - 1.6) / 1.5) ** 2) * smoothstep(1.0, 5.0, GR[w])
            H[w] = H[w] - 0.95 * bowl * smoothstep(0.0, 2.0, GR[w]) + rim

    # ---- water: the lagoon, the pond, the stream down to the sea
    W = np.zeros((N, N), dtype=np.float32)
    basin = Z_LAGOON - np.minimum(3.6, 0.08 + np.maximum(-LG, 0) * 0.30)
    H = np.where(LG < 0, basin, H)
    bank = (LG >= 0) & (LG < 9) & (H < Z_LAGOON + 6.0)       # a gentle shore, except under the waterfall's cliff
    H = np.where(bank, np.clip(H, Z_LAGOON + 0.03 + LG * 0.05, Z_LAGOON + 0.06 + LG * 0.28), H)
    W = np.where(LG < 4, Z_LAGOON, W)

    z_pond = at(Hs2, POND[:2]) - 0.55
    H = np.where(PD < 0, z_pond - np.minimum(1.5, 0.25 + np.maximum(-PD, 0) * 0.3), H)
    H = np.where((PD >= 0) & (PD < 7), np.maximum(np.minimum(H, z_pond + 0.2 + PD * 0.45), z_pond + 0.08 + PD * 0.03),
                 H)
    W = np.where(PD < 5, z_pond, W)

    dcs = bilinear(DC, SP[:, 0], SP[:, 1])
    k_sea = int(np.argmax(dcs < 14)) if (dcs < 14).any() else len(SP) - 1
    s_sea = SS[k_sea]
    zw = (Z_LAGOON - 0.12) * np.clip(1 - s_st / s_sea, 0, 1)
    hw = 2.8 + 2.4 * np.clip(s_st / s_sea, 0, 1.3)
    bed = zw - 0.42 - 0.25 * np.clip(1 - (d_st / hw) ** 2, 0, 1)
    near = (d_st < hw + 16) & (LG > 0)
    H = np.where(near, np.minimum(H, bed + np.maximum(d_st - hw, 0) * 0.55), H)
    H = np.where(near & (d_st > hw + 0.6) & (d_st < hw + 9), np.maximum(H, zw + 0.22), H)
    W = np.where((d_st < hw + 0.7) & (LG >= 4), zw, W)
    stream = dict(P=SP, S=SS, s_sea=float(s_sea))

    H = H.astype(np.float32)
    wet = H < W - 0.02

    # ---- what grows where
    n1 = fbm(X / 60, Y / 60, 2, seed=71)
    JF = np.minimum(DPA - (37 + 7 * n1), DC - 33)
    JF = np.minimum(JF, np.minimum(GR - 27, TE - 15))
    JF = np.minimum(JF, np.hypot(X - CLUBHOUSE[0], Y - CLUBHOUSE[1]) - 34)
    JF = np.minimum(JF, FW - 20)
    gy, gx = np.gradient(H, CELL)
    slope = np.hypot(gx, gy)

    # ---- surface types at 0.625 m
    u = dict((k, upsample(v)) for k, v in dict(DC=DC, DPA=DPA, FW=FW, GR=GR, TE=TE, BK=BK, JF=JF, H=H, W=W,
                                                slope=slope, n1=n1).items())
    T = np.full((MN, MN), ROUGH, dtype=np.uint8)
    T[u['DPA'] > 29 + 4 * u['n1']] = NATIVE
    T[u['JF'] > 0] = JUNGLE
    T[(u['DC'] < 25 + 5 * u['n1']) & (u['H'] < 2.6)] = BEACH
    T[(u['slope'] > 1.25 + 0.3 * u['n1']) & (u['H'] > 3.0)] = ROCK
    T[u['FW'] < 0] = FAIRWAY
    T[u['GR'] < 1.7] = FRINGE
    T[u['BK'] < 0] = BUNKER
    T[u['TE'] < 0] = TEE
    T[u['GR'] < 0] = GREEN
    uwet = u['H'] < u['W'] - 0.02
    T[uwet & (u['W'] > 0.01)] = WATER
    T[uwet & (u['W'] <= 0.01)] = OCEAN

    # ---- final hole data
    out_holes = []
    for h in holes:
        tee = h['tee']
        pin = h['pin']
        samp = h['P'][::10]
        if not np.allclose(samp[-1], h['P'][-1]):
            samp = np.vstack([samp, h['P'][-1]])
        out_holes.append(dict(
            n=h['n'], par=h['par'], name=h['name'], length=round(h['L'], 1),
            tee=[float(tee[0]), float(tee[1]), float(tri_height(H, tee[0], tee[1]))],
            tee_dir=[float(h['t0'][0]), float(h['t0'][1])],
            green=[float(h['green'][0]), float(h['green'][1]), float(tri_height(H, *h['green']))],
            green_r=round(h['r0'], 2),
            pin=[float(pin[0]), float(pin[1]), float(tri_height(H, pin[0], pin[1]))],
            path=[[round(float(p[0]), 1), round(float(p[1]), 1), round(float(tri_height(H, p[0], p[1])), 2)]
                  for p in samp],
            bunkers=[[round(float(c[0]), 1), round(float(c[1]), 1), round(rb, 1)] for c, rb, _, _ in h['bunkers']],
        ))

    # ---- the waterfall: where the shelf's edge meets the lagoon
    sdir = np.array([sx1 - sx0, sy1 - sy0])
    sdir /= np.hypot(*sdir)
    tip = np.array([sx1, sy1])
    lip = tip
    for step in np.arange(0, 60, 0.25):
        q = tip + sdir * step
        if float(tri_height(H, q[0], q[1])) < Z_SPUR - 5.0:
            break
        lip = q
    lip = lip - sdir * 0.6
    foot = lip + sdir * 4.4
    brook = [np.array([sx0, sy0]) + (lip - np.array([sx0, sy0])) * t for t in np.linspace(0, 1, 24)]
    waterfall = dict(
        lip=[float(lip[0]), float(lip[1]), float(tri_height(H, lip[0], lip[1]))],
        foot=[float(foot[0]), float(foot[1]), Z_LAGOON], dir=[float(sdir[0]), float(sdir[1])], width=8.0,
        brook=[[float(q[0]), float(q[1]), float(tri_height(H, q[0], q[1]))] for q in brook])
    log('waterfall lip z %.1f, foot in lagoon by %.1f m' % (waterfall['lip'][2], -at(LG, foot)))

    fields = dict(H=H, W=W, T=T, DC=DC.astype(np.float32), DPA=DPA, FW=FW, GR=GR, TE=TE, BK=BK,
                  JF=JF.astype(np.float32), LG=LG, PD=PD, DST=d_st, SST=s_st, slope=slope.astype(np.float32))
    meta = dict(n=N, cell=CELL, half=HALF, mask_n=MN, z_lagoon=Z_LAGOON, z_pond=float(z_pond), z_spur=Z_SPUR,
                lagoon=list(LAGOON), pond=list(POND), clubhouse=list(CLUBHOUSE), type_names=TYPE_NAMES,
                stream=[[round(float(p[0]), 1), round(float(p[1]), 1)] for p in SP[::6]],
                stream_s_sea=float(s_sea), holes=out_holes, waterfall=waterfall,
                stream_fine=[[float(p[0]), float(p[1])] for p in SP],
                par=sum(h['par'] for h in holes), length=round(sum(h['L'] for h in holes)))

    # ---- report
    if verbose:
        for h, o in zip(holes, out_holes):
            fwm = (h['fw'] < 0)
            smax = float(slope[fwm].max()) if fwm.any() else 0
            gm = np.zeros((N, N), bool)
            gm[h['gw']] = h['gd'] < 0
            log('hole %2d par %d %4.0f m  tee z %5.1f  green z %5.1f  bunkers %d  fairway slope max %.2f  '
                'green slope max %.3f  min coast %.0f' % (
                    h['n'], h['par'], h['L'], o['tee'][2], o['green'][2], len(h['bunkers']), smax,
                    float(slope[gm].max()), float(DC[(h['d'] < 16) & ~wet].min())))
        cnt = np.bincount(T.ravel(), minlength=12) * MCELL * MCELL / 1e4
        log('hectares: ' + ', '.join('%s %.1f' % (TYPE_NAMES[k], cnt[k]) for k in range(12)))
        for h in holes:
            for o in holes:
                if o['n'] > h['n']:
                    sep = float(o['fw'][h['fw'] < 2].min()) if (h['fw'] < 2).any() else 99
                    if sep < 14:
                        log('  fairways of %d and %d come within %.0f m' % (h['n'], o['n'], sep))
    return fields, meta


# ---------------------------------------------------------------- pictures

def write_png(path, a):
    a = np.ascontiguousarray(a)
    if a.ndim == 2:
        a = a[:, :, None]
    hgt, wid, ch = a.shape
    ctype = {1: 0, 3: 2, 4: 6}[ch]
    raw = np.concatenate([np.zeros((hgt, 1), np.uint8), a.reshape(hgt, wid * ch)], axis=1).tobytes()

    def chunk(tag, data):
        c = struct.pack('>I', len(data)) + tag + data
        return c + struct.pack('>I', zlib.crc32(tag + data) & 0xFFFFFFFF)

    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', wid, hgt, 8, ctype, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))


PALETTE = np.array([
    (38, 112, 168), (232, 214, 160), (86, 142, 62), (122, 186, 78), (150, 214, 104), (128, 196, 92),
    (244, 232, 190), (30, 86, 44), (128, 120, 110), (132, 198, 90), (64, 176, 196), (104, 138, 64)], dtype=np.float32)

DIGITS = {'0': '111101101101111', '1': '010110010010111', '2': '111001111100111', '3': '111001111001111',
          '4': '101101111001001', '5': '111100111001111', '6': '111100111101111', '7': '111001001001001',
          '8': '111101111101111', '9': '111101111001111'}


def draw_number(img, cx, cy, text, scale=3, fg=(255, 255, 255), bg=(20, 24, 30)):
    wid = (4 * len(text) - 1) * scale
    x0 = int(cx - wid / 2)
    y0 = int(cy - 2.5 * scale)
    pad = scale + 1
    img[max(y0 - pad, 0):y0 + 5 * scale + pad, max(x0 - pad, 0):x0 + wid + pad] = bg
    for n, ch in enumerate(text):
        bits = DIGITS[ch]
        for r in range(5):
            for c in range(3):
                if bits[r * 3 + c] == '1':
                    yy = y0 + r * scale
                    xx = x0 + (n * 4 + c) * scale
                    img[yy:yy + scale, xx:xx + scale] = fg


def course_map(fields, meta, size=1024, numbers=True):
    """A top-down map of the course, north up. Returns an RGB image."""
    step = MN // size
    T = fields['T'][::step, ::step]
    img = PALETTE[T]
    Hu = upsample(fields['H'])[::step, ::step]
    gy, gx = np.gradient(Hu, MCELL * step)
    shade = np.clip(1.0 + 0.9 * (gx * -0.6 + gy * 0.6), 0.55, 1.35)
    land = (T != OCEAN) & (T != WATER)
    img = np.where(land[:, :, None], img * shade[:, :, None], img)
    deep = np.clip(-Hu / 7.0, 0, 1)
    img = np.where((T == OCEAN)[:, :, None], lerp(np.array([92, 196, 204.0]), np.array([28, 92, 150.0]),
                                                   deep[:, :, None]), img)
    img = np.clip(img, 0, 255).astype(np.uint8)[::-1].copy()       # north up
    if numbers:
        for h in meta['holes']:
            px = (h['tee'][0] + HALF) / (2 * HALF) * size
            py = (HALF - h['tee'][1]) / (2 * HALF) * size
            draw_number(img, px, py, str(h['n']), scale=2)
            qx = int((h['pin'][0] + HALF) / (2 * HALF) * size)
            qy = int((HALF - h['pin'][1]) / (2 * HALF) * size)
            img[qy - 2:qy + 3, qx - 2:qx + 3] = (220, 30, 30)
    return img


def load():
    """The cached course, building it if the cache is missing."""
    npz = os.path.join(CACHE, 'course.npz')
    js = os.path.join(CACHE, 'course.json')
    if not (os.path.exists(npz) and os.path.exists(js)):
        main()
    with open(js) as f:
        meta = json.load(f)
    z = np.load(npz)
    return dict((k, z[k]) for k in z.files), meta


def main():
    os.makedirs(CACHE, exist_ok=True)
    fields, meta = build()
    np.savez_compressed(os.path.join(CACHE, 'course.npz'), **fields)
    with open(os.path.join(CACHE, 'course.json'), 'w') as f:
        json.dump(meta, f)
    write_png(os.path.join(CACHE, 'preview.png'), course_map(fields, meta))
    print('wrote', CACHE)


if __name__ == '__main__':
    main()
