"""Writes the course for the game: meshes as .glb, heights, surface types and hole data.

    python export_godot.py            # into ../OffsideGolf/course/

Godot's axes are x east, y up, z south, so a point (x, y, z) here becomes (x, z, -y) there.
"""
import json
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen       # noqa: E402
import meshes    # noqa: E402

OUT = os.path.join(HERE, '..', 'OffsideGolf', 'course')


def vertex_normals(v, f):
    n = np.zeros_like(v, dtype=np.float64)
    fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    for k in range(3):
        np.add.at(n, f[:, k], fn)
    ln = np.linalg.norm(n, axis=1)
    ln[ln < 1e-12] = 1
    return (n / ln[:, None]).astype(np.float32)


def to_godot(a):
    return np.stack([a[:, 0], a[:, 2], -a[:, 1]], axis=1).astype(np.float32)


def write_glb(path, named):
    """named: list of (node name, mesh). One node and one mesh each."""
    blob = bytearray()
    views, accessors, gmeshes, nodes, materials = [], [], [], [], []
    mat_index = {}

    def add(arr, target, comp, kind, normalized=False, minmax=False):
        while len(blob) % 4:
            blob.append(0)
        data = np.ascontiguousarray(arr).tobytes()
        views.append(dict(buffer=0, byteOffset=len(blob), byteLength=len(data), target=target))
        blob.extend(data)
        acc = dict(bufferView=len(views) - 1, componentType=comp, count=len(arr), type=kind)
        if normalized:
            acc['normalized'] = True
        if minmax:
            acc['min'] = [float(x) for x in arr.min(0)]
            acc['max'] = [float(x) for x in arr.max(0)]
        accessors.append(acc)
        return len(accessors) - 1

    for name, m in named:
        v = to_godot(m['v'])
        f = m['f'].astype(np.uint32)
        n = to_godot(m['n']) if 'n' in m else vertex_normals(v, f)
        attrs = dict(POSITION=add(v, 34962, 5126, 'VEC3', minmax=True), NORMAL=add(n, 34962, 5126, 'VEC3'))
        if 'uv' in m:
            uv = np.stack([m['uv'][:, 0], 1 - m['uv'][:, 1]], axis=1).astype(np.float32)
            attrs['TEXCOORD_0'] = add(uv, 34962, 5126, 'VEC2')
        if 'col' in m:
            attrs['COLOR_0'] = add(m['col'].astype(np.uint8), 34962, 5121, 'VEC4', normalized=True)
        if m['mat'] not in mat_index:
            mat_index[m['mat']] = len(materials)
            materials.append(dict(name=m['mat'], doubleSided=m['mat'] != 'terrain',
                                  pbrMetallicRoughness=dict(baseColorFactor=[1, 1, 1, 1], metallicFactor=0,
                                                            roughnessFactor=0.9)))
        gmeshes.append(dict(name=name, primitives=[dict(attributes=attrs, indices=add(f.ravel(), 34963, 5125, 'SCALAR'),
                                                        material=mat_index[m['mat']])]))
        nodes.append(dict(name=name, mesh=len(gmeshes) - 1))
    while len(blob) % 4:
        blob.append(0)
    doc = dict(asset=dict(version='2.0', generator='OffsideGolf course exporter'), scene=0,
               scenes=[dict(nodes=list(range(len(nodes))))], nodes=nodes, meshes=gmeshes, materials=materials,
               accessors=accessors, bufferViews=views, buffers=[dict(byteLength=len(blob))])
    js = json.dumps(doc, separators=(',', ':')).encode()
    js += b' ' * (-len(js) % 4)
    with open(path, 'wb') as fh:
        fh.write(struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)))
        fh.write(struct.pack('<II', len(js), 0x4E4F534A) + js)
        fh.write(struct.pack('<II', len(blob), 0x004E4942) + bytes(blob))


def gpos(p):
    return [round(float(p[0]), 3), round(float(p[2]), 3), round(float(-p[1]), 3)]


def bridge_placement(F, meta):
    """Where the 11th crosses the stream."""
    h = meta['holes'][10]
    pts = np.array(h['path'])
    P, S = gen.catmull([p[:2] for p in pts], 1.0)
    d = gen.bilinear(F['DST'], P[:, 0], P[:, 1])
    k = int(np.argmin(d))
    tg = P[min(k + 3, len(P) - 1)] - P[max(k - 3, 0)]
    tg /= np.hypot(*tg)
    length = 22.0
    ends = [P[k] - tg * length / 2, P[k] + tg * length / 2]
    z = max(float(gen.tri_height(F['H'], e[0], e[1])) for e in ends) + 0.25
    return dict(pos=[float(P[k][0]), float(P[k][1]), z], yaw=float(np.arctan2(tg[1], tg[0])), length=length)


