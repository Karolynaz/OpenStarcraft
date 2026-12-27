# Menu metalwork for the two 3DS screens, at one Mac logical pixel per 3DS pixel.
# From the repository root:
#   blender -b --factory-startup -P nintendo3ds/tools/menu_layers.py -- [layer ...]
# The metals, bevels, joints and panels are the Mac ones: everything above the
# camera in mac/tools/menu_frames.py is executed here unchanged.
import bpy as b, math, sys
from pathlib import Path
from mathutils import Vector
import numpy as np

HERE=Path(__file__).resolve().parent
ART=HERE.parent/'art/menu'
ART.mkdir(parents=True,exist_ok=True)
MAC=HERE.parents[1]/'mac/tools/menu_frames.py'
source=MAC.read_text()
exec(compile(source[:source.index("cam=obj('Orthographic'")],str(MAC),'exec'),globals())
# Ready-room windows and the organic growth share the Mac definitions too.
exec(compile(source[source.index('def strand('):source.index('base_metals=')],str(MAC),'exec'),globals())

wanted=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
SCALE=4
sc.render.film_transparent=True
sc.cycles.samples=20
cam=obj('Orthographic',b.data.cameras.new('UI camera'),None)
cam.data.type='ORTHO';cam.data.clip_end=1600;sc.camera=cam
lamps=[]
for kind,power in [('SUN',1.75),('AREA',165000)]:
 lamp=b.data.lights.new('Overhead '+kind,kind);lamp.energy=power
 if kind=='SUN':lamp.angle=math.radians(15)
 else:
  lamp.shape='RECTANGLE';lamp.size=1160;lamp.size_y=24;lamp.spread=math.radians(15)
 lamps.append(obj('Light',lamp,None))

def bake(name,w=320,h=240,top=0):
 """Render the current scene as the w x h layer whose first row is `top`."""
 if not wanted or name in wanted:
  # Keep the Mac rig: its beam meets the buttons at the foot of the screen.
  lift=-190
  for lamp in lamps:
   lamp.location=(w/2,55-lift,184 if lamp.data.type=='AREA' else 144)
   lamp.rotation_euler=(Vector((w/2,-404-lift,0))-lamp.location).to_track_quat('-Z','Y').to_euler()
  cam.location=(w/2,-(top+h/2),850);cam.data.ortho_scale=max(w,h)
  sc.render.resolution_x=w*SCALE;sc.render.resolution_y=h*SCALE
  big=str(ART/(name+'.big.png'))
  sc.render.filepath=big
  b.ops.render.render(write_still=True)
  image=b.data.images.load(big);image.colorspace_settings.name='Non-Color'
  px=np.empty(w*h*SCALE*SCALE*4,np.float32);image.pixels.foreach_get(px)
  px=px.reshape(h*SCALE,w*SCALE,4)
  b.data.images.remove(image);Path(big).unlink()
  alpha=px[...,3:]
  px=np.concatenate([px[...,:3]*alpha,alpha],2).reshape(h,SCALE,w,SCALE,4).mean((1,3))
  a=px[...,3:]
  px[...,:3]=np.where(a>0,px[...,:3]/np.maximum(a,1e-6),0)
  out=b.data.images.new(name,w,h,alpha=True);out.colorspace_settings.name='Non-Color'
  out.pixels.foreach_set(px.astype(np.float32).ravel())
  out.filepath_raw=str(ART/(name+'.png'));out.file_format='PNG';out.save()
  b.data.images.remove(out)
 for o in list(sc.objects):
  if o.type in ('MESH','CURVE'):b.data.objects.remove(o,do_unlink=True)

# ---- Shared pieces ---------------------------------------------------------
def button(l,t,r,d):panel(l,t,r,d,black,5)

