# From repository root: blender -b --factory-startup -P mac/tools/menu_frames.py -- wide
# Use classic instead of wide for 4:3. Append a layer name to render only that layer.
from pathlib import Path
import bpy as b, os, math, struct
from mathutils import Vector
D=os.path.dirname(__file__)
b.ops.wm.read_factory_settings(use_empty=True)
sc=b.context.scene
sc.render.engine='CYCLES'
sc.cycles.samples=14
sc.cycles.use_denoising=True
sc.cycles.max_bounces=3
sc.render.resolution_x=2562
sc.render.resolution_y=1440
sc.render.resolution_percentage=100
sc.view_settings.view_transform='Standard'
sc.world=b.data.worlds.new('Studio')
sc.world.color=(.019,.02,.023)
def mat(name,c,metal=0):
 m=b.data.materials.new(name);m.use_nodes=True
 n=m.node_tree.nodes; link=m.node_tree.links.new
 p=n.get('Principled BSDF')
 if not metal:
  e=n.new('ShaderNodeEmission');e.inputs[0].default_value=(*c,1);link(e.outputs[0],n.get('Material Output').inputs[0])
 else:
  p.inputs['Metallic'].default_value=metal;p.inputs['Roughness'].default_value=.35
  t=n.new('ShaderNodeTexCoord');noise=n.new('ShaderNodeTexNoise');noise.inputs['Scale'].default_value=1.35; noise.inputs['Detail'].default_value=4
  link(t.outputs['Object'],noise.inputs['Vector'])
  ramp=n.new('ShaderNodeValToRGB')
  for el,k,v in zip(ramp.color_ramp.elements,[.24,.75],[.32,1.52]):
   el.position=k; el.color=tuple(i*v for i in c)+(1,)
  link(noise.outputs[0],ramp.inputs[0]);link(ramp.outputs[0],p.inputs['Base Color'])
  bump=n.new('ShaderNodeBump');bump.inputs['Strength'].default_value=.32;bump.inputs['Distance'].default_value=.19
  link(noise.outputs[0],bump.inputs['Height']);link(bump.outputs[0],p.inputs['Normal'])
 return m
def steel(s):return mat('Gunmetal '+str(s),(s*.98,s*.99,s*1.02),.74)
iron=steel(.042);rim=steel(.077);shadow=steel(.012);edge=steel(.21);black=mat('Black',(.0005,.0006,.001));navy=mat('Glass',(.0013,.0017,.003));red=mat('Crimson',(.22,.003,.001));hot=mat('Signal',(.9,.008,.001));lime=mat('Lit',(.46,.93,.12));green=mat('Green',(.105,.47,.035));blue=mat('Blue',(.45,.59,.9));white=mat('White',(.86,.91,1))
def obj(name,data,m):
 o=b.data.objects.new(name,data);sc.collection.objects.link(o)
 if m:data.materials.append(m)
 return o
def bevel(o,v):
 if v:
  a=o.modifiers.new('Machined edges','BEVEL');a.segments=3;a.width=v;a.harden_normals=True
  if v>=.38 and o.data.materials[0] in (iron,rim):
   o.data.materials.append(edge);a.material=1
  o.modifiers.new('Normals','WEIGHTED_NORMAL')
def poly(points,z,h,m,v=0):
 if m in (shadow,iron,rim,edge) and v>=.38 and len(points)>=4:
  path=list(map(Vector,points));points=[]
  for i,q in enumerate(path):
   a=path[i-1]-q;c=path[(i+1)%len(path)]-q
   r=min(3.2 if v>=.8 else 1.8,a.length*.38,c.length*.38)
   if r<.66:points.append(q);continue
   for t in (0,.25,.5,.75,1):
    points.append(q+r*((1-t)**2*a.normalized()+t*t*c.normalized()))
 pts=[(x,-y) for x,y in points];N=len(pts)
 if sum(x*pts[(i+1)%N][1]-y*pts[(i+1)%N][0] for i,(x,y) in enumerate(pts))<0:pts.reverse()
 mesh=b.data.meshes.new('Plate')
 faces=[tuple(reversed(range(N))),tuple(range(N,2*N))]+[(i,(i+1)%N,(i+1)%N+N,i+N) for i in range(N)]
 mesh.from_pydata([(x,y,k) for k in (z-h,z) for x,y in pts],[],faces);mesh.update()
 bevel(obj('Plate',mesh,m),v)