def main():
    os.makedirs(OUT, exist_ok=True)
    F, meta = gen.load()
    H = F['H']

    chunks = meshes.terrain_chunks(F)
    write_glb(os.path.join(OUT, 'terrain.glb'), [(c['name'], c) for c in chunks])
    water = meshes.water_meshes(F, meta)
    write_glb(os.path.join(OUT, 'water.glb'), [(m['name'], m) for m in water])
    protos = meshes.prototypes()
    br = bridge_placement(F, meta)
    named = ([(k, v) for k, v in protos.items()] + [(m['name'], m) for m in meshes.canopy_mesh(F, 3)]
             + [('bridge', meshes.bridge(br['length']))])
    write_glb(os.path.join(OUT, 'props.glb'), named)

    # heights and water levels, row 0 at the north edge (Godot's -z), as the collider wants them
    H[::-1].astype('<f4').tofile(os.path.join(OUT, 'height.bin'))
    F['W'][::-1].astype('<f4').tofile(os.path.join(OUT, 'water.bin'))
    # raw bytes, so Godot reads them exactly as written instead of importing them as compressed textures
    np.ascontiguousarray(F['T'][::-1]).tofile(os.path.join(OUT, 'surface.bin'))
    sp = meshes.splat(F)
    sp.tofile(os.path.join(OUT, 'splat.bin'))
    gen.write_png(os.path.join(gen.CACHE, 'splat.png'), sp)
    gen.write_png(os.path.join(OUT, 'map.png'), gen.course_map(F, meta, numbers=False))

    inst = meshes.scatter(F, meta)
    offsets = {}
    with open(os.path.join(OUT, 'instances.bin'), 'wb') as fh:
        pos = 0
        for kind in ('palm', 'tree', 'bush', 'fern', 'rock'):
            a = inst[kind]
            g = np.stack([a[:, 0], a[:, 2], -a[:, 1], a[:, 3], a[:, 4], a[:, 5]], axis=1).astype('<f4')
            fh.write(g.tobytes())
            offsets[kind] = [pos, len(g)]
            pos += g.size
        t = inst['trunks']
        g = np.stack([t[:, 0], t[:, 2], -t[:, 1], t[:, 3], t[:, 4]], axis=1).astype('<f4')
        fh.write(g.tobytes())
        offsets['trunks'] = [pos, len(g)]

    holes = []
    for h in meta['holes']:
        holes.append(dict(n=h['n'], par=h['par'], name=h['name'], length=h['length'], tee=gpos(h['tee']),
                          tee_dir=[h['tee_dir'][0], -h['tee_dir'][1]], green=gpos(h['green']), green_r=h['green_r'],
                          pin=gpos(h['pin']), path=[gpos(p) for p in h['path']]))
    wf = meta['waterfall']
    doc = dict(n=gen.N, cell=gen.CELL, half=gen.HALF, mask_n=gen.MN, par=meta['par'], length=meta['length'],
               type_names=meta['type_names'], z_lagoon=meta['z_lagoon'], holes=holes, instances=offsets,
               clubhouse=gpos([meta['clubhouse'][0], meta['clubhouse'][1],
                               float(gen.tri_height(H, *meta['clubhouse']))]),
               bridge=dict(pos=gpos(br['pos']), yaw=br['yaw'], length=br['length']),
               waterfall=dict(lip=gpos(wf['lip']), foot=gpos(wf['foot'])),
               chunks=[dict(name=c['name'], lod=c['lod'], has_lod0=c['has_lod0'],
                            centre=[float(c['v'][:, 0].mean()), float(-c['v'][:, 1].mean())]) for c in chunks])
    with open(os.path.join(OUT, 'course.json'), 'w') as fh:
        json.dump(doc, fh)
    sizes = dict((n, os.path.getsize(os.path.join(OUT, n)) // 1024) for n in sorted(os.listdir(OUT))
                 if not n.endswith('.import'))
    print('wrote', os.path.normpath(OUT), sizes)


if __name__ == '__main__':
    main()
