"""Turns the course numbers from gen.py into meshes. Pure numpy, no Blender.

A mesh is a dict: v (n x 3, z up), f (m x 3), and optionally n (normals), uv (n x 2, v up), col (n x 4 bytes,
sRGB), plus mat, the name of its material. build_blend.py makes Blender objects of them; export_godot.py
writes them as .glb for the game.
"""
import math

import numpy as np

import gen
from gen import N, CELL, HALF, MN, MCELL, fbm, smoothstep, lerp

CHUNK = 64          # height cells per terrain chunk side (80 m)
NCHUNK = (N - 1) // CHUNK


def mesh(v, f, mat, **extra):
    m = dict(v=np.asarray(v, dtype=np.float32), f=np.asarray(f, dtype=np.int32).reshape(-1, 3), mat=mat)
    m.update(extra)
    return m


def join(meshes, mat=None):
    vs, fs, cs, off = [], [], [], 0
    for m in meshes:
        vs.append(m['v'])
        fs.append(m['f'] + off)
        if 'col' in m:
            cs.append(m['col'])
        off += len(m['v'])
    out = mesh(np.concatenate(vs), np.concatenate(fs), mat or meshes[0]['mat'])
    if len(cs) == len(meshes):
        out['col'] = np.concatenate(cs)
    return out


def rgba(col, n):
    c = np.empty((n, 4), dtype=np.uint8)
    c[:, :3] = np.clip(np.asarray(col, dtype=np.float32), 0, 255)
    c[:, 3] = 255
    return c


# ---------------------------------------------------------------- grids

def grid_mesh(jj, ii, Z, quad_ok):
    """A mesh over grid rows jj and columns ii (index arrays into the height grid). Z gives the heights on that
    sub-grid; quad_ok says which cells to keep. Every cell is cut from its south-west corner to its north-east
    one. Returns vertices, faces, and for each vertex its (row, column) in the sub-grid."""
    nj, ni = len(jj), len(ii)
    use = np.zeros((nj, ni), dtype=bool)
    q = quad_ok
    use[:-1, :-1] |= q
    use[:-1, 1:] |= q
    use[1:, :-1] |= q
    use[1:, 1:] |= q
    idx = -np.ones((nj, ni), dtype=np.int64)
    idx[use] = np.arange(use.sum())
    rj, ri = np.nonzero(use)
    v = np.stack([gen.AX[ii][ri], gen.AX[jj][rj], Z[rj, ri]], axis=1)
    sw = idx[:-1, :-1][q]
    se = idx[:-1, 1:][q]
    nw = idx[1:, :-1][q]
    ne = idx[1:, 1:][q]
    f = np.concatenate([np.stack([sw, se, ne], axis=1), np.stack([sw, ne, nw], axis=1)])
    return v, f, rj, ri