def rect(x,y,r,d,z,m,c=0,v=0,h=1):
 a=[(x+c,y),(r-c,y),(r,y+c),(r,d-c),(r-c,d),(x+c,d),(x,d-c),(x,y+c)] if c else [(x,y),(r,y),(r,d),(x,d)]
 poly(a,z,h,m,v)
def disk(x,y,r,z,m,v=.5,s=32,h=2):
 b.ops.mesh.primitive_cylinder_add(vertices=s,radius=r,depth=h,location=(x,-y,z-h/2))
 o=b.context.object;o.data.materials.append(m);bevel(o,v)
def strip(path,w,z,m,v=.4,h=2):
 p=list(map(Vector,path))
 ns=[Vector((-a.y,a.x)).normalized() for a in [q-r for r,q in zip(p,p[1:])]]
 offsets=[(a+c)*w/(2*(1+a.dot(c))) for a,c in zip([ns[0]]+ns,ns+[ns[-1]])]
 poly([a+n for a,n in zip(p,offsets)]+[a-n for a,n in zip(p,offsets)][::-1],z,h,m,v)
def panel(l,t,r,d,m,z=1,trim=red):
 for i,(s,ma) in enumerate([(0,shadow),(.5,rim),(2.3,black),(4,trim),(4.85,m)]):
  rect(l+s,t+s,r-s,d-s,z+i*.36,ma,4-s*.48,.44 if i==1 else 0)
def pivot(x,y,r,z):
 for k,scale,m in [(0,1.12,shadow),(2,1,iron),(3,.92,shadow),(5,.86,rim)]:
  disk(x,y,r*scale,z+k,m,min(1.9,r*.15),48,4)
 for side in (-1,1):
  disk(x+side*r*.69,y-r*.27,r*.095,z+5.6,shadow,.2,6)
  disk(x+side*r*.69,y-r*.27,r*.049,z+6,edge,.15,6)
 for j in (0,1):
  w=r*(.48-.15*j);t=y+r*(-.86+j*.94)
  rect(x-w,t,x+w,t+r*.94,z+6,iron,1,.7,2)
  rect(x-w*.84,t+.1*r,x+w*.84,t+.84*r,z+6.25,black,.4)
  for i in range(4):
   a=t+r*(.12+i*.19)
   rect(x-w*.78,a,x+w*.78,a+.108*r,z+6.8,iron if i else rim,0,.24)
def cap(x,y,r,z):
 for i,(k,m) in enumerate([(1,shadow),(.9,rim),(.75,black),(.61,iron)]):
  poly([(x+math.cos(a*math.pi/3)*r*k,y+math.sin(a*math.pi/3)*r*k*.88) for a in range(6)],z+i*.7,2,m,.5)
def rail(x,y,sign,L):
 def P(a):return [(x+sign*u,y+v+(max(0,-u-62)*.21 if y<100 else 0)) for u,v in a]
 def A(a,z,m,v=.7):poly(P(a),z,3,m,v)
 A([(-L,-25),(-60,-25),(-54,-21),(-39,-21),(-28,-28),(-5,-28),(14,-9),(13,14),(-7,28),(-27,18),(-L,18)],7,shadow,1.3)
 A([(-L,-24),(-82,-24),(-74,-19),(-51,-19),(-40,-26),(-8,-26),(9,-9),(-9,-7),(-24,-13),(-L,-13)],10,rim,1)
 A([(-L,3),(-33,3),(-23,-6),(0,-6),(-4,17),(-22,19),(-31,13),(-L,13)],10,iron,1)
 for t in [-16,8]:
  strip(P([(-L,t),(-29,t)]),4.6,10.4,shadow,.25)
  for u in range(-L,-37,8):A([(u,t+2),(u+4,t-2),(u+8,t-2),(u+4,t+2)],10.7,rim,.14)
  for u in range(-65,-L,-57):
   for j in range(3):strip(P([(u+j*2.6,t-3),(u+j*2.6,t+3)]),1.55,11.4,iron,.4)
 strip(P([(-L,-23),(-83,-23),(-75,-18),(-51,-18),(-40,-25),(-9,-25),(5,-11)]),1.25,11.3,edge,.37)
 strip(P([(-L,-7),(-53,-7),(-46,-12)]),3,9,iron,.6)
 for u in [-37,-32,-27,-22]:
  A([(u,-17),(u+3,-21),(u+6,-21),(u+3,-17)],11.4,shadow,.2)
 for j in range(2):
  u=-49+j*12
  A([(u,-3),(u+10,-13),(u+21,-13),(u+11,-3)],12,iron)
  A([(u+3,-4),(u+11,-12),(u+18,-12),(u+10,-4)],12.2,black,.2)
