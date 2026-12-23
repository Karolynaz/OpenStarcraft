# From the project root: blender -b --factory-startup -P mac/tools/menu_frames.py -- rally
# Use the actual profile dialog's studio, ribbed rails, fasteners and materials.
sc.render.resolution_x=sc.render.resolution_y=192
cam.location.x=427
cam.location.y=-404
cam.data.ortho_scale=128
sc.cycles.samples=32
x,y=427,404
brace([(x,y+27),(x,y+60)],8,7)
rect(x-9,y+40,x+9,y+48,10,iron,2,1,4)
# Black enamel and a recessed crimson keyline.
rect(x-37,y-58,x+37,y+39,10,shadow,6,1,4)
before_face=set(sc.objects)
rect(x-35,y-56,x+35,y+37,11,black,5)
rect(x-31,y-53,x+31,y+34,12,red,4)
rect(x-28,y-50,x+28,y+31,13,black,3)
face=set(sc.objects)-before_face
for sign in (-1,1):
 def rail(path,width):
  brace([(x+sign*u,y+v) for u,v in path],width,17)
 rail([(13,-57),(29,-57),(37,-49),(37,-28),(40,-25),(40,6),(37,9),(37,30),(29,38),(14,38)],6)
 pivot(x+sign*37,y-49,6.6,20)
 cap(x+sign*37,y+30,5.2,20)
# Three solid ochre chevrons. Keep the gaps open at native resolution.
ochre=mat('Dark yellow enamel',(.54,.318,.008))
for top in (-44,-21,2):
 poly([(x+u,y+top+v) for u,v in [(-21,0),(0,9),(21,0),(21,12),(0,21),(-21,12)]],14,1,ochre)
sc.render.filepath=str(Path(D).parent/'art'/'rally.png')
b.ops.render.render(write_still=True)

# Only the inset and chevrons are shared with the organic marker.
hardware=[o for o in sc.objects if o.type=='MESH' and o not in face and o.active_material!=ochre]
for o in hardware:
 o.hide_render=True
frame=set(sc.objects)
def tissue(name,colour):
 m=mat(name,colour,.08)
 p=m.node_tree.nodes.get('Principled BSDF')
 p.inputs['Metallic'].default_value=0
 p.inputs['Roughness'].default_value=.31
 p.inputs['Emission Color'].default_value=(*colour,1)
 p.inputs['Emission Strength'].default_value=.24
 return m

flesh=tissue('Carapace',(.22,.038,.023))
vein=tissue('Sinew',(.39,.093,.028))
root=tissue('Creep',(.082,.009,.033))
def strand(points,r,m,z):
 c=b.data.curves.new('Tendril','CURVE')
 c.dimensions='3D'
 c.bevel_depth=r
 c.bevel_resolution=4
 s=c.splines.new('BEZIER')
 s.bezier_points.add(len(points)-1)
 for p,(u,v,size) in zip(s.bezier_points,points):
  p.co=(x+u,-y-v,z)
  p.radius=size
  p.handle_left_type=p.handle_right_type='AUTO'
 obj('Growth',c,m)

# Two curved chitin wings meet at a tapered stem.
for sign in (-1,1):
 def wing(points,r,m,z):
  strand([(sign*u,v,size) for u,v,size in points],r,m,z)
 wing([(-5,-56,.36),(23,-56,.8),(36,-45,1),(36,-16,.9),(37,15,1),(29,33,1),(9,40,.9),(0,56,.2)],8,root,16)
 wing([(-3,-55,.05),(21,-57,.65),(36,-46,1),(35,-25,.65),(40,-4,.95),(34,21,.72),(26,34,.98),(9,39,.7),(0,59,.05)],6,flesh,24)
 wing([(8,-54,.02),(25,-55,.52),(37,-43,1),(45,-30,.01)],4,vein,30)
 for i in range(3):
  v=-38+21*i+sign*2
  wing([(30,v,.01),(36,v+7,1),(44,v+11,.84),(46,v+22,.01)],5,root,28)
  wing([(30,v,.01),(36,v+7,.88),(42,v+11,.75),(46,v+21,.01)],4,flesh,32)
  wing([(30,v,.01),(34,v+7,.7),(41,v+13,.46),(44,v+19,.01)],2,vein,36)
 wing([(39,8,.01),(35,25,.75),(24,34,1),(9,38,.44),(0,49,.01)],3,vein,32)
 wing([(29,28,.02),(23,37,.9),(13,42,.75),(8,52,.01)],3.8,flesh,29)
strand([(0,33,.85),(0,43,1),(-1,53,.65),(0,62,.02)],7,root,20)
strand([(-9,35,.01),(-2,42,.96),(1,51,.7),(0,62,.02)],4.5,flesh,32)
strand([(7,37,.01),(2,43,.9),(-1,48,.5),(0,60,.02)],2,vein,37)
sc.render.filepath=str(Path(D).parent/'art'/'rally-zerg.png')
b.ops.render.render(write_still=True)
for o in set(sc.objects)-frame:
 b.data.objects.remove(o,do_unlink=True)

for o in hardware:
 o.hide_render=False

# Retain the bevels, lighting and brushed finish of the original alloy.
for m,level in [(shadow,.12),(iron,.56),(rim,.81),(edge,1)]:
 ramp=next(n for n in m.node_tree.nodes if n.type=='VALTORGB').color_ramp
 for e,k in zip(ramp.elements,(.55,1.35)):
  e.color=tuple(level*k*v for v in (1,.56,.065))+(1,)
 p=m.node_tree.nodes.get('Principled BSDF')
 p.inputs['Emission Color'].default_value=(1,.49,.028,1)
 p.inputs['Emission Strength'].default_value=level*.26

# A luminous blue inset, with the brightest strips by the emitter edges.
blue_edge=mat('Emitter',(.038,.46,1))
rect(x-31,y-53,x+31,y+34,12.25,blue_edge,4)
for i in range(12):
 t=(1-i/12)**3
 glass=mat('Blue projection',(.002+.008*t,.027+.16*t,.15+.58*t))
 rect(x-28+i,y-50+i,x+28-i,y+31-i,13.04+i*.06,glass,max(0,3-i),h=.05)
scan=mat('Scan lines',(.013,.18,.55))
for v in range(-46,31,5):
 rect(x-26,y+v,x+26,y+v+.65,13.86,scan,h=.05)
sc.render.filepath=str(Path(D).parent/'art'/'rally-protoss.png')
b.ops.render.render(write_still=True)
