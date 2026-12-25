"""BNR34 tail. One skin wraps from wheel arch to wheel arch, and the bumper, lamp
panels and boot face are cut from it. The boot lid closes the top.

u runs around the plan curve in cm from the centreline, z is height."""
from model import *
from bisect import bisect_right
from math import exp
from skyline_body import P,K,curve,steps,rounded,flank,belt
from skyline_front import smooth,fillet,divide,shrink,sheet,recess,edge,emblem

ARCH=170.85          # rear edge of the wheel opening
BACK=237.5           # rearmost point of the bumper; the plate reaches 238
SEAM=62.             # bumper to lamp panel joint across the back

def make_plan():
    points=[(2.,-42),(.6,-20),(0,0),(.6,20),(2.,42),(3.7,57),(5.6,68),(7.9,75.6),(11.2,81.2),(16.4,84.9),(24,86.6),(37,87.4),(BACK-ARCH,88.2),(80,88.6)]
    points=[V(p) for p in points]
    out=[]
    for i in range(2,len(points)-2):
        a,b,c,d=points[i-1:i+3]
        for t in steps(0,1,40)[:-1]:
            out.append(.5*((2*b)+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(3*b-a-3*c+d)*t**3))
    out.append(points[-2])
    length=[0.]
    for a,b in zip(out,out[1:]): length.append(length[-1]+(b-a).length)
    return out,length
PLAN,LENGTH=make_plan()
END=LENGTH[-1]

def plan(u):
    w=min(abs(u),END)
    i=min(max(0,bisect_right(LENGTH,w)-1),len(PLAN)-2)
    t=(w-LENGTH[i])/(LENGTH[i+1]-LENGTH[i])
    return PLAN[i].lerp(PLAN[i+1],t),(PLAN[i+1]-PLAN[i]).normalized()

def seam_height(u):
    """The joint falls from the tail corner to the wheel arch."""
    return SEAM-5*max(0,min(1,(plan(u)[0].x-13)/(BACK-ARCH-13)))

# How far the tail leans forward from the bumper face at each height.
LEAN=[(12,4.2),(16,3.),(22,1.5),(30,.5),(38,.1),(45,0),(51,0),(54,.4),(56,1.9),(58,3.6),(60,4.4),(64,4.9),
      (74,5.3),(82,5.9),(87,7.2),(91,8.7),(94,10.5),(95.3,12.1),(96,13.8),(97,18)]

def skin(u,z,off=0.):
    s=-1 if u<0 else 1
    p,d=plan(u)
    # Measure the ledge from the joint, which is lower along the side.
    level=z+(SEAM-seam_height(u))*smooth(z,42,54)*(1-smooth(z,66,88))
    back=p.x+curve(level,LEAN)*(1-smooth(p.x,15,60))
    x=-(BACK-back)
    h=belt(x)
    side=flank(x,max(22,min(z,h)))
    y=p.y*side/flank(x,55)
    # The lamp panel sits inboard of the bumper corner.
    y-=1.5*smooth(level,54,59)*smooth(abs(u),20,70)*(1-smooth(p.x,12,48))
    k=1-smooth(BACK-back,ARCH,ARCH+24)
    y+=(side-y)*k
    return V((x-d.y*off,s*min(89.25,y+d.x*off),z))

def at(y,z):
    """Distance around the tail where the skin reaches this half width."""
    lo,hi=0.,END*.75
    for _ in range(30):
        m=(lo+hi)/2
        if skin(m,z).y<abs(y): lo=m
        else: hi=m
    return lo if y>=0 else -lo

def loop_at(points): return [(at(y,z),z) for y,z in points]

def surface(u,z):
    y=abs(skin(u,z).y) if abs(u)<30 else 99
    # Shallow pocket behind the number plate.
    off=-1.7*(1-smooth(y,20.2,21.8))*smooth(z,28.6,30)*(1-smooth(z,43,45.2))
    # Lower corners flick out like the factory extensions.
    off+=.7*(1-smooth(z,17,21.5))*(1-smooth(abs(u),END-16,END-2))*smooth(abs(u),60,70)
    return off