def hang(x,side,top,drop=30,reach=66):
 """Short arm from the upper edge, a joint on the corner and a retaining shoe."""
 def arm(pts,w,z):brace([(x+side*u,v) for u,v in pts],w,z)
 arm([(reach-16,-10),(reach-16,top-9),(reach-24,top-1),(16,top-1),(9,top+2),(0,top+11)],5,9)
 arm([(reach-24,top-1),(reach,top-1),(reach+6,top+2)],3.4,10)
 arm([(0,top+10),(0,top+drop),(3,top+drop+3),(3,top+drop+15)],4,10)
 pivot(x,top+11,8,14)
 cap(x+side*3,top+drop+14,5,14)
 for j in range(3):
  u=20+j*6
  strip([(x+side*u,top+1),(x+side*(u+3),top-3)],2.2,13,rim,.3)

def legs(buttons,joints,t,d):
 """Footer buttons on jointed legs that rise from the lower edge."""
 for l,r in buttons:button(l,t,r,d)
 for x,left,right in joints:
  brace([(x,252),(x,d+1)],5.5,8)
  for side,has in ((-1,left),(1,right)):
   if not has:continue
   def arm(pts,w,z):brace([(x+side*u,v) for u,v in pts],w,z)
   arm([(0,d-2),(7,d+3),(24,d+3),(28,d),(39,d)],3.6,10)
   arm([(0,t+12),(0,t+8),(8,t),(20,t),(24,t-3),(35,t-3),(39,t)],3.2,10)
   for j in range(3):
    u=11+j*4
    strip([(x+side*u,d+4.5),(x+side*(u+2),d+1.5)],1.7,14,rim,.2)
  brace([(x,t+12),(x,d)],4,9)
  pivot(x,d-1,7.4,14)
  cap(x,t+9,4.4,14)

FOOT=(194,222)
# One, two and three buttons share a row; the layer starts at y=184.
legs([(104,216)],[(104,0,1),(216,1,0)],*FOOT);bake('footer1',320,56,184)
legs([(42,154),(166,278)],[(160,1,1),(42,0,1),(278,1,0)],*FOOT);bake('footer2',320,56,184)
legs([(14,104),(115,205),(216,306)],[(109.5,1,1),(210.5,1,1)],*FOOT);bake('footer3',320,56,184)

# ---- Screen rim ------------------------------------------------------------
def frame(W):
 H=240
 # Slim outer rails.
 for pts in ([(0,1.4),(W,1.4)],[(0,H-1.4),(W,H-1.4)],[(1.4,0),(1.4,H)],[(W-1.4,0),(W-1.4,H)]):
  strip(pts,4.4,2,shadow,.3);strip(pts,2.6,3,iron,.5)
 for s in (0,1):
  def X(x):return W-x if s else x
  def P(points):return [(X(x),y) for x,y in points]
  # Upper gusset, upper joint and the plate that leaves it along the edge.
  poly(P([(0,0),(33,0),(28,6),(22,8),(8,22),(6,30),(0,35)]),6,3,shadow,1)
  poly(P([(0,0),(29,0),(25,4),(18,6),(6,18),(4,26),(0,30)]),7.5,3,iron,1)
  pivot(X(9),9,8,11)
  cap(X(22),3.5,3.6,10)
  strip(P([(26,2.2),(52,2.2),(56,3.6),(78,3.6),(82,2.2),(106,2.2)]),5,6,shadow,.6)
  strip(P([(28,1.8),(53,1.8),(57,3.2),(77,3.2),(81,1.8),(104,1.8)]),3.2,8,iron,.7)
  for i in range(4):strip([(X(60+i*4),1),(X(62+i*4),5)],1.5,10,rim,.2)
  # Side clamps with their small hex bolts.
  poly(P([(0,48),(3,50),(6,56),(6,70),(3,76),(0,78)]),6,3,shadow,.8)
  poly(P([(0,51),(2.4,53),(4.6,58),(4.6,68),(2.4,73),(0,75)]),7.5,3,iron,.7)
  cap(X(3),63,3.7,10)
  for a,d in ((92,120),(126,146),(154,184)):
   strip([(X(1.8),a),(X(1.8),d)],4.6,6,shadow,.5);strip([(X(1.6),a+2),(X(1.6),d-2)],3,7.6,iron if a!=126 else rim,.6)
  cap(X(3),192,3.7,10)
  # Lower joint.
  poly(P([(0,204),(3,207),(6,219),(18,232),(30,235),(34,H),(0,H)]),6,3,shadow,1)
  poly(P([(0,209),(2.6,211),(4.6,221),(17,235),(28,237),(30,H),(0,H)]),7.5,3,iron,.9)
  pivot(X(8),H-8,6.4,11)
  strip(P([(32,H-2),(60,H-2),(64,H-3.4),(84,H-3.4),(88,H-2),(118,H-2)]),4.6,6,shadow,.6)
  strip(P([(34,H-1.7),(61,H-1.7),(65,H-3),(83,H-3),(87,H-1.7),(116,H-1.7)]),3,8,iron,.7)