def brace(p,w,z):
 w=w*1.52
 strip(p,w+2,z-2,shadow,1,4);strip(p,w,z,iron,1.1,3)
 strip(p,w*.62,z+.55,shadow,.42)
 strip(p,w*.48,z+.95,iron,.62)
def teeth(x,y,n):
 for i in range(n):
  u=x+i*8
  poly([(u,y+6),(u+6,y),(u+10,y),(u+4,y+6)],13.5,1,shadow,.15)
cam=obj('Orthographic',b.data.cameras.new('UI camera'),None);cam.location=(427,-240,850);cam.data.type='ORTHO';cam.data.ortho_scale=854;cam.data.clip_end=1600;sc.camera=cam
# Broad overhead key, with a tighter grazing beam aimed at the buttons
for kind,power in [('SUN',1.75),('AREA',165000)]:
 lamp=b.data.lights.new('Overhead '+kind,kind);lamp.energy=power
 if kind=='SUN': lamp.angle=math.radians(15)
 else:
  lamp.shape='RECTANGLE';lamp.size=1160;lamp.size_y=24;lamp.spread=math.radians(15)
 o=obj('Light',lamp,None);o.location=(427,55,184 if kind=='AREA' else 144)
 o.rotation_euler=(Vector((427,-404,0))-o.location).to_track_quat('-Z','Y').to_euler()
import sys
wide='wide' in sys.argv
I=107 if wide else 0
W=640+2*I
cam.location.x=W/2;cam.data.ortho_scale=W
sc.render.resolution_x=W*2;sc.render.resolution_y=960
sc.render.film_transparent=True
def bake(name):
 sc.render.filepath=str(Path.cwd()/'mac/art'/('menu-'+('wide-' if wide else 'classic-')+name+'.png'))
 if (sys.argv[-1]=='pause-controls' and name in ('game-end','game-pause','game-controls')) or (sys.argv[-1]=='briefing' and name.startswith('brief-')) or sys.argv[-1] in ('classic','wide',name) or (sys.argv[-1]=='game' and name.startswith('game-')):
  b.ops.render.render(write_still=True)
 for o in list(sc.objects):
  if o.type in ('MESH','CURVE'):b.data.objects.remove(o,do_unlink=True)
if sys.argv[-1]=='rally':
 from runpy import run_path
 run_path(str(Path(D)/'rally_flags.py'),init_globals=globals())
 sys.exit(0)

# Compact radio assembly anchored to the viewport, portrait aperture 60 x 56.
if sys.argv[-1] in ('radio','wide','classic'):
 panel(25,6,97,74,navy,trim=black)
 brace([(-8,32),(8,32),(16,40),(27,40)],8,6)
 for sign in (-1,1):
  def jaw(points):
   return [(x,40+sign*y) for x,y in points]
  brace(jaw([(26,0),(26,24),(36,34),(46,34),(50,37),(62,37),(66,34),(72,34)]),3.7,11)
  brace(jaw([(81,34),(89,34),(96,27),(96,17)]),2.6,10)
  cap(96,40+sign*17,3.8,14)
 pivot(26,40,8,18)
 bake('radio')
 if sys.argv[-1]=='radio':sys.exit(0)
def mount(x,side,y,top=39):
 def X(u):return x+side*u
 def arm(pts,w,z):brace([(X(u),v) for u,v in pts],w,z)
 # A shoulder clamped to a rail and a short retaining shoe.
 arm([(-x if side==1 else x-W,y),(-16,y),(0,y-16),(0,top+7),(12,top-5),(49,top-5),(55,top-10),(80,top-10),(87,top-5),(115,top-5),(122,top)],8,9)
 arm([(0,y-20),(0,y+26),(5,y+31),(5,y+48)],6,10)
 pivot(x,y-13,11,15)
 cap(X(5),y+46,7,15)
 for j in range(4):
  u=12+j*8
  strip([(X(u),top-3),(X(u+4),top-7)],3,13,rim,.3)
def board(left,right,y,h):
 panel(left,y,right,h,navy)
 mount(left,1,102,y)
 mount(right,-1,96,y)
