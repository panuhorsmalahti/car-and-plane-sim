"""Factory-style BNR34 wheel assembly. X forward, Y axle, Z up, cm.

Nissan lists 18x9JJ wheels, 245/40ZR18 tires, 30 mm offset and 114.3 mm PCD.
See References/Nissan-Skyline-R34/mechanical/factory-wheels.jpg.
"""
from model import *
from math import radians

RADIUS=32.66
BEAD=22.86
paint.update({
    'wheel_alloy': (.36,.345,.31,.72,.26),
    'wheel_inner': (.095,.091,.080,.68,.44),
    'wheel_liner': (.012,.012,.013,0,.92),
    'wheel_strut': (.041,.040,.037,.46,.54),
    'wheel_lip': (.47,.45,.40,.76,.24),
    'wheel_steel': (.25,.24,.22,.85,.39),
    'wheel_oxide': (.095,.068,.046,.53,.74),
    'wheel_gold': (.53,.28,.043,.59,.31),
    'wheel_gold_dark': (.29,.15,.025,.62,.40),
    'wheel_cap': (.018,.018,.018,.15,.25),
    'wheel_stem': (.021,.021,.020,0,.68),
    'pbr:WHEEL_SIDE': (1,1,1,0,.69),
    'pbr:WHEEL_TREAD': (1,1,1,0,.78),
    'pbr:WHEEL_ROTOR': (1,1,1,.85,.39),
    'tex:WHEEL_CAP': (1,1,1,0.12,.28,0),
})

def polar(radius,angle,y):
    return V((radius*cos(angle),y,radius*sin(angle)))

def uv_surface(finish,rows,uvs,out=None):
    cols=len(rows[0])
    faces=[(j*cols+i,j*cols+i+1,(j+1)*cols+i+1,(j+1)*cols+i)
          for j in range(len(rows)-1) for i in range(cols-1)]
    add(finish,[p for row in rows for p in row],faces,True,out,uvs)

def sidewall(side):
    # Convex sidewall bows out beyond the bead. Bead is an 18-inch diameter.
    profile=[(22.65,11.0),(22.91,11.65),(23.15,12.05),(23.8,12.22),
             (24.5,12.31),(25.7,12.42),(27.1,12.50),(28.4,12.51),
             (29.5,12.36),(30.5,12.04),(31.1,11.64),(31.65,11.2)]
    rows=[];uv=[]
    for r,y in profile:
        row=[]
        for i in range(697):
            a=i*tau/696
            shoulder=tread_depth(side*11.2,a)*smoothstep((r-30.5)/1.15)
            p=polar(r-shoulder,a,side*y)
            row.append(p)
            uv.append((.5+side*p.x/(2*RADIUS),.5-p.z/(2*RADIUS)))
        rows.append(row)
    uv_surface('pbr:WHEEL_SIDE',rows,uv,out=side*Y)

def smoothstep(x):
    x=max(0,min(1,x))
    return x*x*(3-2*x)

def tread_depth(y,a):
    # Four main drainage channels and staggered diagonal channels between ribs.
    # A smooth groove wall leaves rounded rubber edges, not painted lines.
    depth=0
    for g in (-7.15,-2.4,2.4,7.15):
        d=abs(y-g)
        depth=max(depth,.70*(1-smoothstep((d-.18)/.21)))
    band=0 if y<-7.15 else 1 if y<-2.4 else 2 if y<2.4 else 3 if y<7.15 else 4
    if band!=2:
        # Continuous repeating pitches and alternating slant.
        t=a/tau*58 + (.14 if band%2 else .59) + (.16 if band<2 else -.16)*y
        d=abs((t+.5)%1-.5)
        depth=max(depth,.55*(1-smoothstep((d-.046)/.065)))
    else:
        t=a/tau*58+.34+.11*y
        d=abs((t+.5)%1-.5)
        if abs(y)>1.2:
            depth=max(depth,.32*(1-smoothstep((d-.025)/.056)))
    return depth

def tread():
    # More cross-section samples at the long grooves, so even grazing light
    # reveals them. Angular subdivision is sufficient for the transverse blocks.
    ys=sorted(set([-11.2,11.2]+[-11.2+22.4*i/76 for i in range(77)]+
                  [g+d for g in (-7.15,-2.4,2.4,7.15) for d in (-.43,-.23,-.16,.16,.23,.43)]))
    rows=[];uv=[]
    for y in ys:
        row=[]
        shoulder=smoothstep((abs(y)-9.25)/1.95)
        crown=RADIUS-.08*(y/11.2)**2-.93*shoulder
        for i in range(697):
            a=i*tau/696
            r=crown-tread_depth(y,a)
            p=polar(r,a,y)
            row.append(p)
            uv.append((i/696,(y+11.2)/22.4))
        rows.append(row)
    # Radial outward normals. Vertex order is outward for the parameterization.
    uv_surface('pbr:WHEEL_TREAD',list(reversed(rows)),[p for j in reversed(range(len(rows))) for p in uv[j*697:(j+1)*697]])
    # Inner bead walls seal the tire carcass to the rim.
    for side in (-1,1):
        lathe('wheel_stem',(0,0,0),Y,[(side*11.0,22.65),(side*10.4,22.15),(side*9.7,21.8)],96)

