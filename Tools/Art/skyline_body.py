"""BNR34 V-spec exterior, in road-local centimeters. X forward, Y right.

The nose is in skyline_front.py and the tail in skyline_rear.py."""
from model import *
from math import exp

paint.update({
    'r34:paint': (.013,.112,.47,.42,.29),
    'r34:seal': (.012,.0125,.014,1,.55),
    'r34:mesh': (.13,.14,.15,.3,.4),
    # Polished, but bright enough to read inside the dark grille opening.
    'r34:badge': (.62,.64,.66,.3,.22),
    'r34:lip': (.018,.019,.022,.14,.42),
    'r34:chrome': (.80,.82,.84,.96,.11),
    'r34:lamp': (.80,.83,.85,.7,.12,.10),
    'r34:bezel': (.006,.0062,.007,0,.30),
    'r34:projector': (.10,.19,.34,.9,.04),
    # Heating wires are drawn like glass, since anything solid that thin throws a dotted shadow.
    'r34:wire': (.02,.014,.010,0,.4,0,.85),
    'r34:lens': (.03,.034,.038,0,.05,0,.06),
    'r34:red': (.45,.009,.012,.22,.21,.11),
    'r34:amber': (.91,.26,.004,.26,.21,.15),
    'r34:clear': (.52,.56,.58,.35,.23,.09),
    # Parts that light up: what they are, and the side they are on. Lamps.cpp switches them.
    **{f'lamp:{k}{side}': v for side in 'LR' for k,v in {
        'dip': (.10,.19,.34,.9,.04), 'dipbowl': (.80,.83,.85,.7,.12), 'main': (.018,.019,.022,.14,.42), 'mainbowl': (.80,.83,.85,.7,.12),
        'side': (.52,.56,.58,.35,.23), 'tail': (.45,.009,.012,.22,.21,.06), 'brake': (.45,.009,.012,.22,.21,.06),
        'fog': (.45,.009,.012,.22,.21,.06), 'back': (.52,.56,.58,.35,.23,.06), 'turn': (.91,.26,.004,.26,.21,.12)}.items()},
    'lamp:stop': (.45,.009,.012,.22,.21,.06),
    'r34:window': (.019,.038,.045,.08,.09,0,.22),
    'r34:rear': (.012,.026,.034,.08,.095,0,.4),
})
P='r34:paint'
K='r34:seal'

def interp(x,points):
    """Piecewise linear interpolation between measured body stations."""
    for (a,y),(b,z) in zip(points,points[1:]):
        if x<=b:
            return y+(z-y)*max(0,(x-a)/(b-a))
    return points[-1][1]

def curve(x,points):
    """Monotone cubic through the body stations, so reflections have no kinks."""
    if x<=points[0][0]: return points[0][1]
    if x>=points[-1][0]: return points[-1][1]
    slopes=[(b[1]-a[1])/(b[0]-a[0]) for a,b in zip(points,points[1:])]
    def tangent(i):
        if i==0 or i==len(points)-1: return 0
        a,b=slopes[i-1],slopes[i]
        return 0 if a*b<=0 else 2*a*b/(a+b)
    i=next(i for i in range(len(points)-1) if x<=points[i+1][0])
    (a,y),(b,z)=points[i],points[i+1]
    h=b-a;t=(x-a)/h
    return ((2*t**3-3*t*t+1)*y+(t**3-2*t*t+t)*h*tangent(i)
            +(-2*t**3+3*t*t)*z+(t**3-t*t)*h*tangent(i+1))

def steps(a,b,n):
    return [a+(b-a)*i/n for i in range(n+1)]

def rounded(x,y,w,h,r,n=6):
    pts=[]
    for i,(dx,dy) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))):
        for a in steps(i*pi/2,(i+1)*pi/2,n):
            pts.append((x+dx*(w*.5-r)+r*cos(a),y+dy*(h*.5-r)+r*sin(a)))
    return pts

def rise(t):
    """Crown of the roof from the rear window (0) to the windscreen (1), already falling towards both."""
    return 3.2*(1-abs(2*t-1)**3.3)

def roof(m,offset=0):
    rows=[]
    for x in steps(-83,27,42):
        t=(x+83)/110
        h=132.8+rise(t)
        w=60+2.6*sin(pi*t)
        rows.append([(x,w*u,h-4.1*u*u+offset) for u in steps(-1,1,44)])
    grid(m,rows,out=Z)

