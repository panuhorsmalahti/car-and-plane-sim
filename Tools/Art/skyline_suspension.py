"""BNR34 multilink hardware. Links run along +X from the body end; the game poses them.

Hardpoints come from Source/SimulationGame/R34Hardpoints.h.
"""
import re
from math import dist
from model import *

paint.update({
    'pbr:WHEEL_SUSPCAST': (1,1,1,.86,.46),
    'pbr:WHEEL_SUSPSTEEL': (1,1,1,.35,.40),
    'susp_spring': (.030,.033,.038,.55,.27),
    'susp_chrome': (.66,.68,.70,.98,.14),
    'susp_zinc': (.40,.37,.27,.90,.34),
    'susp_rubber': (.009,.009,.010,0,.66),
})
CAST,STEEL = 'pbr:WHEEL_SUSPCAST','pbr:WHEEL_SUSPSTEEL'

def links():
    text=(root/'Source/SimulationGame/R34Hardpoints.h').read_text()
    for name,*v in re.findall(r'^LINK\((\w+),\s*(.*?)\)',text,re.M):
        n=[float(x) for x in ','.join(v).split(',')]
        yield name,dist(n[1:4],n[4:7])

def bolt(p,axis,r=.95):
    a=V(axis).normalized()
    disc('susp_zinc',V(p),a,r*1.35,.22,24)
    disc('susp_zinc',V(p)+a*.42,a,r,.65,6)
    disc('susp_zinc',V(p)+a*.95,a,r*.42,.5,12)

def bushing(x,r=2.0,w=4.4):
    """Pressed rubber bush in a welded eye, axis across the link."""
    p=V((x,0,0))
    lathe(STEEL,p,Y,[(-w/2,r*.78),(-w/2,r*.96),(-w/2+.3,r),(w/2-.3,r),(w/2,r*.96),(w/2,r*.78)],36)
    lathe('susp_rubber',p,Y,[(-w/2-.15,r*.42),(-w/2-.45,r*.60),(-w/2,r*.80),(w/2,r*.80),(w/2+.45,r*.60),(w/2+.15,r*.42)],36)
    disc('susp_zinc',p,Y,r*.42,w+1.1,24)
    for s in (-1,1):
        bolt((x,s*(w/2+.65),0),(0,s,0),r*.36)

def ball_joint(x,r=1.45):
    p=V((x,0,0))
    disc(STEEL,p,Z,r,1.5,32)
    lathe('susp_rubber',p,Z,[(.55,r*.88),(.9,r*.98),(1.15,r*.68),(1.45,r*.82),(1.75,r*.46),(2.0,r*.52)],32)
    bolt((x,0,2.0),Z,r*.42)

def beam(mat,length,half,thick,waist=.72,x0=1.5):
    """Forged tapered arm: rounded flanges either side of a shallow web."""
    rows=[]
    for i in range(33):
        t=i/32
        k=1-(1-waist)*sin(pi*t)
        x=x0+(length-2*x0)*t
        w,h=half*k,thick*(1-.25*sin(pi*t))
        web=h*(1-.62*min(1,sin(pi*t)*2.2))
        rows.append([V((x,y,z)) for y,z in [(-w,0),(-w*.94,h*.82),(-w*.72,h),(-w*.44,h*.88),
            (-w*.25,web),(w*.25,web),(w*.44,h*.88),(w*.72,h),(w*.94,h*.82),(w,0),
            (w*.94,-h*.82),(w*.72,-h),(0,-h*.9),(-w*.72,-h),(-w*.94,-h*.82)]])
    grid(mat,rows,True)

def tube(mat,x0,x1,r,n=28):
    lathe(mat,(0,0,0),X,[(x0,.001),(x0,r*.9),(x0+r*.1,r),(x1-r*.1,r),(x1,r*.9),(x1,.001)],n)

def build_links():
    for name,length in links():
        part(name)
        if 'Lower' in name:
            beam(CAST,length,2.35 if name=='FrontLower' else 1.7,1.15)
            bushing(0,2.25,5.0);ball_joint(length,1.7)
        elif 'Upper' in name:
            beam(CAST,length,1.25,.82)
            bushing(0,1.55,3.4);ball_joint(length,1.2)
        else:
            tube(STEEL,1.2,length-1.2,.72)
            bushing(0,1.35,2.8);ball_joint(length,1.05)
            if 'Tie' in name or 'Toe' in name:
                for x in (length*.67,length*.73):
                    disc('susp_zinc',(x,0,0),X,1.05,.75,6)
                line('susp_zinc',[(length*.67,0,0),(length*.9,0,0)],.52,18)