def spoke(angle):
    # One forged spoke. The narrow outer neck flares as it merges into the hub.
    # Closed, elliptical cross-sections create the concave face and soft edge highlights.
    profile=[(5.1,3.55,7.35,1.8),(6.8,3.7,8.05,1.65),(8.2,3.12,8.85,1.55),
             (10.3,2.38,8.45,1.45),(12.8,1.73,8.35,1.25),(15.5,1.48,8.75,1.05),
             (18.2,1.59,9.55,.88),(20.3,1.77,10.6,.74),(22.4,2.0,11.45,.64)]
    along=V((cos(angle),0,sin(angle)))
    across=V((-sin(angle),0,cos(angle)))
    rows=[]
    for r,w,y,d in profile:
        rows.append([along*r+across*(w*cos(i*tau/20))+Y*(y+d*sin(i*tau/20)) for i in range(20)])
    grid('wheel_alloy',list(reversed(rows)),True)

def rim():
    # 18-inch bead seat and 9-inch nominal rim width. The well, hump,
    # rolled bead flanges and back face are part of the continuous metal barrel.
    lathe('wheel_inner',(0,0,0),Y,[(-11.45,22.86),(-11.8,23.2),(-12.0,23.05),(-11.8,21.75),
          (-10.9,21.35),(-7,21.25),(-3.2,20.45),(3.8,20.45),(8.9,21.3),
          (10.6,21.7),(11.3,22.8),(11.6,23.2)],192)
    lathe('wheel_alloy',(0,0,0),Y,[(8.4,21.15),(9.8,21.25),(11.2,21.78),
         (12.07,22.18),(12.27,22.58),(12.2,23.05),(11.9,23.25),(11.25,23.1),(10.9,22.82)],192)
    ring('wheel_lip',(0,12.05,0),Y,22.74,.22,144)
    for i in range(6):
        spoke(i*tau/6+pi/2)
    # OEM cover conceals the five lug nuts. The circular seam and small release notch remain.
    lathe('wheel_alloy',(0,0,0),Y,[(7.2,9.1),(8.15,9.4),(9.7,8.8),(10.5,8.1),
          (11.0,7.4),(11.15,7.05),(11.2,6.9),(11.5,5.75),(12.0,4.4),(12.4,3.3)],128)
    ring('wheel_stem',(0,11.2,0),Y,7.05,.085,108)
    box('wheel_stem',(0,11.23,-7.03),(.85,.18,.42),.07)
    disc('wheel_lip',(0,12.4,0),Y,3.35,.80,64)
    disc('wheel_cap',(0,12.87,0),Y,2.95,.36,64)
    disc_uv('tex:WHEEL_CAP',(0,13.07,0),X,Z,2.78,out=Y,n=80)
    # Hidden hub and five studs for the inner view.
    disc('wheel_steel',(0,-3.3,0),Y,6.6,3.5,48)
    for i in range(5):
        a=i*tau/5
        p=polar(5.715,a,-4.95)
        disc('wheel_steel',p,Y,.85,1.2,6)
    # Angled valve stem and wheel balancing clips in the barrel.
    a=radians(27)
    q=polar(21.3,a,9.75);t=q+Y*1.72+V((-cos(a),0,-sin(a)))*1.3
    disc('wheel_stem',q,Y,.64,.65,20)
    line('wheel_stem',[q,t],.31,12)
    disc('wheel_steel',t,(t-q).normalized(),.30,.6,12)
    for a in (2.53,2.62,2.71):
        q=polar(21.1,a,6.6)
        box('wheel_steel',q,(1.6,1.8,.7),.12,(0,-a,0))

def rotor(radius,width):
    # Plain swept friction surfaces, ventilated across the outer edge.
    # The disc and wheel spin together. The caliper is a separate component.
    hat=8.5
    lathe('wheel_oxide',(0,0,0),Y,[(-3.5,0.01),(-3.5,hat),(-2.2,hat),
          (.9,hat),(2.3,hat),(2.5,0.01)],96)
    inner=8.9
    for side in (-1,1):
        plane=1.6+side*width*.5
        # Annulus with planar UV coordinates, concentric wear marks.
        rows=[];uv=[]
        for r in (inner,radius-.16,radius):
            row=[]
            for i in range(193):
                p=polar(r,i*tau/192,plane)
                row.append(p)
                uv.append((.5+p.x/37,.5-p.z/37))
            rows.append(row)
        uv_surface('pbr:WHEEL_ROTOR',rows,uv,out=side*Y)
        lathe('wheel_steel',(0,0,0),Y,[(plane-side*.54,radius-.16),(plane,radius-.08),(plane,radius)],128)
    for i in range(42):
        a=i*tau/42
        box('wheel_oxide',polar(radius-1.6,a,1.6),(3.0,width-.98,.32),.11,(0,-a,0))