def terrain_chunks(F):
    """The ground, in 80 m chunks. Chunks near play get a full-detail mesh (lod0, every height sample, so it
    matches the game's collider exactly) and all chunks get a coarse one (lod1, every fourth sample)."""
    H, W, DPA = F['H'], F['W'], F['DPA']
    gy, gx = np.gradient(H.astype(np.float64), CELL)
    nl = np.sqrt(gx * gx + gy * gy + 1)
    NX, NY, NZ = -gx / nl, -gy / nl, 1 / nl
    dry = H - W
    out = []
    for cj in range(NCHUNK):
        for ci in range(NCHUNK):
            j0, i0 = cj * CHUNK, ci * CHUNK
            sl = (slice(j0, j0 + CHUNK + 1), slice(i0, i0 + CHUNK + 1))
            if dry[sl].max() < -0.5:
                continue
            near = DPA[sl].min() < 55
            for lod, st in (('lod0', 1), ('lod1', 4)):
                if lod == 'lod0' and not near:
                    continue
                jj = np.arange(j0, j0 + CHUNK + 1, st)
                ii = np.arange(i0, i0 + CHUNK + 1, st)
                Z = H[np.ix_(jj, ii)]
                # a cell is kept unless all of it is well under water
                blk = dry[j0:j0 + CHUNK, i0:i0 + CHUNK].reshape(CHUNK // st, st, CHUNK // st, st).max(axis=(1, 3))
                corner = dry[np.ix_(jj, ii)]
                cmax = np.maximum(np.maximum(corner[:-1, :-1], corner[:-1, 1:]),
                                  np.maximum(corner[1:, :-1], corner[1:, 1:]))
                ok = np.maximum(blk, cmax) > -0.5
                if not ok.any():
                    continue
                v, f, rj, ri = grid_mesh(jj, ii, Z, ok)
                gj, gi = jj[rj], ii[ri]
                nrm = np.stack([NX[gj, gi], NY[gj, gi], NZ[gj, gi]], axis=1)
                # a skirt round the chunk hides the hairline gaps between chunks of different detail
                nj, ni = len(jj), len(ii)
                idx = -np.ones((nj, ni), dtype=np.int64)
                idx[rj, ri] = np.arange(len(v))
                loop = ([(0, c) for c in range(ni)] + [(r, ni - 1) for r in range(1, nj)]
                        + [(nj - 1, c) for c in range(ni - 2, -1, -1)] + [(r, 0) for r in range(nj - 2, 0, -1)])
                loop.append(loop[0])
                top = np.array([idx[r, c] for r, c in loop])
                drop = 0.6 + 0.5 * st
                sv, sf, sn = [], [], []
                base = len(v)
                for k in range(len(top) - 1):
                    a, b = top[k], top[k + 1]
                    if a < 0 or b < 0:
                        continue
                    n0 = base + len(sv)
                    sv.append(v[a] - (0, 0, drop))
                    sv.append(v[b] - (0, 0, drop))
                    sn.append(nrm[a])
                    sn.append(nrm[b])
                    sf.append((b, a, n0))
                    sf.append((b, n0, n0 + 1))
                if sv:
                    v = np.concatenate([v, np.array(sv)])
                    nrm = np.concatenate([nrm, np.array(sn)])
                    f = np.concatenate([f, np.array(sf)])
                uv = np.stack([(v[:, 0] + HALF) / (2 * HALF), (v[:, 1] + HALF) / (2 * HALF)], axis=1)
                out.append(mesh(v, f, 'terrain', n=nrm, uv=uv, name='terrain_%02d_%02d_%s' % (cj, ci, lod),
                                chunk=(cj, ci), lod=lod, has_lod0=bool(near)))
    return out


def water_colour(depth, foam, flow):
    """Vertex colour for water: red is depth (0 shallow to 1 deep), green is foam, blue says it flows."""
    c = np.empty((len(depth), 4), dtype=np.uint8)
    c[:, 0] = np.clip(depth, 0, 1) * 255
    c[:, 1] = np.clip(foam, 0, 1) * 255
    c[:, 2] = np.clip(flow, 0, 1) * 255
    c[:, 3] = 255
    return c


def water_meshes(F, meta):
    H, W, LG, PD = F['H'], F['W'], F['LG'], F['PD']
    out = []
    # the sea: every fourth sample out to the edge of the square, then one big ring to the horizon
    st = 4
    jj = np.arange(0, N, st)
    ii = np.arange(0, N, st)
    Hc = H[np.ix_(jj, ii)]
    hmin = H[:N - 1, :N - 1].reshape((N - 1) // st, st, (N - 1) // st, st).min(axis=(1, 3))
    sea = (W[:N - 1, :N - 1].reshape((N - 1) // st, st, (N - 1) // st, st).min(axis=(1, 3)) < 0.01)
    hmax = H[:N - 1, :N - 1].reshape((N - 1) // st, st, (N - 1) // st, st).max(axis=(1, 3))
    ok = (hmin < 0.12) & sea & (hmax > -7.0)
    v, f, rj, ri = grid_mesh(jj, ii, np.zeros_like(Hc), ok)
    d = -Hc[rj, ri]
    edge = np.maximum(np.abs(v[:, 0]), np.abs(v[:, 1]))
    d = np.maximum(d, 5.0 * smoothstep(HALF - 70.0, HALF - 4.0, edge))      # deep by the edge of the square
    col = water_colour(d / 4.6, 1 - smoothstep(0.0, 0.55, d), np.zeros(len(d)))
    far = 9000.0
    # deep water is one colour, so one big sheet just under the detailed part carries it to the horizon
    ring_v = [(-far, -far, -0.06), (far, -far, -0.06), (far, far, -0.06), (-far, far, -0.06)]
    b = len(v)
    v = np.concatenate([v, np.array(ring_v, dtype=np.float64)])
    f = np.concatenate([f, np.array([(0, 1, 2), (0, 2, 3)]) + b])
    col = np.concatenate([col, water_colour(np.ones(4), np.zeros(4), np.zeros(4))])
    out.append(mesh(v, f, 'water', col=col, name='sea'))

    # still fresh water: the lagoon and the pond, at full detail
    fall = np.array(meta['waterfall']['foot'][:2])
    for name, D, z in (('lagoon', LG, meta['z_lagoon']), ('pond', PD, meta['z_pond'])):
        rows, cols = np.nonzero(D < 5)
        jj = np.arange(rows.min() - 1, rows.max() + 2)
        ii = np.arange(cols.min() - 1, cols.max() + 2)
        Hc = H[np.ix_(jj, ii)]
        Dc = D[np.ix_(jj, ii)]
        mn = np.minimum(np.minimum(Hc[:-1, :-1], Hc[:-1, 1:]), np.minimum(Hc[1:, :-1], Hc[1:, 1:]))
        dn = np.minimum(np.minimum(Dc[:-1, :-1], Dc[:-1, 1:]), np.minimum(Dc[1:, :-1], Dc[1:, 1:]))
        v, f, rj, ri = grid_mesh(jj, ii, np.full(Hc.shape, z), (mn < z + 0.05) & (dn < 4.5))
        d = z - Hc[rj, ri]
        foam = 1 - smoothstep(0.0, 0.4, d)
        if name == 'lagoon':
            r = np.hypot(v[:, 0] - fall[0], v[:, 1] - fall[1])
            foam = np.maximum(foam, 1 - smoothstep(4.0, 13.0, r + 2.5 * fbm(v[:, 0] / 5, v[:, 1] / 5, 2, seed=5)))
        out.append(mesh(v, f, 'water', col=water_colour(d / 4.4, foam, np.zeros(len(d))), name=name))

    # the stream: a ribbon down its bed
    SP = np.array(meta['stream_fine'])
    SS = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(SP, axis=0).T))])
    s_sea = meta['stream_s_sea']
    keep = SS <= s_sea + 14
    SP, SS = SP[keep], SS[keep]
    tg = np.gradient(SP, axis=0)
    tg /= np.hypot(tg[:, 0], tg[:, 1])[:, None]
    nr = np.stack([-tg[:, 1], tg[:, 0]], axis=1)
    hw = 2.8 + 2.4 * np.clip(SS / s_sea, 0, 1.3) + 0.9
    zw = (meta['z_lagoon'] - 0.12) * np.clip(1 - SS / s_sea, 0, 1) + 0.02
    vs, fs, uvs = [], [], []
    for k in range(len(SP)):
        for side, t in ((-1, 0.0), (0, 0.5), (1, 1.0)):
            p = SP[k] + nr[k] * hw[k] * side
            vs.append((p[0], p[1], zw[k]))
            uvs.append((t, SS[k] / 6.0))
    for k in range(len(SP) - 1):
        a = k * 3
        for c in (0, 1):
            fs.append((a + c + 1, a + c, a + c + 3))
            fs.append((a + c + 1, a + c + 3, a + c + 4))
    vs = np.array(vs)
    edge = np.tile([1.0, 0.0, 1.0], len(SP))
    out.append(mesh(vs, fs, 'water', uv=np.array(uvs), name='stream',
                    col=water_colour(np.full(len(vs), 0.18), 0.55 * edge, np.ones(len(vs)))))

    # the waterfall: a sheet from the lip of the shelf into the lagoon, and the brook that feeds it
    wf = meta['waterfall']
    lip, foot = np.array(wf['lip']), np.array(wf['foot'])
    dirn = np.array(wf['dir'])
    side = np.array([-dirn[1], dirn[0]])
    rows, cols = 12, 6
    vs, fs, uvs, cs = [], [], [], []
    for r in range(rows + 1):
        t = r / rows
        fwd = 1.2 + 2.6 * t ** 0.6
        z = lerp(lip[2], foot[2] - 0.2, t ** 1.7)
        for c in range(cols + 1):
            u = c / cols - 0.5
            bulge = 0.9 * (1 - (2 * u) ** 2)
            wid = wf['width'] * (1 + 0.25 * t)
            p = lip[:2] + dirn * (fwd + bulge) + side * u * wid
            vs.append((p[0], p[1], z))
            uvs.append((c / cols, t * 4.0))
            cs.append((0.35 * 255, (0.35 + 0.65 * t) * 255, 255, 255))
    for r in range(rows):
        for c in range(cols):
            a = r * (cols + 1) + c
            fs.append((a, a + cols + 1, a + 1))
            fs.append((a + 1, a + cols + 1, a + cols + 2))
    out.append(mesh(vs, fs, 'waterfall', uv=np.array(uvs), col=np.array(cs, dtype=np.uint8), name='waterfall'))

    bp = np.array(wf['brook'])
    bs = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(bp[:, :2], axis=0).T))])
    tg = np.gradient(bp[:, :2], axis=0)
    tg /= np.hypot(tg[:, 0], tg[:, 1])[:, None]
    nr = np.stack([-tg[:, 1], tg[:, 0]], axis=1)
    vs, fs, uvs = [], [], []
    for k in range(len(bp)):
        for sd in (-1, 1):
            p = bp[k, :2] + nr[k] * 0.5 * wf['width'] * sd
            vs.append((p[0], p[1], bp[k, 2] + 0.12))
            uvs.append((0.5 + 0.5 * sd, bs[k] / 6.0))
    for k in range(len(bp) - 1):
        a = k * 2
        fs.append((a + 1, a, a + 2))
        fs.append((a + 1, a + 2, a + 3))
    out.append(mesh(vs, fs, 'water', uv=np.array(uvs), name='brook',
                    col=water_colour(np.full(len(vs), 0.15), np.full(len(vs), 0.4), np.ones(len(vs)))))
    return out


