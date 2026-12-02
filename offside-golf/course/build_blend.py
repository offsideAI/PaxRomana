"""Builds Offside Island in Blender from the same meshes the game uses, and saves course.blend.

    blender -b --factory-startup -P build_blend.py

Run export_godot.py first: the ground's material reads the splat map it writes.
"""
import math
import os
import sys
import time

import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen       # noqa: E402
import meshes    # noqa: E402

T0 = time.time()
MATS = {}


def log(msg):
    print('[%5.1fs] %s' % (time.time() - T0, msg), flush=True)


def lin(c):
    """sRGB bytes to the linear colour Blender's nodes want."""
    c = np.asarray(c, dtype=np.float64) / 255.0
    return tuple(np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4))


# ---------------------------------------------------------------- node helpers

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
    if isinstance(v, bpy.types.NodeSocket):
        nt.links.new(v, inp)
    elif isinstance(v, (int, float)):
        inp.default_value = v
    elif len(v) == 3 and len(inp.default_value) == 4:
        inp.default_value = (v[0], v[1], v[2], 1.0)
    else:
        inp.default_value = v


def mixc(nt, fac, a, b):
    n = nd(nt, 'ShaderNodeMix', data_type='RGBA', blend_type='MIX')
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
    return n.outputs[0]


HAZE = (0.50, 0.70, 0.92)


def add_haze(nt, bsdf, out, reach=8000.0, amount=0.7):
    cam = nd(nt, 'ShaderNodeCameraData')
    e = fmath(nt, 'EXPONENT', fmath(nt, 'MULTIPLY', cam.outputs['View Distance'], -1.0 / reach))
    fac = fmath(nt, 'MULTIPLY', fmath(nt, 'SUBTRACT', 1.0, e), amount)
    em = nd(nt, 'ShaderNodeEmission')
    put(nt, em.inputs['Color'], HAZE)
    mx = nd(nt, 'ShaderNodeMixShader')
    nt.links.new(fac, mx.inputs[0])
    nt.links.new(bsdf.outputs[0], mx.inputs[1])
    nt.links.new(em.outputs[0], mx.inputs[2])
    nt.links.new(mx.outputs[0], out.inputs['Surface'])


# ---------------------------------------------------------------- materials
# The colours here are the ones the game's shaders use too (OffsideGolf/shaders).

COL = dict(
    rough0=(44, 106, 36), rough1=(64, 128, 44), native0=(124, 140, 62), native1=(96, 126, 52),
    floor=(44, 78, 34), fair0=(92, 170, 58), fair1=(112, 192, 70), fringe=(104, 178, 66),
    green0=(132, 210, 88), green1=(146, 222, 98), sand0=(240, 224, 176), sand1=(226, 206, 154),
    rock0=(112, 106, 98), rock1=(156, 150, 138),
    shallow=(64, 214, 200), mid=(20, 150, 188), deep=(10, 84, 150), foam=(245, 252, 250),
)