def caliper(radius,width,front):
    # Gold body wraps around the stationary pad and rotor. Curved volume is
    # made from axial sections so there are no sharp rectangular corners.
    # Front caliper is trailing, rear is leading in the source photos.
    center=pi if front else 0
    half=.47 if front else .39
    rows=[]
    for i in range(33):
        a=center-half+2*half*i/32
        t=(i/32-.5)*2
        outer=radius+1.6-.7*abs(t)**3
        low=radius-3.85+.9*abs(t)**3
        rows.append([polar(r,a,y) for r,y in [(low,3.15),(low+.3,5.2),(low+1.0,6.25),
                    (outer-.85,6.4),(outer,5.65),(outer+.16,2.1),(outer,-1.95),
                    (outer-.6,-3.15),(low+.55,-2.6),(low,1.8)]])
    grid('wheel_gold',rows,True)
    add('wheel_gold',rows[0],[tuple(range(len(rows[0])))],out=V((0,0,1)))
    add('wheel_gold',rows[-1],[tuple(range(len(rows[-1])))],out=V((0,0,-1)))
    # Recessed black pad ends and piston housing ribs.
    for t in (-.72,.72):
        a=center+half*t
        p=polar(radius-2.0,a,5.9)
        disc('wheel_gold_dark',p,Y,1.42,.8,24)
        disc('wheel_steel',p+Y*.47,Y,.44,.32,6)
        q=polar(radius-1.8,a,2.7)
        box('wheel_cap',q,(2.3,1.1,2.1),.3,(0,-a,0))
    p=polar(radius-1.4,center,6.50)
    # Text faces outward in the same orientation as the OEM vertical lettering.
    label('red',p,'brembo',1.50,Z,-X)
    line('wheel_steel',[polar(radius+1.1,center-half*.69,3.6),polar(radius+1.5,center,4.0),
                       polar(radius+1.1,center+half*.7,3.6)],.24,10)
    q=polar(radius+.25,center+half*.8,4.4)
    disc('wheel_steel',q,Y,.48,.58,6)
    line('wheel_stem',[q+Y*.36,q+Y*.1+Z*2.7,q-Y*2.2+Z*5.2],.24,10)

def mirror_caliper(layer,radius,front):
    # Reflect the geometry into the left upright and reverse winding.
    # Lettering is recreated facing the left camera; the hose stays above.
    left=layer+'Left'
    for (name,finish),(points,faces,smooth,uvs) in list(meshes.items()):
        if name!=layer or finish=='red':
            continue
        meshes[(left,finish)]=([V((p.x,-p.y,p.z)) for p in points],
            [tuple(reversed(f)) for f in faces],list(smooth),list(uvs))
    part(left)
    p=polar(radius-1.4,pi if front else 0,-6.50)
    label('red',p,'brembo',1.50,-Z,-X)

def build_wheelhouses():
    part('Body')
    for s in (-1,1):
        for cx in (-133.25,133.25):
            inner=44 if cx>0 else 51
            angles=[radians(-12+204*i/72) for i in range(73)]
            rows=[]
            for a in angles:
                rows.append([(cx+r*cos(a),s*y,33+r*sin(a))
                             for y,r in ((inner,40),(inner+5,40.5),(70,39.7),(81,38.5),(85,37.9))])
            grid('wheel_liner',rows,out=-Z)
            # Opaque pressed backing panel, upper wheel well from centerline to arch.
            pts=[(cx+40*cos(a),s*inner,33+40*sin(a)) for a in angles]
            add('wheel_liner',pts,[tuple(range(len(pts)))],out=s*Y)
            for a in (radians(22),radians(61),radians(104),radians(149)):
                q=V((cx+38.5*cos(a),s*82,33+38.5*sin(a)))
                disc('wheel_stem',q,s*Y,.55,.3,12)
            # Suspension structure is tucked inboard of the tire.
            base=V((cx-5,s*(inner+4),48))
            top=base+V((-3,-s*4,35))
            line('wheel_strut',[base,top],2.0,18)
            line('wheel_steel',[top-Z*9,top],.86,12)
            coil=[base+V((-3*t,s*(-4*t),7+20*t))+V((3.45*cos(t*tau*6),3.45*sin(t*tau*6),0))
                  for i in range(121) for t in (i/120,)]
            line('wheel_strut',coil,.42,8)

def build_wheels():
    part('Wheel')
    sidewall(-1)
    sidewall(1)
    tread()
    rim()
    for name,r,w,front in [('FrontRotor',16.20,3.0,True),('RearRotor',15.0,2.2,False)]:
        part(name);rotor(r,w)
        layer='FrontCaliper' if front else 'RearCaliper'
        part(layer);caliper(r,w,front)
        mirror_caliper(layer,r,front)
    part('Body')
    build_wheelhouses()