board(28+I,W-28-I,39,369)
bake('dialog')
# Continuous bevel around the outside of the tabs, with no crossbars.
def tabbed(name,first,count,top,left,bottom):
 right=W-left
 pitch=(right-7-first)//count
 for d,width,z,material,v in [(3.5,7,2,black,0),(5,3.8,2.5,shadow,.45),(5,2.8,3,rim,.68),(0,1,4,red,0)]:
  l,r,t,h=left-d,right+d,top-d,bottom+d
  path=[(l,t+12),(l,t+5),(l+5,t)]
  for i in range(count):
   x=first+i*pitch-d
   end=first+(i+1)*pitch-16+d
   path.extend([(x,t),(x,t-25),(x+5,t-30),(end-4,t-30),(end,t-26),(end,t)])
  path.extend([(r-5,t),(r,t+5),(r,h-5),(r-5,h)])
  if name=='game-footer':
   step=(330 if wide else 233)+d
   path.extend([(step+5,h),(step,h+5),(step,442+d),(step-5,447+d)])
   h=447+d
  path.extend([(l+5,h),(l,h-5),(l,t+11)])
  strip(path,width,z,material,v)
 if name!='game-footer':
  for x,side in [(left-3,1),(right+3,-1)]:
   brace([(x-side*46,133),(x-side*16,133),(x,117),(x,86),(x+side*8,76)],8,9)
   brace([(x,117),(x,152),(x+side*4,156),(x+side*4,173)],5,10)
   pivot(x,117,10,14)
   cap(x+side*4,173,6,14)
  bake(name)
tabbed('options',56,6,74,32,365)
tabbed('lobby',264,3,74,32,365)
panel(40,70,355+I,369,navy);panel(364+I,70,W-40,337,navy)
mount(40,1,132,70);mount(W-40,-1,129,70)
for s in [-1,1]:
 x=360+I
 brace([(x+s*8,71),(x+s*19,61),(x+s*48,61),(x+s*53,66),(x+s*84,66)],6,10)
cap(360+I,68,9,14)
bake('browser')
board(47,W-47,69,374)
bake('missions')
# One fork holding the two central menu buttons.
for y in [360,438]:
 panel(I+230,y,I+430,y+31,black)
rail(I+87,377,1,I+102)
pivot(I+87,377,15,14)
brace([(I+87,377),(I+112,402),(I+183,402),(I+198,417)],13,10)
for sign,y in [(-1,375),(1,453)]:
 brace([(I+174,402),(I+190,402),(I+216,y),(I+231,y)],10,11)
 brace([(I+231,y),(I+246,y+sign*16),(I+271,y+sign*16),(I+277,y+sign*20),(I+292,y+sign*20),(I+300,y+sign*15)],6,11)
 pivot(I+231,y,10,14)
cap(I+180,402,10,14)
bake('title')

