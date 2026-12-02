"""Renders stills of the course from course.blend.

    blender -b course.blend -P render.py -- Cam_Island [width height]
    blender -b course.blend -P render.py -- all

Pictures go to renders/<camera>.png.
"""
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
args = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
sc = bpy.context.scene
SQUARE = ('Cam_Lagoon_Top', 'Cam_Top')
names = [o.name for o in bpy.data.objects if o.type == 'CAMERA'] if (not args or args[0] == 'all') else [args[0]]
for name in names:
    w, h = (int(args[1]), int(args[2])) if len(args) > 2 else ((1440, 1440) if name in SQUARE else (1920, 1080))
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.camera = bpy.data.objects[name]
    sc.render.filepath = os.path.join(HERE, 'renders', name + '.png')
    sc.render.image_settings.file_format = 'PNG'
    bpy.ops.render.render(write_still=True)
    print('wrote', sc.render.filepath)
