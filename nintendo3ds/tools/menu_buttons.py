# Renders the 3DS menu buttons, dialog frame, fields and arrows in Blender and
# packs them into art/buttons.rgba5551 (256x256, tiled for the 3DS GPU).
# From nintendo3ds/: Blender -b --factory-startup -P tools/menu_buttons.py -- /tmp/buttons.png
# Shapes and metals come from the Mac's mac/tools/menu_frames.py, so both ports
# share one look. Keep the regions below in step with include/button_skin.h.
import array, math, sys
from pathlib import Path
import bpy as b
from mathutils import Vector
ROOT = Path(__file__).resolve().parents[2]
SIZE, SCALE = 256, 4
source = (ROOT/'mac/tools/menu_frames.py').read_text()
exec(compile(source.split('cam=obj(')[0], 'menu_frames.py', 'exec'), globals())

sc.cycles.samples = 48
sc.render.resolution_x = sc.render.resolution_y = SIZE*SCALE
sc.render.film_transparent = True
sc.world.color = (.09, .095, .105)
cam = obj('Orthographic', b.data.cameras.new('UI camera'), None)
cam.location = (SIZE/2, -SIZE/2, 400)
cam.data.type = 'ORTHO'
cam.data.ortho_scale = SIZE
cam.data.clip_end = 900
sc.camera = cam
for power, angle, spread in ((3.4, (-52, -14, 0), 12), (.9, (38, 26, 0), 40)):
    lamp = b.data.lights.new('Key', 'SUN')
    lamp.energy, lamp.angle = power, math.radians(spread)
    o = obj('Key', lamp, None)
    # Light from the upper left, as in the original interface art.
    o.rotation_euler = [math.radians(-a) for a in angle]

# Brighter than on the desktop: 25 px buttons on a dim handheld screen.
steels = dict(iron=steel(.15), rim=steel(.27), edge=steel(.55), shadow=steel(.02))
golds = dict(iron=mat('Yellow steel', (.62, .40, .03), .7), rim=mat('Yellow alloy', (.86, .60, .07), .66),
             edge=mat('Polished', (1, .86, .32), .55), shadow=mat('Oxide', (.10, .055, .004), .6))
fleshes = dict(iron=mat('Tissue', (.42, .12, .09), .15), rim=mat('Sinew', (.60, .22, .13), .2),
               edge=mat('Ridge', (.82, .42, .27), .15), shadow=mat('Vein', (.09, .02, .05), .2))
fills = {'normal': mat('Fill', (.0016, .0022, .0045)), 'hot': mat('Fill hot', (.040, .0045, .003)),
         'off': mat('Fill off', (.0022, .0024, .003))}
lines = {'normal': mat('Line', (.26, .006, .003)), 'hot': mat('Line hot', (1, .075, .012)), 'off': mat('Line off', (.018, .02, .025))}
gold_line = mat('Amber', (.46, .26, .01)); gold_hot = mat('Amber hot', (1, .72, .10))
glow = mat('Glow', (.13, .010, .005))

def use(metals):
    globals().update(metals)

def frame(x, y, w, h, c, line, fill, z=0):
    """Machined rim, dark gap, signal line and backing."""
    rect(x, y, x+w, y+h, z, shadow, c, .3, 2)
    rect(x+.6, y+.6, x+w-.6, y+h-.6, z+2, rim, c-.2, .75, 2)
    rect(x+3, y+3, x+w-3, y+h-3, z+2.4, black, c-1.2)
    rect(x+4, y+4, x+w-4, y+h-4, z+2.8, line, c-1.6)
    rect(x+5, y+5, x+w-5, y+h-5, z+3.2, fill, c-2)

def button(x, y, style, state):
    w, h = 64, 32
    metals = {'steel': steels, 'gold': golds, 'flesh': fleshes}[style]
    if state == 'off':
        metals = dict(metals, rim=metals['iron'], edge=metals['iron'])
    use(metals)
    line = lines[state]
    if style == 'gold' and state != 'off':
        line = gold_hot if state == 'hot' else gold_line
    frame(x, y, w, h, 5, line, fills[state])
    if state == 'hot':
        rect(x+7, y+7, x+w-7, y+h-7, 3.4, glow, 2)
        rect(x+9, y+9, x+w-9, y+h-9, 3.6, fills['hot'], 1)
    # Clamps stay inside the 12 px corners, which are never stretched.
    for sx, ox in ((1, x), (-1, x+w)):
        for sy, oy in ((1, y), (-1, y+h)):
            P = lambda pts: [(ox+sx*u, oy+sy*v) for u, v in pts]
            poly(P([(0, 11), (0, 4.4), (4.4, 0), (11, 0), (9, 3.4), (5.6, 3.4), (3.4, 5.6), (3.4, 9)]), 5.4, 3, iron, .6)
            strip(P([(1.5, 9.5), (1.5, 5), (5, 1.5), (9.5, 1.5)]), .9, 5.8, edge, .15, 1)
            if style == 'flesh':
                for u, v, r in ((3.2, 3.2, 2.3), (7.6, 1.9, 1.35), (1.9, 7.6, 1.35)):
                    disk(ox+sx*u, oy+sy*v, r, 7, rim, r*.5, 16, 2)
            else:
                disk(ox+sx*3.6, oy+sy*3.6, 1.15, 6.4, shadow, .2, 12, 1)

