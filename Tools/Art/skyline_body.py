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
    'r34:chrome': (.71,.73,.75,.96,.15),
    'r34:lamp': (.77,.8,.82,.6,.16,.22),
    'r34:projector': (.10,.19,.34,.9,.04),
    'r34:lens': (.038,.056,.067,.08,.08,0,.12),
    'r34:red': (.45,.009,.012,.22,.21,.11),
    'r34:amber': (.91,.26,.004,.26,.21,.15),
    'r34:clear': (.52,.56,.58,.35,.23,.09),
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

def roof(m,offset=0):
    rows=[]
    for x in steps(-83,27,42):
        t=(x+83)/110
        h=132.8+3.2*sin(pi*t)
        w=60+2.6*sin(pi*t)
        rows.append([(x,w*u,h-4.1*u*u+offset) for u in steps(-1,1,44)])
    grid(m,rows,out=Z)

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
    front_top=[side(-41+59*u,128+.75*sin(pi*u)) for u in steps(0,1,24)]
    front_top.extend([side(18+56*u,128-37.5*u**1.25) for u in steps(0,1,20)[1:]])
    front_base=[side(-52+127*u,92-3*u) for u in steps(0,1,44)]
    rear_top=[side(-101+35*u,95.3+30.7*(1-(1-u)**1.4)) for u in steps(0,1,12)]
    rear_top.extend([side(-66+17*u,126+2*u) for u in steps(0,1,16)[1:]])
    rear_base=[side(-102+42*u,94-2*u) for u in steps(0,1,28)]
    pane('r34:window',front_base,front_top)
    pane('r34:rear',rear_base,rear_top)
    grid('r34:lip',[[front_base[0],front_top[0]],[rear_base[-1],rear_top[-1]]],out=s*Y)
    line(K,[front_base[0],front_top[0]],.6,12)
    # Match the outer edge directly to the roof crown and glass margins.
    def roof_edge(x):
        t=(x+83)/110
        return V((x,s*(60+2.6*sin(pi*t)),128.7+3.2*sin(pi*t)))
    rail=rear_top+[front_top[0]]+front_top[1:]
    outside=[V((-150+67*u,s*(72-12*u),97+31.7*u)) for u in steps(0,1,12)[:-1]]
    outside.extend([roof_edge(x) for x in steps(-83,-49,16)])
    outside.append(roof_edge(-41))
    outside.extend([roof_edge(x) for x in steps(-41,27,24)[1:]])
    outside.extend([V((27+61*u,s*(60+16*u),128.7-40.7*u)) for u in steps(0,1,20)[1:]])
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
                    z=88+40.7*t+4.1*(1-u*u)*t
                    y=76-16*t
                else:
                    x=-150+67*t-3.8*(1-u*u)*sin(pi*t)
                    z=97+31.7*t+4.1*(1-u*u)*t
                    y=72-12*t
                row.append(V((x,s*y*u,z)))
            rows.append(row)
        grid('r34:window' if front else 'r34:rear',rows,out=Z)
        for edge in (rows[0],rows[-1],[r[-1] for r in rows]):
            line(K,edge,.6,14)
        if not front:
            for i in range(2,23,2):
                line('r34:mesh',rows[i],.065,5)

def belt(x):
    return curve(x,[(-227,96),(-176,97),(-150,97),(-102,94),(-54,92),(75,89),(88,88),(133,82),(187,75),(212,73)])

def flank(x,z):
    # Subtle shoulder and pressed horizontal character line. The flares
    # taper into the doors, with a folded return at the wheel opening.
    h=belt(x)
    w=curve(x,[(-228,83.5),(-206,86.5),(-168,87),(-95,85.6),(-52,84.8),(72,85.1),(92,86),(132,87),(180,86),(208,82)])
    t=(h-z)/max(1,h-25)
    y=w-8*max(0,1-3.7*t)**2-1.6*max(0,1.85*t-1)**2
    y+=.32*exp(-((z-52)/2.3)**2)-.18*exp(-((z-49.5)/1.9)**2)
    d=abs(abs(x)-133.25)
    dist=sqrt(d*d+(z-32.66)**2)
    if z<32.66: dist=d
    flare=exp(-((dist-37.6)/13)**2)*min(1,max(0,(z-25)/18))
    y+=flare*max(0,89.25-y)*max(0,min(1,(h-z)/8))
    return min(y,89.25)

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
        y=min(88.75,flank(x,26))
        rows.append([(x,s*(y+dy),z) for dy,z in ((-1.5,26.8),(0,26),(.45,25),(.5,22),(.25,21),(-.25,20.5),(-1.6,18),(-1.8,16),(-2.8,15.2),(-9,15.2))])
    grid(P,rows,out=s*Y)
    # Close the skirt ends where they face into the wheel wells.
    for row,out in ((rows[0],-X),(rows[-1],X)):
        add(P,row,[tuple(range(len(row)))],out=out)
    line(K,[point(x,26.4,.05) for x in steps(-95.65,95.65,60)],.15,8)
    # Uniform narrow shadow gaps and a body-colour perimeter on the door.
    seam=[(-54,92),(-56,88),(-56.5,65),(-53,46),(-48,31),(-44,26.7),(-38,25.9),
          (69,25.9),(74,27),(77,31),(79,49),(79,76),(77,83),(72,89)]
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
    for w,h,depth,m in ((20,6,.22,K),(18.8,5.4,.42,'r34:lip'),(17.2,4.0,1.06,P)):
        box(m,c+s*Y*depth,(w,.74,h),.34)
    disc('r34:chrome',c+Y*s*1.55-X*7,s*Y,1.1,.42,32)
    disc(K,c+Y*s*1.8-X*7,s*Y,.47,.15,18)
    line(K,[point(x,77.5-.85*sin(pi*t),.15) for t in steps(0,1,20) for x in (-40+12*t,)],.24)
    if s>0:
        loop=rounded(-164,80,19,17,2.6)
        seam_line(loop+[loop[0]])
    # Fender repeater and GT badge.
    c=point(90,66,.5)
    box(K,c,(7.7,1.3,4.2),.62)
    box('r34:amber',c+s*Y*.72,(6.8,.85,3.35),.39)
    for x in steps(-2.8,2.8,12):
        line('r34:clear',[c+V((x,s*1.17,-1.25)),c+V((x,s*1.17,1.25))],.052,5)
    c=point(90,37,.5)
    box('r34:chrome',c,(4.4,.6,4.6),.26)
    box('r34:red',c+s*Y*.4,(3.7,.3,3.9),.12)
    label('white',c+s*Y*.62,'GT',2.2,s*X)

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
