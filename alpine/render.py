"""Renders stills or the drone flight from village.blend.

    blender -b village.blend -P render.py -- still Cam_Hero [width height] [frame]
    blender -b village.blend -P render.py -- flight [width height] [first last]

Stills go to renders/<camera>.png (the drone camera: renders/drone_<frame>.png). The flight is written
as numbered PNG frames in renders/frames/, skipping any that already exist, so an interrupted render
can be resumed; join them with:

    ffmpeg -y -framerate 24 -i renders/frames/%04d.png -c:v libx264 -pix_fmt yuv420p -crf 17 renders/drone_flight.mp4
"""
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
args = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
sc = bpy.context.scene
mode = args[0] if args else 'still'

if mode == 'still':
    cam = args[1] if len(args) > 1 else 'Cam_Hero'
    if len(args) > 3:
        sc.render.resolution_x, sc.render.resolution_y = int(args[2]), int(args[3])
    frame = int(args[4]) if len(args) > 4 else 1
    sc.camera = bpy.data.objects[cam]
    sc.frame_set(frame)
    name = cam if cam != 'Drone' else 'drone_%04d' % frame
    sc.render.filepath = os.path.join(HERE, 'renders', name + '.png')
    sc.render.image_settings.file_format = 'PNG'
    bpy.ops.render.render(write_still=True)
    print('wrote', sc.render.filepath)
else:
    if len(args) > 2:
        sc.render.resolution_x, sc.render.resolution_y = int(args[1]), int(args[2])
    first = int(args[3]) if len(args) > 3 else sc.frame_start
    last = int(args[4]) if len(args) > 4 else sc.frame_end
    sc.camera = bpy.data.objects['Drone']
    sc.frame_start, sc.frame_end = first, last
    sc.render.image_settings.file_format = 'PNG'
    sc.render.filepath = os.path.join(HERE, 'renders', 'frames', '')
    sc.render.use_overwrite = False
    bpy.ops.render.render(animation=True)
    print('frames', first, 'to', last, 'done')
