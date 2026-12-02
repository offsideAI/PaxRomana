"""Builds the alpine village from nothing and saves it as village.blend beside this file.

    blender -b --factory-startup -P build_village.py

Everything is generated here: the valley and its mountains, the stream and the brook, the roads, the
squares, the church and the chapel, the chalets and barns with the stone bases and terraces that seat
them on the slope, the bridges, fences, trees, rocks, the sky, the sun and the camera's flight.
Render with render.py.

Units are metres, Z is up, +Y is north. The valley runs north-south; the village is on the west bank.
"""
import math
import os
import random
import time

import bmesh
import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
SEED = 11
rng = random.Random(SEED)
nprng = np.random.default_rng(SEED)
T0 = time.time()


def log(msg):
    print("[%6.1fs] %s" % (time.time() - T0, msg), flush=True)


# ------------------------------------------------------------------------------------------- noise

def _hash2(ix, iy, seed):
    n = (ix * 374761393 + iy * 668265263 + seed * 2147483647) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    n = n ^ (n >> 16)
    return (n & 0xFFFFFF) / float(0xFFFFFF)


def vnoise(x, y, seed=0):
    """Value noise in -1..1."""
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    x0 = np.floor(x)
    y0 = np.floor(y)
    fx = x - x0
    fy = y - y0
    ix = x0.astype(np.int64)
    iy = y0.astype(np.int64)
    u = fx * fx * fx * (fx * (fx * 6 - 15) + 10)
    v = fy * fy * fy * (fy * (fy * 6 - 15) + 10)
    a = _hash2(ix, iy, seed)
    b = _hash2(ix + 1, iy, seed)
    c = _hash2(ix, iy + 1, seed)
    d = _hash2(ix + 1, iy + 1, seed)
    return (a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v) * 2 - 1


def fbm(x, y, octaves=4, seed=0):
    s = 0.0
    amp = 1.0
    tot = 0.0
    for o in range(octaves):
        s = s + amp * vnoise(x, y, seed + o * 17)
        tot += amp
        x, y = (0.8 * x - 0.6 * y) * 2.03, (0.6 * x + 0.8 * y) * 2.03
        amp *= 0.5
    return s / tot


def ridged(x, y, octaves=5, seed=0):
    """Ridged noise in 0..1: sharp crests, for mountains."""
    s = 0.0
    amp = 1.0
    tot = 0.0
    for o in range(octaves):
        n = 1.0 - np.abs(vnoise(x, y, seed + o * 31))
        s = s + amp * n * n
        tot += amp
        x, y = (0.8 * x - 0.6 * y) * 2.07, (0.6 * x + 0.8 * y) * 2.07
        amp *= 0.5
    return s / tot


def smoothstep(e0, e1, x):
    t = np.clip((np.asarray(x, dtype=np.float64) - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def softramp(t, k):
    """About 0 for t well below 0, about t for t well above 0, smooth between."""
    return 0.5 * (np.sqrt(t * t + k * k) + t)


# ------------------------------------------------------------------------------------------ terrain

NEAR_R = 240          # the fine (1 m) terrain covers -NEAR_R..NEAR_R in x and y
FSTEP = 20            # grid step of the coarse terrain
FX0, FX1, FY0, FY1 = -4400, 4400, -3000, 8000


def stream_x(y):
    """x of the main stream's centre line at a given y."""
    return 78.0 + 14.0 * np.sin(y / 60.0 + 0.5) + 120.0 * np.sin(y / 900.0)


def stream_dir(y):
    """Unit vector along the stream (pointing north) at y."""
    dx = 14.0 / 60.0 * math.cos(y / 60.0 + 0.5) + 120.0 / 900.0 * math.cos(y / 900.0)
    n = math.hypot(dx, 1.0)
    return dx / n, 1.0 / n


def base_height(x, y, fine=True):
    """The untouched ground: a valley floor rising gently north, meadow slopes, then mountains."""
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    d = x - stream_x(y)
    a = np.abs(d)
    west = d < 0
    zv = 0.035 * y
    s1 = np.where(west, 0.105, 0.07)
    a0 = np.where(west, 205.0, 120.0)
    s2 = np.where(west, 0.32, 0.38)
    ac = 2600.0 * np.tanh(a / 2600.0)           # the flanks level off instead of climbing for ever
    h = zv + s1 * softramp(ac - 10.0, 6.0) + (s2 - s1) * softramp(ac - a0, 70.0)
    m = smoothstep(180.0, 2400.0, a)
    h = h + m * (ridged(x / 1500.0, y / 1500.0, 5, 11) * 950.0 - 180.0)
    mn = smoothstep(1800.0, 6500.0, y)          # the massif that closes the head of the valley
    h = h + mn * (100.0 + 950.0 * ridged(x / 1900.0 + 3.1, y / 1900.0 - 1.7, 5, 23)) * (
        0.3 + 0.7 * smoothstep(0.0, 500.0, a))
    h = h + smoothstep(120.0, 700.0, a) * 45.0 * fbm(x / 260.0, y / 260.0, 4, 5)
    h = h + smoothstep(8.0, 45.0, a) * 1.5 * fbm(x / 60.0, y / 60.0, 3, 9)
    if fine:
        h = h + smoothstep(8.0, 30.0, a) * 0.12 * fbm(x / 7.0, y / 7.0, 2, 13)
    return h


def tri_sample(H, x0, y0, step, x, y):
    """Height at (x, y) on a grid meshed as two triangles per cell (diagonal 00-11): exact, not bilinear."""
    gx = (np.asarray(x, dtype=np.float64) - x0) / step
    gy = (np.asarray(y, dtype=np.float64) - y0) / step
    i = np.clip(np.floor(gx).astype(np.int64), 0, H.shape[1] - 2)
    j = np.clip(np.floor(gy).astype(np.int64), 0, H.shape[0] - 2)
    fx = np.clip(gx - i, 0.0, 1.0)
    fy = np.clip(gy - j, 0.0, 1.0)
    h00 = H[j, i]
    h10 = H[j, i + 1]
    h01 = H[j + 1, i]
    h11 = H[j + 1, i + 1]
    return np.where(fx >= fy, h00 + (h10 - h00) * fx + (h11 - h10) * fy, h00 + (h11 - h01) * fx + (h01 - h00) * fy)


class Terrain:
    def __init__(self):
        ax = np.arange(-NEAR_R, NEAR_R + 1, dtype=np.float64)
        self.X, self.Y = np.meshgrid(ax, ax)                     # indexed [j (y), i (x)]
        fx = np.arange(FX0, FX1 + 1, FSTEP, dtype=np.float64)
        fy = np.arange(FY0, FY1 + 1, FSTEP, dtype=np.float64)
        self.FX, self.FY = np.meshgrid(fx, fy)
        self.far = base_height(self.FX, self.FY, fine=False)
        border = NEAR_R - np.maximum(np.abs(self.X), np.abs(self.Y))
        self.wb = smoothstep(0.0, 40.0, border)                  # 0 on the rim of the fine terrain
        self.edit = smoothstep(10.0, 50.0, border)               # where the ground may be reshaped
        hf = tri_sample(self.far, FX0, FY0, FSTEP, self.X, self.Y)
        self.near = self.wb * base_height(self.X, self.Y) + (1 - self.wb) * hf
        self.occ = np.zeros(self.near.shape, dtype=bool)         # built on: no trees, no fence posts
        self.path_d = np.full(self.near.shape, 1e9)              # distance to the nearest road edge
        self.stream_d = np.full(self.near.shape, 1e9)
        self.brook_d = np.full(self.near.shape, 1e9)

    def h(self, x, y):
        x = np.asarray(x, dtype=np.float64)
        y = np.asarray(y, dtype=np.float64)
        inside = (np.abs(x) <= NEAR_R) & (np.abs(y) <= NEAR_R)
        hn = tri_sample(self.near, -NEAR_R, -NEAR_R, 1.0, np.clip(x, -NEAR_R, NEAR_R), np.clip(y, -NEAR_R, NEAR_R))
        hf = tri_sample(self.far, FX0, FY0, FSTEP, x, y)
        return np.where(inside, hn, hf)

    def hf(self, x, y):
        return float(self.h(x, y))

    def grid_at(self, field, x, y, default):
        """Nearest-cell lookup of a field of the fine grid; `default` outside it."""
        x = np.asarray(x, dtype=np.float64)
        y = np.asarray(y, dtype=np.float64)
        inside = (np.abs(x) <= NEAR_R) & (np.abs(y) <= NEAR_R)
        i = np.clip(np.rint(x).astype(np.int64) + NEAR_R, 0, 2 * NEAR_R)
        j = np.clip(np.rint(y).astype(np.int64) + NEAR_R, 0, 2 * NEAR_R)
        return np.where(inside, field[j, i], default)

    def win(self, cx, cy, r):
        n = 2 * NEAR_R + 1
        i0 = max(0, int(math.floor(cx - r)) + NEAR_R)
        i1 = min(n, int(math.ceil(cx + r)) + NEAR_R + 1)
        j0 = max(0, int(math.floor(cy - r)) + NEAR_R)
        j1 = min(n, int(math.ceil(cy + r)) + NEAR_R + 1)
        if i0 >= i1 or j0 >= j1:
            return None
        return (slice(j0, j1), slice(i0, i1))

    def dist_field(self, pts, radius, vals=None):
        """Distance from every fine-grid point to a densely sampled polyline, and the value at the nearest sample."""
        D = np.full(self.near.shape, 1e9)
        V = np.zeros(self.near.shape)
        for k in range(len(pts)):
            px, py = pts[k]
            sl = self.win(px, py, radius)
            if sl is None:
                continue
            d = np.hypot(self.X[sl] - px, self.Y[sl] - py)
            m = d < D[sl]
            D[sl] = np.where(m, d, D[sl])
            if vals is not None:
                V[sl] = np.where(m, vals[k], V[sl])
        return D, V

    def stamp_pad(self, cx, cy, hu, hv, ang, level, cut=True, fill=True, drop=0.12, occupy=True):
        """Levels a rotated rectangle. Cutting grades back into the slope beyond the rectangle; filling
        stops a metre inside its edge, so the retaining wall built there stands clear of the ground."""
        sl = self.win(cx, cy, math.hypot(hu, hv) + 9.0)
        if sl is None:
            return
        H = self.near[sl]
        ca, sa = math.cos(ang), math.sin(ang)
        u = (self.X[sl] - cx) * ca + (self.Y[sl] - cy) * sa
        v = -(self.X[sl] - cx) * sa + (self.Y[sl] - cy) * ca
        dx = np.abs(u) - hu
        dy = np.abs(v) - hv
        sd = np.hypot(np.maximum(dx, 0), np.maximum(dy, 0)) + np.minimum(np.maximum(dx, dy), 0)
        target = level - drop
        if cut:
            near_edge = sd < 1.0
            excess = float(np.max(np.where(near_edge, H - target, 0.0))) if near_edge.any() else 0.0
            blend = 2.0 + 1.3 * max(excess, 0.0)
            w = (1 - smoothstep(0.7, 0.7 + blend, sd)) * self.edit[sl]
            H = np.where(H > target, H + (target - H) * w, H)
        if fill:
            H = np.where((sd < -1.0) & (H < target), target, H)
        self.near[sl] = H
        if occupy:
            self.occ[sl] |= sd < 0.6

    def stamp_path(self, pts, hw, blend=3.0):
        """Flattens the ground across a road and smooths it along the road."""
        z = self.h(pts[:, 0], pts[:, 1])
        k = 14
        ker = np.hanning(2 * k + 1)
        ker /= ker.sum()
        zs = np.convolve(np.pad(z, k, mode='edge'), ker, mode='valid')
        D, V = self.dist_field(pts, hw + 0.6 + blend + 1.5, zs)
        w = (1 - smoothstep(hw + 0.6, hw + 0.6 + blend, D)) * self.edit
        self.near += (V - self.near) * w
        self.path_d = np.minimum(self.path_d, D - hw)

    def carve(self, pts, depth, w0, w1):
        D, _ = self.dist_field(pts, w1 + 3.0)
        self.near -= depth * (1 - smoothstep(w0, w1, D)) * smoothstep(0.0, 60.0, NEAR_R - np.maximum(
            np.abs(self.X), np.abs(self.Y)))
        return D


def catmull(points, step=0.5):
    """A smooth curve through the points, resampled every `step` metres."""
    P = np.array(points, dtype=np.float64)
    if len(P) > 2:
        Q = np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]])
        out = []
        for k in range(len(P) - 1):
            p0, p1, p2, p3 = Q[k], Q[k + 1], Q[k + 2], Q[k + 3]
            n = max(2, int(np.linalg.norm(p2 - p1) / step))
            t = np.linspace(0, 1, n, endpoint=False)[:, None]
            out.append(0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t
                              + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3))
        out.append(P[-1:])
        P = np.vstack(out)
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]
    m = max(2, int(s[-1] / step) + 1)
    si = np.linspace(0, s[-1], m)
    return np.stack([np.interp(si, s, P[:, k]) for k in range(P.shape[1])], axis=1)


# ---------------------------------------------------------------------------------------- materials

MATS = {}


def _mat(name):
    m = bpy.data.materials.new(name)
    if m.node_tree is None or len(m.node_tree.nodes) == 0:
        m.use_nodes = True
    nt = m.node_tree
    bsdf = next(n for n in nt.nodes if n.bl_idname == 'ShaderNodeBsdfPrincipled')
    out = next(n for n in nt.nodes if n.bl_idname == 'ShaderNodeOutputMaterial')
    MATS[name] = m
    return nt, bsdf, out


def nd(nt, kind, **props):
    n = nt.nodes.new(kind)
    for k, v in props.items():
        setattr(n, k, v)
    return n


def put(nt, inp, v):
    """Connects a socket to an input, or sets the input's value."""
    if isinstance(v, bpy.types.NodeSocket):
        nt.links.new(v, inp)
    elif isinstance(v, (int, float)):
        inp.default_value = v
    elif len(v) == 3 and len(inp.default_value) == 4:
        inp.default_value = (v[0], v[1], v[2], 1.0)
    else:
        inp.default_value = v


def mixc(nt, fac, a, b, blend='MIX'):
    n = nd(nt, 'ShaderNodeMix', data_type='RGBA', blend_type=blend)
    put(nt, n.inputs[0], fac)
    put(nt, n.inputs[6], a)
    put(nt, n.inputs[7], b)
    return n.outputs[2]


def fmath(nt, op, a, b=None, clamp=False):
    n = nd(nt, 'ShaderNodeMath', operation=op, use_clamp=clamp)
    put(nt, n.inputs[0], a)
    if b is not None:
        put(nt, n.inputs[1], b)
    return n.outputs[0]


def framp(nt, x, e0, e1):
    """Smooth step from 0 at e0 to 1 at e1."""
    n = nd(nt, 'ShaderNodeMapRange', interpolation_type='SMOOTHSTEP')
    put(nt, n.inputs[0], x)
    n.inputs[1].default_value = e0
    n.inputs[2].default_value = e1
    return n.outputs[0]


def noise(nt, vec, scale, detail=2.0, rough=0.5):
    n = nd(nt, 'ShaderNodeTexNoise')
    if vec is not None:
        put(nt, n.inputs['Vector'], vec)
    n.inputs['Scale'].default_value = scale
    n.inputs['Detail'].default_value = detail
    n.inputs['Roughness'].default_value = rough
    return n


def mapped(nt, vec, scale=(1, 1, 1), loc=(0, 0, 0)):
    n = nd(nt, 'ShaderNodeMapping')
    put(nt, n.inputs['Vector'], vec)
    n.inputs['Scale'].default_value = scale
    n.inputs['Location'].default_value = loc
    return n


def obj_coords(nt):
    return nd(nt, 'ShaderNodeTexCoord').outputs['Object']


HAZE = (0.42, 0.60, 0.92)