# Profile editor sits above the shaded settings screen.
cx=W//2
panel(cx-196,136,cx+196,344,navy)
for sign in (-1,1):
 x=cx+sign*196
 brace([(sign*W//2+cx,118),(x+sign*31,118),(x,149),(x,192),(x-sign*5,197),(x-sign*5,222)],8,9)
 brace([(x,149),(x-sign*14,135),(x-sign*44,135),(x-sign*53,127),(x-sign*91,127),(x-sign*98,134)],7,10)
 pivot(x,149,10,14)
 panel(cx+sign*92-84,290,cx+sign*92+84,326,black,5)
 brace([(x,266),(x,293),(x-sign*18,309),(x-sign*18,319),(x-sign*28,329),(x-sign*48,329)],6,10)
 cap(x-sign*18,309,8,14)
bake('profile')

# In-game overlays. Pause and End Mission use separate controls to accommodate hidden actions.
def console(half,top,bottom):
 panel(cx-half,top,cx+half,bottom,navy)
 for side in (-1,1):
  x=cx+side*half
  def arm(path,w=7):
   brace([(x-side*u,y) for u,y in path],w,11)
  y=top+20
  arm([(-W,y+19),(-44,y+19),(-35,y+14),(-15,y+14),(0,y)],8)
  arm([(0,y+43),(0,y),(19,top),(43,top),(50,top-6),(75,top-6),(81,top),(half-12 if half<114 else 101,top)])
  pivot(x,y,11,15)
  cap(x,y+43,6,14)
  arm([(0,bottom-48),(0,bottom-11),(13,bottom+1),(38,bottom+1),(44,bottom+6),(65,bottom+6),(71,bottom),(91,bottom)],6)
  cap(x,bottom-12,9,15)
  for i in range(3):
   u=side*(49+7*i)
   strip([(x-u,bottom+8),(x-u-side*3,bottom+4)],2.8,14,shadow,.2)
def control(x,y,half,height=30):
 panel(x-half,y,x+half,y+height,black,5)
 for s in (-1,1):
  a=x+s*half
  brace([(a-s*15,y+1),(a-s*5,y+1),(a,y+6),(a,y+height-6),(a-s*5,y+height-1),(a-s*15,y+height-1)],3,9)
  cap(a,y+height/2,4.7,12)
console(164,116,364)
bake('game-end')
console(278,48,432)
for y in range(100,356,32): control(cx,y,246,29)
control(cx,381,95,32)
bake('game-save')
console(251,62,418)
control(cx,365,92,32)
bake('game-objectives')
tabbed('game-footer',176,4,58,19,369)
# Lower corner clamps leave the score tabs and independent footer free.
for x,side,bottom in [(16,1,450),(W-16,-1,372)]:
 def shoe(path,w):
  brace([(x+side*u,bottom-v) for u,v in path],w,10)
 shoe([(-24,56),(-13,56),(0,43),(0,12),(12,0),(41,0),(47,-6),(71,-6),(78,0),(111,0)],8)
 shoe([(0,41),(0,69),(5,74),(5,91)],5)
 pivot(x,bottom-43,10,15)
 cap(x+side*5,bottom-91,6,14)
bake('game-footer')
console(119,208,272)
bake('game-loading')
console(143,84,396)
bake('game-pause')
control(cx,132,112,28)
control(cx,205,126,32)
bake('game-controls')

# Ready rooms: shared apertures for the four live feeds, transcript and goals.
def strand(points,r,m,z):
 data=b.data.curves.new('Tendon','CURVE')
 data.dimensions='3D';data.resolution_u=8;data.bevel_depth=r;data.bevel_resolution=3
 spline=data.splines.new('BEZIER');spline.bezier_points.add(len(points)-1)
 for q,(x,y,k) in zip(spline.bezier_points,points):
  q.co=(x,-y,z);q.radius=k
  q.handle_left_type=q.handle_right_type='AUTO'
 obj('Arc',data,m)
def growth(x,y,s,d,length):
 # A muscular root, a ribbed section and a finer twisting vein.
 def cord(pts,r,m,z):
  strand([(x+s*u,y+d*v,k) for u,v,k in pts],r,m,z)
 cord([(0,41,.05),(-3,25,.5),(-1,11,1.15),(7,1,1.38),(23,-3,.72),(length*.73,0,.96),(length,1,.04)],5.6,flesh,18)
 cord([(0,35,.05),(-6,13,.85),(6,-3,1),(24,-6,.62),(length*.72,1,.85),(length+10,0,.04)],1.55,vein,24)
 cord([(1,23,.05),(4,7,.9),(14,3,1),(25,1,.3),(36,-2,.05)],1.6,sinew,24)
 for j in range(7):
  a=14+j*2.35
  cord([(a-2,1,.15),(a,-2,.96),(a-1,-5,.4)],1.22,sinew,23)
 for u,v,r in ((3,6,3.8),(9,2,2.1),(1,14,1.4),(length*.72,-1,2.6)):
  o=obj('Nodule',bulb,None);o.location=(x+s*u,-y-d*v,22);o.scale=(r*.87,r,r*.74)

def fittings(x,y,s,d,length):
 def path(pts):return [(x+s*u,y+d*v) for u,v in pts]
 brace(path([(0,23),(0,10),(10,0),(length*.53,0),(length*.62,-4),(length*.85,-4),(length,0)]),5,10)
 cap(x,y+d*13,6,14)
 if race=='z' and (s==d or (x-I+y)%3==0):
  growth(x,y,s,d,length)

def window(l,t,r,bot,face=False):
 panel(l,t,r,bot,black if face else navy)
 for x,s in [(l,1),(r,-1)]:
  for y,d in [(t,1),(bot,-1)]:
   fittings(x,y,s,d,min(84,(r-l)*.4))
 if face:
  for y in range(t+12,bot-7,4):rect(l+8,y,r-8,y+.5,4,grid)
  for i in range(-9,10):
   h=1+abs(math.cos(i*.72))*4
   x=(l+r)/2+i*4
   rect(x,t+59-h,x+1,t+59+h,5,grid)
base_metals=(iron,rim,edge,shadow,navy,red)
for race in 'tpz':
 if race=='p':
  iron=mat('Yellow steel',(.57,.36,.016),.71);rim=mat('Yellow alloy',(.82,.56,.035),.68)
  edge=mat('Polished edge',(.99,.82,.22),.55);shadow=mat('Oxide',(.119,.067,.004),.67)
  red=mat('Amber inlay',(.42,.255,.006))
 elif race=='z':
  iron,rim,edge,shadow,navy,red=base_metals
  flesh=mat('Tissue',(.54,.134,.093),.18)
  vein=mat('Vein',(.20,.05,.17),.25)
  sinew=mat('Sinew',(.57,.21,.115),.24)
  b.ops.mesh.primitive_ico_sphere_add(subdivisions=2,radius=1)
  seed=b.context.object;bulb=seed.data;bulb.materials.append(mat('Cyst',(.62,.19,.175),.21))
  for f in bulb.polygons:f.use_smooth=True
  b.data.objects.remove(seed,do_unlink=True)
 grid=mat('Standby',{'t':(.006,.009,.012),'p':(.026,.019,.003),'z':(.022,.004,.014)}[race])
 # Original 640x480 ready-room coordinates, centered in both formats.
 def support(points):
  path=[(I+x,y) for x,y in points]
  brace(path,8,-2)
  pivot(*path[-2],9,13)
  if race=='z':
   strand([(x,y-4,1 if i<len(path)-1 else .08) for i,(x,y) in enumerate(path)],4,flesh,-6)
   strand([(x,y+(-7 if i%2 else 4),.84) for i,(x,y) in enumerate(path)],1.55,vein,-5)
 support([(-I,66),(12,66),(46,100)])
 support([(640+I,66),(628,66),(594,100)])
 support([(145,-10),(179,0),(208,28)])
 support([(508,-10),(472,0),(443,28)])
 support([(126,206),(153,227),(184,195)])
 support([(-I,229),(20,229),(42,253),(42,299)])
 support([(378,493),(346,456),(315,433)])
 for x,y in ((33,98),(183,26),(338,26),(479,98)):
  window(I+x,y,I+x+128,y+118,True)
 window(I+179,167,I+463,311)
 # The shoulder below the transcript leaves the heading at its original height.
 for j,(s,ma) in enumerate([(0,shadow),(.7,rim),(2.6,black),(4,red),(5,navy)]):
  poly([(I+x,y) for x,y in [(25+s,304+s),(37+s,292+s),(145-s*.4,292+s),(184-s*.4,330+s),(265-s,330+s),(275-s,340+s),(275-s,459-s),(265-s,469-s),(36+s,469-s),(25+s,458-s)]],2+j*.4,1,ma,.48 if j==1 else 0)
 for x,y,s,d in ((25,292,1,1),(25,469,1,-1),(275,469,-1,-1),(275,330,-1,1)):
  fittings(I+x,y,s,d,62)
 control(I+374,402,76,32)
 if race=='z':
  # Long, uneven tendrils cross the seams while leaving bare steel exposed.
  for x,y,length in [(179,311,284),(25,469,250),(179,167,284),(33,98,128),(479,216,128),(298,434,152)]:
   strand([(I+x+u*length,y+v,k) for u,v,k in [(0,0,.03),(.22,2,.61),(.35,-1,1.22),(.47,0,.58),(.60,2,.95),(.84,0,.12)]],3.4,flesh,17)
   strand([(I+x+u*length,y+v,k) for u,v,k in [(.15,0,.1),(.26,-2,.75),(.39,4,1),(.5,1,.65),(.64,-2,.95),(.94,1,.1)]],1.3,vein,21)
  growth(I+298,402,1,1,56)
  growth(I+450,434,-1,-1,51)
  for x,y,k in [(33,98,118),(338,26,118),(463,167,144),(25,304,155),(275,335,126)]:
   strand([(I+x+u,y+k*t,r) for u,t,r in [(0,0,.08),(-2,.23,.74),(1,.46,1),(-2,.74,.43),(0,1,.06)]],3.7,flesh,18)
   strand([(I+x+u,y+k*t,r) for u,t,r in [(0,0,.2),(4,.28,.84),(-6,.56,.97),(2,.84,.83),(0,1,.12)]],1.3,vein,23)
 bake('brief-'+race)