frame(320);bake('rim-bottom')
frame(400);bake('rim-top',400)

# ---- Windows ---------------------------------------------------------------
L,R,T,D=14,306,24,186
def board(l=L,r=R,t=T,d=D):
 panel(l,t,r,d,navy);hang(l,1,t);hang(r,-1,t)
board();bake('board')

# The red line runs along pixel centres, which keeps it one pixel thick.
# The Mac outline: one continuous bevel around tabs that stay open below.
def tabbed(first,count,top,left,right,bottom,rise=20,gap=12,widths=None):
 pitch=(right-6+gap-first)/count
 spans=[(round(first+i*pitch),round(first+(i+1)*pitch)-gap) for i in range(count)]
 if widths:spans=[(first+sum(widths[:i])+gap*i,first+sum(widths[:i+1])+gap*i) for i in range(count)]
 for d,width,z,material,v in [(3.5,7,2,black,0),(5,3.8,2.5,shadow,.45),(5,2.8,3,rim,.68),(-.5,1,4,red,0)]:
  l,r,t,h=left-d,right+d,top-d,bottom+d
  path=[(l,t+12),(l,t+4),(l+4,t)]
  for start,stop in spans:
   x,end=start-d,stop+d
   path.extend([(x,t),(x,t-rise+4),(x+4,t-rise),(end-4,t-rise),(end,t-rise+4),(end,t)])
  path.extend([(r-4,t),(r,t+4),(r,h-4),(r-4,h),(l+4,h),(l,h-4),(l,t+11)])
  strip(path,width,z,material,v)
  if material is red:poly(path[1:-1],3.9,1,navy)
 for x,side in [(left-3,1),(right+3,-1)]:
  def arm(pts,w,z):brace([(x+side*u,v) for u,v in pts],w,z)
  arm([(-24,top+38),(-6,top+38),(0,top+32),(0,top+10),(4,top+2)],4.6,9)
  arm([(0,top+30),(0,top+54),(2,top+56),(2,top+68)],3.4,10)
  pivot(x,top+34,6.6,14)
  cap(x+side*2,top+68,4,14)
tabbed(first=24,count=5,top=36,left=18,right=302,bottom=181);bake('options')
tabbed(first=106,count=3,top=36,left=18,right=302,bottom=181);bake('lobby')
tabbed(first=24,count=4,top=36,left=18,right=302,bottom=181,widths=(63,43,67,63));bake('results')

# Pause console, with the Mac side arms cut short by the screen edges.
def console(cx,half,top,bottom):
 panel(cx-half,top,cx+half,bottom,navy)
 for side in (-1,1):
  x=cx+side*half
  def arm(path,w=5,z=11):brace([(x-side*u,y) for u,y in path],w,z)
  y=top+15
  arm([(-200,y+13),(-34,y+13),(-27,y+9),(-11,y+9),(0,y)],5.4)
  arm([(0,y+31),(0,y),(14,top),(31,top),(36,top-4),(53,top-4),(57,top),(72,top)],4.4)
  pivot(x,y,8,15)
  cap(x,y+31,4.6,14)
  arm([(0,bottom-34),(0,bottom-8),(9,bottom+1),(27,bottom+1),(31,bottom+4),(46,bottom+4),(50,bottom),(64,bottom)],4)
  cap(x,bottom-9,6.4,15)
  for i in range(3):
   u=side*(35+5*i)
   strip([(x-u,bottom+6),(x-u-side*2,bottom+3)],2,14,shadow,.2)