def top(u): return belt(skin(u,90).x)

CORNER=at(79,80)
def deck_point(v,t):
    """Boot top: v across the car, t from the rear window to the tail."""
    def rim(q,s):
        # Along the shoulder from the window to the tail corner.
        x0=150.
        arch=(ARCH-x0)/(ARCH-x0+END-CORNER)
        if q<arch:
            x=-(x0+(ARCH-x0)*q/arch)
            return V((x,s*flank(x,belt(x)),belt(x)))
        u=END+(CORNER-END)*(q-arch)/(1-arch)
        return skin(s*u,top(u))
    def front(q): return V((-150,q*flank(-150,97),97+1.3*(1-q*q)))
    def rear(q): return skin(q*CORNER,top(q*CORNER))
    a,b=rim(t,-1),rim(t,1)
    w=(v+1)/2
    p=a.lerp(b,w)+front(v).lerp(rear(v),t)
    q=front(-1).lerp(front(1),w).lerp(rear(-1).lerp(rear(1),w),t)
    # A little crown keeps the panel from looking pressed flat.
    return p-q+Z*(1-v**4)*1.1*sin(pi*min(1,t))**.8

def deck():
    grid(P,[[deck_point(v,t) for v in steps(-1,1,72)] for t in steps(0,1,44)],out=Z)
    line(K,[V((x,y,98.5)) for x,y in [(-150,-68),(-150,0),(-150,68)]],.25,10)
    for s in (-1,1):
        start=at(59,95.9)/CORNER
        line(K,[deck_point(s*(.845+(start-.845)*t),t)+Z*.03 for t in steps(0,1,40)],.2,8)
    wing()

def wing():
    """Adjustable aerofoil: black upper skin, painted underside, struts and end plates."""
    def section(t,above):
        x=-230.8+27.8*t
        camber=110.9+6.*(1-t)**2.2
        thick=4.4*sqrt(max(0,1-t))*t**.8+.4*(1-t)
        return V((x,0,camber+(thick*.6 if above else -thick*.4)))
    across=[Y*y for y in steps(-76.5,76.5,24)]
    def strip(mat,points,out): grid(mat,[[p+y for p in points] for y in across],out=out)
    strip(P,[section(t,True) for t in steps(0,.999,18)]+[section(.999,False)],Z)
    # The adjustable flap shows its dark face to the rear, above the painted main plane.
    strip('r34:lip',[section(0,True),section(0,True)-X*.25-Z*.25]+[section(t,False)-X*.2 for t in steps(0,.4,8)],-X)
    strip(P,[section(.4,False)+X*.3,section(.4,False)-X*.9-Z*.35,section(.4,False)-X*.9-Z*1.1,section(.46,False)-Z*.75]+[section(t,False) for t in steps(.58,.999,10)],-Z)
    for y in (-37,0,37): box(K,section(.4,False)+Y*y-X*.7,(1.3,1.1,1.6),.2)
    outline=fillet([(-232.5,117.9),(-219,117.),(-206,113.8),(-201.6,111.2),(-204,108.9),(-213,107.3),(-222,107.6),(-229.5,110.4),(-233,114)],[1.6,6,5,1.2,3,6,6,4,2.5],5)
    c=sum((V(p) for p in outline),V((0,0)))/len(outline)
    for s in (-1,1):
        rows=[]
        for y,k in ((75.6,.94),(75.9,.985),(76.6,1),(77.6,1),(78.4,.97),(78.8,.9)):
            rows.append([V((c.x+(a-c.x)*k,s*y,c.y+(b-c.y)*k)) for a,b in outline+outline[:1]])
        grid(P,rows)
        for row,direction in ((rows[0],-s*Y),(rows[-1],s*Y)):
            add(P,row[:-1],[tuple(range(len(row)-1))],out=direction)
        disc(K,(-226,s*78.85,113.6),s*Y,.75,.25,20)
        # Strut flares into a foot on the boot lid.
        strut=[]
        for z,w,d,x in ((96.8,14.5,27,-203.5),(98.3,13.4,26,-203.5),(99.1,9.6,22.5,-203.8),(100.6,6.4,18.5,-204.6),(103,5.,16.4,-206),(106.5,4.4,14.6,-207.4),(109.4,4.4,15.,-209),(111.2,4.8,15.4,-209.6)):
            r=min(w,d)*.42
            loop=rounded(0,0,d,w,r)
            strut.append([(x+a,s*47+b,z-(a*.1 if z>108 else 0)) for a,b in loop+loop[:1]])
        grid(P,strut)
        line(K,[(x,y,97.7) for x,y in [(-203.5+a,s*47+b) for a,b in rounded(0,0,27.2,14.7,6.)]],.12,6)