def build_struts():
    # Eye-to-eye rest lengths, matching the axle table in R34SuspensionRig.cpp.
    for axle,a,b,radius in [('Front',(2,16,-11),(-1,28,35),2.55),('Rear',(-5,16,-12),(-7,23,34),2.4)]:
        length=dist(a,b)
        seat=length*.42
        part(axle+'Damper')
        bushing(0,1.8,3.8)
        tube(STEEL,1.2,4.2,1.65)
        tube(STEEL,3.6,length*.60,radius)
        lathe('susp_zinc',(0,0,0),X,[(seat-1.5,radius),(seat-1.3,radius+.55),(seat-.9,radius+.55),(seat-.7,radius)],48)
        lathe(STEEL,(0,0,0),X,[(seat-.75,radius),(seat-.55,4.9),(seat-.05,5.55),(seat+.25,5.45),
              (seat-.05,4.75),(seat,radius)],64)
        lathe('susp_rubber',(0,0,0),X,[(length*.59,radius),(length*.605,radius+.18),(length*.62,1.2)],48)
        part(axle+'Rod')
        # Measured from the top mount downwards.
        tube('susp_chrome',.5,length*.62,.92,32)
        lathe('susp_rubber',(0,0,0),X,[(2.0,.95),(2.4,2.5),(3.4,2.15),(4.0,2.45),(5.0,2.05),(5.6,2.35),(6.6,1.1)],40)
        part(axle+'Coil')
        span=length*.58-2
        turns=6.5;wire=.66;r=4.15
        points=[]
        for i in range(521):
            t=i/520
            # Closed, flat-wound ends with an even pitch between them.
            u=t*turns
            h=min(1,max(0,(u-.8)/(turns-1.6)))
            x=wire+(span-2*wire)*(h*.92+t*.08)
            points.append((x,r*cos(u*tau),r*sin(u*tau)))
        line('susp_spring',points,wire,14)
    part('TopMount')
    disc(STEEL,(.2,0,0),X,5.7,.8,48)
    lathe('susp_rubber',(0,0,0),X,[(-1.6,1.2),(-1.5,3.4),(-.6,3.9),(-.2,3.9)],40)
    bolt((1.0,0,0),X,1.25)
    for i in range(3):
        a=i*tau/3+.5
        bolt((.7,4.3*cos(a),4.3*sin(a)),X,.62)

def build_bar_and_shaft():
    for name,a,b in [('FrontBarArm',(24,30,-6),(7,21,-3)),('RearBarArm',(-27,30,-5),(-9,22,-3))]:
        part(name);length=dist(a,b)
        line(STEEL,[(0,0,0),(length*.25,0,0),(length*.75,0,0),(length-.5,0,0)],1.12,20)
        disc(STEEL,(length,0,0),Z,1.55,.75,28)
        disc('susp_rubber',(0,0,0),Y,1.9,2.8,32)
        box('susp_zinc',(0,0,0),(3.0,1.5,4.6),.45)
    part('DropLink')
    length=dist((7,21,-3),(3,20,-12.5))
    tube('susp_zinc',.4,length-.4,.56,18)
    ball_joint(0,.95);ball_joint(length,.95)
    part('HalfShaft')
    length=52.0
    tube(STEEL,5,length-5,1.65,36)
    for x,d in [(3.6,1),(length-3.6,-1)]:
        disc('susp_zinc',(x-d*2.3,0,0),X,4.1,2.4,48)
        ribs=[(x-d*1.2,3.9)]
        for i in range(11):
            ribs.append((x+d*(i*.62-.4),3.9-i*.22+(.42 if i%2 else 0)))
        lathe('susp_rubber',(0,0,0),X,ribs if d>0 else ribs[::-1],48)
        for i in range(6):
            a=i*tau/6
            bolt((x-d*3.6,2.8*cos(a),2.8*sin(a)),(-d,0,0),.45)

