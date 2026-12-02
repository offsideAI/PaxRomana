"""Writes the course for the Apple Vision Pro edition (OffsideGolf-AVP/OffsideGolfAVP/Course/).

    python export_avp.py

RealityKit on visionOS has no custom shaders, so what the Quest edition's shaders work out every frame is
baked here instead: the ground's colours into one texture, the water's into another, and the plants' vertex
colours into a short palette of plain materials. Meshes go into a small binary container (.ogm, described
at write_ogm) that the app reads straight into RealityKit meshes.

Axes are the app's: x east, y up, z south, so a point (x, y, z) here becomes (x, z, -y) there.
"""
import json
import os
import shutil
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen             # noqa: E402
import meshes          # noqa: E402
import export_godot    # noqa: E402
from gen import N, HALF, smoothstep, lerp    # noqa: E402

OUT = os.path.join(HERE, '..', 'OffsideGolf-AVP', 'OffsideGolfAVP', 'Course')
QUEST = os.path.join(HERE, '..', 'OffsideGolf', 'course')
GROUND_PX = 4096
WATER_PX = 2048
CELL_M = 256.0          # plants are merged into one mesh for every square of this size


def write_ogm(path, named):
    """named: list of (name, mesh). A mesh may carry 'n' (normals), 'uv' and 'mat' (one palette index a face).

    File: 'OGM1', count (u32), then for each mesh: name length (u16), name, vertex count (u32), index count
    (u32), flags (u8: 1 normals, 2 uvs, 4 face materials), positions (3 f32 each), normals, uvs (2 f32 each),
    indices (u32), face materials (u8 each). Little-endian throughout.
    """
    with open(path, 'wb') as f:
        f.write(b'OGM1' + struct.pack('<I', len(named)))
        for name, m in named:
            v = export_godot.to_godot(np.asarray(m['v']))
            idx = np.asarray(m['f'], dtype='<u4').ravel()
            n = export_godot.to_godot(m['n']) if 'n' in m else export_godot.vertex_normals(v, np.asarray(m['f']))
            n = np.array(n, dtype=np.float32)
            n[np.linalg.norm(n, axis=1) < 0.5] = (0, 1, 0)      # a vertex only degenerate faces touch: point it up
            flags = 1 | (2 if 'uv' in m else 0) | (4 if 'mat_index' in m else 0)
            nb = name.encode()
            f.write(struct.pack('<H', len(nb)) + nb + struct.pack('<IIB', len(v), len(idx), flags))
            f.write(v.astype('<f4').tobytes())
            f.write(np.asarray(n, dtype='<f4').tobytes())
            if 'uv' in m:
                f.write(np.asarray(m['uv'], dtype='<f4').tobytes())
            f.write(idx.tobytes())
            if 'mat_index' in m:
                f.write(np.asarray(m['mat_index'], dtype=np.uint8).tobytes())


def resample(A, size):
    """Grid A (N x N over the whole square) sampled at the centres of size x size pixels, row 0 south."""
    c = (np.arange(size) + 0.5) * (2 * HALF / size) - HALF
    u = (c + HALF) / gen.CELL
    i = np.clip(np.floor(u).astype(np.int64), 0, N - 2)
    f = (u - i).astype(np.float32)
    A = A.astype(np.float32)
    rows = A[:, i] * (1 - f) + A[:, i + 1] * f
    return rows[i, :] * (1 - f)[:, None] + rows[i + 1, :] * f[:, None]


def rgb(*c):
    return np.array(c, dtype=np.float32)