def mat_terrain(splat_path):
    nt, bsdf, out = _mat('terrain')
    img = bpy.data.images.load(splat_path)
    img.colorspace_settings.name = 'Non-Color'
    img.alpha_mode = 'CHANNEL_PACKED'
    img.pack()
    tex = nd(nt, 'ShaderNodeTexImage', image=img, interpolation='Cubic', extension='EXTEND')
    nt.links.new(nd(nt, 'ShaderNodeTexCoord').outputs['UV'], tex.inputs['Vector'])
    sep = nd(nt, 'ShaderNodeSeparateColor')
    nt.links.new(tex.outputs['Color'], sep.inputs[0])
    fair, putt, sand, wild = sep.outputs[0], sep.outputs[1], sep.outputs[2], tex.outputs['Alpha']
    geo = nd(nt, 'ShaderNodeNewGeometry')
    pos = geo.outputs['Position']
    xyz = nd(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(pos, xyz.inputs[0])
    nrm = nd(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(geo.outputs['True Normal'], nrm.inputs[0])

    n_big = noise(nt, pos, 0.09, 3.0)
    n_fine = noise(nt, pos, 1.6, 2.0)
    col = mixc(nt, framp(nt, n_big, 0.35, 0.65), lin(COL['rough0']), lin(COL['rough1']))
    native = mixc(nt, framp(nt, n_fine, 0.3, 0.7), lin(COL['native0']), lin(COL['native1']))
    col = mixc(nt, framp(nt, wild, 0.26, 0.34), col, native)
    col = mixc(nt, framp(nt, wild, 0.46, 0.54), col, lin(COL['floor']))
    wet = framp(nt, xyz.outputs['Z'], 0.45, 0.0)
    sandc = mixc(nt, framp(nt, n_fine, 0.3, 0.7), lin(COL['sand0']), lin(COL['sand1']))
    sandc = mixc(nt, fmath(nt, 'MULTIPLY', wet, 0.45), sandc, lin((150, 132, 96)))
    col = mixc(nt, framp(nt, sand, 0.47, 0.53), col, sandc)
    rock = mixc(nt, framp(nt, noise(nt, pos, 0.35, 4.0), 0.35, 0.7), lin(COL['rock0']), lin(COL['rock1']))
    col = mixc(nt, framp(nt, nrm.outputs['Z'], 0.64, 0.52), col, rock)
    stripe = fmath(nt, 'SINE', fmath(nt, 'ADD', fmath(nt, 'MULTIPLY', xyz.outputs['X'], 0.45),
                                     fmath(nt, 'MULTIPLY', xyz.outputs['Y'], 0.45)))
    fairc = mixc(nt, framp(nt, stripe, -0.25, 0.25), lin(COL['fair0']), lin(COL['fair1']))
    col = mixc(nt, framp(nt, fair, 0.47, 0.53), col, fairc)
    col = mixc(nt, framp(nt, putt, 0.31, 0.35), col, lin(COL['fringe']))
    fine = fmath(nt, 'SINE', fmath(nt, 'SUBTRACT', fmath(nt, 'MULTIPLY', xyz.outputs['X'], 1.6),
                                   fmath(nt, 'MULTIPLY', xyz.outputs['Y'], 1.6)))
    greenc = mixc(nt, framp(nt, fine, -0.3, 0.3), lin(COL['green0']), lin(COL['green1']))
    col = mixc(nt, framp(nt, putt, 0.485, 0.515), col, greenc)
    nt.links.new(col, bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = 0.92
    bump = nd(nt, 'ShaderNodeBump')
    bump.inputs['Strength'].default_value = 0.25
    bump.inputs['Distance'].default_value = 0.08
    nt.links.new(n_fine, bump.inputs['Height'])
    nt.links.new(bump.outputs[0], bsdf.inputs['Normal'])
    add_haze(nt, bsdf, out)


def mat_water():
    nt, bsdf, out = _mat('water')
    a = nd(nt, 'ShaderNodeAttribute', attribute_name='Col')
    sep = nd(nt, 'ShaderNodeSeparateColor')
    nt.links.new(a.outputs['Color'], sep.inputs[0])
    depth, foam = sep.outputs[0], sep.outputs[1]
    pos = nd(nt, 'ShaderNodeNewGeometry').outputs['Position']
    col = mixc(nt, framp(nt, depth, 0.0, 0.45), lin(COL['shallow']), lin(COL['mid']))
    col = mixc(nt, framp(nt, depth, 0.35, 1.0), col, lin(COL['deep']))
    lace = noise(nt, pos, 0.9, 3.0, 0.6)
    edge = framp(nt, fmath(nt, 'ADD', foam, fmath(nt, 'MULTIPLY', fmath(nt, 'SUBTRACT', lace, 0.5), 0.9)), 0.55, 0.75)
    col = mixc(nt, edge, col, lin(COL['foam']))
    nt.links.new(col, bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = 0.07
    bsdf.inputs['IOR'].default_value = 1.33
    ripple = nd(nt, 'ShaderNodeBump')
    ripple.inputs['Strength'].default_value = 0.22
    ripple.inputs['Distance'].default_value = 0.12
    nt.links.new(noise(nt, pos, 0.55, 3.0, 0.55), ripple.inputs['Height'])
    nt.links.new(ripple.outputs[0], bsdf.inputs['Normal'])
    add_haze(nt, bsdf, out)


def mat_waterfall():
    nt, bsdf, out = _mat('waterfall')
    uv = nd(nt, 'ShaderNodeTexCoord').outputs['UV']
    mp = nd(nt, 'ShaderNodeMapping')
    nt.links.new(uv, mp.inputs['Vector'])
    mp.inputs['Scale'].default_value = (9.0, 0.7, 1.0)
    streak = noise(nt, mp.outputs[0], 2.2, 4.0, 0.6)
    a = nd(nt, 'ShaderNodeAttribute', attribute_name='Col')
    sep = nd(nt, 'ShaderNodeSeparateColor')
    nt.links.new(a.outputs['Color'], sep.inputs[0])
    white = framp(nt, fmath(nt, 'ADD', streak, fmath(nt, 'MULTIPLY', sep.outputs[1], 0.45)), 0.5, 0.95)
    col = mixc(nt, white, lin((120, 200, 220)), (1.0, 1.0, 1.0))
    nt.links.new(col, bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = 0.35
    try:
        nt.links.new(col, bsdf.inputs['Emission Color'])
        bsdf.inputs['Emission Strength'].default_value = 0.25
    except KeyError:
        pass


def mat_foliage():
    nt, bsdf, out = _mat('foliage')
    a = nd(nt, 'ShaderNodeAttribute', attribute_name='Col')
    pos = nd(nt, 'ShaderNodeNewGeometry').outputs['Position']
    leaves = noise(nt, pos, 1.4, 3.0, 0.6)
    hsv = nd(nt, 'ShaderNodeHueSaturation')
    nt.links.new(a.outputs['Color'], hsv.inputs['Color'])
    nt.links.new(fmath(nt, 'ADD', fmath(nt, 'MULTIPLY', leaves, 0.7), 0.65), hsv.inputs['Value'])
    hsv.inputs['Saturation'].default_value = 1.08
    nt.links.new(hsv.outputs[0], bsdf.inputs['Base Color'])
    bsdf.inputs['Roughness'].default_value = 0.8
    bump = nd(nt, 'ShaderNodeBump')
    bump.inputs['Strength'].default_value = 0.6
    bump.inputs['Distance'].default_value = 0.3
    nt.links.new(leaves, bump.inputs['Height'])
    nt.links.new(bump.outputs[0], bsdf.inputs['Normal'])
    try:
        bsdf.inputs['Subsurface Weight'].default_value = 0.0
    except KeyError:
        pass
    add_haze(nt, bsdf, out)


# ---------------------------------------------------------------- objects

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


def np_object(name, coll, m, smooth=True, colour='srgb', loc=(0, 0, 0), rotz=0.0):
    v = np.asarray(m['v'], dtype=np.float32)
    f = np.asarray(m['f'], dtype=np.int32)
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(v))
    me.vertices.foreach_set('co', v.ravel())
    me.loops.add(f.size)
    me.loops.foreach_set('vertex_index', f.ravel())
    me.polygons.add(len(f))
    me.polygons.foreach_set('loop_start', np.arange(0, f.size, 3, dtype=np.int32))
    try:
        me.polygons.foreach_set('loop_total', np.full(len(f), 3, dtype=np.int32))
    except Exception:
        pass
    me.materials.append(MATS[m['mat']])
    if 'col' in m:
        c = m['col'].astype(np.float32) / 255.0
        if colour == 'srgb':
            c[:, :3] = np.where(c[:, :3] <= 0.04045, c[:, :3] / 12.92, ((c[:, :3] + 0.055) / 1.055) ** 2.4)
        ca = me.color_attributes.new('Col', 'FLOAT_COLOR', 'POINT')
        ca.data.foreach_set('color', c.ravel())
    if 'uv' in m:
        layer = me.uv_layers.new(name='UVMap')
        layer.data.foreach_set('uv', np.asarray(m['uv'], dtype=np.float32)[f.ravel()].ravel())
    me.update(calc_edges=True)
    if smooth:
        me.shade_smooth()
    ob = bpy.data.objects.new(name, me)
    ob.location = loc
    ob.rotation_euler = (0, 0, rotz)
    coll.objects.link(ob)
    return ob


SUN_AZ = math.radians(-58.0)      # the sun stands in the south-east
SUN_EL = math.radians(50.0)
SKY_STRENGTH = 0.42
SUN_ENERGY = 5.2
CLOUD_BRIGHT = 20.0


def make_world_and_sun(coll):
    sc = bpy.context.scene
    world = bpy.data.worlds.new('Sky') if not bpy.data.worlds else bpy.data.worlds[0]
    sc.world = world
    if world.node_tree is None or len(world.node_tree.nodes) == 0:
        world.use_nodes = True
    nt = world.node_tree
    nt.nodes.clear()
    out = nd(nt, 'ShaderNodeOutputWorld')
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
    view = nd(nt, 'ShaderNodeTexCoord').outputs['Generated']
    norm = nd(nt, 'ShaderNodeVectorMath', operation='NORMALIZE')
    nt.links.new(view, norm.inputs[0])
    sp = nd(nt, 'ShaderNodeSeparateXYZ')
    nt.links.new(norm.outputs[0], sp.inputs[0])
    zz = fmath(nt, 'ADD', fmath(nt, 'MAXIMUM', sp.outputs['Z'], 0.0), 0.12)
    plane = nd(nt, 'ShaderNodeCombineXYZ')
    nt.links.new(fmath(nt, 'DIVIDE', sp.outputs['X'], zz), plane.inputs['X'])
    nt.links.new(fmath(nt, 'DIVIDE', sp.outputs['Y'], zz), plane.inputs['Y'])
    puffs = noise(nt, plane.outputs[0], 1.0, 6.0, 0.55)
    cover = fmath(nt, 'MULTIPLY', framp(nt, puffs, 0.58, 0.74), framp(nt, sp.outputs['Z'], 0.03, 0.22))
    cloud = mixc(nt, framp(nt, puffs, 0.60, 0.95), (0.62, 0.66, 0.74), (1.0, 1.0, 1.0))
    scale = nd(nt, 'ShaderNodeVectorMath', operation='SCALE')
    nt.links.new(cloud, scale.inputs[0])
    scale.inputs['Scale'].default_value = CLOUD_BRIGHT
    bgs = []
    for sat, val in ((1.6, 0.85), (0.7, 1.0)):     # what the camera sees; what lights the scene
        tint = nd(nt, 'ShaderNodeHueSaturation')
        tint.inputs['Saturation'].default_value = sat
        tint.inputs['Value'].default_value = val
        nt.links.new(sky.outputs[0], tint.inputs['Color'])
        bg = nd(nt, 'ShaderNodeBackground')
        nt.links.new(mixc(nt, fmath(nt, 'MULTIPLY', cover, 0.92), tint.outputs[0], scale.outputs[0]),
                     bg.inputs['Color'])
        bg.inputs['Strength'].default_value = SKY_STRENGTH
        bgs.append(bg)
    pick = nd(nt, 'ShaderNodeMixShader')
    nt.links.new(nd(nt, 'ShaderNodeLightPath').outputs['Is Camera Ray'], pick.inputs[0])
    nt.links.new(bgs[1].outputs[0], pick.inputs[1])
    nt.links.new(bgs[0].outputs[0], pick.inputs[2])
    nt.links.new(pick.outputs[0], out.inputs['Surface'])

    light = bpy.data.lights.new('Sun', 'SUN')
    light.energy = SUN_ENERGY
    light.color = (1.0, 0.95, 0.86)
    light.angle = math.radians(1.5)
    ob = bpy.data.objects.new('Sun', light)
    ob.location = (0, 0, 600)
    ob.rotation_euler = sun_dir.to_track_quat('Z', 'Y').to_euler()
    coll.objects.link(ob)


def camera(coll, name, pos, look, lens=35.0, ortho=None):
    cam = bpy.data.cameras.new(name)
    cam.lens = lens
    cam.clip_start = 0.3
    cam.clip_end = 30000
    if ortho:
        cam.type = 'ORTHO'
        cam.ortho_scale = ortho
    ob = bpy.data.objects.new(name, cam)
    ob.location = pos
    d = Vector(look) - Vector(pos)
    ob.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    coll.objects.link(ob)
    return ob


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
    sc.view_settings.exposure = -0.1


def main():
    reset_scene()
    F, meta = gen.load()
    H = F['H']
    splat = os.path.join(gen.CACHE, 'splat.png')
    if not os.path.exists(splat):
        raise SystemExit('run export_godot.py first: %s is missing' % splat)
    mat_terrain(splat)
    mat_water()
    mat_waterfall()
    mat_foliage()

    c_ter, c_wat, c_veg, c_det, c_cam = (collection(n) for n in ('Terrain', 'Water', 'Vegetation', 'Details',
                                                                 'Camera_and_light'))
    # the ground, as one mesh at full detail (the game has it in chunks)
    idx = np.arange(gen.N)
    dry = H - F['W']
    mx = np.maximum(np.maximum(dry[:-1, :-1], dry[:-1, 1:]), np.maximum(dry[1:, :-1], dry[1:, 1:]))
    v, f, rj, ri = meshes.grid_mesh(idx, idx, H, mx > -0.5)
    uv = np.stack([(v[:, 0] + gen.HALF) / (2 * gen.HALF) + 0.5 / 1024, (v[:, 1] + gen.HALF + 0.625) / (2 * gen.HALF)],
                  axis=1)
    np_object('Island', c_ter, meshes.mesh(v, f, 'terrain', uv=uv))
    log('ground: %d triangles' % len(f))

    for m in meshes.water_meshes(F, meta):
        np_object(m['name'].capitalize(), c_wat, m, colour='raw')
    log('water')

    protos = meshes.prototypes()
    inst = meshes.scatter(F, meta)
    np_object('Canopy', c_veg, meshes.join(meshes.canopy_mesh(F, 2)))
    for kind in ('palm', 'tree', 'bush', 'fern', 'rock'):
        np_object(kind.capitalize() + 's', c_veg, meshes.instance_mesh(protos[kind], inst[kind]))
        log('%s: %d' % (kind, len(inst[kind])))

    for h in meta['holes']:
        pin = h['pin']
        np_object('Flag_%02d' % h['n'], c_det, protos['flag'], smooth=False, loc=pin, rotz=0.6 * h['n'])
        cup = meshes.tube([(0, 0, 0.004), (0, 0, 0.006)], [0.054, 0.054], 16, (12, 12, 12), cap=True)
        np_object('Cup_%02d' % h['n'], c_det, cup, smooth=False, loc=pin)
        tee, t0 = np.array(h['tee'][:2]), np.array(h['tee_dir'])
        side = np.array([-t0[1], t0[0]])
        for sgn in (-1, 1):
            p = tee + t0 * 1.2 + side * 2.6 * sgn
            np_object('TeeMarker_%02d' % h['n'], c_det, protos['tee_marker'],
                      loc=(p[0], p[1], float(gen.tri_height(H, p[0], p[1]))))
    ch = meta['clubhouse']
    np_object('Clubhouse', c_det, protos['clubhouse'], smooth=False,
              loc=(ch[0], ch[1], float(gen.tri_height(H, ch[0], ch[1])) - 0.1))
    import export_godot
    br = export_godot.bridge_placement(F, meta)
    np_object('Bridge', c_det, meshes.bridge(br['length']), smooth=False, loc=br['pos'], rotz=br['yaw'])
    log('details')

    make_world_and_sun(c_cam)
    hz = lambda x, y: float(gen.tri_height(H, x, y))
    lg = meta['lagoon']
    h9, h18, h1, h6 = (meta['holes'][k] for k in (8, 17, 0, 5))
    bpy.context.scene.camera = camera(c_cam, 'Cam_Island', (-760, -980, 560), (0, 40, 10), lens=32)
    camera(c_cam, 'Cam_Lagoon_Top', (lg[0] + 2, lg[1] + 6, 175), (lg[0] + 2, lg[1] + 6.2, 12), lens=40)
    camera(c_cam, 'Cam_Lagoon', (lg[0] - 95, lg[1] - 80, 46), (lg[0] + 8, lg[1] + 30, 22), lens=30)
    t9 = h9['tee']
    camera(c_cam, 'Cam_Hole9_Tee', (t9[0] - 9, t9[1] + 1.5, t9[2] + 2.4), (h9['pin'][0], h9['pin'][1] + 14, 15), lens=24)
    t18 = h18['tee']
    camera(c_cam, 'Cam_Hole18_Tee', (t18[0] + 10, t18[1] + 4, t18[2] + 3.0), (h18['pin'][0], h18['pin'][1], 2), lens=24)
    t1, d1 = h1['tee'], h1['tee_dir']
    camera(c_cam, 'Cam_Hole1_Tee', (t1[0] - d1[0] * 6, t1[1] - d1[1] * 6, t1[2] + 2.0),
           (t1[0] + d1[0] * 200, t1[1] + d1[1] * 200, t1[2] + 6), lens=22)
    g6 = h6['green']
    camera(c_cam, 'Cam_Green6', (g6[0] - 34, g6[1] - 12, g6[2] + 5.5), (g6[0] + 4, g6[1], g6[2] + 0.5), lens=30)
    camera(c_cam, 'Cam_East_Coast', (640, -330, 120), (380, 40, 0), lens=28)
    camera(c_cam, 'Cam_Top', (0, 0, 2000), (0, 0.01, 0), ortho=1300)
    render_settings()
    path = os.path.join(HERE, 'course.blend')
    bpy.ops.wm.save_as_mainfile(filepath=path)
    log('saved %s, %d objects' % (path, len(bpy.data.objects)))


main()