def knuckle(front):
    """Right-hand upright in hub coordinates. Negative Y is inboard."""
    def p(x,inboard,z): return V((x,-inboard,z))
    lathe(CAST,(0,0,0),Y,[(-10.2,2.6),(-9.9,5.2),(-8.6,6.2),(-7.2,5.7),(-6.4,7.2),(-5.2,7.2),(-5.0,4.0)],48)
    for i in range(4):
        a=i*tau/4+tau/8
        bolt((6.0*cos(a),-6.5,6.0*sin(a)),(0,-1,0),.62)
    def limb(points,r0,r1):
        rows=[]
        pts=[V(q) for q in points]
        for i,q in enumerate(pts):
            a,u,v=basis(pts[min(i+1,len(pts)-1)]-pts[max(i-1,0)])
            r=r0+(r1-r0)*i/(len(pts)-1)
            rows.append([q+u*(r*cos(j*tau/20))+v*(r*.68*sin(j*tau/20)) for j in range(20)])
        grid(CAST,rows,True)
        disc(CAST,pts[-1],Z,r1*1.15,r1*1.5,24)
    lower=(1.5 if front else 5,9,-12.5 if front else -13)
    limb([p(0,9,-3),p(lower[0]*.6,9.2,-8),p(*lower)],2.8,1.55)
    if front:
        limb([p(0,8.5,4),p(-.4,11.5,11),p(-.8,14,18),p(-1,15,24),p(-1,15,29)],2.7,1.35)
        limb([p(-2,8.5,-1),p(-8,9.5,-2),p(-13,10,-2)],1.9,1.05)
    else:
        limb([p(0,9,4),p(3,11,11),p(3,12,17)],2.4,1.15)
        limb([p(0,9,4),p(-3,11,11),p(-3,12,17)],2.4,1.15)
        limb([p(-2,9,-3),p(-6,9.5,-9),p(-6,9,-13)],2.0,1.3)
        limb([p(-4,9,-2),p(-10,10,-5),p(-15,10,-7)],1.7,1.0)
        limb([p(2,9,-3),p(5,10,-7),p(6,10,-9)],1.7,1.0)

def build_knuckles():
    for front,name in [(True,'FrontKnuckle'),(False,'RearKnuckle')]:
        part(name);knuckle(front)
        for (layer,finish),(pts,faces,smooth,uvs) in list(meshes.items()):
            if layer==name:
                meshes[(name+'Left',finish)]=([V((q.x,-q.y,q.z)) for q in pts],
                    [tuple(reversed(f)) for f in faces],list(smooth),list(uvs))

def build_chassis_side():
    """Subframes, differentials, steering rack and bar, fixed to the body (road at z=0)."""
    part('Body')
    for cx,front in [(133.25,True),(-133.25,False)]:
        hub=V((cx,0,33.0-1.45))
        y_at=74 if front else 74.5
        def at(x,inboard,z,s): return V((cx+x,s*(y_at-inboard),hub.z+z))
        for x,z in [(22,-12),(-17,-12)]:
            line(STEEL,[at(x,37,z,-1),at(x,52,z-1.5,-1),at(x,52,z-1.5,1),at(x,37,z,1)],2.3,24)
        for s in (-1,1):
            line(STEEL,[at(27,37,-11,s),at(22,37,-12,s),at(-17,37,-12,s)],2.0,20)
            upper=(23,35) if front else (13,34)
            line(STEEL,[at(-13,37,-12,s),at(-11,upper[1]+2,upper[0],s),at(9,upper[1]+2,upper[0],s),at(7,37,-12,s)],1.6,18)
            for x,z in [(22,-12),(-17,-12)]:
                bolt(at(x,37,z-2.4,s),(0,0,-1),1.15)
        lathe(CAST,hub,Y,[(-14,3.2),(-12,6.0),(-8,9.2),(0,10.4),(8,9.2),(12,6.0),(14,3.2)],48)
        disc(CAST,hub+V((-10 if front else 10,0,0)),X,6.8,3.0,40)
        for i in range(10):
            a=i*tau/10
            bolt(hub+V((-11.8 if front else 11.8,5.6*cos(a),5.6*sin(a))),(-1 if front else 1,0,0),.55)
        # Anti-roll bar torsion section between the two arm pivots.
        x,z=(24,-6) if front else (-27,-5)
        line(STEEL,[at(x,30,z,-1),at(x,30,z,1)],1.12,20)
        if front:
            line(CAST,[at(-15,39,-2,-1),at(-15,39,-2,1)],2.7,24)
            for s in (-1,1):
                lathe('susp_rubber',at(-15,39,-2,s),V((0,s,0)),[(-1,3.0),(0,2.4),(.6,2.8),(1.2,2.0),(1.8,2.4),(2.4,.9)],32)

def build_suspension():
    build_links();build_struts();build_bar_and_shaft();build_knuckles();build_chassis_side()

def finish_uvs():
    """Box-style chart so the metal grain keeps its real size on every part."""
    for (_,material),(vertices,_,_,uvs) in meshes.items():
        if material in (CAST,STEEL):
            uvs[:]=[((p.x+.43*p.y)/9,(p.z+.71*p.y)/9) for p in vertices]