def bake_ground(F, size=GROUND_PX):
    """The ground's colours, as the Quest edition's terrain shader would draw them. North is up."""
    px = 2 * HALF / size
    c = ((np.arange(size) + 0.5) * px - HALF).astype(np.float32)
    X, Y = np.meshgrid(c, c)
    n1_grid = gen.fbm(gen.X / 60, gen.Y / 60, 2, seed=71)
    big = resample((gen.fbm(gen.X / 90, gen.Y / 90, 3, seed=140) * 0.5 + 0.5), size)
    fine = gen.vnoise(X / 2.2, Y / 2.2, seed=141).astype(np.float32)
    sand_grid = np.minimum(F['BK'], np.where(F['H'] < 2.6, F['DC'] - (25 + 5 * n1_grid), 1e3))
    fw = resample(np.minimum(F['FW'], F['TE']), size)
    gr = resample(F['GR'], size)
    sand = resample(sand_grid, size)
    jf = resample(F['JF'], size)
    h = resample(F['H'], size)
    gy, gx = np.gradient(F['H'].astype(np.float64), gen.CELL)
    up = resample(1.0 / np.sqrt(gx * gx + gy * gy + 1), size)

    def mix(a, b, t):
        return a + (b - a) * t[:, :, None]

    col = mix(rgb(44, 106, 36), rgb(64, 128, 44), smoothstep(0.35, 0.65, big))
    native = mix(rgb(124, 140, 62), rgb(96, 126, 52), fine)
    col = mix(col, native, smoothstep(-9.6, -6.4, jf))
    col = mix(col, np.broadcast_to(rgb(44, 78, 34), col.shape), smoothstep(-1.6, 1.6, jf))
    sandc = mix(rgb(240, 224, 176), rgb(226, 206, 154), fine)
    sandc = mix(sandc, np.broadcast_to(rgb(150, 132, 96), col.shape), 0.45 * smoothstep(0.45, 0.0, h))
    col = mix(col, sandc, smoothstep(0.3, -0.3, sand))
    rock = mix(rgb(112, 106, 98), rgb(156, 150, 138), 0.5 * (big + fine))
    col = mix(col, rock, smoothstep(0.64, 0.52, up))
    stripe = smoothstep(-0.25, 0.25, np.sin((X + Y) * 0.45))
    col = mix(col, mix(rgb(92, 170, 58), rgb(112, 192, 70), stripe), smoothstep(0.3, -0.3, fw))
    col = mix(col, np.broadcast_to(rgb(104, 178, 66), col.shape), smoothstep(1.9, 1.5, gr))
    mown = smoothstep(-0.3, 0.3, np.sin((X - Y) * 1.6))
    col = mix(col, mix(rgb(132, 210, 88), rgb(146, 222, 98), mown), smoothstep(0.15, -0.15, gr))
    col = col * (0.9 + 0.14 * fine)[:, :, None]
    return np.clip(col, 0, 255).astype(np.uint8)[::-1]


def bake_water(F, size=WATER_PX):
    """The water's colours by depth, with foam along the shore and under the waterfall. North is up."""
    px = 2 * HALF / size
    c = ((np.arange(size) + 0.5) * px - HALF).astype(np.float32)
    X, Y = np.meshgrid(c, c)
    depth = resample(F['W'] - F['H'], size)
    edge = np.maximum(np.abs(X), np.abs(Y))
    depth = np.maximum(depth, 5.0 * smoothstep(HALF - 70.0, HALF - 4.0, edge))
    d = np.clip(depth / 4.5, 0, 1)
    shallow, mid, deep = rgb(58, 194, 186), rgb(20, 150, 188), rgb(10, 84, 150)
    col = shallow + (mid - shallow) * smoothstep(0.0, 0.45, d)[:, :, None]
    col = col + (deep - col) * smoothstep(0.35, 1.0, d)[:, :, None]
    lace = gen.fbm(X / 3.0, Y / 3.0, 2, seed=150).astype(np.float32)
    foam = smoothstep(0.55, 0.75, (1 - smoothstep(0.0, 0.5, depth)) + lace * 0.45)
    col = col + (rgb(245, 252, 250) - col) * foam[:, :, None]
    return np.clip(col, 0, 255).astype(np.uint8)[::-1]


def kmeans(points, k, seed=1, rounds=12):
    rng = np.random.default_rng(seed)
    points = points.astype(np.float32)
    k = min(k, len(np.unique(points, axis=0)))
    centres = points[rng.choice(len(points), k, replace=False)]
    for _ in range(rounds):
        d = ((points[:, None, :] - centres[None, :, :]) ** 2).sum(axis=2)
        label = d.argmin(axis=1)
        for j in range(k):
            if (label == j).any():
                centres[j] = points[label == j].mean(axis=0)
    d = ((points[:, None, :] - centres[None, :, :]) ** 2).sum(axis=2)
    return centres, d.argmin(axis=1)


class Palette:
    """The plain colours every prop and plant is painted from: one RealityKit material each."""

    def __init__(self):
        self.colours = []

    def paint(self, m, k, seed=1):
        """Gives every face of mesh m one of k colours close to its vertex colours. Returns the indices."""
        face_col = m['col'][:, :3].astype(np.float32)[m['f']].mean(axis=1)
        if len(face_col) > 40000:
            sample = face_col[np.random.default_rng(seed).choice(len(face_col), 40000, replace=False)]
            centres, _ = kmeans(sample, k, seed)
            label = ((face_col[:, None, :] - centres[None, :, :]) ** 2).sum(axis=2).argmin(axis=1)
        else:
            centres, label = kmeans(face_col, k, seed)
        base = len(self.colours)
        self.colours += [[int(round(float(x))) for x in c] for c in centres]
        return (label + base).astype(np.uint8)