def crowns(x, y, cell=10.0, seed=90):
    """Rounded bumps like tree crowns seen from above: 1 at the middle of a crown, 0 in the gaps."""
    cx = np.floor(x / cell)
    cy = np.floor(y / cell)
    best = np.full(np.shape(x), 9.0)
    for oy in (-1, 0, 1):
        for ox in (-1, 0, 1):
            px = (cx + ox + 0.15 + 0.7 * gen._hash2(cx + ox, cy + oy, seed)) * cell
            py = (cy + oy + 0.15 + 0.7 * gen._hash2(cx + ox, cy + oy, seed + 1)) * cell
            size = 0.5 + 0.3 * gen._hash2(cx + ox, cy + oy, seed + 2)
            best = np.minimum(best, np.hypot(x - px, y - py) / (cell * size))
    return np.clip(1 - best * best, 0, 1)


def canopy_mesh(F, st=3):
    """The jungle from above: one lumpy shell over the trees, instead of tens of thousands of crowns.
    Returns a list of meshes, one per 160 m tile, so the game can skip the ones out of view."""
    H, JF, slope = F['H'], F['JF'], F['slope']
    jj = np.arange(0, N, st)
    ii = np.arange(0, N, st)
    Xc, Yc = np.meshgrid(gen.AX[ii], gen.AX[jj])
    jf = JF[np.ix_(jj, ii)]
    wet = (H < F['W'] - 0.02)[np.ix_(jj, ii)]
    jf = np.where(wet, np.minimum(jf, -3.0), jf)
    rocky = smoothstep(1.2, 1.9, slope[np.ix_(jj, ii)])
    rng = np.random.default_rng(5)
    jit = rng.uniform(-0.8, 0.8, Xc.shape + (2,)) * (jf > 2)[:, :, None]
    Xj, Yj = Xc + jit[:, :, 0], Yc + jit[:, :, 1]
    crown = crowns(Xj, Yj)
    tall = ((8.0 + 5.5 * crown + 2.5 * fbm(Xc / 70, Yc / 70, 2, seed=82)) * smoothstep(-1.0, 13.0, jf)
            * (1 - rocky))
    Z = H[np.ix_(jj, ii)] + tall - 0.3
    mx = np.maximum(np.maximum(jf[:-1, :-1], jf[:-1, 1:]), np.maximum(jf[1:, :-1], jf[1:, 1:]))
    tmax = np.maximum(np.maximum(tall[:-1, :-1], tall[:-1, 1:]), np.maximum(tall[1:, :-1], tall[1:, 1:]))
    ok = (mx > -1.0) & (tmax > 0.6)
    lit_all = np.clip(0.5 + 0.62 * crown + 0.12 * fbm(Xc / 9, Yc / 9, 2, seed=83), 0.4, 1.25)
    hue_all = fbm(Xc / 45, Yc / 45, 2, seed=84)
    out = []
    tile = max(1, int(round(160.0 / (CELL * st))))
    nq = len(jj) - 1
    for tj in range(0, nq, tile):
        for ti in range(0, nq, tile):
            sub = np.zeros_like(ok)
            sub[tj:tj + tile, ti:ti + tile] = ok[tj:tj + tile, ti:ti + tile]
            if not sub.any():
                continue
            v, f, rj, ri = grid_mesh(jj, ii, Z, sub)
            v[:, 0] += jit[rj, ri, 0]
            v[:, 1] += jit[rj, ri, 1]
            hue = hue_all[rj, ri][:, None]
            base = lerp(np.array([30.0, 98, 42]), np.array([70.0, 146, 50]), np.clip(0.5 + hue, 0, 1))
            col = rgba(base * lit_all[rj, ri][:, None], len(v))
            out.append(mesh(v, f, 'foliage', col=col, name='canopy_%d_%d' % (tj // tile, ti // tile)))
    return out


# ---------------------------------------------------------------- small things, built by hand

ICO_V = None
ICO_F = None


def _ico():
    global ICO_V, ICO_F
    if ICO_V is None:
        t = (1 + 5 ** 0.5) / 2
        v = np.array([(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t),
                      (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)], dtype=np.float64)
        ICO_V = v / np.linalg.norm(v[0])
        ICO_F = np.array([(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4),
                          (11, 10, 2), (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9),
                          (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)])
    return ICO_V, ICO_F


def blob(c, r, rng, lo, hi, squash=0.8, jitter=0.22, sub=False):
    """A lumpy ball of leaves, darker underneath."""
    v, f = _ico()
    if sub:
        v, f = subdivide(v, f)
    v = v * (1 + rng.uniform(-jitter, jitter, (len(v), 1)))
    v = v * np.array([r, r, r * squash])
    t = np.clip(v[:, 2] / (r * squash) * 0.5 + 0.5, 0, 1)[:, None]
    col = lerp(np.array(lo, dtype=np.float64), np.array(hi, dtype=np.float64), t)
    return mesh(v + np.array(c), f, 'foliage', col=rgba(col, len(v)))


def subdivide(v, f):
    v = [tuple(p) for p in v]
    cache = {}

    def mid(a, b):
        key = (min(a, b), max(a, b))
        if key not in cache:
            m = (np.array(v[a]) + np.array(v[b])) / 2
            v.append(tuple(m / np.linalg.norm(m)))
            cache[key] = len(v) - 1
        return cache[key]

    nf = []
    for a, b, c in f:
        ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
        nf += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
    return np.array(v), np.array(nf)


def tube(points, radii, sides, col0, col1=None, cap=False):
    pts = np.array(points, dtype=np.float64)
    col1 = col0 if col1 is None else col1
    vs, fs, cs = [], [], []
    for k, p in enumerate(pts):
        d = pts[min(k + 1, len(pts) - 1)] - pts[max(k - 1, 0)]
        d /= np.linalg.norm(d)
        a = np.cross(d, (0, 1, 0) if abs(d[1]) < 0.9 else (1, 0, 0))
        a /= np.linalg.norm(a)
        b = np.cross(d, a)
        for s in range(sides):
            th = 2 * math.pi * s / sides
            vs.append(p + radii[k] * (math.cos(th) * a + math.sin(th) * b))
            cs.append(lerp(np.array(col0, dtype=np.float64), np.array(col1, dtype=np.float64), k / (len(pts) - 1)))
    for k in range(len(pts) - 1):
        for s in range(sides):
            a0 = k * sides + s
            a1 = k * sides + (s + 1) % sides
            fs.append((a0, a1, a1 + sides))
            fs.append((a0, a1 + sides, a0 + sides))
    if cap:
        vs.append(pts[-1])
        cs.append(np.array(col1, dtype=np.float64))
        top = (len(pts) - 1) * sides
        for s in range(sides):
            fs.append((top + s, top + (s + 1) % sides, len(vs) - 1))
    return mesh(np.array(vs), fs, 'foliage', col=rgba(np.array(cs), len(vs)))


def leaf(base, az, length, width, rise, droop, rows, col0, col1, fold=0.12):
    """One long leaf: leaves the stem at `rise` (radians above level) and arcs over. Three vertices a row,
    folded along its rib."""
    out = np.array([math.cos(az), math.sin(az), 0.0])
    side = np.array([-math.sin(az), math.cos(az), 0.0])
    vs, fs, cs = [], [], []
    for r in range(rows + 1):
        t = r / rows
        ang = rise - droop * t
        # integrate the arc so the leaf keeps its length
        steps = max(r, 1) * 4
        ts = np.linspace(0, t, steps + 1)
        a = rise - droop * ts
        hx = np.trapezoid(np.cos(a), ts) * length
        hz = np.trapezoid(np.sin(a), ts) * length
        p = np.array(base) + out * hx + np.array([0, 0, hz])
        w = width * math.sin(math.pi * (0.12 + 0.88 * t)) ** 0.8 if t < 1 else 0.0
        col = lerp(np.array(col0, dtype=np.float64), np.array(col1, dtype=np.float64), t)
        up = np.array([-math.sin(ang) * out[0], -math.sin(ang) * out[1], math.cos(ang)])
        vs += [p - side * w + up * fold * w * 2, p, p + side * w + up * fold * w * 2]
        cs += [col * 1.06, col * 0.86, col * 1.06]
    for r in range(rows):
        a = r * 3
        fs += [(a, a + 1, a + 4), (a, a + 4, a + 3), (a + 1, a + 2, a + 5), (a + 1, a + 5, a + 4)]
    return mesh(np.array(vs), fs, 'foliage', col=rgba(np.array(cs), len(vs)))


TRUNK0, TRUNK1 = (112, 92, 70), (150, 128, 100)
FROND0, FROND1 = (48, 128, 44), (120, 168, 62)


def palm(seed, far=False):
    rng = np.random.default_rng(seed)
    h = 8.2
    lean = 1.5
    seg = 3 if far else 7
    pts = [(lean * (k / seg) ** 2, 0.0, h * k / seg) for k in range(seg + 1)]
    rad = [0.24 - 0.10 * k / seg + (0.05 if k == 0 else 0) for k in range(seg + 1)]
    parts = [tube(pts, rad, 3 if far else 6, TRUNK0, TRUNK1)]
    top = np.array(pts[-1])
    n = 7 if far else 10
    for k in range(n):
        az = 2 * math.pi * k / n + rng.uniform(-0.2, 0.2)
        rise = rng.uniform(0.25, 1.05) if k % 2 else rng.uniform(-0.1, 0.5)
        parts.append(leaf(top + (0, 0, 0.1), az, rng.uniform(3.4, 4.4), 0.62 if not far else 0.8, rise,
                          rng.uniform(1.5, 2.1), 2 if far else 4, FROND0, FROND1))
    if not far:
        for k in range(2):
            a = rng.uniform(0, 6.28)
            parts.append(blob(top + (0.3 * math.cos(a), 0.3 * math.sin(a), -0.25), 0.19, rng, (92, 70, 40),
                              (120, 96, 58), squash=1.0, jitter=0.05))
    return join(parts)


def tree(seed, far=False):
    rng = np.random.default_rng(seed)
    lo, hi = (24, 82, 38), (78, 152, 56)
    if far:
        parts = [tube([(0, 0, 0), (0, 0, 6)], [0.4, 0.28], 3, TRUNK0, (90, 76, 58)),
                 blob((0, 0, 8.6), 4.6, rng, lo, hi, squash=0.72, jitter=0.2)]
        return join(parts)
    parts = [tube([(0, 0, 0), (0.15, 0.1, 2.6), (0.0, 0.3, 5.2), (0.2, 0.2, 7.2)], [0.46, 0.36, 0.3, 0.2], 6,
                  (84, 70, 54), (100, 84, 62))]
    parts.append(blob((0.1, 0.2, 9.6), 3.5, rng, lo, hi, squash=0.75))
    for k in range(5):
        a = 2 * math.pi * k / 5 + rng.uniform(-0.3, 0.3)
        r = rng.uniform(2.5, 3.3)
        parts.append(blob((r * math.cos(a), r * math.sin(a), rng.uniform(7.0, 9.0)), rng.uniform(2.3, 3.0), rng,
                          lo, hi, squash=0.78))
    return join(parts)


def bush(seed):
    rng = np.random.default_rng(seed)
    parts = []
    for k in range(3):
        a = rng.uniform(0, 6.28)
        parts.append(blob((0.7 * math.cos(a), 0.7 * math.sin(a), rng.uniform(0.6, 0.9)), rng.uniform(0.9, 1.3), rng,
                          (28, 92, 40), (86, 160, 60), squash=0.8))
    return join(parts)


def fern(seed):
    """A rosette of broad arching leaves, like the big-leaved plants round the lagoon in the reference."""
    rng = np.random.default_rng(seed)
    parts = []
    n = 9
    for k in range(n):
        az = 2 * math.pi * k / n + rng.uniform(-0.25, 0.25)
        parts.append(leaf((0, 0, 0.15), az, rng.uniform(1.5, 2.2), rng.uniform(0.3, 0.42), rng.uniform(0.7, 1.25),
                          rng.uniform(1.3, 2.0), 3, (40, 122, 46), (132, 190, 70), fold=0.2))
    return join(parts)


def rock(seed):
    rng = np.random.default_rng(seed)
    m = blob((0, 0, 0.25), 1.0, rng, (92, 88, 82), (150, 146, 136), squash=0.62, jitter=0.25)
    return m


def box(x0, x1, y0, y1, z0, z1, col):
    v = np.array([(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1),
                  (x0, y1, z1)], dtype=np.float64)
    # every face has its own vertices so the box shades flat
    quads = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    vs, fs = [], []
    for q in quads:
        b = len(vs)
        vs += [v[k] for k in q]
        fs += [(b, b + 1, b + 2), (b, b + 2, b + 3)]
    return mesh(np.array(vs), fs, 'foliage', col=rgba(col, len(vs)))


def pyramid(x0, x1, y0, y1, z0, z1, inset, col0, col1):
    vs, fs, cs = [], [], []
    a = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)]
    b = [(x0 + inset, y0 + inset, z1), (x1 - inset, y0 + inset, z1), (x1 - inset, y1 - inset, z1),
         (x0 + inset, y1 - inset, z1)]
    for k in range(4):
        n = len(vs)
        vs += [a[k], a[(k + 1) % 4], b[(k + 1) % 4], b[k]]
        cs += [col0, col0, col1, col1]
        fs += [(n, n + 1, n + 2), (n, n + 2, n + 3)]
    n = len(vs)
    vs += b
    cs += [col1] * 4
    fs += [(n, n + 1, n + 2), (n, n + 2, n + 3)]
    return mesh(np.array(vs, dtype=np.float64), fs, 'foliage', col=rgba(np.array(cs, dtype=np.float64), len(vs)))


def flag():
    pole = tube([(0, 0, 0), (0, 0, 2.3)], [0.014, 0.014], 6, (240, 240, 232), cap=True)
    v = np.array([(0, 0.015, 2.3), (0, 0.015, 1.82), (0.7, 0.015, 2.06)])
    cloth = mesh(v, [(0, 1, 2), (0, 2, 1)], 'foliage', col=rgba((214, 40, 36), 3))
    return join([pole, cloth])


def tee_marker():
    rng = np.random.default_rng(1)
    return blob((0, 0, 0.07), 0.075, rng, (230, 230, 230), (255, 255, 255), squash=1.0, jitter=0.0, sub=True)


def clubhouse():
    """An open pavilion with a thatched roof, on a low deck."""
    wood, dark, thatch0, thatch1 = (150, 112, 74), (104, 76, 50), (176, 150, 92), (214, 190, 128)
    parts = [box(-7, 7, -5, 5, 0.0, 0.45, wood), box(-7.4, 7.4, -5.4, 5.4, 0.0, 0.3, dark)]
    for x in (-6.2, -2.1, 2.1, 6.2):
        for y in (-4.3, 4.3):
            parts.append(box(x - 0.14, x + 0.14, y - 0.14, y + 0.14, 0.45, 3.3, dark))
    parts.append(box(-2.2, 2.2, 1.2, 4.0, 0.45, 2.9, (232, 222, 200)))
    parts.append(pyramid(-8.2, 8.2, -6.2, 6.2, 3.2, 5.6, 4.6, thatch0, thatch1))
    parts.append(pyramid(-3.6, 3.6, -1.6, 1.6, 5.6, 7.0, 1.3, thatch1, thatch0))
    return join(parts)


def bridge(length, width=3.2):
    wood, dark = (160, 122, 80), (110, 82, 54)
    parts = [box(-length / 2, length / 2, -width / 2, width / 2, -0.14, 0.0, wood)]
    n = int(length / 2.2) + 1
    for k in range(n + 1):
        x = -length / 2 + length * k / n
        for y in (-width / 2 + 0.06, width / 2 - 0.06):
            parts.append(box(x - 0.06, x + 0.06, y - 0.06, y + 0.06, 0.0, 1.0, dark))
    for y in (-width / 2 + 0.06, width / 2 - 0.06):
        parts.append(box(-length / 2, length / 2, y - 0.04, y + 0.04, 0.92, 1.02, dark))
    return join(parts)


def prototypes():
    return dict(palm=palm(1), palm_far=palm(1, far=True), tree=tree(2), tree_far=tree(2, far=True), bush=bush(3),
                fern=fern(4), rock=rock(5), flag=flag(), tee_marker=tee_marker(), clubhouse=clubhouse())


# ---------------------------------------------------------------- where the plants stand

def scatter(F, meta):
    """Positions of every palm, tree, bush, fern and rock: for each kind an array of
    x, y, z, turn (radians), size, tint (0..1)."""
    H, T, DC, DPA, JF, LG, DST, SST = (F[k] for k in ('H', 'T', 'DC', 'DPA', 'JF', 'LG', 'DST', 'SST'))
    rng = np.random.default_rng(99)

    def cand(spacing):
        n = int(2 * HALF / spacing)
        gx, gy = np.meshgrid(np.arange(n), np.arange(n))
        x = (gx + rng.uniform(0.1, 0.9, gx.shape)) * spacing - HALF
        y = (gy + rng.uniform(0.1, 0.9, gy.shape)) * spacing - HALF
        x, y = x.ravel(), y.ravel()
        t = T[np.clip(((y + HALF) / MCELL).astype(int), 0, MN - 1), np.clip(((x + HALF) / MCELL).astype(int), 0, MN - 1)]
        return x, y, t, rng.uniform(0, 1, x.shape)

    def f(G, x, y):
        return gen.bilinear(G, x, y)

    def pack(x, y, lo, hi, sink=0.15):
        z = gen.tri_height(H, x, y) - sink
        return np.stack([x, y, z, rng.uniform(0, 6.283, x.shape), rng.uniform(lo, hi, x.shape),
                         rng.uniform(0, 1, x.shape)], axis=1).astype(np.float32)

    s_sea = meta['stream_s_sea']
    out = {}

    # palms: behind the beaches, loose in the unmown ground, and round the lagoon
    x, y, t, u = cand(7.0)
    dc, lg, dpa = f(DC, x, y), f(LG, x, y), f(DPA, x, y)
    m = ((t == gen.BEACH) & (dc > 15) & (u < 0.28)) | ((t == gen.NATIVE) & (u < 0.3)) \
        | ((t == gen.ROUGH) & (dpa > 25) & (u < 0.05)) \
        | ((lg > 2) & (lg < 22) & np.isin(t, (gen.NATIVE, gen.JUNGLE, gen.ROUGH)) & (u < 0.3))
    out['palm'] = pack(x[m], y[m], 0.8, 1.35)

    # jungle trees: thick along the jungle's edge, a few tall ones deeper in to break up the canopy
    x, y, t, u = cand(6.0)
    jf = f(JF, x, y)
    m = (t == gen.JUNGLE) & (((jf < 16) & (u < 0.62)) | ((jf >= 16) & (u < 0.085)))
    tr = pack(x[m], y[m], 0.75, 1.3)
    deep = f(JF, tr[:, 0], tr[:, 1]) >= 16
    tr[deep, 4] *= 1.45
    out['tree'] = tr

    x, y, t, u = cand(4.5)
    jf, lg = f(JF, x, y), f(LG, x, y)
    m = np.isin(t, (gen.JUNGLE, gen.NATIVE)) & (jf > -7) & (jf < 5) & (u < 0.42)
    out['bush'] = pack(x[m], y[m], 0.7, 1.5, sink=0.3)

    x, y, t, u = cand(2.8)
    jf, lg, dst, sst = f(JF, x, y), f(LG, x, y), f(DST, x, y), f(SST, x, y)
    hwid = 2.8 + 2.4 * np.clip(sst / s_sea, 0, 1.3)
    soft = np.isin(t, (gen.JUNGLE, gen.NATIVE, gen.ROUGH, gen.ROCK))
    m = soft & (((lg > 0.6) & (lg < 24) & (u < 0.5)) | ((dst > hwid + 1.2) & (dst < hwid + 7) & (u < 0.4))
                | ((jf > -3) & (jf < 4) & (u < 0.1)))
    m &= f(DPA, x, y) > 13
    fr = pack(x[m], y[m], 0.6, 1.5, sink=0.05)
    by_water = (f(LG, fr[:, 0], fr[:, 1]) < 12) & (rng.uniform(0, 1, len(fr)) < 0.5)
    fr[by_water, 4] *= 1.9
    out['fern'] = fr

    x, y, t, u = cand(3.6)
    lg, dst, sst = f(LG, x, y), f(DST, x, y), f(SST, x, y)
    hwid = 2.8 + 2.4 * np.clip(sst / s_sea, 0, 1.3)
    m = ((np.abs(dst - hwid - 0.6) < 1.6) & (sst < s_sea) & (lg > 3) & (u < 0.11)) \
        | ((lg > -2.0) & (lg < 2.5) & (u < 0.09)) | ((t == gen.BEACH) & (u < 0.012)) | ((t == gen.ROCK) & (u < 0.03))
    rk = pack(x[m], y[m], 0.45, 1.5, sink=0.2)
    big = T[np.clip(((rk[:, 1] + HALF) / MCELL).astype(int), 0, MN - 1),
            np.clip(((rk[:, 0] + HALF) / MCELL).astype(int), 0, MN - 1)] == gen.ROCK
    rk[big, 4] *= 2.6
    out['rock'] = rk

    # trunks a ball can hit: palms and trees near play
    col = []
    for kind, r, h in (('palm', 0.2, 8.0), ('tree', 0.38, 7.0)):
        a = out[kind]
        near = (f(DPA, a[:, 0], a[:, 1]) < 40)
        for p in a[near]:
            col.append((p[0], p[1], p[2], r * p[4], h * p[4]))
    out['trunks'] = np.array(col, dtype=np.float32)
    return out


def instance_mesh(proto, inst):
    """All instances of a prototype baked into one mesh (for Blender; the game instances them itself)."""
    v0, f0, c0 = proto['v'], proto['f'], proto['col']
    n, nv = len(inst), len(v0)
    ca, sa = np.cos(inst[:, 3])[:, None], np.sin(inst[:, 3])[:, None]
    s = inst[:, 4][:, None]
    x = (v0[None, :, 0] * ca - v0[None, :, 1] * sa) * s + inst[:, 0][:, None]
    y = (v0[None, :, 0] * sa + v0[None, :, 1] * ca) * s + inst[:, 1][:, None]
    z = v0[None, :, 2] * s + inst[:, 2][:, None]
    v = np.stack([x, y, z], axis=2).reshape(-1, 3)
    f = (f0[None, :, :] + (np.arange(n) * nv)[:, None, None]).reshape(-1, 3)
    tint = (0.82 + 0.36 * inst[:, 5])[:, None, None]
    col = np.clip(c0[None, :, :3].astype(np.float32) * tint, 0, 255)
    col = np.concatenate([col, np.full((n, nv, 1), 255.0)], axis=2).reshape(-1, 4).astype(np.uint8)
    return mesh(v, f, proto['mat'], col=col)


def splat(F, size=1024):
    """What the ground shader reads, north up: red fairway and tee, green the putting surface and its fringe,
    blue sand, alpha how wild the ground is. Each is a soft distance, 0.5 on the edge."""
    def enc(d, span):
        return np.clip(0.5 - d / span, 0, 1)

    n1 = fbm(gen.X / 60, gen.Y / 60, 2, seed=71)
    sand = np.minimum(F['BK'], np.where(F['H'] < 2.6, F['DC'] - (25 + 5 * n1), 1e3))
    r = enc(np.minimum(F['FW'], F['TE']), 10.0)
    g = enc(F['GR'], 10.0)
    b = enc(sand, 10.0)
    a = np.clip(0.5 + np.minimum(F['JF'], 60) / 40.0, 0, 1)
    img = np.stack([r, g, b, a], axis=2)[:size, :size]
    return (img[::-1] * 255 + 0.5).astype(np.uint8)
