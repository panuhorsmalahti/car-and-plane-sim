"""R34 mirror shells and glass outlines. Dimensions in road-local centimeters."""
from model import *
from math import radians

# Orientation is the positive-X forward-facing housing axis in Unreal degrees.
# The reflective face looks along its negative X axis.
LAYOUT = (
    ('Center', (36.0, 0.0, 119.5), -0.5, -13.0, 22.4, 6.4, 1.0, False),
    ('Left', (57.5, -91.5, 95.0), -4.5, -27.0, 17.4, 10.1, 1.25, True),
    ('Right', (57.5, 91.5, 95.0), -6.0, 15.0, 17.4, 10.1, 1.25, True),
)
paint.update({
    'mirror:glass': (.91,.95,.98,0,.065),
    'mirror_gasket': (.014,.014,.014,0,.78),
    'mirror_trim': (.027,.027,.026,0,.46),
    'mirror_edge': (.055,.055,.052,0,.35),
    'mirror_steel': (.31,.31,.30,.8,.29),
})

def basis_frame(pitch,yaw):
    p,y=radians(pitch),radians(yaw)
    forward=V((cos(p)*cos(y),cos(p)*sin(y),sin(p)))
    right=V((-sin(y),cos(y),0))
    return forward,right,forward.cross(right)

def outline(center=False,left=False):
    # Closed, smoothly interpolated contour. The outboard side rounds off
    # like the original OEM housing and the inner edge is nearly upright.
    if center:
        control=[(-1,-.48),(-.98,.51),(-.86,.89),(-.56,.98),(.56,.98),(.86,.89),
                 (.98,.51),(1,-.48),(.86,-.89),(.56,-.98),(-.56,-.98),(-.86,-.89)]
    else:
        control=[(-.97,-.50),(-.98,.32),(-.79,.78),(-.35,.96),(.35,.98),
                 (.76,.80),(.96,.43),(.99,-.10),(.82,-.63),(.40,-.92),
                 (-.37,-.98),(-.80,-.82)]
    if left:
        control=[(-u,v) for u,v in reversed(control)]
    curve=[]
    n=len(control)
    for i in range(n):
        p0,p1,p2,p3=[V(control[j%n]) for j in (i-1,i,i+1,i+2)]
        for k in range(8):
            t=k/8
            p=.5*((2*p1)+(-p0+p2)*t+(2*p0-5*p1+4*p2-p3)*t*t+
                  (-p0+3*p1-3*p2+p3)*t*t*t)
            curve.append(p)
    # Normalize to the exact aperture extents used by the capture frustum.
    max_x=max(abs(p.x) for p in curve); max_y=max(abs(p.y) for p in curve)
    return [(p.x/max_x,p.y/max_y) for p in curve]

def glass_and_shell(name,origin,pitch,yaw,width,height,convex):
    center=name=='Center'
    points=outline(center,name=='Left')
    O=V(origin); F,R,U=basis_frame(pitch,yaw)
    def world(x,y,z):
        return O+F*x+R*y+U*z
    def shape(x,w,h,shift=0):
        return [world(x,u*w*.5,v*h*.5+shift) for u,v in points]

    part('Body')
    # The thin stepped glass seal is inset into a continuous rounded shell.
    rings=[
        shape(-.16,width,height),
        shape(-.40,width+.28,height+.28),
        shape(-.46,width+.65,height+.65),
        shape(-.14,width+.96,height+.94),
        shape(.30,width+1.18,height+1.12)
    ]
    grid('mirror_gasket',list(reversed(rings)),True)
    # Body-coloured fairing and rolled edge. The nose tapers into a smooth
    # closed shape; the glass plane remains independent of the housing.
    if center:
        rings=[shape(.1,width+1.4,height+1.26),
               shape(.65,width+1.65,height+1.48),
               shape(1.7,width+1.66,height+1.50),
               shape(2.6,width+1.36,height+1.18),
               shape(3.2,width*.94,height*.89),
               shape(3.6,width*.79,height*.70)]
        material='mirror_trim'
    else:
        rings=[shape(.02,width+1.18,height+1.14),
               shape(.65,width+2.55,height+2.10,.10),
               shape(2.1,width+3.55,height+2.72,.24),
               shape(4.55,width+3.6,height+2.55,.40),
               shape(7.10,width+2.78,height+1.95,.38),
               shape(9.15,width*.90,height*.82,.24),
               shape(10.3,width*.64,height*.61,.18),
               shape(10.93,width*.34,height*.33,.12),
               shape(11.16,width*.08,height*.08,.05)]
        material='r34:paint'
    grid(material,list(reversed(rings)),True)
    add(material,rings[-1],[tuple(range(len(points)))],True,out=F)
    line('mirror_edge',rings[0]+[rings[0][0]],.12,8)
    # Mirror glass is a real flat aperture with smooth edge normals, not a
    # rectangular overlay. Its UVs are rectilinear in the local mirror plane.
    part('Mirror'+name)
    verts=[V((0,0,0))]
    uvs=[(.5,.5)]
    for u,v in points:
        verts.append(V((0,u*width*.5,v*height*.5)))
        uvs.append((.5-u*.5,.5-v*.5))
    add('mirror:glass',verts,[(0,i+1,1+(i+1)%len(points)) for i in range(len(points))],
        True,out=-X,uvs=uvs)
    part('Body')
    if center:
        # Rounded windshield mount, short angled stem, ball joint, day/night tab.
        anchor=V((53,0,117.7))
        base=world(3.45,0,1.0)
        line('mirror_trim',[anchor,V((51,0,121.5)),V((44,0,121.8)),base],1.03,20)
        disc('mirror_trim',anchor,unit_normal((-.56,0,.83)),2.35,.85,40)
        lathe('mirror_trim',base, F, [(-.4,.15),(0,1.35),(.7,1.58),(1.6,1.24),(2,.4)],32)
        box('mirror_trim',world(.5,0,-height*.5-1.0),(2.2,2.25,1.25),.56)
        for i in range(4):
            box('mirror_gasket',world(-.35,-.65+i*.43,-height*.5-.85),(.3,.18,.55),.055)