def main():
    os.makedirs(OUT, exist_ok=True)
    F, meta = gen.load()
    if not os.path.exists(os.path.join(QUEST, 'course.json')):
        export_godot.main()
    # the numbers the simulation reads are the Quest edition's, byte for byte
    for name in ('course.json', 'height.bin', 'water.bin', 'surface.bin', 'instances.bin'):
        shutil.copyfile(os.path.join(QUEST, name), os.path.join(OUT, name))

    chunks = meshes.terrain_chunks(F)
    write_ogm(os.path.join(OUT, 'terrain.ogm'), [(c['name'], c) for c in chunks])

    waters = []
    for m in meshes.water_meshes(F, meta):
        if m['name'] != 'waterfall':
            v = np.asarray(m['v'])
            m = dict(m, uv=np.stack([(v[:, 0] + HALF) / (2 * HALF), (v[:, 1] + HALF) / (2 * HALF)], axis=1))
        waters.append((m['name'], m))
    write_ogm(os.path.join(OUT, 'water.ogm'), waters)

    pal = Palette()
    protos = meshes.prototypes()
    named = []
    for name, k in (('flag', 2), ('tee_marker', 1), ('clubhouse', 5)):
        named.append((name, dict(protos[name], mat_index=pal.paint(protos[name], k))))
    br = export_godot.bridge_placement(F, meta)
    bridge = meshes.bridge(br['length'])
    named.append(('bridge', dict(bridge, mat_index=pal.paint(bridge, 2))))

    canopy = meshes.join(meshes.canopy_mesh(F, 3))
    canopy_paint = pal.paint(canopy, 6)
    cv = np.asarray(canopy['v'])
    cf = np.asarray(canopy['f'])
    cc = cv[cf].mean(axis=1)
    key = (np.floor((cc[:, 0] + HALF) / 320.0) * 10 + np.floor((cc[:, 1] + HALF) / 320.0)).astype(int)
    for k in np.unique(key):
        sel = key == k
        used, inv = np.unique(cf[sel], return_inverse=True)
        named.append(('canopy_%d' % k, dict(v=cv[used], f=inv.reshape(-1, 3), mat='foliage', mat_index=canopy_paint[sel])))

    # plants: every square of the island gets one mesh of everything growing in it, and a lighter one
    # (simpler trees and palms, nothing smaller) for when it is far away
    inst = meshes.scatter(F, meta)
    paint = {}
    for kind, k in (('palm', 3), ('palm_far', 3), ('tree', 3), ('tree_far', 3), ('bush', 2), ('fern', 2), ('rock', 2)):
        paint[kind] = pal.paint(protos[kind], k, seed=3)
    cells = {}
    for kind in ('palm', 'tree', 'bush', 'fern', 'rock'):
        a = inst[kind]
        ck = np.floor((a[:, 0] + HALF) / CELL_M).astype(int) * 10 + np.floor((a[:, 1] + HALF) / CELL_M).astype(int)
        for k in np.unique(ck):
            cells.setdefault(int(k), {})[kind] = a[ck == k]
    centres = {}
    counts = dict(near=0, far=0)
    for k, kinds in sorted(cells.items()):
        for level, wanted in (('near', (('palm', 'palm'), ('tree', 'tree'), ('bush', 'bush'), ('fern', 'fern'), ('rock', 'rock'))),
                              ('far', (('palm', 'palm_far'), ('tree', 'tree_far')))):
            parts, mats = [], []
            for kind, proto in wanted:
                if kind in kinds:
                    parts.append(meshes.instance_mesh(protos[proto], kinds[kind]))
                    mats.append(np.tile(paint[proto], len(kinds[kind])))
            if not parts:
                continue
            m = meshes.join(parts)
            named.append(('veg_%s_%d' % (level, k), dict(v=m['v'], f=m['f'], mat='foliage', mat_index=np.concatenate(mats))))
            counts[level] += len(m['f'])
        centres[str(k)] = [(k // 10 + 0.5) * CELL_M - HALF, -((k % 10 + 0.5) * CELL_M - HALF)]
    write_ogm(os.path.join(OUT, 'props.ogm'), named)

    gen.write_png(os.path.join(OUT, 'ground.png'), bake_ground(F))
    gen.write_png(os.path.join(OUT, 'water.png'), bake_water(F))
    with open(os.path.join(OUT, 'scene.json'), 'w') as fh:
        json.dump(dict(palette=pal.colours, veg_cells=centres, cell=CELL_M,
                       chunks=[dict(name=c['name'], lod=c['lod'], has_lod0=c['has_lod0'],
                                    centre=[float(c['v'][:, 0].mean()), float(-c['v'][:, 1].mean())]) for c in chunks]), fh)
    sizes = dict((n, os.path.getsize(os.path.join(OUT, n)) // 1024) for n in sorted(os.listdir(OUT)))
    print('wrote', os.path.normpath(OUT), sizes)
    print('palette %d colours, plants %d triangles near and %d far' % (len(pal.colours), counts['near'], counts['far']))


if __name__ == '__main__':
    main()