def add_haze(nt, bsdf, out, reach=9000.0, amount=0.7):
    """Distant surfaces fade towards the colour of the air."""
    cam = nd(nt, 'ShaderNodeCameraData')
    e = fmath(nt, 'EXPONENT', fmath(nt, 'MULTIPLY', cam.outputs['View Distance'], -1.0 / reach))
    fac = fmath(nt, 'MULTIPLY', fmath(nt, 'SUBTRACT', 1.0, e), amount)
    em = nd(nt, 'ShaderNodeEmission')
    put(nt, em.inputs['Color'], HAZE)
    em.inputs['Strength'].default_value = 1.0
    mx = nd(nt, 'ShaderNodeMixShader')
    nt.links.new(fac, mx.inputs[0])
    nt.links.new(bsdf.outputs[0], mx.inputs[1])
    nt.links.new(em.outputs[0], mx.inputs[2])
    nt.links.new(mx.outputs[0], out.inputs['Surface'])


def plain(name, col, rough=0.8, metal=0.0):
    nt, bsdf, out = _mat(name)
    put(nt, bsdf.inputs['Base Color'], col)
    bsdf.inputs['Roughness'].default_value = rough
    bsdf.inputs['Metallic'].default_value = metal
    return nt, bsdf, out


def mat_wood(name, dark, light, plank=0.22):
    """Timber walls: horizontal boards, each a slightly different shade, with a dark joint between."""
    nt, bsdf, out = _mat(name)
    oc = obj_coords(nt)
    z = nd(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(oc, z.inputs[0])
    zz = fmath(nt, 'MULTIPLY', z.outputs['Z'], 1.0 / plank)
    groove = fmath(nt, 'LESS_THAN', fmath(nt, 'FRACT', zz), 0.09)
    board = nd(nt, 'ShaderNodeTexWhiteNoise', noise_dimensions='1D')
    nt.links.new(fmath(nt, 'FLOOR', zz), board.inputs['W'])
    grain = noise(nt, mapped(nt, oc, (0.7, 0.7, 14.0)).outputs[0], 2.5, 3.0)
    col = mixc(nt, grain.outputs[0], dark, light)
    hsv = nd(nt, 'ShaderNodeHueSaturation')
    nt.links.new(col, hsv.inputs['Color'])
    nt.links.new(fmath(nt, 'ADD', fmath(nt, 'MULTIPLY', board.outputs[0], 0.45), 0.78), hsv.inputs['Value'])
    col = mixc(nt, groove, hsv.outputs[0], (dark[0] * 0.3, dark[1] * 0.3, dark[2] * 0.3))
    nt.links.new(col, bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = 0.85


def mat_stone(name, c1, c2, mortar, scale=2.4):
    """Rubble masonry: irregular stones of varying shade in mortar."""
    nt, bsdf, out = _mat(name)
    v = mapped(nt, obj_coords(nt), (1.0, 1.0, 1.7)).outputs[0]
    cells = nd(nt, 'ShaderNodeTexVoronoi', feature='F1')
    nt.links.new(v, cells.inputs['Vector'])
    cells.inputs['Scale'].default_value = scale
    edge = nd(nt, 'ShaderNodeTexVoronoi', feature='DISTANCE_TO_EDGE')
    nt.links.new(v, edge.inputs['Vector'])
    edge.inputs['Scale'].default_value = scale
    shade = nd(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(cells.outputs['Color'], shade.inputs[0])
    col = mixc(nt, shade.outputs[0], c1, c2)
    joint = fmath(nt, 'LESS_THAN', edge.outputs['Distance'], 0.045)
    col = mixc(nt, joint, col, mortar)
    nt.links.new(col, bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = 0.92
    bump = nd(nt, 'ShaderNodeBump')
    bump.inputs['Strength'].default_value = 0.6
    bump.inputs['Distance'].default_value = 0.05
    nt.links.new(fmath(nt, 'MINIMUM', edge.outputs['Distance'], 0.12), bump.inputs['Height'])
    nt.links.new(bump.outputs[0], bsdf.inputs['Normal'])


def mat_roof(name, c1, c2, joint, moss=0.0):
    """Shingles in horizontal courses. Ridges run along the object's Y axis."""
    nt, bsdf, out = _mat(name)
    oc = obj_coords(nt)
    s = nd(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(oc, s.inputs[0])
    c = nd(nt, 'ShaderNodeCombineXYZ')
    nt.links.new(s.outputs['Y'], c.inputs['X'])
    nt.links.new(s.outputs['Z'], c.inputs['Y'])
    br = nd(nt, 'ShaderNodeTexBrick', offset=0.5)
    nt.links.new(c.outputs[0], br.inputs['Vector'])
    put(nt, br.inputs['Color1'], c1)
    put(nt, br.inputs['Color2'], c2)
    put(nt, br.inputs['Mortar'], joint)
    br.inputs['Scale'].default_value = 1.0
    br.inputs['Mortar Size'].default_value = 0.012
    br.inputs['Brick Width'].default_value = 0.34
    br.inputs['Row Height'].default_value = 0.13
    col = br.outputs['Color']
    weather = noise(nt, oc, 0.7, 3.0)
    col = mixc(nt, fmath(nt, 'MULTIPLY', framp(nt, weather.outputs[0], 0.45, 0.75), 0.35), col,
               (c1[0] * 0.55, c1[1] * 0.55, c1[2] * 0.55))
    if moss > 0:
        patches = noise(nt, oc, 0.35, 2.0)
        col = mixc(nt, fmath(nt, 'MULTIPLY', framp(nt, patches.outputs[0], 0.55, 0.72), moss), col, (0.16, 0.2, 0.07))
    nt.links.new(col, bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = 0.8


def mat_noisy(name, c1, c2, scale, rough=0.9, world=False):
    """Two colours mottled together: plaster, gravel, soil."""
    nt, bsdf, out = _mat(name)
    vec = nd(nt, 'ShaderNodeNewGeometry').outputs['Position'] if world else obj_coords(nt)
    n = noise(nt, vec, scale, 3.0)
    nt.links.new(mixc(nt, n.outputs[0], c1, c2), bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = rough
    return nt, bsdf, out


def mat_cobble(name):
    nt, bsdf, out = _mat(name)
    pos = nd(nt, 'ShaderNodeNewGeometry').outputs['Position']
    v = mapped(nt, pos, (1.0, 1.0, 0.0)).outputs[0]
    cells = nd(nt, 'ShaderNodeTexVoronoi', feature='F1')
    nt.links.new(v, cells.inputs['Vector'])
    cells.inputs['Scale'].default_value = 2.6
    edge = nd(nt, 'ShaderNodeTexVoronoi', feature='DISTANCE_TO_EDGE')
    nt.links.new(v, edge.inputs['Vector'])
    edge.inputs['Scale'].default_value = 2.6
    shade = nd(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(cells.outputs['Color'], shade.inputs[0])
    col = mixc(nt, shade.outputs[0], (0.33, 0.30, 0.26), (0.47, 0.43, 0.36))
    col = mixc(nt, fmath(nt, 'LESS_THAN', edge.outputs['Distance'], 0.05), col, (0.2, 0.19, 0.17))
    big = noise(nt, pos, 0.12, 2.0)
    col = mixc(nt, fmath(nt, 'MULTIPLY', big.outputs[0], 0.3), col, (0.52, 0.48, 0.4))
    nt.links.new(col, bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = 0.85


def mat_terrain():
    """One material for all the ground: meadow, forest floor, stream gravel, rock on steep faces, snow up high."""
    nt, bsdf, out = _mat('terrain')
    geo = nd(nt, 'ShaderNodeNewGeometry')
    pos = geo.outputs['Position']
    sp = nd(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(pos, sp.inputs[0])
    sn = nd(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(geo.outputs['Normal'], sn.inputs[0])
    z = sp.outputs['Z']
    nz = sn.outputs['Z']
    broad = noise(nt, pos, 0.016, 4.0).outputs[0]
    patch = noise(nt, pos, 0.11, 3.0).outputs[0]
    fine = noise(nt, pos, 0.9, 2.0).outputs[0]
    grass = mixc(nt, framp(nt, broad, 0.35, 0.7), (0.07, 0.21, 0.03), (0.17, 0.34, 0.05))
    grass = mixc(nt, fmath(nt, 'MULTIPLY', framp(nt, patch, 0.45, 0.8), 0.55), grass, (0.30, 0.40, 0.08))
    grass = mixc(nt, fmath(nt, 'MULTIPLY', fine, 0.25), grass, (0.10, 0.25, 0.04))
    micro = noise(nt, pos, 7.0, 2.0).outputs[0]
    grass = mixc(nt, fmath(nt, 'MULTIPLY', framp(nt, micro, 0.42, 0.68), 0.4), grass, (0.045, 0.14, 0.025))
    dots = nd(nt, 'ShaderNodeTexVoronoi', feature='F1')            # drifts of meadow flowers
    nt.links.new(mapped(nt, pos, (1.0, 1.0, 0.0)).outputs[0], dots.inputs['Vector'])
    dots.inputs['Scale'].default_value = 2.4
    kind = nd(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(dots.outputs['Color'], kind.inputs[0])
    petal = mixc(nt, fmath(nt, 'GREATER_THAN', kind.outputs[0], 0.5), (0.9, 0.72, 0.08), (0.92, 0.9, 0.85))
    drift = fmath(nt, 'MULTIPLY', fmath(nt, 'LESS_THAN', dots.outputs['Distance'], 0.11), framp(nt, patch, 0.52, 0.7))
    grass = mixc(nt, drift, grass, petal)
    grass = mixc(nt, framp(nt, z, 300.0, 800.0), grass, (0.21, 0.25, 0.09))          # thin alpine turf
    plots = nd(nt, 'ShaderNodeTexVoronoi', feature='F1')
    nt.links.new(mapped(nt, pos, (1.0, 1.0, 0.0)).outputs[0], plots.inputs['Vector'])
    plots.inputs['Scale'].default_value = 0.014
    plot = nd(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(plots.outputs['Color'], plot.inputs[0])
    alt = fmath(nt, 'SUBTRACT', z, fmath(nt, 'MULTIPLY', sp.outputs['Y'], 0.035))
    farmed = fmath(nt, 'SUBTRACT', 1.0, framp(nt, alt, 55.0, 100.0))
    swath = fmath(nt, 'FRACT', fmath(nt, 'MULTIPLY', fmath(nt, 'ADD', fmath(nt, 'MULTIPLY', sp.outputs['X'], 0.8),
                                                         fmath(nt, 'MULTIPLY', sp.outputs['Y'], 0.6)), 0.3))
    mown = fmath(nt, 'MULTIPLY', fmath(nt, 'LESS_THAN', plot.outputs[0], 0.34), farmed)
    grass = mixc(nt, fmath(nt, 'MULTIPLY', mown, fmath(nt, 'ADD', 0.35, fmath(nt, 'MULTIPLY', fmath(
        nt, 'LESS_THAN', swath, 0.5), 0.15))), grass, (0.27, 0.39, 0.075))
    lush = fmath(nt, 'MULTIPLY', fmath(nt, 'GREATER_THAN', plot.outputs[0], 0.74), farmed)
    grass = mixc(nt, fmath(nt, 'MULTIPLY', lush, 0.4), grass, (0.04, 0.15, 0.025))
    forest = nd(nt, 'ShaderNodeAttribute', attribute_name='forest').outputs[2]
    col = mixc(nt, forest, grass, (0.035, 0.085, 0.03))
    gravel = nd(nt, 'ShaderNodeAttribute', attribute_name='gravel').outputs[2]
    col = mixc(nt, gravel, col, mixc(nt, fine, (0.20, 0.18, 0.15), (0.36, 0.32, 0.26)))
    strata = noise(nt, mapped(nt, pos, (1.0, 1.0, 6.0)).outputs[0], 0.01, 5.0, 0.6).outputs[0]
    rock = mixc(nt, strata, (0.13, 0.12, 0.11), (0.36, 0.33, 0.29))
    steep = framp(nt, fmath(nt, 'SUBTRACT', 1.0, nz), 0.17, 0.33)
    high = fmath(nt, 'MULTIPLY', framp(nt, fmath(nt, 'ADD', z, fmath(nt, 'MULTIPLY', broad, 300.0)), 950.0, 1350.0), 0.8)
    col = mixc(nt, fmath(nt, 'MAXIMUM', steep, high), col, rock)
    snow_line = fmath(nt, 'ADD', z, fmath(nt, 'MULTIPLY', fmath(nt, 'SUBTRACT', patch, 0.5), 380.0))
    snow = fmath(nt, 'MULTIPLY', framp(nt, snow_line, 1000.0, 1250.0), framp(nt, nz, 0.45, 0.70))
    col = mixc(nt, snow, col, (0.86, 0.90, 0.95))
    nt.links.new(col, bsdf.inputs['Base Color'])
    nt.links.new(mixc(nt, snow, (0.92, 0.92, 0.92), (0.55, 0.55, 0.55)), bsdf.inputs['Roughness'])
    bump = nd(nt, 'ShaderNodeBump')
    bump.inputs['Strength'].default_value = 0.35
    bump.inputs['Distance'].default_value = 1.0
    nt.links.new(fmath(nt, 'ADD', fmath(nt, 'MULTIPLY', strata, 6.0), fmath(nt, 'MULTIPLY', fine, 0.25)),
                 bump.inputs['Height'])
    nt.links.new(bump.outputs[0], bsdf.inputs['Normal'])
    add_haze(nt, bsdf, out)


def mat_water():
    """Running water: the pattern slides along the stream (the mesh's V coordinate) as the frames advance."""
    nt, bsdf, out = _mat('water')
    uv = nd(nt, 'ShaderNodeTexCoord').outputs['UV']
    mp = mapped(nt, uv, (1.0, 1.0, 1.0))
    drv = mp.inputs['Location'].driver_add('default_value', 1)
    drv.driver.expression = 'frame*0.011'
    streaks = noise(nt, mapped(nt, mp.outputs[0], (5.0, 1.3, 1.0)).outputs[0], 3.0, 4.0, 0.6).outputs[0]
    swirl = noise(nt, mapped(nt, mp.outputs[0], (2.0, 2.0, 1.0)).outputs[0], 2.0, 2.0).outputs[0]
    col = mixc(nt, swirl, (0.02, 0.11, 0.13), (0.07, 0.25, 0.25))
    foam = framp(nt, streaks, 0.64, 0.76)
    col = mixc(nt, foam, col, (0.85, 0.92, 0.92))
    nt.links.new(col, bsdf.inputs['Base Color'])
    nt.links.new(mixc(nt, foam, (0.06, 0.06, 0.06), (0.5, 0.5, 0.5)), bsdf.inputs['Roughness'])
    bump = nd(nt, 'ShaderNodeBump')
    bump.inputs['Strength'].default_value = 0.25
    bump.inputs['Distance'].default_value = 0.3
    nt.links.new(streaks, bump.inputs['Height'])
    nt.links.new(bump.outputs[0], bsdf.inputs['Normal'])
    add_haze(nt, bsdf, out)


def mat_vertex_colour(name, rough=0.85, haze=False, leaf_scale=3.0):
    """Colour comes from the mesh's 'Col' attribute (trees: one shade per tree, lighter towards the light)."""
    nt, bsdf, out = _mat(name)
    a = nd(nt, 'ShaderNodeAttribute', attribute_name='Col')
    pos = nd(nt, 'ShaderNodeNewGeometry').outputs['Position']
    leaves = noise(nt, pos, leaf_scale, 3.0, 0.6).outputs[0]
    hsv = nd(nt, 'ShaderNodeHueSaturation')
    nt.links.new(a.outputs[0], hsv.inputs['Color'])
    nt.links.new(fmath(nt, 'ADD', fmath(nt, 'MULTIPLY', leaves, 1.1), 0.45), hsv.inputs['Value'])
    nt.links.new(hsv.outputs[0], bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = rough
    bump = nd(nt, 'ShaderNodeBump')
    bump.inputs['Strength'].default_value = 0.9
    bump.inputs['Distance'].default_value = 0.25
    nt.links.new(leaves, bump.inputs['Height'])
    nt.links.new(bump.outputs[0], bsdf.inputs['Normal'])
    if haze:
        add_haze(nt, bsdf, out)


def make_materials():
    mat_terrain()
    mat_water()
    mat_wood('wood_a', (0.16, 0.075, 0.03), (0.36, 0.19, 0.08))
    mat_wood('wood_b', (0.07, 0.038, 0.02), (0.17, 0.09, 0.045))
    mat_wood('wood_c', (0.14, 0.10, 0.07), (0.30, 0.23, 0.16))
    mat_wood('wood_barn', (0.06, 0.045, 0.035), (0.16, 0.12, 0.09), plank=0.3)
    plain('wood_dark', (0.055, 0.03, 0.018), 0.8)
    plain('wood_light', (0.50, 0.36, 0.20), 0.8)
    plain('wood_fence', (0.24, 0.17, 0.11), 0.9)
    plain('door', (0.11, 0.06, 0.03), 0.7)
    mat_stone('stone', (0.30, 0.28, 0.25), (0.56, 0.52, 0.44), (0.62, 0.59, 0.52))
    mat_stone('stone_bridge', (0.26, 0.25, 0.24), (0.50, 0.48, 0.44), (0.55, 0.54, 0.5), scale=1.8)
    plain('stone_cap', (0.42, 0.41, 0.38), 0.9)
    plain('stone_step', (0.47, 0.45, 0.41), 0.9)
    mat_noisy('plaster', (0.80, 0.77, 0.70), (0.93, 0.91, 0.86), 1.2, 0.9)
    mat_roof('roof', (0.20, 0.19, 0.185), (0.31, 0.30, 0.28), (0.07, 0.07, 0.07), moss=0.35)
    mat_roof('roof_wood', (0.17, 0.13, 0.10), (0.29, 0.23, 0.17), (0.06, 0.045, 0.035), moss=0.25)
    mat_roof('roof_dark', (0.10, 0.11, 0.115), (0.17, 0.18, 0.185), (0.04, 0.04, 0.04))
    mat_cobble('cobble')
    mat_noisy('road', (0.36, 0.32, 0.26), (0.52, 0.47, 0.38), 0.5, 0.95, world=True)
    mat_noisy('soil', (0.10, 0.065, 0.04), (0.18, 0.12, 0.07), 2.0, 0.95)
    mat_noisy('lawn', (0.12, 0.28, 0.05), (0.2, 0.36, 0.07), 0.3, 0.95, world=True)
    nt, bsdf, _ = plain('glass', (0.02, 0.035, 0.06), 0.06)
    bsdf.inputs['Specular IOR Level'].default_value = 1.0
    plain('louvre', (0.03, 0.025, 0.02), 0.7)
    plain('trim', (0.82, 0.80, 0.74), 0.7)
    plain('clock', (0.88, 0.85, 0.72), 0.5)
    plain('gold', (0.9, 0.62, 0.14), 0.25, 1.0)
    plain('shutter_green', (0.03, 0.15, 0.06), 0.6)
    plain('shutter_red', (0.30, 0.035, 0.03), 0.6)
    plain('shutter_brown', (0.10, 0.055, 0.03), 0.7)
    plain('flower_red', (0.75, 0.015, 0.02), 0.6)
    plain('flower_pink', (0.85, 0.16, 0.32), 0.6)
    plain('flower_white', (0.9, 0.88, 0.82), 0.6)
    plain('flower_yellow', (0.9, 0.62, 0.05), 0.6)
    plain('leaf', (0.05, 0.18, 0.03), 0.8)
    plain('veg', (0.10, 0.30, 0.05), 0.8)
    plain('cow_brown', (0.25, 0.13, 0.06), 0.8)
    plain('cow_cream', (0.78, 0.72, 0.6), 0.8)
    mat_vertex_colour('foliage')
    mat_vertex_colour('needles', haze=True, leaf_scale=1.6)
    plain('trunk', (0.09, 0.06, 0.04), 0.9)
    mat_noisy('rock', (0.24, 0.22, 0.19), (0.46, 0.42, 0.36), 1.5, 0.9)


# ------------------------------------------------------------------------------------- mesh builder

class MB:
    """Collects boxes and prisms into one mesh with a material per face."""

    def __init__(self):
        self.v = []
        self.f = []
        self.fm = []
        self.mats = []
        self.mi = {}

    def _m(self, name):
        if name not in self.mi:
            if name not in MATS:
                raise KeyError('no material named ' + name)
            self.mi[name] = len(self.mats)
            self.mats.append(name)
        return self.mi[name]

    def face(self, mat, idx):
        self.f.append(tuple(idx))
        self.fm.append(self._m(mat))

    def hexa(self, mat, p):
        """Eight corners: the bottom four anticlockwise seen from above, then the top four above them."""
        b = len(self.v)
        self.v.extend(tuple(q) for q in p)
        m = self._m(mat)
        for q in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
            self.f.append((b + q[0], b + q[1], b + q[2], b + q[3]))
            self.fm.append(m)

    def box(self, mat, x0, x1, y0, y1, z0, z1):
        self.hexa(mat, ((x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
                        (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)))

    def extrude(self, mat, ring0, ring1):
        """Two matching rings of points joined by side faces and capped."""
        b = len(self.v)
        n = len(ring0)
        self.v.extend(tuple(q) for q in ring0)
        self.v.extend(tuple(q) for q in ring1)
        m = self._m(mat)
        for i in range(n):
            j = (i + 1) % n
            self.f.append((b + i, b + j, b + n + j, b + n + i))
            self.fm.append(m)
        self.f.append(tuple(b + i for i in reversed(range(n))))
        self.fm.append(m)
        self.f.append(tuple(b + n + i for i in range(n)))
        self.fm.append(m)

    def prism_y(self, mat, pts_xz, y0, y1):
        self.extrude(mat, [(x, y0, z) for x, z in pts_xz], [(x, y1, z) for x, z in pts_xz])

    def prism_z(self, mat, pts_xy, z0, z1):
        self.extrude(mat, [(x, y, z0) for x, y in pts_xy], [(x, y, z1) for x, y in pts_xy])

    def cone_z(self, mat, pts_xy, z0, apex):
        b = len(self.v)
        n = len(pts_xy)
        self.v.extend((x, y, z0) for x, y in pts_xy)
        self.v.append(tuple(apex))
        m = self._m(mat)
        for i in range(n):
            self.f.append((b + i, b + (i + 1) % n, b + n))
            self.fm.append(m)
        self.f.append(tuple(b + i for i in reversed(range(n))))
        self.fm.append(m)

    def frustum(self, mat, cx, cy, z0, z1, r0, r1, segs, rot=0.0):
        a = [rot + 2 * math.pi * i / segs for i in range(segs)]
        if r1 <= 1e-6:
            self.cone_z(mat, [(cx + r0 * math.cos(t), cy + r0 * math.sin(t)) for t in a], z0, (cx, cy, z1))
        else:
            self.extrude(mat, [(cx + r0 * math.cos(t), cy + r0 * math.sin(t), z0) for t in a],
                         [(cx + r1 * math.cos(t), cy + r1 * math.sin(t), z1) for t in a])

    def beam(self, mat, p0, p1, w, h):
        """A rectangular bar from p0 to p1: w wide (horizontally), h deep."""
        p0 = Vector(p0)
        p1 = Vector(p1)
        ax = (p1 - p0).normalized()
        side = Vector((0, 0, 1)).cross(ax)
        if side.length < 1e-6:
            side = Vector((1, 0, 0))
        side.normalize()
        up = ax.cross(side)
        s = side * (w / 2)
        u = up * (h / 2)
        self.hexa(mat, (p0 - s - u, p0 + s - u, p1 + s - u, p1 - s - u, p0 - s + u, p0 + s + u, p1 + s + u, p1 - s + u))

    def cyl(self, mat, p0, p1, r, segs=6):
        p0 = Vector(p0)
        p1 = Vector(p1)
        ax = (p1 - p0).normalized()
        e1 = Vector((0, 0, 1)).cross(ax)
        if e1.length < 1e-6:
            e1 = Vector((1, 0, 0))
        e1.normalize()
        e2 = ax.cross(e1)
        ring = [e1 * (r * math.cos(2 * math.pi * i / segs)) + e2 * (r * math.sin(2 * math.pi * i / segs))
                for i in range(segs)]
        self.extrude(mat, [p0 + q for q in ring], [p1 + q for q in ring])

    def blob(self, mat, c, r, rz=None):
        """An octahedron: a flower head or a small bush."""
        rz = r if rz is None else rz
        b = len(self.v)
        x, y, z = c
        self.v.extend(((x + r, y, z), (x, y + r, z), (x - r, y, z), (x, y - r, z), (x, y, z + rz), (x, y, z - rz)))
        m = self._m(mat)
        for q in ((0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4), (1, 0, 5), (2, 1, 5), (3, 2, 5), (0, 3, 5)):
            self.f.append((b + q[0], b + q[1], b + q[2]))
            self.fm.append(m)

    def sphere(self, mat, c, r, segs=10, rings=6):
        b = len(self.v)
        m = self._m(mat)
        self.v.append((c[0], c[1], c[2] - r))
        for j in range(1, rings):
            ph = -math.pi / 2 + math.pi * j / rings
            for i in range(segs):
                th = 2 * math.pi * i / segs
                self.v.append((c[0] + r * math.cos(ph) * math.cos(th), c[1] + r * math.cos(ph) * math.sin(th),
                               c[2] + r * math.sin(ph)))
        self.v.append((c[0], c[1], c[2] + r))
        top = b + 1 + (rings - 1) * segs
        for i in range(segs):
            k = (i + 1) % segs
            self.f.append((b, b + 1 + k, b + 1 + i))
            self.fm.append(m)
            self.f.append((top, top - segs + i, top - segs + k))
            self.fm.append(m)
            for j in range(rings - 2):
                r0 = b + 1 + j * segs
                self.f.append((r0 + i, r0 + k, r0 + segs + k, r0 + segs + i))
                self.fm.append(m)

    def to_object(self, name, coll, loc=(0, 0, 0), rotz=0.0, smooth=False):
        me = bpy.data.meshes.new(name)
        me.from_pydata(self.v, [], self.f)
        for mname in self.mats:
            me.materials.append(MATS[mname])
        me.polygons.foreach_set('material_index', self.fm)
        bm = bmesh.new()
        bm.from_mesh(me)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(me)
        bm.free()
        if smooth:
            me.shade_smooth()
        me.update()
        ob = bpy.data.objects.new(name, me)
        ob.location = loc
        ob.rotation_euler = (0, 0, rotz)
        coll.objects.link(ob)
        return ob


def np_object(name, coll, V, F, mat, smooth=False, colours=None, attrs=None, uv=None):
    """A mesh from numpy arrays: V (n, 3), F (m, 3 or 4)."""
    me = bpy.data.meshes.new(name)
    me.from_pydata(V.tolist(), [], F.tolist())
    me.materials.append(MATS[mat])
    if smooth:
        me.shade_smooth()
    if colours is not None:
        ca = me.color_attributes.new('Col', 'FLOAT_COLOR', 'POINT')
        ca.data.foreach_set('color', np.c_[colours, np.ones(len(colours))].astype(np.float32).ravel())
    for k, arr in (attrs or {}).items():
        at = me.attributes.new(k, 'FLOAT', 'POINT')
        at.data.foreach_set('value', np.asarray(arr, dtype=np.float32).ravel())
    if uv is not None:
        layer = me.uv_layers.new(name='UVMap')
        vi = np.zeros(len(me.loops), dtype=np.int32)
        me.loops.foreach_get('vertex_index', vi)
        layer.data.foreach_set('uv', uv[vi].astype(np.float32).ravel())
    me.update()
    ob = bpy.data.objects.new(name, me)
    coll.objects.link(ob)
    return ob


# ------------------------------------------------------------------------- parts shared by buildings

def facades(a, b):
    """Frames for the four walls of a box 2a wide (x) and 2b deep (y): origin, direction along, outward normal."""
    return {'F': ((0.0, -b), (1.0, 0.0), (0.0, -1.0)), 'B': ((0.0, b), (-1.0, 0.0), (0.0, 1.0)),
            'R': ((a, 0.0), (0.0, 1.0), (1.0, 0.0)), 'L': ((-a, 0.0), (0.0, -1.0), (-1.0, 0.0))}


def fpoint(F, u, n):
    (ox, oy), (tx, ty), (nx, ny) = F
    return ox + tx * u + nx * n, oy + ty * u + ny * n


def fbox(mb, mat, F, u0, u1, z0, z1, n0, n1):
    """A box on a wall: u along the wall, z up, n outward."""
    xa, ya = fpoint(F, u0, n0)
    xb, yb = fpoint(F, u1, n1)
    mb.box(mat, min(xa, xb), max(xa, xb), min(ya, yb), max(ya, yb), z0, z1)


def fprism(mb, mat, F, pts_uz, n0, n1):
    """A polygon drawn on a wall (u, z) and given thickness outward."""
    r0 = [fpoint(F, u, n0) + (z,) for u, z in pts_uz]
    r1 = [fpoint(F, u, n1) + (z,) for u, z in pts_uz]
    mb.extrude(mat, r0, r1)


def window(mb, F, u, z, ww, wh, shutter=None, frame='trim'):
    fbox(mb, 'glass', F, u - ww / 2, u + ww / 2, z, z + wh, -0.02, 0.03)
    fr = 0.07
    fbox(mb, frame, F, u - ww / 2 - fr, u - ww / 2, z - fr, z + wh + fr, 0.0, 0.07)
    fbox(mb, frame, F, u + ww / 2, u + ww / 2 + fr, z - fr, z + wh + fr, 0.0, 0.07)
    fbox(mb, frame, F, u - ww / 2, u + ww / 2, z + wh, z + wh + fr, 0.0, 0.07)
    fbox(mb, frame, F, u - ww / 2 - 0.04, u + ww / 2 + 0.04, z - fr, z, 0.0, 0.11)
    fbox(mb, frame, F, u - 0.02, u + 0.02, z, z + wh, 0.0, 0.05)
    fbox(mb, frame, F, u - ww / 2, u + ww / 2, z + wh * 0.62, z + wh * 0.62 + 0.035, 0.0, 0.05)
    if shutter:
        sw = ww * 0.5
        for s in (-1, 1):
            c = u + s * (ww / 2 + fr + 0.03 + sw / 2)
            fbox(mb, shutter, F, c - sw / 2, c + sw / 2, z - 0.03, z + wh + 0.03, 0.0, 0.045)


def arch_pts(u, z, ww, wh, segs=8):
    """A rectangle with a round head."""
    pts = [(u - ww / 2, z), (u + ww / 2, z)]
    for i in range(segs + 1):
        t = math.pi * i / segs
        pts.append((u + ww / 2 * math.cos(t), z + wh - ww / 2 + ww / 2 * math.sin(t)))
    return pts


def arched(mb, F, u, z, ww, wh, mat='glass', surround='trim'):
    fprism(mb, surround, F, arch_pts(u, z - 0.1, ww + 0.3, wh + 0.25), 0.0, 0.05)
    fprism(mb, mat, F, arch_pts(u, z, ww, wh), 0.0, 0.09)


def flower_row(mb, F, u0, u1, n, z, colours, r):
    """A planter with a strip of leaves and flower heads."""
    fbox(mb, 'wood_dark', F, u0, u1, z - 0.17, z, n - 0.11, n + 0.11)
    fbox(mb, 'leaf', F, u0 + 0.02, u1 - 0.02, z, z + 0.13, n - 0.15, n + 0.15)
    k = max(2, int((u1 - u0) / 0.2))
    for i in range(k):
        u = u0 + (i + 0.5) * (u1 - u0) / k + r.uniform(-0.04, 0.04)
        x, y = fpoint(F, u, n + r.uniform(-0.08, 0.14))
        mb.sphere(r.choice(colours), (x, y, z + r.uniform(0.1, 0.22)), r.uniform(0.09, 0.14), 6, 4)
        if r.random() < 0.5:
            x, y = fpoint(F, u + r.uniform(-0.08, 0.08), n + 0.17)
            mb.sphere(r.choice(colours), (x, y, z - r.uniform(0.0, 0.12)), r.uniform(0.07, 0.11), 6, 4)


def railing(mb, F, u0, u1, n, zf, wood, along=True, n1=None):
    """Balustrade of flat boards with a top and bottom rail. along=True runs along the wall at distance n;
    along=False runs outward from n to n1 at position u0."""
    if along:
        fbox(mb, 'wood_dark', F, u0, u1, zf + 0.93, zf + 1.0, n - 0.05, n + 0.05)
        fbox(mb, 'wood_dark', F, u0, u1, zf + 0.10, zf + 0.17, n - 0.035, n + 0.035)
        k = max(1, int((u1 - u0) / 0.165))
        for i in range(k):
            c = u0 + (i + 0.5) * (u1 - u0) / k
            fbox(mb, wood, F, c - 0.058, c + 0.058, zf + 0.17, zf + 0.93, n - 0.016, n + 0.016)
    else:
        fbox(mb, 'wood_dark', F, u0 - 0.05, u0 + 0.05, zf + 0.93, zf + 1.0, n, n1)
        fbox(mb, 'wood_dark', F, u0 - 0.035, u0 + 0.035, zf + 0.10, zf + 0.17, n, n1)
        k = max(1, int((n1 - n) / 0.165))
        for i in range(k):
            c = n + (i + 0.5) * (n1 - n) / k
            fbox(mb, wood, F, u0 - 0.016, u0 + 0.016, zf + 0.17, zf + 0.93, c - 0.058, c + 0.058)


def balcony(mb, F, u0, u1, zf, depth, wood, colours, r):
    fbox(mb, 'wood_dark', F, u0, u1, zf - 0.10, zf, 0.0, depth)
    k = max(2, int((u1 - u0) / 1.5) + 1)
    for i in range(k):                                           # the joists it stands on
        c = u0 + 0.2 + i * (u1 - u0 - 0.4) / (k - 1)
        fbox(mb, 'wood_dark', F, c - 0.07, c + 0.07, zf - 0.30, zf - 0.10, 0.0, depth - 0.05)
    railing(mb, F, u0, u1, depth - 0.06, zf, wood)
    railing(mb, F, u0 + 0.06, 0, 0.0, zf, wood, along=False, n1=depth)
    railing(mb, F, u1 - 0.06, 0, 0.0, zf, wood, along=False, n1=depth)
    k = max(2, int((u1 - u0) / 2.8) + 1)
    for i in range(k):
        c = u0 + 0.06 + i * (u1 - u0 - 0.12) / (k - 1)
        fbox(mb, 'wood_dark', F, c - 0.06, c + 0.06, zf, zf + 1.02, depth - 0.12, depth)
    if colours:
        for i in range(k - 1):
            a = u0 + 0.06 + i * (u1 - u0 - 0.12) / (k - 1) + 0.25
            b = u0 + 0.06 + (i + 1) * (u1 - u0 - 0.12) / (k - 1) - 0.25
            flower_row(mb, F, a, b, depth + 0.08, zf + 0.9, colours, r)


def gable_roof(mb, mat, a, y0, y1, zt, pitch, oe, og, t=0.16, timber=True):
    """Two roof slopes over walls 2a wide whose tops are at zt; ridge along Y. Returns the ridge height."""
    tp = math.tan(pitch)
    zr = zt + a * tp + 0.28
    xe = a + oe
    for s in (-1, 1):
        ze = zr - xe * tp
        mb.prism_y(mat, [(0, zr), (s * xe, ze), (s * xe, ze - t), (0, zr - t)], y0 - og, y1 + og)
        if timber:
            xi = xe - 0.05
            zi = zr - t - xi * tp
            mb.prism_y('wood_dark', [(0, zr - t), (s * xi, zi), (s * xi, zi - 0.09), (0, zr - t - 0.09)],
                       y0 - og + 0.05, y1 + og - 0.05)
            for yb in (y0 - og - 0.05, y1 + og - 0.01):          # barge boards
                mb.prism_y('wood_dark', [(0, zr + 0.03), (s * (xe + 0.03), ze + 0.03 - 0.03 * tp),
                                         (s * (xe + 0.03), ze - t - 0.17), (0, zr - t - 0.17)], yb, yb + 0.06)
    mb.box('roof_dark', -0.15, 0.15, y0 - og, y1 + og, zr - 0.03, zr + 0.06)
    if timber:
        for xk in (0.0, -a * 0.5, a * 0.5, -a, a):               # purlins, showing under the overhang
            ztop = zr - t - 0.09 - abs(xk) * tp
            mb.box('wood_dark', xk - 0.11, xk + 0.11, y0 - og + 0.15, y1 + og - 0.15, ztop - 0.24, ztop)
    return zr


def firewood(mb, F, u0, u1, r):
    """Split logs stacked against a wall, ends outward."""
    rad = 0.085
    rows = r.randint(6, 9)
    cols = int((u1 - u0) / (2 * rad))
    for j in range(rows):
        for i in range(cols):
            u = u0 + rad + i * 2 * rad + (rad if j % 2 else 0.0)
            if u > u1:
                continue
            x0, y0 = fpoint(F, u, 0.02)
            x1, y1 = fpoint(F, u, 0.42 + r.uniform(-0.04, 0.04))
            z = 0.02 + rad + j * rad * 1.78
            mb.cyl('wood_light', (x0, y0, z), (x1, y1, z), rad * r.uniform(0.85, 1.0), 6)


def build_chalet(mb, P, r):
    """A chalet in its own frame: floor at z = 0, front wall on -Y, ridge along Y. A stone ground storey
    carries one or two timber storeys; the stone carries on down to P['drop'] below the floor so that the
    house stands in the slope."""
    a, b = P['w'] / 2, P['d'] / 2
    barn = P['kind'] == 'barn'
    bh = 0.7 if barn else 2.55
    sh = 3.3 if barn else 2.5
    n = P['n']
    zt = bh + n * sh
    wood = P['wood']
    e = 0.14
    if barn or P['ground'] == 'stone':
        mb.box('stone', -a - e, a + e, -b - e, b + e, -P['drop'], bh)
    else:
        mb.box('stone', -a - e - 0.06, a + e + 0.06, -b - e - 0.06, b + e + 0.06, -P['drop'], 0.32)
        mb.box('plaster', -a - e, a + e, -b - e, b + e, 0.32, bh)
    mb.box(wood, -a, a, -b, b, bh, zt)
    zg = zt + a * math.tan(P['pitch'])
    mb.prism_y(wood, [(-a, zt), (a, zt), (0, zg)], -b, b)
    mb.box('wood_dark', -a - 0.06, a + 0.06, -b - 0.06, b + 0.06, bh, bh + 0.16)
    for k in range(1, n + 1):
        zz = bh + k * sh
        mb.box('wood_dark', -a - 0.04, a + 0.04, -b - 0.04, b + 0.04, zz - 0.08, zz + 0.08)
    for sx in (-1, 1):
        for sy in (-1, 1):
            mb.box('wood_dark', sx * a - 0.09, sx * a + 0.09, sy * b - 0.09, sy * b + 0.09, bh, zt)
    gable_roof(mb, P['roof'], a, -b, b, zt, P['pitch'], P['oe'], P['og'])
    F = facades(a, b)
    G = facades(a + e, b + e)
    if barn:
        fbox(mb, 'door', F['F'], -1.3, 1.3, bh + 0.05, bh + 2.6, 0.0, 0.05)
        fbox(mb, 'wood_dark', F['F'], -1.45, 1.45, bh + 2.6, bh + 2.75, 0.0, 0.08)
        fbox(mb, 'wood_dark', F['F'], -0.03, 0.03, bh + 0.05, bh + 2.6, 0.05, 0.07)
        fbox(mb, 'stone_step', G['F'], -1.6, 1.6, -P['drop'], bh, 0.0, 1.2)       # the ramp to the door
        if zg - zt > 1.4:
            fbox(mb, 'door', F['F'], -0.45, 0.45, zt + 0.2, zt + 1.1, 0.0, 0.05)
        if P['firewood']:
            firewood(mb, G['R'], -b + 0.5, b - 0.5, r)
        return
    sh_mat = P['shutter']
    # ground storey: the door, with a step down to the terrace, and small windows
    du = P['door_u']
    fbox(mb, 'door', G['F'], du - 0.55, du + 0.55, 0.02, 2.05, 0.0, 0.05)
    fbox(mb, 'trim', G['F'], du - 0.68, du - 0.55, 0.0, 2.18, 0.0, 0.07)
    fbox(mb, 'trim', G['F'], du + 0.55, du + 0.68, 0.0, 2.18, 0.0, 0.07)
    fbox(mb, 'trim', G['F'], du - 0.68, du + 0.68, 2.05, 2.18, 0.0, 0.07)
    fbox(mb, 'stone_step', G['F'], du - 0.9, du + 0.9, -0.4, 0.0, 0.0, 0.55)
    for u in (-a * 0.6, a * 0.6):
        if abs(u - du) > 1.5:
            window(mb, G['F'], u, 1.0, 0.8, 0.95, sh_mat)
    for key in ('L', 'R'):
        for u in (-b * 0.45, b * 0.45):
            window(mb, G[key], u, 1.15, 0.7, 0.8, None)
    # timber storeys
    nf = 3 if P['w'] < 10.5 else 4
    us = np.linspace(-a + 1.5, a - 1.5, nf)
    for k in range(n):
        zf = bh + k * sh
        bal = P['balconies'] > k
        for i, u in enumerate(us):
            if bal and i == nf // 2:
                window(mb, F['F'], u, zf + 0.1, 0.9, 1.95, None)            # the balcony door
            else:
                window(mb, F['F'], u, zf + 0.95, 0.95, 1.15, sh_mat)
                if not bal and P['flowers'] and r.random() < 0.8:
                    flower_row(mb, F['F'], u - 0.5, u + 0.5, 0.2, zf + 0.9, P['flowers'], r)
        ns = 2 if P['d'] < 9.6 else 3
        for key in ('L', 'R'):
            for u in np.linspace(-b + 1.7, b - 1.7, ns):
                window(mb, F[key], u, zf + 0.95, 0.9, 1.1, sh_mat)
        for u in (-a * 0.45, a * 0.45):
            window(mb, F['B'], u, zf + 0.95, 0.9, 1.1, sh_mat)
    if zg - zt > 1.75:
        for key in ('F', 'B'):
            window(mb, F[key], 0.0, zt + 0.4, 0.75, 0.85, sh_mat)
    # balconies across the front; the upper one is narrower
    for k in range(P['balconies']):
        zf = bh + k * sh
        half = a + 0.25 if k == 0 else a * 0.7
        balcony(mb, F['F'], -half, half, zf, 1.25, wood, P['flowers'], r)
    if P['side_balcony']:
        balcony(mb, F['R'], -b, b * 0.35, bh, 1.1, wood, None, r)
    # chimney
    cx = a * 0.36 * P['chimney_side']
    cy = b * 0.2
    zc = zt + (a - abs(cx)) * math.tan(P['pitch'])
    mb.box('plaster', cx - 0.36, cx + 0.36, cy - 0.36, cy + 0.36, zc - 0.5, zc + 1.25)
    mb.box('stone_cap', cx - 0.46, cx + 0.46, cy - 0.46, cy + 0.46, zc + 1.25, zc + 1.34)
    if P['firewood']:
        firewood(mb, G['L'], -b + 0.6, b * 0.3, r)


def build_church(mb, drop, small, r):
    """A church in its own frame: floor at z = 0, door and tower at -Y, nave along Y, apse at +Y.
    small=True gives a wayside chapel with a bell turret on the ridge in place of the tower."""
    if small:
        nw, nl, wh, pitch = 5.0, 7.6, 3.3, math.radians(52)
    else:
        nw, nl, wh, pitch = 9.0, 19.0, 6.6, math.radians(50)
    a, b = nw / 2, nl / 2
    mb.box('stone', -a - 0.15, a + 0.15, -b - 0.15, b + 0.15, -drop, 0.5)
    mb.box('plaster', -a, a, -b, b, 0.5, wh)
    zg = wh + a * math.tan(pitch)
    mb.prism_y('plaster', [(-a, wh), (a, wh), (0, zg)], -b, b)
    zr = gable_roof(mb, 'roof', a, -b, b, wh, pitch, 0.45, 0.3, t=0.14, timber=False)
    mb.box('trim', -a - 0.12, a + 0.12, -b - 0.12, b + 0.12, wh - 0.2, wh)
    F = facades(a, b)
    # the apse, a half octagon with a half-cone roof
    ra = a * 0.82
    ring = [(ra * math.cos(math.pi * i / 4), b + ra * math.sin(math.pi * i / 4)) for i in range(5)]
    mb.prism_z('stone', [(x * 1.04, b + (y - b) * 1.04) for x, y in ring], -drop, 0.5)
    mb.prism_z('plaster', ring, 0.5, wh - 0.5)
    mb.cone_z('roof', [(x * 1.12, b + (y - b) * 1.12) for x, y in ring], wh - 0.5, (0.0, b, wh + ra * 0.9))
    nwin = 1 if small else 4
    for key in ('L', 'R'):
        for u in (np.linspace(-b + 3.6, b - 2.4, nwin) if nwin > 1 else [0.0]):
            arched(mb, F[key], u, 1.5 if small else 2.2, 0.7 if small else 1.0, 1.5 if small else 3.2)
    if small:
        arched(mb, F['F'], 0.0, 0.5, 1.1, 2.2, 'door')
        fbox(mb, 'stone_step', F['F'], -1.0, 1.0, -drop, 0.5, 0.0, 0.7)
        cy = -b + 1.4
        mb.box('plaster', -0.6, 0.6, cy - 0.6, cy + 0.6, zr - 0.6, zr + 1.3)
        for key, Fk in facades(0.6, 0.6).items():
            Fk = ((Fk[0][0], Fk[0][1] + cy), Fk[1], Fk[2])
            arched(mb, Fk, 0.0, zr + 0.25, 0.45, 0.8, 'louvre')
        mb.frustum('roof_dark', 0.0, cy, zr + 1.3, zr + 1.55, 1.15, 0.8, 4, math.pi / 4)
        mb.frustum('roof_dark', 0.0, cy, zr + 1.5, zr + 3.9, 0.82, 0.0, 8, math.pi / 8)
        top = zr + 3.9
        mb.box('gold', -0.03, 0.03, cy - 0.03, cy + 0.03, top - 0.1, top + 0.7)
        mb.box('gold', -0.2, 0.2, cy - 0.03, cy + 0.03, top + 0.38, top + 0.44)
        return
    # the tower stands across the front wall
    tw, th = 4.7, 17.5
    ty0, ty1 = -b - tw + 1.2, -b + 1.2
    cy = (ty0 + ty1) / 2
    mb.box('stone', -tw / 2 - 0.15, tw / 2 + 0.15, ty0 - 0.15, ty1 + 0.15, -drop, 0.6)
    mb.box('plaster', -tw / 2, tw / 2, ty0, ty1, 0.6, th)
    mb.box('trim', -tw / 2 - 0.22, tw / 2 + 0.22, ty0 - 0.22, ty1 + 0.22, th, th + 0.3)
    mb.box('trim', -tw / 2 - 0.08, tw / 2 + 0.08, ty0 - 0.08, ty1 + 0.08, th - 5.2, th - 5.0)
    TF = {k: ((Fk[0][0], Fk[0][1] + cy), Fk[1], Fk[2]) for k, Fk in facades(tw / 2, tw / 2).items()}
    for key in 'FBLR':
        arched(mb, TF[key], 0.0, th - 4.3, 1.2, 2.9, 'louvre')
        for j in range(5):                                       # louvre slats
            fbox(mb, 'wood_dark', TF[key], -0.6, 0.6, th - 4.1 + j * 0.42, th - 4.02 + j * 0.42, 0.09, 0.13)
    for key in 'FLR':                                            # clock faces
        cz = th - 6.6
        ring16 = [(1.02 * math.cos(2 * math.pi * i / 20), cz + 1.02 * math.sin(2 * math.pi * i / 20)) for i in range(20)]
        fprism(mb, 'wood_dark', TF[key], ring16, 0.0, 0.04)
        face = [(0.88 * math.cos(2 * math.pi * i / 20), cz + 0.88 * math.sin(2 * math.pi * i / 20)) for i in range(20)]
        fprism(mb, 'clock', TF[key], face, 0.0, 0.07)
        fbox(mb, 'wood_dark', TF[key], -0.03, 0.03, cz, cz + 0.7, 0.07, 0.09)
        fbox(mb, 'wood_dark', TF[key], 0.0, 0.5, cz - 0.03, cz + 0.03, 0.07, 0.09)
    for z in (5.0, 8.6):
        arched(mb, TF['F'], 0.0, z, 0.55, 1.3)
    arched(mb, TF['F'], 0.0, 0.6, 1.7, 3.0, 'door')
    fbox(mb, 'stone_step', TF['F'], -1.6, 1.6, -drop, 0.6, 0.0, 0.5)
    fbox(mb, 'stone_step', TF['F'], -2.0, 2.0, -drop, 0.3, 0.5, 1.0)
    base = th + 0.3
    mb.frustum('roof_dark', 0.0, cy, base, base + 2.0, (tw / 2 + 0.3) * math.sqrt(2), 2.0, 4, math.pi / 4)
    mb.frustum('roof_dark', 0.0, cy, base + 1.7, base + 12.5, 2.05, 0.0, 8, math.pi / 8)
    top = base + 12.5
    mb.sphere('gold', (0.0, cy, top + 0.05), 0.3)
    mb.box('gold', -0.04, 0.04, cy - 0.04, cy + 0.04, top, top + 1.5)
    mb.box('gold', -0.4, 0.4, cy - 0.04, cy + 0.04, top + 0.95, top + 1.03)


def build_platform(T, cx, cy, ang, level, hu, hv, surface, sides='FBLR', parapet=0.0, stairs=(), fence=False,
                   thick=0.45):
    """A levelled terrace seen from its own frame (top at z = 0). Where the ground outside is lower, a stone
    retaining wall is built down to it; `stairs` are flights of steps (side, position, width) down to the
    ground. Returns the mesh builder."""
    mb = MB()
    mb.box(surface, -hu, hu, -hv, hv, -0.3, 0.0)
    ca, sa = math.cos(ang), math.sin(ang)

    def ground(F, u, n):
        x, y = fpoint(F, u, n)
        return T.hf(cx + x * ca - y * sa, cy + x * sa + y * ca) - level

    halves = {'F': hu, 'B': hu, 'L': hv, 'R': hv}
    FR = facades(hu, hv)
    for key in sides:
        F = FR[key]
        half = halves[key]
        gaps = [(u, wd) for k, u, wd in stairs if k == key]
        npc = max(1, int(round((2 * half + 2 * thick) / 1.5)))
        edges = np.linspace(-half - thick, half + thick, npc + 1)
        walled = []
        for i in range(npc):
            u0, u1 = edges[i], edges[i + 1]
            hs = [ground(F, uu, nn) for uu in (u0, (u0 + u1) / 2, u1) for nn in (thick + 0.15, thick + 0.8)]
            if -min(hs) < 0.22:
                continue
            in_gap = any(abs((u0 + u1) / 2 - g) < wd / 2 + 0.3 for g, wd in gaps)
            top = 0.0 if in_gap else (parapet if (-min(hs) > 0.7 and parapet > 0) else 0.07)
            fbox(mb, 'stone', F, u0, u1, min(hs) - 0.7, top, 0.0, thick)
            if top > 0.3:
                fbox(mb, 'stone_cap', F, u0, u1, top, top + 0.07, -0.04, thick + 0.04)
            if not in_gap:
                walled.append((u0, u1, top))
        if fence:
            k = max(1, int(round(2 * half / 1.9)))
            pts = np.linspace(-half, half, k + 1)
            for i, u in enumerate(pts):
                if any(abs(u - g) < wd / 2 + 0.15 for g, wd in gaps):
                    continue
                fbox(mb, 'wood_fence', F, u - 0.05, u + 0.05, -0.1, 1.0, 0.12, 0.22)
                if i < k and not any(abs((u + pts[i + 1]) / 2 - g) < wd / 2 + 0.9 for g, wd in gaps):
                    for z in (0.45, 0.85):
                        fbox(mb, 'wood_fence', F, u, pts[i + 1], z, z + 0.09, 0.15, 0.19)
        for g, wd in gaps:
            for i in range(60):
                ztop = -(i + 1) * 0.17
                n0 = thick + i * 0.30
                hg = min(ground(F, g, n0 + 0.15), ground(F, g - wd / 2, n0 + 0.15), ground(F, g + wd / 2, n0 + 0.15))
                if ztop <= hg + 0.03:
                    break
                fbox(mb, 'stone_step', F, g - wd / 2, g + wd / 2, hg - 0.7, ztop, n0, n0 + 0.30)
    return mb


# ------------------------------------------------------------------------------------------- layout

SQUARE = dict(x=0.0, y=0.0, hu=17.0, hv=13.0)
YARD = dict(x=4.0, y=34.5, hu=12.0, hv=15.5)
CHAPEL = dict(x=-153.0, y=80.0, face=-55.0)

LOWER_SQUARE = dict(x=40.0, y=-48.5, hu=8.0, hv=5.0)

# name, x, y, the way the front faces (degrees, 0 = east, -90 = south), width, depth, timber storeys
HOUSES = [
    ('W1', -22.8, -7.0, 0, 11, 10, 2), ('W2', -22.8, 7.6, 0, 10, 10, 2), ('S1', -4, -24, -90, 14, 11, 2),
    ('SE1', 25, -27.5, -75, 10, 9, 1), ('E1', 29, -7, 0, 10, 9, 1), ('E2', 29.5, 9.5, -10, 9, 9, 2),
    ('E3', 61, -6, -45, 10, 9, 2), ('E4', 38.5, -25, -90, 9, 8.5, 1),
    ('U1', -40, 13, -80, 10, 9, 2), ('U2', -58, -19, -90, 11, 10, 2), ('U3', -66, 9, -85, 9.5, 9, 1),
    ('U4', -86, -25, -100, 12, 10, 2), ('U5', -92, 11, -90, 10, 9, 2), ('U6', -118, -19, -80, 10, 9.5, 1),
    ('U7', -114, 23, -95, 11, 10, 2),
    ('N1', -31, 26, -60, 10, 9, 2), ('N2', -44, 65, -70, 11, 10, 2), ('N3', -62, 40, -80, 10, 9, 1),
    ('N4', -90, 77, -75, 12, 10, 2), ('N5', -100, 42, -90, 10, 9, 2),
    ('P1', 29, 40, 0, 10, 9, 2), ('P2', 53, 26, -20, 9.5, 9, 1), ('P3', 57, 57, -30, 10, 9, 2),
    ('P4', 22, 65, -90, 11, 9, 1),
    ('M1', -5, -52, -80, 10, 9, 2), ('M2', 31, -63, -90, 10, 9, 1), ('M3', -25, -62, -100, 11, 10, 2),
    ('M4', 31, -119, -90, 10, 9, 2), ('M5', 0, -123, -95, 11, 10, 1),
    ('F1', -84, -105, -90, 10, 9, 2), ('F2', -113, -121, -80, 9, 9, 1),
    ('G1', 108, -48, 180, 10, 9, 2), ('G2', 125, -8, -150, 11, 10, 2), ('G3', 135, 34, 180, 10, 9, 1),
    ('G4', 145, 78, -160, 10, 9, 2), ('G5', 106, -88, 170, 9, 9, 1),
]
BARNS = [('B1', -141, -5, -90, 7, 8), ('B2', -68, 85, -70, 7, 8), ('B3', -2, -151, -90, 7, 8),
         ('B4', -70, -141, -100, 7, 8), ('B5', 147, 118, 180, 7, 8), ('B6', -150, 30, -80, 6.5, 7.5)]
FORCED_FLOOR = {'W1', 'W2'}             # these two open straight onto the square
GARDENS = ['U2', 'N3', 'M1', 'G2', 'F1', 'P4']


def house_specs():
    woods = ['wood_a', 'wood_b', 'wood_c', 'wood_a', 'wood_b']
    shutters = ['shutter_green', 'shutter_red', 'shutter_brown', None, 'shutter_green']
    palettes = [['flower_red'], ['flower_red', 'flower_pink'], ['flower_red', 'flower_white'],
                ['flower_pink', 'flower_white'], ['flower_red', 'flower_yellow'], ['flower_red']]
    specs = []
    for i, (name, x, y, face, w, d, n) in enumerate(HOUSES):
        r = random.Random(SEED * 1000 + i)
        specs.append(dict(name=name, kind='chalet', x=x, y=y, face=face, w=float(w), d=float(d), n=n,
                          wood=woods[r.randrange(len(woods))], shutter=shutters[r.randrange(len(shutters))],
                          ground='stone' if r.random() < 0.55 else 'plaster',
                          roof='roof' if r.random() < 0.7 else 'roof_wood',
                          pitch=math.radians(r.uniform(21, 26)), oe=r.uniform(1.2, 1.5), og=r.uniform(1.3, 1.7),
                          balconies=n if r.random() < 0.8 else max(1, n - 1), side_balcony=r.random() < 0.3,
                          flowers=palettes[r.randrange(len(palettes))], door_u=r.choice([0.0, -1.6, 1.6]),
                          chimney_side=r.choice([-1, 1]), firewood=r.random() < 0.45, terrace=True,
                          fenced=r.random() < 0.6, garden=name in GARDENS, rand=r))
    for i, (name, x, y, face, w, d) in enumerate(BARNS):
        r = random.Random(SEED * 2000 + i)
        specs.append(dict(name=name, kind='barn', x=x, y=y, face=face, w=float(w), d=float(d), n=1,
                          wood='wood_barn', roof='roof_wood', ground='stone', pitch=math.radians(r.uniform(24, 29)),
                          oe=0.8, og=0.9, firewood=r.random() < 0.6, terrace=False, garden=False, rand=r))
    for P in specs:
        P['rot'] = math.radians(P['face'] + 90.0)        # object rotation that turns local -Y to the facing
    return specs


def local_to_world(P, u, v):
    c, s = math.cos(P['rot']), math.sin(P['rot'])
    return P['x'] + u * c - v * s, P['y'] + u * s + v * c


def bridge_ends(y, length):
    """The two ends of a bridge square across the main stream at y."""
    tx, ty = stream_dir(y)
    cx = float(stream_x(y))
    px, py = ty, -tx                         # across the stream, pointing east
    return (cx - px * length / 2, y - py * length / 2), (cx + px * length / 2, y + py * length / 2)


B1W, B1E = bridge_ends(-40.0, 23.0)
B2W, B2E = bridge_ends(-140.0, 23.0)
BROOK = [(-238, -96), (-180, -88), (-120, -80), (-60, -78), (-10, -86), (25, -95), (float(stream_x(-101.0)) - 2, -101)]
TB1 = ((19.4, -98.3), (18.6, -89.3))          # timber bridges over the brook: (south end, north end)
TB2 = ((-100.4, -83.0), (-100.0, -76.0))

# name: (points, half width, fence side or None)
ROADS = {
    'valley_south': ([(float(stream_x(y)) - 32, y) for y in range(-900, -250, 50)]
                     + [(17, -236), (21, -170), (20.5, -125), TB1[0]], 2.0, None),
    'valley_village': ([TB1[1], (17, -75), (14, -60), (11.5, -32), (9.5, -15), (8, -11)], 2.0, 'both'),
    'north_west': ([(-9, 11), (-11, 15), (-16, 24), (-30, 40), (-52, 55), (-78, 62), (-105, 60), (-130, 48)], 1.8,
                   'both'),
    'upper_lane': ([(-15, 0.5), (-19, 0.5), (-30, 1), (-48, -4), (-70, -10), (-95, -8), (-120, 0), (-135, 25),
                    (-130, 48)], 1.5, 'left'),
    'chapel': ([(-130, 48), (-142, 62), (-149.5, 72.5)], 1.0, None),
    'bridge_road': ([(12.5, -41), (30, -42.5), (48, -39.5), B1W], 1.8, 'both'),
    'east_link': ([B1E, (87, -44.5), (91, -43)], 1.8, None),
    'east_road': ([(88, -110), (86, -70), (91, -43), (100, -15), (112, 15), (122, 50), (128, 100), (126, 160),
                   (124, 236)] + [(float(stream_x(y)) + 27, y) for y in range(280, 800, 50)], 1.8, 'left'),
    'bridge2_west': ([(21, -141.5), (28, -141), B2W], 1.8, None),
    'bridge2_east': ([B2E, (72, -137), (88, -110)], 1.8, None),
    'lower_lane': ([(22.5, 1.5), (36, 2), (47.5, -10), (51, -28), (48, -39.5)], 1.3, None),
    'east_lane': ([(36, 2), (40, 22), (42, 46), (36, 66)], 1.3, None),
    'church_walk': ([(4, 12), (4, 17.5)], 1.6, None),
    'footpath': ([(-95, -8), (-98, -45), TB2[1]], 1.0, None),
    'footpath_south': ([TB2[0], (-97, -105), (-82, -126)], 1.0, None),
}


# -------------------------------------------------------------------------------------- scene set-up

def collection(name):
    c = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(c)
    return c


def reset_scene():
    for ob in list(bpy.data.objects):
        bpy.data.objects.remove(ob, do_unlink=True)
    for coll in (bpy.data.meshes, bpy.data.materials, bpy.data.lights, bpy.data.cameras):
        for item in list(coll):
            coll.remove(item)
    for c in list(bpy.data.collections):
        bpy.data.collections.remove(c)


SUN_AZ = math.radians(-44.0)      # where the sun stands: south-east
SUN_EL = math.radians(41.0)


def make_world_and_sun(coll):
    sc = bpy.context.scene
    world = bpy.data.worlds.new('Sky') if not bpy.data.worlds else bpy.data.worlds[0]
    sc.world = world
    if world.node_tree is None or len(world.node_tree.nodes) == 0:
        world.use_nodes = True
    nt = world.node_tree
    nt.nodes.clear()
    out = nd(nt, 'ShaderNodeOutputWorld')
    bg = nd(nt, 'ShaderNodeBackground')
    sky = nd(nt, 'ShaderNodeTexSky')
    for kind in ('MULTIPLE_SCATTERING', 'NISHITA', 'HOSEK_WILKIE'):
        try:
            sky.sky_type = kind
            break
        except TypeError:
            continue
    sun_dir = Vector((math.cos(SUN_EL) * math.cos(SUN_AZ), math.cos(SUN_EL) * math.sin(SUN_AZ), math.sin(SUN_EL)))
    if hasattr(sky, 'sun_disc'):
        sky.sun_disc = False
        sky.sun_elevation = SUN_EL
        sky.sun_rotation = math.atan2(sun_dir.x, sun_dir.y)
    # fair-weather clouds painted on the sky: noise on a plane far overhead, thinning to the horizon
    view = nd(nt, 'ShaderNodeTexCoord').outputs['Generated']
    norm = nd(nt, 'ShaderNodeVectorMath', operation='NORMALIZE')
    nt.links.new(view, norm.inputs[0])
    sp = nd(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(norm.outputs[0], sp.inputs[0])
    zz = fmath(nt, 'ADD', fmath(nt, 'MAXIMUM', sp.outputs['Z'], 0.0), 0.12)
    plane = nd(nt, 'ShaderNodeCombineXYZ')
    nt.links.new(fmath(nt, 'DIVIDE', sp.outputs['X'], zz), plane.inputs['X'])
    nt.links.new(fmath(nt, 'DIVIDE', sp.outputs['Y'], zz), plane.inputs['Y'])
    drift = mapped(nt, plane.outputs[0])
    drv = drift.inputs['Location'].driver_add('default_value', 0)
    drv.driver.expression = 'frame*0.0006'
    puffs = noise(nt, drift.outputs[0], 1.1, 6.0, 0.55).outputs[0]
    cover = fmath(nt, 'MULTIPLY', framp(nt, puffs, 0.56, 0.72), framp(nt, sp.outputs['Z'], 0.03, 0.22))
    body = framp(nt, puffs, 0.60, 0.95)
    cloud = mixc(nt, body, (0.62, 0.66, 0.74), (1.0, 1.0, 1.0))
    scale = nd(nt, 'ShaderNodeVectorMath', operation='SCALE')
    nt.links.new(cloud, scale.inputs[0])
    scale.inputs['Scale'].default_value = CLOUD_BRIGHT
    shown = None
    for sat, val, strength in ((1.7, 0.85, SKY_STRENGTH), (0.7, 1.0, SKY_STRENGTH)):
        tint = nd(nt, 'ShaderNodeHueSaturation')
        tint.inputs['Saturation'].default_value = sat
        tint.inputs['Value'].default_value = val
        nt.links.new(sky.outputs[0], tint.inputs['Color'])
        col = mixc(nt, fmath(nt, 'MULTIPLY', cover, 0.92), tint.outputs[0], scale.outputs[0])
        if shown is None:
            shown = bg
        else:
            bg = nd(nt, 'ShaderNodeBackground')
        nt.links.new(col, bg.inputs['Color'])
        bg.inputs['Strength'].default_value = strength
    pick = nd(nt, 'ShaderNodeMixShader')
    nt.links.new(nd(nt, 'ShaderNodeLightPath').outputs['Is Camera Ray'], pick.inputs[0])
    nt.links.new(bg.outputs[0], pick.inputs[1])
    nt.links.new(shown.outputs[0], pick.inputs[2])
    nt.links.new(pick.outputs[0], out.inputs['Surface'])

    light = bpy.data.lights.new('Sun', 'SUN')
    light.energy = SUN_ENERGY
    light.color = (1.0, 0.93, 0.82)
    light.angle = math.radians(1.2)
    ob = bpy.data.objects.new('Sun', light)
    ob.location = (0, 0, 400)
    ob.rotation_euler = sun_dir.to_track_quat('Z', 'Y').to_euler()
    coll.objects.link(ob)


SKY_STRENGTH = 0.35
SUN_ENERGY = 5.5
CLOUD_BRIGHT = 22.0

FPS = 24
SECONDS = 20
# time (s), where the drone is, what it looks at
FLIGHT = [
    (0.0, (150, -950, 400), (40, 900, 190)),
    (5.0, (120, -650, 270), (30, 700, 150)),
    (10.0, (60, -390, 160), (10, 400, 78)),
    (15.0, (-40, -215, 82), (8, 150, 42)),
    (20.0, (-78, -128, 46), (14, 60, 34)),
]


def make_camera(coll):
    sc = bpy.context.scene
    cam = bpy.data.cameras.new('Drone')
    cam.lens = 26.0
    cam.sensor_width = 36.0
    cam.clip_start = 3.0
    cam.clip_end = 20000.0
    ob = bpy.data.objects.new('Drone', cam)
    coll.objects.link(ob)
    aim = bpy.data.objects.new('DroneAim', None)
    aim.empty_display_size = 4.0
    coll.objects.link(aim)
    con = ob.constraints.new('TRACK_TO')
    con.target = aim
    con.track_axis = 'TRACK_NEGATIVE_Z'
    con.up_axis = 'UP_Y'
    sc.camera = ob
    sc.render.fps = FPS
    sc.frame_start = 1
    sc.frame_end = FPS * SECONDS
    times = np.array([k[0] for k in FLIGHT])
    pos = np.array([k[1] for k in FLIGHT], dtype=np.float64)
    tgt = np.array([k[2] for k in FLIGHT], dtype=np.float64)

    def spline(P, t):
        k = int(np.clip(np.searchsorted(times, t, side='right') - 1, 0, len(times) - 2))
        u = (t - times[k]) / (times[k + 1] - times[k])
        p1, p2 = P[k], P[k + 1]
        p0 = P[k - 1] if k > 0 else 2 * p1 - p2
        p3 = P[k + 2] if k + 2 < len(P) else 2 * p2 - p1
        return 0.5 * (2 * p1 + (p2 - p0) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u * u
                      + (3 * p1 - p0 - 3 * p2 + p3) * u ** 3)

    for f in range(sc.frame_start, sc.frame_end + 1):
        t = (f - 1) / (sc.frame_end - 1) * SECONDS
        ob.location = spline(pos, t)
        aim.location = spline(tgt, t)
        ob.keyframe_insert('location', frame=f)
        aim.keyframe_insert('location', frame=f)
    # two fixed cameras for stills
    for name, loc, look, lens in (('Cam_Hero', (-70, -120, 40), (14, 60, 30), 28.0),
                                  ('Cam_Terrain', (-48, -64, 21), (-62, -10, 15), 30.0),
                                  ('Cam_Top', (-5, -20, 520), (-5, -20, 0), 40.0),
                                  ('Cam_Square', (24, -36, 31), (0, 12, 11), 30.0),
                                  ('Cam_Bridge', (36, -64, 12), (72, -38, 5), 30.0),
                                  ('Cam_Slope', (-30, -50, 19), (-92, -16, 19), 30.0),
                                  ('Cam_Sky', (0, -300, 150), (0, 300, 420), 20.0)):
        c = bpy.data.cameras.new(name)
        c.lens = lens
        c.clip_start = 1.0
        c.clip_end = 20000.0
        o = bpy.data.objects.new(name, c)
        o.location = loc
        d = Vector(look) - Vector(loc)
        o.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
        coll.objects.link(o)


def render_settings():
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_EEVEE'
    sc.render.resolution_x = 1920
    sc.render.resolution_y = 1080
    sc.render.resolution_percentage = 100
    ee = sc.eevee
    ee.taa_render_samples = 64
    ee.use_raytracing = True
    ee.use_shadows = True
    ee.shadow_ray_count = 2
    ee.shadow_step_count = 8
    try:
        ee.ray_tracing_options.resolution_scale = '2'
        ee.fast_gi_distance = 12.0
    except Exception:
        pass
    for vt in ('AgX', 'Filmic', 'Standard'):
        try:
            sc.view_settings.view_transform = vt
            break
        except TypeError:
            continue
    for look in ('AgX - Punchy', 'AgX - Medium High Contrast', 'Medium High Contrast'):
        try:
            sc.view_settings.look = look
            break
        except TypeError:
            continue
    sc.view_settings.exposure = -0.2
    log('view transform %s, look %s' % (sc.view_settings.view_transform, sc.view_settings.look))


# ----------------------------------------------------------------------------------- world geometry

def make_terrain_meshes(T, coll):
    n = 2 * NEAR_R + 1
    V = np.stack([T.X.ravel(), T.Y.ravel(), T.near.ravel()], axis=1)
    j, i = np.meshgrid(np.arange(n - 1), np.arange(n - 1), indexing='ij')
    v00 = (j * n + i).ravel()
    F = np.concatenate([np.stack([v00, v00 + 1, v00 + n + 1], axis=1), np.stack([v00, v00 + n + 1, v00 + n], axis=1)])
    gravel = np.maximum(1 - smoothstep(5.5, 10.5, T.stream_d), 1 - smoothstep(1.4, 3.4, T.brook_d))
    forest = forest_density(T.X, T.Y, T.near)
    np_object('Terrain_near', coll, V, F, 'terrain', smooth=True, attrs={'forest': forest, 'gravel': gravel})
    ny, nx = T.far.shape
    V = np.stack([T.FX.ravel(), T.FY.ravel(), T.far.ravel()], axis=1)
    j, i = np.meshgrid(np.arange(ny - 1), np.arange(nx - 1), indexing='ij')
    x0 = FX0 + i * FSTEP
    y0 = FY0 + j * FSTEP
    keep = ~((x0 >= -NEAR_R) & (x0 + FSTEP <= NEAR_R) & (y0 >= -NEAR_R) & (y0 + FSTEP <= NEAR_R)).ravel()
    v00 = (j * nx + i).ravel()[keep]
    F = np.concatenate([np.stack([v00, v00 + 1, v00 + nx + 1], axis=1), np.stack([v00, v00 + nx + 1, v00 + nx], axis=1)])
    a = np.abs(T.FX - stream_x(T.FY))
    np_object('Terrain_far', coll, V, F, 'terrain', smooth=True,
              attrs={'forest': forest_density(T.FX, T.FY, T.far), 'gravel': 1 - smoothstep(6.0, 16.0, a)})


def forest_density(x, y, h):
    """0..1: how wooded the ground is. Meadows around the village, forest on the flanks up to the tree line."""
    alt = h - 0.035 * y
    n = fbm(x / 230.0, y / 230.0, 3, 31)
    band = smoothstep(16.0, 42.0, alt) * (1 - smoothstep(520.0, 720.0, alt))
    f = smoothstep(-0.06, 0.22, n + 0.22 * smoothstep(50.0, 260.0, alt)) * band
    r = np.sqrt(((x + 30.0) / 205.0) ** 2 + ((y + 10.0) / 235.0) ** 2)
    return f * smoothstep(0.75, 1.1, r)


def ribbon(T, pts, hw, lift, across=5, flat=False, z=None):
    """A strip of quads along a polyline: vertices and faces, plus (u across, v along) for texturing."""
    d = np.gradient(pts, axis=0)
    d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
    nrm = np.stack([-d[:, 1], d[:, 0]], axis=1)
    offs = np.linspace(-hw, hw, across)
    P = pts[:, None, :] + nrm[:, None, :] * offs[None, :, None]
    if flat:
        Z = np.repeat(z[:, None], across, axis=1)
    else:
        Z = T.h(P[..., 0], P[..., 1]) + lift
    V = np.concatenate([P, Z[..., None]], axis=2).reshape(-1, 3)
    n = len(pts)
    k, c = np.meshgrid(np.arange(n - 1), np.arange(across - 1), indexing='ij')
    v0 = (k * across + c).ravel()
    F = np.stack([v0, v0 + 1, v0 + across + 1, v0 + across], axis=1)
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))]
    uv = np.stack([np.repeat(np.linspace(0, 1, across)[None, :], n, axis=0), np.repeat(s[:, None] / 12.0, across, axis=1)],
                  axis=2).reshape(-1, 2)
    return V, F, uv


def make_water(T, coll, brook_pts):
    ys = np.arange(-1700.0, 1500.0, 1.5)
    pts = np.stack([stream_x(ys), ys], axis=1)
    border = NEAR_R - np.maximum(np.abs(pts[:, 0]), np.abs(pts[:, 1]))
    z = T.h(pts[:, 0], pts[:, 1]) + 0.35 + 0.25 * smoothstep(0.0, 60.0, border)
    z = np.maximum.accumulate(z)
    V, F, uv = ribbon(T, pts, 6.6, 0.0, across=3, flat=True, z=z)
    np_object('Stream', coll, V, F, 'water', smooth=True, uv=uv)
    zb = T.h(brook_pts[:, 0], brook_pts[:, 1]) + 0.32
    V, F, uv = ribbon(T, brook_pts, 1.5, 0.0, across=3, flat=True, z=zb)
    uv[:, 1] *= 3.0
    np_object('Brook', coll, V, F, 'water', smooth=True, uv=uv[:, ::1] * np.array([1.0, -1.0]))
    return z, ys


def make_roads(T, coll, dense):
    k = 0
    for name, (pts, hw, _) in dense.items():
        mat = 'cobble' if name in ('church_walk', 'lower_lane', 'valley_village', 'bridge_road') else 'road'
        V, F, _ = ribbon(T, pts, hw, 0.09 + 0.012 * k, across=5)
        np_object('Road_' + name, coll, V, F, mat, smooth=True)
        k += 1


def make_stone_bridge(T, name, coll, pw, pe, water_z, width=4.4):
    """A humped single-arch stone bridge from pw to pe."""
    mb = MB()
    pw = np.array(pw)
    pe = np.array(pe)
    L = float(np.linalg.norm(pe - pw))
    ax = (pe - pw) / L
    side = np.array([-ax[1], ax[0]])
    zw, ze = T.hf(*pw) + 0.1, T.hf(*pe) + 0.1
    span = 6.6
    spring = water_z - 0.25

    def top(s):
        return zw + (ze - zw) * (s + L / 2) / L + 0.95 * (1 - (2 * s / L) ** 2)

    crown = top(0.0) - 0.55
    rise = crown - spring
    base = spring - 2.2

    def under(s):
        if abs(s) >= span:
            return base
        return spring + rise * math.sqrt(max(0.0, 1 - (s / span) ** 2))

    ss = sorted(set(np.round(np.r_[np.linspace(-L / 2, -span, 8), np.linspace(-span, span, 37),
                                   np.linspace(span, L / 2, 8)], 4)))
    mid = (pw + pe) / 2

    def P(s, t, z):
        q = mid + ax * s + side * t
        return (float(q[0]), float(q[1]), float(z))

    hw = width / 2
    for i in range(len(ss) - 1):
        s0, s1 = ss[i], ss[i + 1]
        sm = (s0 + s1) / 2
        b0 = under(s0) if abs(sm) < span else base
        b1 = under(s1) if abs(sm) < span else base
        mb.hexa('stone_bridge', (P(s0, -hw, b0), P(s1, -hw, b1), P(s1, hw, b1), P(s0, hw, b0),
                                 P(s0, -hw, top(s0)), P(s1, -hw, top(s1)), P(s1, hw, top(s1)), P(s0, hw, top(s0))))
        mb.hexa('cobble', (P(s0, -hw + 0.4, top(s0)), P(s1, -hw + 0.4, top(s1)), P(s1, hw - 0.4, top(s1)),
                           P(s0, hw - 0.4, top(s0)), P(s0, -hw + 0.4, top(s0) + 0.04), P(s1, -hw + 0.4, top(s1) + 0.04),
                           P(s1, hw - 0.4, top(s1) + 0.04), P(s0, hw - 0.4, top(s0) + 0.04)))
        for sg in (-1, 1):                                       # parapets, with a coping
            t0, t1 = sorted((sg * hw, sg * (hw - 0.4)))
            mb.hexa('stone_bridge', (P(s0, t0, top(s0)), P(s1, t0, top(s1)), P(s1, t1, top(s1)), P(s0, t1, top(s0)),
                                     P(s0, t0, top(s0) + 0.85), P(s1, t0, top(s1) + 0.85), P(s1, t1, top(s1) + 0.85),
                                     P(s0, t1, top(s0) + 0.85)))
            mb.hexa('stone_cap', (P(s0, t0 - 0.05, top(s0) + 0.85), P(s1, t0 - 0.05, top(s1) + 0.85),
                                  P(s1, t1 + 0.05, top(s1) + 0.85), P(s0, t1 + 0.05, top(s0) + 0.85),
                                  P(s0, t0 - 0.05, top(s0) + 0.93), P(s1, t0 - 0.05, top(s1) + 0.93),
                                  P(s1, t1 + 0.05, top(s1) + 0.93), P(s0, t1 + 0.05, top(s0) + 0.93)))
    for sg in (-1, 1):                                           # the ring of arch stones on each face
        for i in range(24):
            t0 = math.pi * i / 24
            t1 = math.pi * (i + 1) / 24
            q = []
            for rr in (1.0, 1.0 + 0.5 / span):
                for t in (t0, t1):
                    q.append((span * rr * math.cos(t), spring + rise * rr * math.sin(t)))
            (sa, za), (sb, zb), (sc, zc), (sd, zd) = q
            o0, o1 = sorted((sg * hw, sg * (hw + 0.07)))
            mb.hexa('stone_cap', (P(sa, o0, za), P(sb, o0, zb), P(sb, o1, zb), P(sa, o1, za),
                                  P(sc, o0, zc), P(sd, o0, zd), P(sd, o1, zd), P(sc, o1, zc)))
    mb.to_object(name, coll)


def make_timber_bridge(T, name, coll, p0, p1, width=2.4):
    mb = MB()
    p0 = np.array(p0)
    p1 = np.array(p1)
    L = float(np.linalg.norm(p1 - p0))
    ax = (p1 - p0) / L
    side = np.array([-ax[1], ax[0]])
    z0, z1 = T.hf(*p0) + 0.22, T.hf(*p1) + 0.22

    def P(s, t, dz=0.0):
        q = p0 + ax * s + side * t
        return (float(q[0]), float(q[1]), z0 + (z1 - z0) * s / L + dz)

    for t in (-width / 2 + 0.25, 0.0, width / 2 - 0.25):
        mb.beam('wood_dark', P(-0.8, t, -0.24), P(L + 0.8, t, -0.24), 0.24, 0.34)
    n = int(L / 0.26)
    for i in range(n):
        s = (i + 0.5) * L / n
        mb.beam('wood_fence', P(s, -width / 2), P(s, width / 2), 0.22, 0.07)
    for t in (-width / 2 + 0.06, width / 2 - 0.06):
        k = max(2, int(L / 2.0) + 1)
        for i in range(k):
            s = i * L / (k - 1)
            mb.beam('wood_dark', P(s, t, 0.0), P(s, t, 1.05), 0.1, 0.1)
        mb.beam('wood_dark', P(0, t, 1.0), P(L, t, 1.0), 0.09, 0.09)
        mb.beam('wood_fence', P(0, t, 0.55), P(L, t, 0.55), 0.06, 0.09)
    for s in (-0.3, L + 0.3):                                    # stone abutments
        zz = z0 + (z1 - z0) * np.clip(s / L, 0, 1)
        q = p0 + ax * s
        mb.box('stone', q[0] - width / 2 - 0.3, q[0] + width / 2 + 0.3, q[1] - 0.5, q[1] + 0.5, zz - 2.2, zz - 0.2)
    mb.to_object(name, coll)


def make_fences(T, coll, dense):
    """Post-and-rail fences beside the roads, broken wherever something is in the way."""
    mb = MB()

    def run(pts):
        zs = T.h(pts[:, 0], pts[:, 1])
        free = (T.grid_at(T.path_d, pts[:, 0], pts[:, 1], 1e9) > 0.45) & ~T.grid_at(T.occ, pts[:, 0], pts[:, 1], False) \
               & (T.grid_at(T.stream_d, pts[:, 0], pts[:, 1], 1e9) > 11.0) & (T.grid_at(T.brook_d, pts[:, 0], pts[:, 1], 1e9) > 3.0) \
               & (np.abs(pts[:, 0]) < NEAR_R - 12) & (np.abs(pts[:, 1]) < NEAR_R - 12)
        for i in range(len(pts)):
            if not free[i]:
                continue
            x, y, z = pts[i, 0], pts[i, 1], zs[i]
            mb.box('wood_fence', x - 0.055, x + 0.055, y - 0.055, y + 0.055, z - 0.3, z + 1.05)
            if i + 1 < len(pts) and free[i + 1]:
                for dz in (0.5, 0.9):
                    mb.beam('wood_fence', (x, y, z + dz), (pts[i + 1, 0], pts[i + 1, 1], zs[i + 1] + dz), 0.05, 0.10)

    for name, (pts, hw, fence) in dense.items():
        if not fence:
            continue
        d = np.gradient(pts, axis=0)
        d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
        nrm = np.stack([-d[:, 1], d[:, 0]], axis=1)
        for sg in ((1, -1) if fence == 'both' else (1,)):
            off = pts + nrm * sg * (hw + 0.75)
            run(catmull(off, 2.3))
    # two fenced pastures
    for cx, cy, rx, ry in ((-42, -40, 13, 9), (-160, -38, 16, 11)):
        ring = [(cx + rx * math.cos(t) * (1 + 0.12 * math.sin(3 * t)), cy + ry * math.sin(t)) for t in
                np.linspace(0, 2 * math.pi, 60)]
        run(catmull(ring, 2.3))
    mb.to_object('Fences', coll)


def make_fountain(T, coll, x, y, z):
    mb = MB()
    seg = 8

    def ring(r):
        return [(r * math.cos(2 * math.pi * i / seg + math.pi / 8), r * math.sin(2 * math.pi * i / seg + math.pi / 8))
                for i in range(seg)]

    mb.prism_z('stone_step', ring(3.1), 0.0, 0.16)
    outer, inner = ring(2.25), ring(1.9)
    for i in range(seg):
        j = (i + 1) % seg
        mb.prism_z('stone_cap', [inner[i], outer[i], outer[j], inner[j]], 0.16, 0.95)
    mb.prism_z('stone_cap', ring(1.9), 0.16, 0.3)
    mb.prism_z('water', ring(1.9), 0.3, 0.8)
    mb.prism_z('stone_cap', ring(0.36), 0.3, 2.1)
    mb.frustum('stone_cap', 0, 0, 1.5, 1.72, 0.45, 0.95, 8, math.pi / 8)
    mb.prism_z('water', ring(0.86), 1.72, 1.76)
    mb.sphere('stone_cap', (0, 0, 2.3), 0.3, 8, 5)
    for i in range(4):
        t = math.pi / 2 * i
        mb.cyl('wood_dark', (0.3 * math.cos(t), 0.3 * math.sin(t), 1.25), (0.75 * math.cos(t), 0.75 * math.sin(t), 1.2), 0.04, 6)
    mb.to_object('Fountain', coll, loc=(x, y, z))


def make_well(coll, x, y, z):
    """A stone well under a little shingled roof."""
    mb = MB()
    ring = lambda r: [(r * math.cos(2 * math.pi * i / 10), r * math.sin(2 * math.pi * i / 10)) for i in range(10)]
    outer, inner = ring(1.0), ring(0.72)
    for i in range(10):
        j = (i + 1) % 10
        mb.prism_z('stone', [inner[i], outer[i], outer[j], inner[j]], 0.0, 0.85)
    mb.prism_z('water', ring(0.72), 0.0, 0.5)
    for sx in (-1, 1):
        mb.box('wood_dark', sx * 1.15 - 0.07, sx * 1.15 + 0.07, -0.07, 0.07, 0.0, 2.3)
    mb.cyl('wood_dark', (-1.15, 0, 1.75), (1.15, 0, 1.75), 0.09, 8)
    gable_roof(mb, 'roof_wood', 0.7, -1.45, 1.45, 2.2, math.radians(35), 0.35, 0.1, t=0.08, timber=False)
    mb.to_object('Well', coll, loc=(x, y, z), rotz=math.pi / 2)


def make_benches(coll, places):
    """Each place is (x, y, z, turn); a bench faces +Y before it is turned."""
    for i, (x, y, z, turn) in enumerate(places):
        mb = MB()
        mb.box('wood_fence', -0.9, 0.9, -0.22, 0.22, 0.42, 0.48)
        mb.box('wood_fence', -0.9, 0.9, -0.26, -0.2, 0.55, 0.9)
        for sx in (-0.75, 0.75):
            mb.box('stone_cap', sx - 0.07, sx + 0.07, -0.24, 0.22, 0.0, 0.42)
        mb.to_object('Bench_%d' % i, coll, loc=(x, y, z), rotz=turn)


def make_cows(T, coll):
    mb = MB()
    spots = [(-46, -43), (-38, -37), (-41, -45), (-35, -42), (-48, -36), (-166, -40), (-155, -34), (-158, -44),
             (-169, -33), (-150, -41)]
    for i, (x, y) in enumerate(spots):
        r = random.Random(900 + i)
        ang = r.uniform(0, 2 * math.pi)
        c, s = math.cos(ang), math.sin(ang)
        z = T.hf(x, y)
        body = 'cow_brown' if r.random() < 0.6 else 'cow_cream'

        def part(mat, x0, x1, y0, y1, z0, z1):
            cs = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
            w = [(x + px * c - py * s, y + px * s + py * c) for px, py in cs]
            mb.hexa(mat, [(wx, wy, z + z0) for wx, wy in w] + [(wx, wy, z + z1) for wx, wy in w])

        other = 'cow_cream' if body == 'cow_brown' else 'cow_brown'
        part(body, -0.95, 0.95, -0.33, 0.33, 0.72, 1.42)
        part(other, -0.5, 0.05, -0.335, 0.335, 1.0, 1.425)                  # markings
        part(other, 0.4, 0.8, -0.335, 0.335, 0.72, 1.05)
        part(body, -1.02, -0.95, -0.04, 0.04, 0.7, 1.36)                    # tail
        if r.random() < 0.6:                                                # grazing
            part(body, 0.9, 1.28, -0.16, 0.16, 0.55, 1.25)
            part(body, 1.15, 1.6, -0.15, 0.15, 0.22, 0.6)
            part('cow_cream', 1.5, 1.66, -0.12, 0.12, 0.22, 0.45)
        else:
            part(body, 0.9, 1.25, -0.16, 0.16, 1.0, 1.55)
            part(body, 1.15, 1.68, -0.15, 0.15, 1.25, 1.62)
            part('cow_cream', 1.6, 1.76, -0.12, 0.12, 1.25, 1.48)
        for lx in (-0.82, 0.68):
            for ly in (-0.29, 0.16):
                part(body, lx, lx + 0.14, ly, ly + 0.13, 0.0, 0.74)
    mb.to_object('Cows', coll)


# ---------------------------------------------------------------------------------------- vegetation

def instances(proto_v, proto_f, pos, scale, rot):
    """Copies of a prototype mesh at many places: numpy only, so tens of thousands are cheap."""
    n = len(proto_v)
    c, s = np.cos(rot)[:, None], np.sin(rot)[:, None]
    X = proto_v[None, :, 0] * scale[:, None, 0]
    Y = proto_v[None, :, 1] * scale[:, None, 1]
    Z = proto_v[None, :, 2] * scale[:, None, 2]
    V = np.stack([X * c - Y * s + pos[:, None, 0], X * s + Y * c + pos[:, None, 1], Z + pos[:, None, 2]], axis=2)
    F = proto_f[None, :, :] + (np.arange(len(pos)) * n)[:, None, None]
    return V.reshape(-1, 3), F.reshape(-1, proto_f.shape[1])


def conifer_proto(tiers, segs):
    """A spruce of unit height: stacked cones. Returns vertices, triangles and a light-to-dark shade per vertex."""
    v, f, shade = [], [], []
    for i in range(tiers):
        z0 = 0.16 + 0.84 * i / tiers * 0.92
        rad = 0.22 * (1 - 0.78 * i / tiers)
        zt = min(1.0, z0 + 0.84 / tiers * 1.9)
        b = len(v)
        for k in range(segs):
            t = 2 * math.pi * (k + 0.5 * (i % 2)) / segs
            v.append((rad * math.cos(t), rad * math.sin(t), z0))
            shade.append(0.62 + 0.25 * i / tiers)
        v.append((0.0, 0.0, zt))
        shade.append(1.1 + 0.25 * i / tiers)
        for k in range(segs):
            f.append((b + k, b + (k + 1) % segs, b + segs))
    return np.array(v), np.array(f), np.array(shade)


def trunk_proto(segs=6, h=0.3, r=0.03):
    v = [(r * math.cos(2 * math.pi * k / segs), r * math.sin(2 * math.pi * k / segs), -0.03) for k in range(segs)]
    v += [(0.6 * r * math.cos(2 * math.pi * k / segs), 0.6 * r * math.sin(2 * math.pi * k / segs), h) for k in range(segs)]
    f = []
    for k in range(segs):
        j = (k + 1) % segs
        f += [(k, j, segs + j), (k, segs + j, segs + k)]
    return np.array(v), np.array(f)


def ico(subdiv, jitter, seed):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=1.0)
    bm.verts.ensure_lookup_table()
    v = np.array([q.co[:] for q in bm.verts])
    f = np.array([[q.index for q in face.verts] for face in bm.faces])
    bm.free()
    r = np.random.default_rng(seed)
    v = v * (1 + r.uniform(-jitter, jitter, (len(v), 1)))
    return v, f


def broadleaf_proto(seed):
    """A round-crowned tree about 1 tall: a cloud of small lumps, lighter towards the top."""
    r = np.random.default_rng(seed)
    vs, fs, sh = [], [], []
    n = 0
    for k in range(int(r.integers(11, 16))):
        v, f = ico(2, 0.10, seed * 10 + k)
        d = r.normal(size=3)
        d /= np.linalg.norm(d)
        c = np.array([0.0, 0.0, 0.66]) + d * math.sqrt(r.uniform(0.15, 1.0)) * np.array([0.21, 0.21, 0.19])
        rad = r.uniform(0.12, 0.18)
        tone = r.uniform(0.85, 1.12) * (0.72 + 0.55 * (c[2] - 0.47) / 0.38)
        sh.append(tone * (0.78 + 0.34 * (v[:, 2] * 0.5 + 0.5)))
        vs.append(v * rad + c)
        fs.append(f + n)
        n += len(v)
    return np.vstack(vs), np.vstack(fs), np.concatenate(sh)


def dilate(mask, r):
    out = mask.copy()
    for dj in range(-r, r + 1):
        for di in range(-r, r + 1):
            if dj * dj + di * di <= r * r:
                out |= np.roll(np.roll(mask, dj, axis=0), di, axis=1)
    return out


def make_vegetation(T, coll):
    blocked = dilate(T.occ, 5)

    def free(x, y, road=3.0, stream=10.5):
        return (~T.grid_at(blocked, x, y, False)) & (T.grid_at(T.path_d, x, y, 1e9) > road) \
            & (T.grid_at(T.stream_d, x, y, 1e9) > stream) & (T.grid_at(T.brook_d, x, y, 1e9) > 3.5)

    def slope(x, y):
        return np.hypot((T.h(x + 3, y) - T.h(x - 3, y)) / 6.0, (T.h(x, y + 3) - T.h(x, y - 3)) / 6.0)

    def jittered(x0, x1, y0, y1, step):
        gx, gy = np.meshgrid(np.arange(x0, x1, step), np.arange(y0, y1, step))
        return (gx + nprng.uniform(-0.45, 0.45, gx.shape) * step).ravel(), (gy + nprng.uniform(-0.45, 0.45, gy.shape) * step).ravel()

    # ---- conifers: full detail near the village, simpler far away
    hi_v, hi_f, hi_s = conifer_proto(5, 8)
    lo_v, lo_f, lo_s = conifer_proto(2, 5)
    tr_v, tr_f = trunk_proto()
    Vs, Fs, Cs, n = [], [], [], 0
    trunks = []
    HI = 520.0
    for lod, (x, y) in (('hi', jittered(-HI, HI, -HI, HI, 6.5)), ('lo', jittered(-2300, 2300, -2300, 3300, 12.0))):
        h = T.h(x, y)
        r = np.hypot(x, y)
        keep = (nprng.random(len(x)) < forest_density(x, y, h) * 0.9) & (slope(x, y) < 0.95)
        keep &= (r < HI) if lod == 'hi' else (r >= HI)
        keep &= free(x, y)
        x, y, h = x[keep], y[keep], h[keep]
        k = len(x)
        height = nprng.uniform(9.0, 19.0, k) * (1.0 if lod == 'hi' else 1.08)
        scale = np.stack([height * nprng.uniform(0.85, 1.2, k)] * 2 + [height], axis=1)
        pos = np.stack([x, y, h - (0.2 if lod == 'hi' else 0.8)], axis=1)
        pv, pf, ps = (hi_v, hi_f, hi_s) if lod == 'hi' else (lo_v, lo_f, lo_s)
        V, F = instances(pv, pf, pos, scale, nprng.uniform(0, 6.28, k))
        base = np.stack([nprng.uniform(0.018, 0.04, k), nprng.uniform(0.07, 0.12, k), nprng.uniform(0.025, 0.05, k)], axis=1)
        Cs.append((base[:, None, :] * ps[None, :, None]).reshape(-1, 3))
        Vs.append(V)
        Fs.append(F + n)
        n += len(V)
        if lod == 'hi':
            trunks.append((pos, scale))
        log('conifers %s: %d' % (lod, k))
    # ---- a few spruces standing alone in the meadows
    x = nprng.uniform(-200, 190, 500)
    y = nprng.uniform(-200, 200, 500)
    keep = free(x, y, 5.0, 12.0) & (nprng.random(500) < 0.11)
    x, y = x[keep], y[keep]
    k = len(x)
    height = nprng.uniform(8.0, 15.0, k)
    scale = np.stack([height * 1.05] * 2 + [height], axis=1)
    pos = np.stack([x, y, T.h(x, y) - 0.2], axis=1)
    V, F = instances(hi_v, hi_f, pos, scale, nprng.uniform(0, 6.28, k))
    base = np.stack([nprng.uniform(0.02, 0.04, k), nprng.uniform(0.08, 0.12, k), nprng.uniform(0.03, 0.05, k)], axis=1)
    Cs.append((base[:, None, :] * hi_s[None, :, None]).reshape(-1, 3))
    Vs.append(V)
    Fs.append(F + n)
    trunks.append((pos, scale))
    solo = np.stack([x, y], axis=1)
    np_object('Conifers', coll, np.vstack(Vs), np.vstack(Fs), 'needles', colours=np.vstack(Cs))
    tp = np.vstack([t[0] for t in trunks])
    ts = np.vstack([t[1] for t in trunks])
    V, F = instances(tr_v, tr_f, tp, np.stack([ts[:, 2]] * 3, axis=1), np.zeros(len(tp)))
    np_object('Conifer_trunks', coll, V, F, 'trunk')

    # ---- broadleaf trees among the houses and along the water
    cand = []
    tries = 0
    taken = list(solo)
    fixed = [(-11.5, 8.5), (11.5, -8.5), (-6, 26), (14, 26), (-45, -30), (60, 20), (35.0, -49.5)]      # on the square, by the church
    while len(cand) < 95 and tries < 20000:
        tries += 1
        if len(cand) < len(fixed):
            x, y = fixed[len(cand)]
            ok = True
        elif tries % 4 == 0:                                     # along the stream
            yy = rng.uniform(-200, 200)
            x, y = float(stream_x(yy)) + rng.choice([-1, 1]) * rng.uniform(11.5, 17), yy
            ok = bool(free(x, y, 3.0, 10.8))
        else:
            x, y = rng.uniform(-175, 165), rng.uniform(-175, 140)
            ok = bool(free(x, y, 2.5, 11.0))
        if ok and all((x - q[0]) ** 2 + (y - q[1]) ** 2 > 42.0 for q in taken):
            cand.append((x, y))
            taken.append((x, y))
    cand = np.array(cand)
    protos = [broadleaf_proto(s) for s in (1, 2, 3, 4)]
    Vs, Fs, Cs, n = [], [], [], 0
    tpos, tscale = [], []
    pick = nprng.integers(0, len(protos), len(cand))
    for pi, (pv, pf, ps) in enumerate(protos):
        sel = cand[pick == pi]
        k = len(sel)
        if not k:
            continue
        size = nprng.uniform(6.0, 10.5, k)
        pos = np.stack([sel[:, 0], sel[:, 1], T.h(sel[:, 0], sel[:, 1]) - 0.1], axis=1)
        scale = np.stack([size * nprng.uniform(0.95, 1.25, k)] * 2 + [size], axis=1)
        V, F = instances(pv, pf, pos, scale, nprng.uniform(0, 6.28, k))
        base = np.stack([nprng.uniform(0.05, 0.13, k), nprng.uniform(0.19, 0.33, k), nprng.uniform(0.025, 0.06, k)], axis=1)
        Cs.append((base[:, None, :] * ps[None, :, None]).reshape(-1, 3))
        Vs.append(V)
        Fs.append(F + n)
        n += len(V)
        tpos.append(pos)
        tscale.append(size)
    np_object('Broadleaf_crowns', coll, np.vstack(Vs), np.vstack(Fs), 'foliage', smooth=True, colours=np.vstack(Cs))
    tv, tf = trunk_proto(7, 0.6, 0.04)
    tpos = np.vstack(tpos)
    tscale = np.concatenate(tscale)
    V, F = instances(tv, tf, tpos, np.stack([tscale] * 3, axis=1), np.zeros(len(tpos)))
    np_object('Broadleaf_trunks', coll, V, F, 'trunk')
    log('broadleaf trees: %d, lone spruces: %d' % (len(cand), len(solo)))

    # ---- bushes on the banks
    yy = nprng.uniform(-225, 225, 150)
    side = nprng.choice([-1.0, 1.0], 150)
    x = stream_x(yy) + side * nprng.uniform(9.0, 12.5, 150)
    keep = free(x, yy, 2.5, 8.5)
    x, yy = x[keep], yy[keep]
    k = len(x)
    bv, bf = ico(1, 0.2, 77)
    size = nprng.uniform(0.9, 2.0, k)
    pos = np.stack([x, yy, T.h(x, yy) + size * 0.35], axis=1)
    V, F = instances(bv, bf, pos, np.stack([size * 1.2, size * 1.2, size * 0.8], axis=1), nprng.uniform(0, 6.28, k))
    base = np.stack([nprng.uniform(0.05, 0.12, k), nprng.uniform(0.2, 0.32, k), nprng.uniform(0.03, 0.06, k)], axis=1)
    shade = 0.75 + 0.35 * (bv[:, 2] * 0.5 + 0.5)
    np_object('Bushes', coll, V, F, 'foliage', smooth=True, colours=(base[:, None, :] * shade[None, :, None]).reshape(-1, 3))


def make_rocks(T, coll, brook_pts):
    protos = [ico(2, 0.16, s) for s in (5, 6, 7, 8)]
    xs, ys, sz = [], [], []
    yy = nprng.uniform(-232, 232, 520)                           # in and beside the stream
    off = nprng.uniform(-9.0, 9.0, 520)
    xs.append(stream_x(yy) + off)
    ys.append(yy)
    sz.append(np.where(np.abs(off) < 4.5, nprng.uniform(0.35, 0.9, 520), nprng.uniform(0.5, 1.7, 520)))
    idx = nprng.integers(0, len(brook_pts), 170)                 # along the brook
    xs.append(brook_pts[idx, 0] + nprng.uniform(-2.6, 2.6, 170))
    ys.append(brook_pts[idx, 1] + nprng.uniform(-2.6, 2.6, 170))
    sz.append(nprng.uniform(0.25, 0.8, 170))
    x = nprng.uniform(-215, 200, 400)                            # boulders in the meadows
    y = nprng.uniform(-215, 215, 400)
    ok = (~T.grid_at(dilate(T.occ, 2), x, y, False)) & (T.grid_at(T.path_d, x, y, 1e9) > 1.5) & (nprng.random(400) < 0.3)
    xs.append(x[ok])
    ys.append(y[ok])
    sz.append(nprng.uniform(0.4, 1.5, int(ok.sum())))
    x = np.concatenate(xs)
    y = np.concatenate(ys)
    s = np.concatenate(sz)
    pick = nprng.integers(0, len(protos), len(x))
    Vs, Fs, n = [], [], 0
    for pi, (pv, pf) in enumerate(protos):
        m = pick == pi
        k = int(m.sum())
        scale = np.stack([s[m] * nprng.uniform(0.8, 1.5, k), s[m] * nprng.uniform(0.8, 1.3, k), s[m] * nprng.uniform(0.5, 0.85, k)], axis=1)
        pos = np.stack([x[m], y[m], T.h(x[m], y[m]) + s[m] * 0.12], axis=1)
        V, F = instances(pv, pf, pos, scale, nprng.uniform(0, 6.28, k))
        Vs.append(V)
        Fs.append(F + n)
        n += len(V)
    np_object('Rocks', coll, np.vstack(Vs), np.vstack(Fs), 'rock', smooth=True)


# --------------------------------------------------------------------------------------------- main

def main():
    reset_scene()
    make_materials()
    C = {k: collection(k) for k in ('Terrain', 'Water', 'Roads', 'Buildings', 'Terraces', 'Bridges', 'Vegetation',
                                    'Details', 'Camera_and_light')}
    log('heights')
    T = Terrain()
    specs = house_specs()

    # ---- 1. shape the ground: squares, then roads, then a seat for every building, then the water
    sq_level = T.hf(SQUARE['x'], SQUARE['y']) + 0.1
    yard_level = T.hf(YARD['x'], YARD['y']) + 0.35

    low_level = T.hf(LOWER_SQUARE['x'], LOWER_SQUARE['y'] + 4.0) + 0.05

    def stamp_squares():
        T.stamp_pad(SQUARE['x'], SQUARE['y'], SQUARE['hu'], SQUARE['hv'], 0.0, sq_level)
        T.stamp_pad(LOWER_SQUARE['x'], LOWER_SQUARE['y'], LOWER_SQUARE['hu'], LOWER_SQUARE['hv'], 0.0, low_level)
        T.stamp_pad(YARD['x'], YARD['y'], YARD['hu'], YARD['hv'], 0.0, yard_level)

    stamp_squares()
    dense = {}
    for name, (pts, hw, fence) in ROADS.items():
        d = catmull(pts, 0.5)
        dense[name] = (d, hw, fence)
        inside = (np.abs(d[:, 0]) < NEAR_R - 8) & (np.abs(d[:, 1]) < NEAR_R - 8)
        if inside.sum() > 2:
            T.stamp_path(d[inside], hw)
    stamp_squares()
    log('roads stamped')
    for P in specs:
        a, b = P['w'] / 2, P['d'] / 2
        hs = [T.hf(*local_to_world(P, u, v)) for u in (-a, 0, a) for v in (-b, 0, b)]
        P['floor'] = sq_level + 0.12 if P['name'] in FORCED_FLOOR else min(hs) + 0.62 * (max(hs) - min(hs)) + 0.1
    chapel = dict(x=CHAPEL['x'], y=CHAPEL['y'], rot=math.radians(CHAPEL['face'] + 90.0), w=5.0, d=7.6)
    chapel['floor'] = max(T.hf(*local_to_world(chapel, u, v)) for u in (-2.5, 2.5) for v in (-3.8, 3.8)) - 0.3
    for P in specs:
        a, b = P['w'] / 2, P['d'] / 2
        T.stamp_pad(P['x'], P['y'], a + 0.5, b + 0.5, P['rot'], P['floor'], cut=True, fill=False)
        if P['terrace']:
            P['t_half'] = (a + 1.3, 2.1)
            P['t_c'] = local_to_world(P, 0.0, -b - 2.1)
            if P['name'] in FORCED_FLOOR:
                P['terrace'] = False
            else:
                T.stamp_pad(P['t_c'][0], P['t_c'][1], P['t_half'][0], P['t_half'][1], P['rot'], P['floor'] - 0.15)
        if P['garden']:
            P['g_c'] = local_to_world(P, a + 5.2, -1.0)
            P['g_level'] = T.hf(*P['g_c']) + 0.1
            T.stamp_pad(P['g_c'][0], P['g_c'][1], 3.2, 4.2, P['rot'], P['g_level'])
    T.stamp_pad(chapel['x'], chapel['y'], 5.0, 6.5, chapel['rot'], chapel['floor'] - 0.1)
    ys = np.arange(-NEAR_R - 5.0, NEAR_R + 5.5, 0.5)
    T.stream_d = T.carve(np.stack([stream_x(ys), ys], axis=1), 2.0, 3.0, 9.0)
    brook_pts = catmull(BROOK, 0.5)
    T.brook_d = T.carve(brook_pts, 0.9, 0.8, 3.4)
    T.occ |= (T.stream_d < 9.5) | (T.brook_d < 3.0)
    log('ground shaped')

    # ---- 2. ground, water, roads
    make_terrain_meshes(T, C['Terrain'])
    water_z, water_y = make_water(T, C['Water'], brook_pts)
    make_roads(T, C['Roads'], dense)
    log('terrain, water, roads')

    # ---- 3. squares and the churches
    build_platform(T, SQUARE['x'], SQUARE['y'], 0.0, sq_level, SQUARE['hu'], SQUARE['hv'], 'cobble', parapet=0.9,
                   stairs=(('R', 1.5, 2.6), ('F', 12.0, 2.4))).to_object(
        'Square', C['Terraces'], loc=(SQUARE['x'], SQUARE['y'], sq_level))
    build_platform(T, YARD['x'], YARD['y'], 0.0, yard_level, YARD['hu'], YARD['hv'], 'lawn', parapet=0.75,
                   stairs=(('F', 0.0, 3.2), ('R', -6.0, 1.8))).to_object(
        'Churchyard', C['Terraces'], loc=(YARD['x'], YARD['y'], yard_level))
    make_fountain(T, C['Details'], SQUARE['x'], SQUARE['y'], sq_level)
    build_platform(T, LOWER_SQUARE['x'], LOWER_SQUARE['y'], 0.0, low_level, LOWER_SQUARE['hu'], LOWER_SQUARE['hv'],
                   'cobble', parapet=0.55, stairs=(('R', 0.0, 2.0),)).to_object(
        'Lower_square', C['Terraces'], loc=(LOWER_SQUARE['x'], LOWER_SQUARE['y'], low_level))
    make_well(C['Details'], LOWER_SQUARE['x'] + 3.0, LOWER_SQUARE['y'] - 0.5, low_level)
    make_benches(C['Details'], [(-9, -10.5, sq_level, 0.0), (5, -10.5, sq_level, 0.0), (-14.5, 4, sq_level, -math.pi / 2),
                                (14.5, -6, sq_level, math.pi / 2), (4, 10.5, sq_level, math.pi),
                                (LOWER_SQUARE['x'] - 4, LOWER_SQUARE['y'] - 3.5, low_level, 0.0),
                                (LOWER_SQUARE['x'] + 1, LOWER_SQUARE['y'] - 3.5, low_level, 0.0)])
    mb = MB()
    build_church(mb, 1.2, False, rng)
    mb.to_object('Church', C['Buildings'], loc=(YARD['x'], YARD['y'] + 4.0, yard_level - 0.05))
    mb = MB()
    cdrop = chapel['floor'] - min(T.hf(*local_to_world(chapel, u, v)) for u in (-3, 3) for v in (-7, 5)) + 0.8
    build_church(mb, cdrop, True, rng)
    mb.to_object('Chapel', C['Buildings'], loc=(chapel['x'], chapel['y'], chapel['floor']), rotz=chapel['rot'])
    log('squares and churches')

    # ---- 4. houses: each on a stone base as deep as its slope needs, with a walled terrace in front
    for P in specs:
        a, b = P['w'] / 2, P['d'] / 2
        ring = [local_to_world(P, u, v) for u in np.linspace(-a - 0.4, a + 0.4, 5) for v in np.linspace(-b - 0.4, b + 0.4, 5)]
        P['drop'] = max(0.7, P['floor'] - min(T.hf(x, y) for x, y in ring) + 0.7)
        mb = MB()
        build_chalet(mb, P, P['rand'])
        mb.to_object(('Barn_' if P['kind'] == 'barn' else 'Chalet_') + P['name'], C['Buildings'],
                     loc=(P['x'], P['y'], P['floor']), rotz=P['rot'])
        if P['terrace']:
            level = P['floor'] - 0.15
            side = P['rand'].choice([-1, 1])
            pm = build_platform(T, P['t_c'][0], P['t_c'][1], P['rot'], level, P['t_half'][0], P['t_half'][1],
                                'road' if P['rand'].random() < 0.5 else 'lawn', sides='FLR',
                                parapet=0.0 if P['fenced'] else 0.5, fence=P['fenced'],
                                stairs=(('F', side * (P['t_half'][0] - 1.6), 1.4),))
            pm.to_object('Terrace_' + P['name'], C['Terraces'], loc=(P['t_c'][0], P['t_c'][1], level), rotz=P['rot'])
        if P['garden']:
            pm = build_platform(T, P['g_c'][0], P['g_c'][1], P['rot'], P['g_level'], 3.2, 4.2, 'soil', fence=True)
            for i in range(5):
                u = -2.4 + i * 1.2
                pm.box('veg', u - 0.25, u + 0.25, -3.6, 3.6, 0.0, P['rand'].uniform(0.2, 0.45))
            pm.to_object('Garden_' + P['name'], C['Terraces'], loc=(P['g_c'][0], P['g_c'][1], P['g_level']), rotz=P['rot'])
    log('houses: %d' % len(specs))

    # ---- 5. bridges, fences, animals, plants, rocks
    def water_at(y):
        return float(np.interp(y, water_y, water_z))

    make_stone_bridge(T, 'Bridge_village', C['Bridges'], B1W, B1E, water_at(-40.0))
    make_stone_bridge(T, 'Bridge_lower', C['Bridges'], B2W, B2E, water_at(-140.0))
    make_timber_bridge(T, 'Bridge_brook_road', C['Bridges'], TB1[0], TB1[1], 4.2)
    make_timber_bridge(T, 'Bridge_brook_path', C['Bridges'], TB2[0], TB2[1], 1.9)
    make_fences(T, C['Details'], dense)
    make_cows(T, C['Details'])
    make_vegetation(T, C['Vegetation'])
    make_rocks(T, C['Details'], brook_pts)
    log('bridges, fences, plants, rocks')

    # ---- 6. light, camera, output
    make_world_and_sun(C['Camera_and_light'])
    make_camera(C['Camera_and_light'])
    render_settings()
    path = os.path.join(HERE, 'village.blend')
    bpy.ops.wm.save_as_mainfile(filepath=path)
    tris = sum(len(o.data.polygons) for o in bpy.data.objects if o.type == 'MESH')
    log('saved %s: %d objects, %d faces' % (path, len(bpy.data.objects), tris))


main()