def bow(u,front):
    """How far the screens and their pillars arch above a straight line."""
    return (3.4 if front else 2.7)*sin(pi*u)

def roof_edge(x,s):
    t=(x+83)/110
    return V((x,s*(60+2.6*sin(pi*t)),128.7+rise(t)))

def window_lines(s):
    """Edge of the side glass and edge of the roof and screens, point by point around the pillars."""
    def side(x,z): return V((x,s*(76-(z-90)*.375),z))
    front_top=[side(-41+59*u,128+.75*sin(pi*u)) for u in steps(0,1,24)]
    front_top.extend([side(18+56*u,128-37.5*u**1.32) for u in steps(0,1,20)[1:]])
    rear_top=[side(-101+35*u,95.3+30.7*(1-(1-u)**1.55)) for u in steps(0,1,12)]
    rear_top.extend([side(-66+17*u,126+2*u) for u in steps(0,1,16)[1:]])
    outside=[V((-150+67*u,s*(72-12*u),97+31.7*u+bow(u,False))) for u in steps(0,1,12)[:-1]]
    outside.extend([roof_edge(x,s) for x in steps(-83,-49,16)])
    outside.append(roof_edge(-41,s))
    outside.extend([roof_edge(x,s) for x in steps(-41,27,24)[1:]])
    outside.extend([V((27+61*u,s*(60+16*u),128.7-40.7*u+bow(u,True))) for u in steps(0,1,20)[1:]])
    return front_top,rear_top,outside

def glasshouse(s):
    # A and C pillars connect the crown to the belt. The rear quarter
    # window ends in a rounded corner ahead of the rear fender.
    def side(x,z):
        return V((x,s*(76-(z-90)*.375),z))
    def pane(m,bottom,top):
        rows=[]
        for t in steps(0,1,16):
            rows.append([a.lerp(b,t)+Y*s*.58*sin(pi*u)*sin(pi*t)
                         for a,b,u in zip(bottom,top,steps(0,1,len(top)-1))])
        grid(m,rows,out=s*Y)
        for edge in (rows[0],rows[-1],[r[0] for r in rows],[r[-1] for r in rows]):
            line(K,edge,.52,12)

    # Curve the upper door glass into the A-pillar. The quarter window
    # follows the lower C-pillar instead of ending in a pointed triangle.
    front_top,rear_top,outside=window_lines(s)
    front_base=[side(-52+127*u,92-3*u) for u in steps(0,1,44)]
    rear_base=[side(-102+42*u,94-2*u) for u in steps(0,1,28)]
    pane('r34:window',front_base,front_top)
    pane('r34:rear',rear_base,rear_top)
    grid('r34:lip',[[front_base[0],front_top[0]],[rear_base[-1],rear_top[-1]]],out=s*Y)
    line(K,[front_base[0],front_top[0]],.6,12)
    # Match the outer edge directly to the roof crown and glass margins.
    rail=rear_top+[front_top[0]]+front_top[1:]
    assert len(rail)==len(outside)
    grid(P,[[a,a.lerp(b,.35)+Y*s*.75,a.lerp(b,.75)+Y*s*.55,b] for a,b in zip(rail,outside)],out=s*Y)
    line(P,outside,.78,16)
    line(K,[side(-103,94),side(-52,92),side(75,89)],.9,12)
    line('r34:lip',[side(-102,93),side(-52,91),side(75,88)],.45,12)
    belt_rows=[]
    for x in steps(-150,88,64):
        z=belt(x)
        outer=V((x,s*flank(x,z),z))
        inside=side(x,z)
        belt_rows.append([inside,inside.lerp(outer,.5)+Z*.3,outer])
    grid(P,belt_rows,out=Z)
    # Close the foot of the C pillar down to the shoulder.
    foot=[]
    for t in steps(0,1,20):
        p=side(-101,95.3).lerp(V((-150,s*72,97)),t)
        foot.append([p+s*Y*.4,side(p.x,belt(p.x))-Z*.2])
    grid(P,foot,out=s*Y)
    # Narrow black ceramic margins around the curved windscreen.
    for front in (True,False):
        rows=[]
        for t in steps(0,1,24):
            row=[]
            for u in steps(0,1,28):
                if front:
                    x=88-61*t+4.4*(1-u*u)*sin(pi*t)
                    z=88+40.7*t+4.1*(1-u*u)*t+bow(t,True)
                    y=76-16*t
                else:
                    x=-150+67*t-3.8*(1-u*u)*sin(pi*t)
                    z=97+31.7*t+4.1*(1-u*u)*t+bow(t,False)
                    y=72-12*t
                row.append(V((x,s*y*u,z)))
            rows.append(row)
        grid('r34:window' if front else 'r34:rear',rows,out=Z)
        for edge in (rows[0],rows[-1],[r[-1] for r in rows]):
            line(K,edge,.6,14)
        if not front:
            for i in range(2,23,2):
                line('r34:wire',rows[i],.065,5)