def control(x,y,half,height):
 panel(x-half,y,x+half,y+height,black,5)
 for s in (-1,1):
  a=x+s*half
  brace([(a-s*12,y+1),(a-s*4,y+1),(a,y+5),(a,y+height-5),(a-s*4,y+height-1),(a-s*12,y+height-1)],2.3,9)
  cap(a,y+height/2,3.7,12)
console(160,104,13,226);bake('pause')
console(160,104,46,196);bake('end')
console(200,168,18,222);bake('objectives',400)
console(160,78,92,148);bake('loading')
# Confirmations and short messages: two of the pause buttons fit inside.
console(160,126,52,190);bake('notice')
# Three-slice button used by every console row.
control(60,2,56,24);bake('control',120,28)

# ---- Ready rooms -----------------------------------------------------------
# Faces, buttons and the transcript slide independently, so nothing here
# crosses from one window to another.
FACES=[(25,144),(39,20),(134,20),(222,41)]
I=0
steel_set=(iron,rim,edge,shadow,navy,red)
def prong(points,w=5):
 brace(points,w,-2);pivot(*points[-2],7,13)
 if race=='z':
  strand([(x,y-3,1 if i<len(points)-1 else .08) for i,(x,y) in enumerate(points)],2.6,flesh,-4)
  strand([(x,y+(-5 if i%2 else 3),.84) for i,(x,y) in enumerate(points)],1.1,vein,-3)
for race in 'tpz':
 iron,rim,edge,shadow,navy,red=steel_set
 if race=='p':
  iron=mat('Yellow steel',(.57,.36,.016),.71);rim=mat('Yellow alloy',(.82,.56,.035),.68)
  edge=mat('Polished edge',(.99,.82,.22),.55);shadow=mat('Oxide',(.119,.067,.004),.67)
  red=mat('Amber inlay',(.42,.255,.006))
 elif race=='z':
  flesh=mat('Tissue',(.54,.134,.093),.18);vein=mat('Vein',(.20,.05,.17),.25);sinew=mat('Sinew',(.57,.21,.115),.24)
  b.ops.mesh.primitive_ico_sphere_add(subdivisions=2,radius=1)
  seed=b.context.object;bulb=seed.data;bulb.materials.append(mat('Cyst',(.62,.19,.175),.21))
  for f in bulb.polygons:f.use_smooth=True
  b.data.objects.remove(seed,do_unlink=True)
 grid=mat('Standby',{'t':(.006,.009,.012),'p':(.026,.019,.003),'z':(.022,.004,.014)}[race])
 prong([(-10,162),(8,162),(19,172)])
 for x in (62,186):prong([(x,-10),(x,6),(x+8,14)])
 prong([(330,66),(314,66),(301,76)])
 for x,y in FACES:window(x-5,y-5,x+78,y+72,True)
 legs([(114,206),(218,310)],[(212,1,1)],204,230)
 if race=='z':
  for x,y in FACES:
   strand([(x+u,y-5+v,k) for u,v,k in [(4,0,.05),(22,1,.8),(38,-1,1),(55,1,.6),(74,0,.05)]],2.2,flesh,17)
   strand([(x+u,y-5+v,k) for u,v,k in [(8,0,.1),(24,-2,.8),(40,2,1),(58,-1,.7),(72,1,.1)]],.9,vein,20)
 bake('brief-'+race)
 # The briefing text has the upper screen to itself.
 for x in (74,326):prong([(x,-10),(x,14),(x+(-12 if x<200 else 12),26)])
 window(24,28,376,226)
 if race=='z':
  for y in (28,226):
   strand([(60+u,y+v,k) for u,v,k in [(0,0,.05),(50,2,.8),(120,-1,1.1),(190,2,.7),(280,0,.05)]],3,flesh,17)
   strand([(60+u,y+v,k) for u,v,k in [(10,0,.1),(60,-2,.8),(130,3,1),(200,-2,.8),(270,1,.1)]],1.2,vein,21)
 bake('briefing-'+race,400)