LAMPS=((70.4,77.4,10.5),(49.6,74.4,8.3))
def circle(y,z,r,n=64): return [(y+r*cos(a),z+r*sin(a)) for a in steps(0,tau,n)[:-1]]

def lamp(y,z,loop,r):
    """Round lamp set square to the panel, with a stepped lens and a domed centre."""
    rim=[skin(u,h,surface(u,h)) for u,h in loop]
    c=sum(rim,V((0,0,0)))/len(rim)
    n=V((0,0,0))
    for a,b in zip(rim,rim[1:]+rim[:1]): n+=(a-c).cross(b-c)
    n.normalize()
    if n.x<0: n=-n       # n points into the car
    recess(loop,surface,4.5,skin=skin,inward=n)
    c+=n*1.35
    disc(K,c+n*2.6,n,r+.2,1.2,64)
    line(K,[p+n*.5 for p in rim+rim[:1]],.16,6)
    lathe('r34:red',c,n,[(2.2,r-.15),(.45,r-.2),(-.1,r-.55),(-.4,r-1.3),(-.45,r*.8),(-.2,r*.76),(.35,r*.72),(.5,r*.6),(.5,r*.52)],72)
    ring('r34:red',c-n*.38,n,r*.79,.2,64)
    dome='r34:amber' if y<60 else 'r34:red'
    k=r*.53
    lathe(dome,c,n,[(.6,k),(-.35,k*.99),(-.8,k*.9),(-1.05,k*.68),(-1.18,k*.35),(-1.2,.02)],56)
    ring('r34:chrome',c-n*.05+n*.35,n,k+.12,.13,48)
    # Ribs of the reflector showing through the outer lens.
    side=n.cross(Z).normalized();up=side.cross(n)
    for i in range(40):
        a=tau*i/40
        v=side*cos(a)+up*sin(a)
        line('r34:red',[c+v*r*.56+n*.42,c+v*r*.71+n*.28],.1,5)

def bumper_light(s,loop):
    mat='r34:red' if s>0 else 'r34:clear'      # fog lamp right, reversing lamp left
    recess(loop,surface,1.6,skin=skin,inward=X)
    glass=lambda u,z:surface(u,z)-.6
    inner=shrink(loop,.3)
    sheet(mat,inner,[],glass,1.2,1.2,skin)
    edge(inner,glass,.2,skin=skin)
    lo,hi=min(p[0] for p in inner),max(p[0] for p in inner)
    for u in steps(lo+.7,hi-.7,20):
        line(mat,[skin(u,z,glass(u,z)+.05) for z in (38.4,40.8,43.3)],.09,5)

