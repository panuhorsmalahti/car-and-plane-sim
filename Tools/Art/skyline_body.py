"""BNR34 V-spec exterior, in road-local centimeters. X forward, Y right."""
from model import *
from math import exp
from mathutils.geometry import delaunay_2d_cdt

paint.update({
    'r34:paint': (.013,.112,.47,.42,.29),
    'r34:seal': (.012,.0125,.014,1,.55),
    'r34:mesh': (.045,.05,.058,.6,.35),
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
    for l,r in [(-224,-170.85),(-95.65,95.65),(170.85,199)]:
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
    seam_line([(-210,96),(-212,89),(-212,65),(-212,59),(-210,57),(-171,54)])
    seam_line([(171,58),(196,58),(199,58)])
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

def bonnet():
    # The hood and front wings meet along the falling headlight shoulder.
    stations=[(88,76,88),(107,76,86.5),(130,75,84),(151,74,81.6),(170,74,79),
              (187,74,76),(201,74,73),(211,74,71)]
    rows=[]
    for x,w,z in stations:
        rows.append([(x,w*u,z+2.9*(1-u*u)+1.2*exp(-((abs(u)-.65)/.105)**2)) for u in steps(-1,1,64)])
    grid(P,rows,out=Z)
    # Fold the front edge down into the upper grille surround.
    nose_edge=[]
    for _,y,_ in rows[-1]:
        z=74-3.2*(y/76)**2
        nose_edge.append(V((front_depth(y,z),y,z)))
    grid(P,[[V(p),V(p).lerp(q,.55)+Z*.25,q] for p,q in zip(rows[-1],nose_edge)],out=Z)
    line(K,[V(p)+Z*.05 for p in rows[-1]],.21,10)
    for s in (-1,1):
        wing=[]
        seam=[]
        for x,w,z in stations:
            edge=V((x,s*w,z))
            side=V((x,s*flank(x,belt(x)),belt(x)))
            seam.append(edge)
            wing.append([edge,edge.lerp(side,.3)+Z*.65,edge.lerp(side,.64)+Z*.9,side])
        grid(P,wing,out=Z)
        line(K,seam,.21,10)
        line(K,[V((88,s*76,88)),V((88,s*68,90)),V((88,0,91))],.3,10)
        # Recessed washer nozzle and wiper assembly.
        box(K,(102,s*31,90.3),(2.3,3.6,.8),.32)
        pivot=V((86,s*49,90))
        disc(K,pivot,Z,1.55,1.1)
        tip=V((85,s*17,91))
        line('r34:lip',[pivot,V((83,s*34,91.4)),tip],.48,10)
        line(K,[V((84,s*45,91)),tip,V((85,s*3,91.2))],.35,10)
    grid('r34:lip',[[V((x,y,87.6+2.3*(1-(y/76)**2))) for y in steps(-76,76,40)] for x in (80,88)],out=Z)

def inside(p,loop):
    x,y=p
    return sum((a[1]>y)!=(b[1]>y) and x<a[0]+(b[0]-a[0])*(y-a[1])/(b[1]-a[1])
               for a,b in zip(loop,loop[1:]+loop[:1]))%2

def face(outline,holes,depth,direction):
    # Constrained triangulation lets the apertures follow the curved bumper
    # without intersecting the lens or leaving a painted surface behind it.
    points=[]
    edges=[]
    for loop in [outline]+holes:
        start=len(points)
        points.extend(loop)
        edges.extend((start+i,start+(i+1)%len(loop)) for i in range(len(loop)))
    for y in steps(-88,88,84):
        for z in steps(14,97,46):
            if inside((y,z),outline) and not any(inside((y,z),hole) for hole in holes):
                points.append((y,z))
    coords,_,faces,*_=delaunay_2d_cdt([V(p) for p in points],edges,[],0,.001)
    verts=[(depth(y,z),y,z) for y,z in coords]
    triangles=[]
    for tri in faces:
        p=sum((coords[i] for i in tri),V((0,0)))/3
        if inside(p,outline) and not any(inside(p,hole) for hole in holes):
            triangles.append(tri)
    add(P,verts,triangles,True,out=direction*X)
    for hole in holes:
        lip=[V((depth(y,z),y,z)) for y,z in hole]
        grid(P,[[p,p-X*direction*.55,p-X*direction*2.8,p-X*direction*5] for p in lip],True)
        line(K,[p-X*direction*2.5 for p in lip+[lip[0]]],.3,8)

def front_depth(y,z):
    a=abs(y)
    x=222-3.5*(a/75)**2-7.5*max(0,(a-72)/17.25)**2
    x-=2.2*max(0,(z-50)/24)**2
    x-=.8*exp(-((z-54)/2.3)**2)
    x-=1.1*exp(-((z-40)/5.5)**2)*min(1,a/35)
    x-=1.5*max(0,(20-z)/4)**2
    return x

def grille(y,z,w,h,depth):
    box(K,(depth-.8,y,z),(1,w+2.6,h+1.6),.46)
    # Expanded metal screen, clipped to the opening.
    for sign in (-1,1):
        for k in steps(-w/2-h,w/2+h,int((w+2*h)/2.3)):
            low=max(-h/2,-w/2-k)
            high=min(h/2,w/2-k)
            if high>low:
                line('r34:mesh',[(depth,y+sign*(k+t),z+t) for t in (low,high)],.095,5)

def emblem(x,y,z,sign,scale):
    right=-Y*sign
    for m,dx in (('r34:chrome',0),('r34:red',.18)):
        label(m,V((x+dx*sign,y,z-1.6*scale)),'R',5.3*scale,right)
    label('r34:chrome',(x,y,z+1.65*scale),'GT',3.3*scale,right)
    for dz in (-.15,.15):
        line('r34:chrome',[V((x,y,z+dz*scale))+right*t*scale for t in (-1.9,1.9)],.1,8)

def headlamp(s,loop):
    # Smoked surround, twin faceted reflectors and prismatic outer turn lens.
    def lens(y,z,dx):
        return V((front_depth(y,z)-dx,y,z))
    edge=[lens(y,z,1.3) for y,z in loop]
    line(K,edge+[edge[0]],.5,12)
    bezel=[lens(y,z,4.2) for y,z in loop]
    add('r34:lip',bezel,[tuple(range(len(loop)))],out=X)
    # Inboard projector with its glass ball, outboard main reflector.
    for y,z,r,projector in [(s*51,62.2,5.1,True),(s*67.5,64,5.7,False)]:
        c=lens(y,z,3.8)
        bowl=[]
        for d,k in ((.05,.12),(.25,.45),(.7,.76),(1.3,.94),(1.7,1)):
            bowl.append([c+X*d+V((0,dy,dz)) for dy,dz in rounded(0,0,r*2.55*k,r*1.9*k,r*.8*k)])
        grid('r34:chrome',bowl,True)
        ring('r34:lip',c+X*1.75,X,r*.83,.42,64)
        ring('r34:chrome',c+X*2.0,X,r*.66,.3,64)
        if projector:
            lathe('r34:projector',c+X*.7,X,[(t*r*.62,r*.64*sqrt(max(.01,1-t*t))) for t in steps(0,1,10)],56)
        else:
            disc('r34:clear',c+X*.9,X,r*.3,.6,40)
            disc('r34:lip',c+X*1.6,X,r*.17,1.4,32)
    # Small side marker at the swept outer tip.
    disc('r34:clear',lens(s*76.5,64.5,2.4),X,2.1,.5,32)
    center=V((s*59,64))
    rows=[]
    for t in steps(.02,1,7):
        rows.append([lens(*center.lerp(V(p),t),.45+.7*t*t) for p in loop])
    grid('r34:lens',rows,True,out=X)
    add('r34:lens',rows[0],[tuple(range(len(loop)))],out=X)
    for y in steps(73,78,6):
        line('r34:clear',[lens(s*y,z,.86) for z in (60.7,64,68.3)],.052,6)

def nose():
    outline=[(y,16) for y in steps(-83,83,56)]
    outline.extend([(86,19),(87,26),(88,39),(88.5,51),(88,57),(85,64),(81,69)])
    outline.extend([(y,74-3.2*(y/76)**2) for y in steps(76,-76,48)])
    outline.extend([(-81,69),(-85,64),(-88,57),(-88.5,51),(-88,39),(-87,26),(-86,19)])
    holes=[rounded(0,59,69,10.8,2),rounded(0,33,73,21,3)]
    lamps=[]
    for s in (-1,1):
        loop=[(s*y,z) for y,z in [(40,57),(40.2,61),(41.8,65),(45,66.8),(69,70.1),(75,69.9),
            (78,68.3),(80,65),(80,61),(78,59),(74,58),(51,56.5),(42,56.2)]]
        lamps.append(loop)
        holes.extend([loop,rounded(s*60,46.6,12.7,7.3,1.45),rounded(s*59,30.8,30,9,2.7),
                      rounded(s*59,20.7,29,4.5,1.5)])
    face(outline,holes,front_depth,1)
    grille(0,59,68,10.3,215)
    grille(0,33,72,20.3,214)
    for z in steps(23.5,42.5,15):
        line('r34:mesh',[(214.5,y,z) for y in (-35,35)],.17,6)
    emblem(219,0,59,1,1.2)
    for s,loop in zip((-1,1),lamps):
        headlamp(s,loop)
        grille(59*s,30.8,29,8.7,213)
        grille(59*s,20.7,28,4.3,212)
        c=V((front_depth(60,46.6)-1.9,s*60,46.6))
        box('r34:amber',c,(1.8,12.5,7.2),.85)
        for y in steps(-5.4,5.4,18):
            line('r34:clear',[c+V((.95,y,z)) for z in (-2.8,2.8)],.068,6)
        # Wrap the bumper into the wheel opening, including its stepped lower lip.
        corner=[(16,83),(19,86),(26,87),(39,88),(51,88.5),(57,88),(64,85),(69,81)]
        rows=[]
        for z in steps(16,69,44):
            y=interp(z,corner)
            edge=V((front_depth(y,z),s*y,z))
            side=V((199,s*flank(199,max(23,z)),z))
            rows.append([edge,edge.lerp(side,.18)+s*Y*.65,edge.lerp(side,.5)+s*Y*.72,side])
        grid(P,rows,out=s*Y)
        line(K,[V((front_depth(y,58),s*y,58)) for y in steps(81,87.6,12)]+[V((199,s*flank(199,58),58))],.2,8)
        # Fill the upper corner above the lens and return the lip under the car.
        wing=[V((x,s*flank(x,belt(x)),belt(x))) for x in steps(199,211,12)]
        grid(P,[[p,p.lerp(q,.5)+Z*.3,q] for p,q in zip(wing,[
            rows[-1][-1].lerp(rows[-1][0],u) for u in steps(0,1,12)])],out=Z)
        # Close the short shoulder between the rounded lamp and upper fascia.
        shoulder=[V((x,s*74,71)) for x in steps(211,front_depth(74,71),12)]
        grid(P,[[p,p.lerp(q,.5)+Z*.4,q] for p,q in zip(shoulder,[
            wing[-1].lerp(rows[-1][0],u) for u in steps(0,1,12)])],out=Z)
        grid('r34:lip',[[p,p-Z*3,p-Z*3-s*Y*8] for p in rows[0]],out=s*Y)
        grid(P,[[V((199,s*flank(199,23),23)),rows[0][-1]],[V((170.85,s*flank(170.85,25),25)),V((170.85,s*flank(170.85,25),16))]],out=s*Y)
    # Carbon splitter follows the bumper plan and sits at the clearance datum.
    rows=[]
    for y in steps(-83,83,86):
        x=front_depth(y,16)
        rows.append([(x-8,y,17),(x,y,16.3),(x+.5,y,15.4),(x+.3,y,13.4),(x-.4,y,13),(x-25,y,13)])
    grid('r34:lip',rows,out=X)
    box('r34:lip',(217,0,39),(3,47,14),.75)
    box('ivory',(218.85,0,39),(.8,44,12),.37)
    box('ocean',(219.3,20,39),(.1,3.5,11.4))
    label('black',(219.4,0,39),'HEL-034',8,-Y)
    for y in (-15,15):
        disc('r34:chrome',(219.45,y,43.6),X,.38,.2,16)

def rear_depth(y,z):
    x=-238+3.1*(y/80)**2+7.5*max(0,(abs(y)-74)/15.25)**2
    x+=3.2*max(0,(z-56)/41)**2
    x+=1.8*max(0,min(1,(z-49)/6))*max(0,min(1,(65-z)/5))
    x+=2.5*max(0,min(1,(25-z)/7))
    return x

def tail():
    outline=[(y,18) for y in steps(-81,81,44)]
    outline.extend([(88,23),(89,39),(88,55),(85,74),(80,90),(74,96)])
    outline.extend([(y,97) for y in steps(70,-70,40)])
    outline.extend([(-74,96),(-80,90),(-85,74),(-88,55),(-89,39),(-88,23)])
    # The fascia meets the quarter panels flush instead of standing proud of them.
    outline=[(max(-flank(-224,z)-.6,min(flank(-224,z)+.6,y)),z) for y,z in outline]
    holes=[rounded(0,37,42,18,2),rounded(-29,42,17.5,7.5,1.3),rounded(29,42,17.5,7.5,1.3)]
    for s in (-1,1):
        for y,z,r in ((70,78,10.8),(48.5,75.2,8.1)):
            holes.append([(s*y+r*cos(a),z+r*sin(a)) for a in steps(0,tau,64)[:-1]])
    face(outline,holes,rear_depth,-1)
    for s in (-1,1):
        for y,z,r in ((70,78,10.8),(48.5,75.2,8.1)):
            c=V((rear_depth(y,z)+1.2,s*y,z))
            disc(K,c+X*2.8,X,r,2.1,64)
            ring('r34:chrome',c+X*.38,X,r-.48,.26,64)
            lathe('r34:red',c,X,[(1.2,r-.7),(.1,r-.7),(-.4,r-1.1),(-.65,r*.75),(-.85,r*.42),(-.87,.1)],72)
            ring('r34:red',c-X*.46,X,r*.78,.24,64)
            disc('r34:amber' if y<60 else 'r34:red',c-X*.95,X,r*.46,.52,48)
            for i in range(32):
                a=tau*i/32
                v=Y*cos(a)+Z*sin(a)
                line('r34:red',[c+v*r*.52-X*.83,c+v*r*.71-X*.68],.09,6)
        # Surround and trunk joint, with the stepped lower valance.
        edge=[(s*y,z) for y,z in ((38,62),(38,70),(40,82),(47,87),(59,92),(63,96))]
        line(K,[V((rear_depth(y,z)-.12,y,z)) for y,z in edge],.22,10)
        rows=[]
        for z in steps(18,96,44):
            y=min(flank(-224,z)+.6,interp(z,[(18,81),(23,88),(39,89),(55,88),(74,85),(90,80),(96,74)]))
            p=V((rear_depth(y,z),s*y,z))
            q=V((-224,s*flank(-224,max(22,z)),z))
            rows.append([p,p.lerp(q,.35)+Y*s*.85,p.lerp(q,.65)+Y*s*.62,q])
        grid(P,rows,out=s*Y)
        grid(P,[[V((-224,s*flank(-224,22),22)),rows[0][-1]],[V((-170.85,s*flank(-170.85,25),25)),V((-170.85,s*flank(-170.85,25),18))]],out=s*Y)
        box('r34:lip',(-235.6,s*29,42),(2.2,18,8),1)
        box('r34:clear' if s>0 else 'r34:red',(-236.8,s*29,42),(1.4,16.5,6.6),.66)
        for y in steps(-7,7,18):
            line('r34:mesh',[(-237.6,s*29+y,z) for z in (39.5,44.5)],.06,5)
    line(K,[V((rear_depth(y,62)+.12,y,62)) for y in steps(-82,82,72)],.19,10)
    line(K,[V((rear_depth(y,54)+.17,y,54)) for y in steps(-85,85,72)],.16,10)
    emblem(-237.6,31,67,-1,1.35)
    ring('r34:chrome',(-236.8,0,74),X,3.6,.46,48)
    box('r34:chrome',(-237.1,0,74),(.7,9,2.3),.3)
    label(K,(-237.52,0,74),'NISSAN',1.68,Y)
    disc('r34:chrome',(-236.8,29,76),X,1.7,1,32)
    disc(K,(-237.4,29,76),X,.92,.3,24)
    for i,letter in enumerate('SKYLINE'):
        y=9.8*(i-3)
        label('r34:chrome',(rear_depth(y,58)-.18,y,58),letter,4.5,Y)
    box('r34:red',(-235.8,0,90),(1.9,22,3.5),.82)
    box('r34:lip',(-235,0,37),(3,41,17),1.2)
    box('ivory',(-237,0,37),(1,39,12),.45)
    box('ocean',(-237.54,-18,37),(.1,3,11.5))
    label('black',(-237.65,0,37),'HEL-034',7.4,Y)
    for y in (-14,14):
        disc('r34:chrome',(-237.7,y,41.5),X,.42,.18,16)
    # Lower valance and recessed rear diffuser.
    rows=[]
    for y in steps(-81,81,48):
        x=rear_depth(y,18)
        rows.append([(x,y,18),(x+.7,y,16.9),(x+1.7,y,15.8),(x+3.6,y,15.5),(x+13,y,15.5)])
    grid(P,rows,out=-X)
    # Sculpted lower corner extensions wrap into the diffuser.
    for s in (-1,1):
        skirt=[]
        for y in steps(55,81,16):
            x=rear_depth(y,18)
            skirt.append([(x+3,s*y,15.7),(x+3,s*y,14.4),(x+4,s*y,13.8),(x+14,s*y,13.8)])
        grid(P,skirt,out=-X)
    box('r34:lip',(-219,0,16),(31,151,5.8),1.9)
    for y in (-38,-18,18,38):
        box('r34:lip',(-225,y,15),(22,1.3,4),.62)
    for y in (-52,-42):
        lathe('r34:chrome',(-231,y,22),X,[(-6.3,4),(-6.3,4.45),(-5.8,4.7),(7,4.7)],48)
        disc(K,(-236,y,22),X,4.1,.65,48)

def deck():
    rows=[]
    for x in steps(-224,-150,22):
        w=interp(x,[(-224,76),(-185,78),(-150,72)])
        rows.append([(x,w*u,97+1.3*(1-u*u)) for u in steps(-1,1,36)])
    grid(P,rows,out=Z)
    # The trunk lid radiuses down into the rear fascia.
    lip=[]
    for _,y,_ in rows[0]:
        z=97-max(0,abs(y)-70)*.45
        lip.append(V((rear_depth(y,z),y,z)))
    grid(P,[[V(p),V(p).lerp(q,.6)+Z*.45,q] for p,q in zip(rows[0],lip)],out=Z)
    for s in (-1,1):
        shoulder=[]
        for x in steps(-224,-150,37):
            w=interp(x,[(-224,76),(-185,78),(-150,72)])
            a=V((x,s*w,97))
            b=V((x,s*flank(x,belt(x)),belt(x)))
            shoulder.append([a,a.lerp(b,.3)+Z*.55,a.lerp(b,.7)+Z*.6,b])
        grid(P,shoulder,out=Z)
        line(K,[row[0]+Z*.05 for row in shoulder],.2,8)
        line(K,[V(row[18+s*15]) for row in rows],.16,8)
        # Aerofoil feet with filleted bases, tapered struts and end plates.
        box(P,(-197,s*47,98.5),(22,14,2.2),1)
        strut=[]
        for z,w,d,x in ((99,10,19,-197),(101,6,16,-198),(109,4,13,-201),(112,4,11,-203)):
            strut.append([(x+dx,s*47+dy,z) for dx,dy in rounded(0,0,d,w,1.8)])
        grid(P,strut,True)
        end=[(-219,117),(-218,114),(-213,111),(-200,110),(-195,111),(-193,114),(-194,116),(-211,118)]
        for y in (76.8,78.5):
            add(P,[(x,s*y,z) for x,z in end],[tuple(range(len(end)))],out=s*Y)
        grid(P,[[(x,s*y,z) for x,z in end] for y in (76.8,78.5)],True)
        line(P,[(x,s*78.5,z) for x,z in end+[end[0]]],.45,12)
        disc('r34:chrome',(-213,s*79,115),Y,.75,.3,20)
    blade=[]
    for y in steps(-77,77,38):
        blade.append([(x,y,z+.9*(y/77)**2) for x,z in [(-216,114.3),(-209,112.6),(-201,112.1),(-194,113.1),
            (-193.5,114.2),(-200,115.1),(-206,115.3),(-215,114.9),(-216,114.3)]])
    grid(P,blade,out=Z)
    line('r34:lip',[row[0] for row in blade],.5,10)
    line(K,[V((x,y,98.5)) for x,y in [(-150,-68),(-150,0),(-150,68)]],.25,10)

def build_body():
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