def belt(x):
    return curve(x,[(-227,96),(-176,97),(-150,97),(-102,94),(-54,92),(75,89),(88,88),(133,82),(187,75),(212,73)])

def flank(x,z):
    # Subtle shoulder and pressed horizontal character line. The flares
    # taper into the doors, with a folded return at the wheel opening.
    h=belt(x)
    # The door sits inside the wheel blisters; the shoulder under the glass runs straight over both.
    shoulder=curve(x,[(-228,83.5),(-206,86.5),(-168,87),(-95,85.6),(-52,84.8),(72,85.1),(92,86),(132,87),(180,86),(208,82)])-8
    w=curve(x,[(-228,83.5),(-206,86.5),(-168,87),(-118,85.8),(-88,84),(-50,82.9),(20,82.6),(66,83),(92,84.4),(132,87),(180,86),(208,82)])
    t=(h-z)/max(1,h-25)
    y=shoulder+(w-shoulder)*(1-max(0,1-3.7*t)**2)-1.3*max(0,1.85*t-1)**2
    # Pressed line along the door: the panel below it stands out and its narrow top edge catches the sky.
    ledge=max(0,min(1,(53.4-z)/2.2)); ledge=ledge*ledge*(3-2*ledge)
    y+=1.15*ledge*max(0,min(1,(108-abs(x+4))/26))
    d=abs(abs(x)-133.25)
    dist=sqrt(d*d+(z-32.66)**2)
    if z<32.66: dist=d
    # Blister over the wheel: full at the opening, then a firm shoulder down to the door.
    reach=max(0,min(1,(dist-40.5)/(25 if x<0 else 21)))
    flare=(1-reach*reach*(3-2*reach))*min(1,max(0,(z-25)/18))
    y+=flare*max(0,89.17-y)*max(0,min(1,(h-z)/8))
    return min(y,89.17)