def emboss(p,text,h,stretch):
    """Raised body-colour lettering, with walls so it catches the light."""
    pts,faces=letters(text)
    front=[V(p)+h*(v.x*Y*stretch+v.y*Z) for v in pts]
    add(P,front,faces,out=-X)
    count={}
    for f in faces:
        for a,b in zip(f,f[1:]+f[:1]): count.setdefault(frozenset((a,b)),[]).append((a,b))
    for edges in count.values():
        a,b=edges[0]
        if len(edges)==1 and (front[a]-front[b]).length>.01:
            c=sum((front[i] for f in faces if a in f and b in f for i in f),V((0,0,0)))/sum(len(f) for f in faces if a in f and b in f)
            add(P,[front[a],front[b],front[b]+X*1.2,front[a]+X*1.2],[(0,1,2,3)],out=(front[a]+front[b])/2-c)

FLOOR=28.6           # top of the lower opening
def tail():
    side_bottom=[(END,21.),(END-14,19.),(at(83,20),16.6),(at(77,18),15.6),(at(69.2,16),15.6),(at(72.6,FLOOR),FLOOR)]
    right=fillet([(0,FLOOR)]+side_bottom[::-1]+[(END,40),(0,40)],[0,1.,.5,2,4,4,0,0,0],6)
    # Keep only the run from the centre opening out to the arch.
    bottom=[tuple(p) for p in right if p[1]<=FLOOR+.01 and p[0]>1]
    arch=[(END,z) for z in steps(21,belt(-ARCH),48)][1:]
    crown=[(u,top(u)) for u in steps(END,-END,190)]
    half=bottom+arch
    outline=half+crown[1:-1]+[(-u,z) for u,z in reversed(half)]
    holes=[]
    for y,z,r in LAMPS:
        for s in (-1,1): holes.append(loop_at([(s*a,b) for a,b in circle(y,z,r)]))
    for s in (-1,1): holes.append(fillet(loop_at([(s*a,b) for a,b in ((21.2,37.2),(38.8,37.5),(38.4,44.3),(21.2,44.3))]),1.1))
    loops=sheet(P,outline,holes,surface,1.3,1.,skin)
    for i,(y,z,r) in enumerate(LAMPS):
        for j in (0,1): lamp(y,z,loops[1+2*i+j],r)
    for s,loop in zip((-1,1),loops[5:]): bumper_light(s,loop)
    bottom=[p for i,p in enumerate(bottom) if not i or (V(p)-V(bottom[i-1])).length>.01]
    # Return the whole lower edge, including the opening, into the car.
    path=[(-u,z) for u,z in reversed(bottom)]+bottom
    fold=[]
    for a,b in zip(path,path[1:]):
        a,b=V(a),V(b)
        for t in steps(0,1,max(1,int((b-a).length/1.4)))[:-1]:
            u,z=a.lerp(b,t)
            o=surface(u,z)
            fold.append([skin(u,z,o),skin(u,z,o-.5)+Z*.1,skin(u,z,o-3.2)+Z*.3])
    grid(P,fold)
    for s in (-1,1):
        well=[]
        for z in steps(21,33.5,10):
            p=skin(s*END,z)
            well.append([p,p-s*Y*.8,p-s*Y*5])
        grid(P,well,out=X)
        # Joints: lamp panel, boot lid and the drop to the wheel arch.
        def draw(points,r=.2):
            # Short steps, so the joint follows the roll over the boot edge.
            fine=[V(points[0])]
            for a,b in zip(points,points[1:]):
                a,b=V(a),V(b)
                n=int((b-a).length/.5)+1
                if (b-a).length>.01: fine+=[a.lerp(b,i/n) for i in range(1,n+1)]
            line(K,[skin(u,z,surface(u,z)+.04) for u,z in fine],r,8)
        lid=fillet([(at(39,SEAM),SEAM),(at(39,79),79),(at(43.6,83.6),83.6),(at(56.6,90.2),90.2),(at(59,95.9),95.9)],[0,3,3,4,0],8)
        draw([(s*u,z) for u,z in lid[8:]])
        draw([(s*at(39,z),z) for z in steps(SEAM+1.8,lid[8][1],14)])
        turn=fillet([(at(43,SEAM),SEAM),(at(39,SEAM),SEAM),(at(39,66),66)],[0,1.8,0],8)[9:18]
        draw([(s*u,z) for u,z in turn])
        draw([(s*u,seam_height(u)) for u in steps(at(40.8,SEAM),END-.4,80)])
    draw([(u,64.2) for u in steps(at(-39,64),at(39,64),50)])
    valance()
    # Badges, lock and high level brake lamp on the boot face.
    def on(y,z): return skin(at(y,z),z)
    p=on(31.6,68.4)
    emblem(p.x-.05,31.6,68.4,-1,1.1)
    p=on(0,73)
    ring('r34:badge',p-X*.35,X,3.6,.42,48)
    box('r34:badge',p-X*.45,(.7,9.2,2.2),.3)
    label(K,p-X*.84,'NISSAN',1.65,Y)
    p=on(29.6,77.6)
    disc('r34:chrome',p-X*.2,X,1.6,.8,32)
    disc(K,p-X*.65,X,.9,.25,24)
    p=on(0,89.4)
    box(K,p+X*.55,(1.9,22.2,3.6),.7)
    box('r34:red',p+X*.35,(2.1,21.4,2.8),.7)
    for i,letter in enumerate('SKYLINE'):
        y=10*(i-3)
        p=on(y,59.2)+Z*1.7
        emboss(p-X*.35,letter,4.4,1.35)
    # Number plate.
    box('r34:lip',(-236.6,0,36.2),(1.2,41,13),.4)
    box('ivory',(-237.4,0,36.2),(.8,39.4,11.6),.3)
    box('ocean',(-237.82,-18,36.2),(.1,3,11))
    label('black',(-238,0,36.2),'HEL-034',7.4,Y)
    for y in (-14,14): disc('r34:chrome',(-237.8,y,40.7),X,.38,.18,16)