def unit_normal(v): return V(v).normalized()

def mounting_sail(side):
    # A compact moulded triangular base integrated into the front corner of
    # the door and windshield pillar. The pedestal flows into the lower shell.
    front=V((84,side*76,88))
    rear=V((60,side*76,88))
    top=V((65,side*72.3,102))
    tri=[rear,front,top]
    C=sum(tri,V((0,0,0)))/3
    # Closed loft across the door's inner and outer mounting surfaces.
    panel_rows=[]
    for depth,scale in ((-1.9,.86),(-1.0,1.0),(.9,1.0),(1.9,.87)):
        panel_rows.append([C+(p-C)*scale+Y*side*depth for p in tri])
    grid('mirror_trim',list(reversed(panel_rows)) if side>0 else panel_rows,True)
    add('mirror_trim',panel_rows[0],[tuple(range(3))],True,out=-side*Y)
    add('mirror_trim',panel_rows[-1],[tuple(range(3))],True,out=side*Y)
    line('mirror_gasket',[rear,front,top,rear],.48,10)
    # Hollow, broad tapered pedestal with an integral painted skirt.
    sections=[
        (V((72,side*77,88.4)),10.0,4.0),
        (V((71,side*80.3,89.6)),9.1,4.2),
        (V((69,side*84.2,91.0)),7.1,3.8),
        (V((66,side*88.9,92.6)),5.6,3.2),
        (V((64,side*91.7,93.4)),4.9,2.8)
    ]
    rings=[]
    for C,w,h in sections:
        rings.append([C+X*(cos(i*tau/32)*w*.5)+Z*(sin(i*tau/32)*h*.5) for i in range(32)])
    grid('mirror_trim',list(reversed(rings)) if side>0 else rings,True)

def write_layout_header():
    # Build-time counterpart to the mesh coordinates. No duplicated,
    # independently tuned camera placement and glass dimensions.
    target=root/'Source/SimulationGame/R34MirrorLayout.h'
    lines=['// Generated from Tools/Art/skyline_mirrors.py. Road-local centimeters.',
           '#pragma once','#include "CoreMinimal.h"','',
           'struct FR34MirrorDefinition','{','    const TCHAR* Layer;',
           '    FVector Origin;','    FRotator Rotation;','    double Width, Height, FieldScale;',
           '    bool Convex;','};','','inline const FR34MirrorDefinition R34Mirrors[] =','{']
    for name,pos,pitch,yaw,w,h,scale,convex in LAYOUT:
        x,y,z=pos
        lines.append(f'    {{TEXT("Mirror{name}"),{{{x},{y},{z}}},{{{pitch},{yaw},0}},'
                     f'{w},{h},{scale},{str(convex).lower()}}},')
    lines.extend(['};',''])
    content='\n'.join(lines)
    if not target.exists() or target.read_text()!=content:
        target.write_text(content,newline='\n')

def build_mirrors():
    for side in (-1,1):
        mounting_sail(side)
    for name,pos,pitch,yaw,w,h,scale,convex in LAYOUT:
        glass_and_shell(name,pos,pitch,yaw,w,h,convex)
    write_layout_header()
    part('Body')