def sides(s):
    def point(x,z,offset=0):
        return V((x,s*(flank(x,z)+offset),z))
    # Contour-conforming strips follow each tire instead of covering it.
    for l,r in [(-95.65,95.65)]:
        rows=[]
        for x in steps(l,r,max(12,int((r-l)/2))):
            h=belt(x)
            bottom=interp(x,[(-224,22),(-185,23),(-171,25),(-95,26),(95,26),(171,25),(199,23)])
            rows.append([point(x,z) for z in steps(bottom,h,38)])
        grid(P,rows,out=s*Y)
    for cx in (-133.25,133.25):
        rows=[]
        lip=[]
        for a in steps(pi,0,92):
            x=cx+37.6*cos(a)
            z=32.66+37.6*sin(a)
            lip.append(point(x,z))
            rows.append([point(x,h) for h in steps(z,belt(x),24)])
        grid(P,rows,out=s*Y)
        lip=[point(cx-37.6,25)]+lip+[point(cx+37.6,25)]
        grid(P,[[p,p-Y*s*.8-Z*.23,p-Y*s*2.7-Z*.45,p-Y*s*4.8] for p in lip],out=-Z)
        line(K,[p-Y*s*4.5 for p in lip],.35,8)
    # Sill with a recessed shoulder, a rolled upper edge and a lower lip.
    rows=[]
    for x in steps(-95.65,95.65,76):
        y=curve(x,[(-95.65,88.7),(-62,87.5),(58,87.5),(95.65,88.7)])
        rows.append([(x,s*(flank(x,28.4)-.4),28.4),(x,s*(flank(x,28)*.5+(y-1.2)*.5),27.6)]+[(x,s*(y+dy),z) for dy,z in ((-1.0,26.9),(0,26),(.45,25),(.5,22),(.25,21),(-.25,20.5),(-1.6,18),(-1.8,16),(-2.8,15.2),(-9,15.2))])
    grid(P,rows,out=s*Y)
    # Close the skirt ends where they face into the wheel wells.
    for row,out in ((rows[0],-X),(rows[-1],X)):
        add(P,row,[tuple(range(len(row)))],out=out)
    line(K,[point(x,28.5,.05) for x in steps(-95.65,95.65,60)],.15,8)
    # Uniform narrow shadow gaps and a body-colour perimeter on the door.
    seam=[(-54,92),(-56,88),(-56.5,65),(-53,46),(-48,33),(-44,29.6),(-38,28.9),
          (69,28.9),(74,29.8),(77,33),(79,49),(79,76),(77,83),(72,89)]
    def seam_line(coords):
        pts=[]
        for a,b in zip(coords,coords[1:]):
            for t in steps(0,1,8)[:-1]:
                x,z=V(a).lerp(V(b),t)
                pts.append(point(x,z,.1))
        pts.append(point(*coords[-1],.1))
        line(K,pts,.20,10)
    seam_line(seam)
    # Recessed handle with a key barrel and painted pull.
    c=point(-34,80)
    # A painted surround, the shadow of the finger recess and the pull over it.
    for w,h,depth,m,dz in ((20.4,5.8,.2,P,0),(17.4,3.7,.52,K,-.45),(17.2,3.,1.12,P,.35)):
        box(m,c+s*Y*depth+Z*dz,(w,.74,h),.34)
    disc('r34:chrome',c+Y*s*1.55-X*7,s*Y,1.1,.42,32)
    disc(K,c+Y*s*1.8-X*7,s*Y,.47,.15,18)
    line(K,[point(x,77.5-.85*sin(pi*t),.15) for t in steps(0,1,20) for x in (-40+12*t,)],.24)
    if s>0:
        loop=rounded(-164,80,19,17,2.6)
        seam_line(loop+[loop[0]])
    # Fender repeater and GT badge.
    c=point(90,66,.5)
    box(K,c,(7.7,1.3,4.2),.62)
    box('lamp:turn'+('R' if s>0 else 'L'),c+s*Y*.72,(6.8,.85,3.35),.39)
    for x in steps(-2.8,2.8,12):
        line('r34:clear',[c+V((x,s*1.17,-1.25)),c+V((x,s*1.17,1.25))],.052,5)
    c=point(90,37,.5)
    # Shield split into white and red, its letters in the other colour.
    shield=[(-2.4,1.75),(-1.2,1.95),(0,2.05),(1.2,1.95),(2.4,1.75),(2.35,-.7),(1.7,-1.5),(0,-2.35),(-1.7,-1.5),(-2.35,-.7)]
    def plate_(mat,points,d): add(mat,[c+V((s*a,s*d,b)) for a,b in points],[tuple(range(len(points)))],out=s*Y)
    grid('r34:chrome',[[c+V((s*a*k,s*d,b*k)) for a,b in shield] for k,d in ((1.12,-.4),(1.12,.2),(1.02,.32))],True,smooth=False)
    plate_('r34:chrome',shield,.32)
    plate_('ivory',[(-2.15,1.55),(-1.1,1.72),(-.06,1.8),(-.06,-2.08),(-1.55,-1.35),(-2.12,-.65)],.36)
    plate_('r34:red',[(.06,1.8),(1.1,1.72),(2.15,1.55),(2.12,-.65),(1.55,-1.35),(.06,-2.08)],.36)
    label('r34:red',c+V((-s*1.08,s*.42,.12)),'G',2.3,s*X)
    label('ivory',c+V((s*1.06,s*.42,.12)),'T',2.3,s*X)

def inside(p,loop):
    x,y=p
    return sum((a[1]>y)!=(b[1]>y) and x<a[0]+(b[0]-a[0])*(y-a[1])/(b[1]-a[1])
               for a,b in zip(loop,loop[1:]+loop[:1]))%2

def build_body():
    from skyline_front import bonnet, nose
    from skyline_rear import tail, deck
    part('Coachwork')
    roof(P)
    for s in (-1,1):
        glasshouse(s)
        sides(s)
    bonnet()
    nose()
    deck()
    tail()
    box(K,(0,0,21),(385,130,15),5)
    part('Body')