def valance():
    """Set-back panel in the lower opening, notched for the exhaust, with two strakes."""
    back=lambda u,z:-2.9
    pipe=-47.
    lower=[(-73.5,18.4),(pipe-11.4,18.4),(pipe-10.4,24.6),(pipe-6.5,27.6),(pipe+6.5,27.6),(pipe+10.4,24.6),(pipe+11.4,18.4),(73.5,18.4),(73.5,29.2),(-73.5,29.2)]
    loop=fillet(loop_at(lower),[0,.8,3,3,3,3,.8,0,0,0],6)
    loops=sheet(P,[tuple(p) for p in loop],[],back,1.5,1.2,skin)
    rim=[skin(u,z,-2.9) for u,z in loops[0] if z<28.5]
    grid(P,[[p,p+X*.5+Z*.1,p+X*3+Z*.3] for p in rim])
    for y in (-27.5,27.5):
        p=skin(at(y,24),24)
        rows=[]
        for z,reach,w in ((28.9,.4,2.6),(27,.4,2.4),(21,-.3,2.1),(16.6,-1.3,1.8),(15.6,-2.2,1.2)):
            q=skin(at(y,z),z)
            rows.append([(q.x-reach+5+a,y+b,z) for a,b in ((0,-w/2),(-4.4,-w/2),(-5,-w/4),(-5,w/4),(-4.4,w/2),(0,w/2))])
        grid(P,rows,out=None)
        add(P,rows[-1],[tuple(range(6))],out=-Z)
    # Under-tray and diffuser.
    box('r34:lip',(-214,0,17.6),(34,134,3.2),1.)
    for y in (-30,-10,10,30,54): box('r34:lip',(-216,y,15.2),(28,.9,4.2),.4)
    box(K,(-222,pipe,23),(8,24,12),2)
    for y in (pipe-5.1,pipe+5.1):
        lathe('r34:chrome',(-229,y,22),X,[(4,4.),(-6.8,4.),(-7.1,4.25),(-6.8,4.55),(-6,4.6),(9,4.6)],48)
        disc(K,(-228,y,22),X,4.05,.4,48)