def panel_frame(x, y, w, h):
    use(steels)
    rect(x+3, y+3, x+w-3, y+h-3, 0, shadow, 7, .3, 2)
    rect(x+3.6, y+3.6, x+w-3.6, y+h-3.6, 2, rim, 6.8, .8, 2)
    rect(x+6.4, y+6.4, x+w-6.4, y+h-6.4, 2.4, black, 5.4)
    rect(x+8, y+8, x+w-8, y+h-8, 2.8, lines['normal'], 4.8)
    rect(x+9, y+9, x+w-9, y+h-9, 3.2, fills['normal'], 4.4)
    # Armour inside the 32 px corners.
    for sx, ox in ((1, x), (-1, x+w)):
        for sy, oy in ((1, y), (-1, y+h)):
            P = lambda pts: [(ox+sx*u, oy+sy*v) for u, v in pts]
            poly(P([(0, 30), (0, 9), (9, 0), (30, 0), (26, 5), (24, 7.4), (12, 7.4), (7.4, 12), (7.4, 24), (5, 26)]), 6, 4, iron, .9)
            strip(P([(1.8, 27), (1.8, 9.8), (9.8, 1.8), (27, 1.8)]), 1.1, 6.5, edge, .2, 1)
            strip(P([(5.2, 23), (5.2, 11.2), (11.2, 5.2), (23, 5.2)]), 1.2, 6.3, shadow, .15, 1)
            disk(ox+sx*8, oy+sy*8, 3.6, 8, shadow, .4, 24, 3)
            disk(ox+sx*8, oy+sy*8, 2.7, 9, rim, .7, 24, 3)
            for i in range(3):
                u = 15+i*3.6
                strip(P([(u, 4.6), (u+1.8, 1.4)]), 1.1, 7, shadow, .1, 1)

def field(x, y, hot):
    use(steels)
    rect(x, y, x+32, y+24, 0, lines['hot'] if hot else iron, 2, 0, 1)
    rect(x+1, y+1, x+31, y+23, .5, fills['hot'] if hot else fills['off'], 1.5, 0, 1)

def arrow(x, y, side, hot):
    use(steels)
    P = lambda k: [(x+12+side*(u*k), y+12+v*k) for u, v in ((-4.5, -7), (6, 0), (-4.5, 7), (-1.6, 0))]
    poly(P(1.25), 1, 2, shadow, .3)
    poly(P(1), 3, 2, lines['hot'] if hot else mat('Arrow', (.62, .05, .012)), 0)

for row, style in enumerate(('steel', 'gold', 'flesh')):
    for col, state in enumerate(('normal', 'hot', 'off')):
        button(1+col*66, 1+row*34, style, state)
panel_frame(1, 104, 96, 96)
for i in range(2):
    field(100+i*34, 104, i)
for i in range(4):
    arrow(100+i*26, 130, -1 if i < 2 else 1, i % 2)

preview = sys.argv[-1]
sc.render.filepath = preview
sc.render.image_settings.file_format = 'PNG'
sc.render.image_settings.color_mode = 'RGBA'
b.ops.render.render(write_still=True)
image = b.data.images.load(preview)
px = array.array('f', [0])*(len(image.pixels))
image.pixels.foreach_get(px)
W = SIZE*SCALE
out = array.array('H', [0])*(SIZE*SIZE)
flat = array.array('f', [0])*(SIZE*SIZE*4)
for y in range(SIZE):
    for x in range(SIZE):
        total = [0.]*4
        for sy in range(SCALE):
            for sx in range(SCALE):
                i = ((W-1-(y*SCALE+sy))*W+x*SCALE+sx)*4
                a = px[i+3]
                for c in range(3): total[c] += px[i+c]*a
                total[3] += a
        a = total[3]/SCALE**2
        # One-bit alpha: edge pixels are blended against black.
        rgb = [min(1, total[c]/SCALE**2) for c in range(3)]
        if a < .5: rgb = [0, 0, 0]
        value = int(rgb[0]*31+.5) << 11 | int(rgb[1]*31+.5) << 6 | int(rgb[2]*31+.5) << 1 | (a >= .5)
        m = 0
        for bit in range(3): m |= (x >> bit & 1) << 2*bit | (y >> bit & 1) << 2*bit+1
        out[((y//8)*(SIZE//8)+x//8)*64+m] = value
        i = ((SIZE-1-y)*SIZE+x)*4
        for c in range(3): flat[i+c] = (value >> (11, 6, 1)[c] & 31)/31
        flat[i+3] = value & 1
(ROOT/'nintendo3ds/art/buttons.rgba5551').write_bytes(out.tobytes())
small = b.data.images.new('atlas', SIZE, SIZE, alpha=True)
small.pixels.foreach_set(flat)
small.filepath_raw = str(Path(preview).with_name('buttons-1x.png'))
small.file_format = 'PNG'
small.save()
