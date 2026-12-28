"""Everyday cars for the Helsinki roads: a hatchback, a saloon, an estate and a van.

Each body is one smooth skin lofted from cross-sections. Glass, lamps, joints and trim are
outlines projected onto that skin, so they follow its curves. X forward, Y right, centimetres."""
import sys, os
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from model import *
import model
import numpy as np
from mathutils.bvhtree import BVHTree

paint.update({
    'r34:paint': (.03,.05,.09,.35,.3),
    'car_glass': (.006,.009,.012,.0,.05),
    'car_seal': (.006,.006,.007,0,.6),
    'car_trim': (.014,.015,.016,0,.62),
    'car_lens': (.55,.60,.64,.25,.07),
    'car_bulb': (.88,.90,.92,.95,.08),
    'car_tail': (.36,.004,.006,.05,.12,.12),
    'car_turn': (.75,.22,.01,.05,.2,.1),
    'car_plate': (.74,.75,.74,0,.4),
    'car_alloy': (.42,.43,.45,.85,.32),
    'car_disc': (.16,.16,.17,.8,.4),
})
TYRE=31.6
def group_(): return model.group

class Shape:
    def __init__(s,name,top,belt,half,tumble,wheels,floor=24,arch=35.5,square=5):
        s.name,s.half,s.tumble,s.wheels,s.floor,s.arch,s.square=name,half,tumble,wheels,floor,arch,square
        xs=np.arange(top[0][0],top[-1][0]+.5,.5)
        s.xs=xs; s.back,s.front=xs[0],xs[-1]
        kernel=np.exp(-.5*(np.arange(-24,25)/8.)**2); kernel/=kernel.sum()
        def soft(points):
            z=np.interp(xs,[p[0] for p in points],[p[1] for p in points])
            return np.convolve(np.pad(z,24,mode='edge'),kernel,'valid')
        s.tops=soft(top); s.belts=soft(belt)
    def top(s,x): return float(np.interp(x,s.xs,s.tops))
    def belt(s,x):
        # The shoulder sinks with the bonnet, without a kink where they part.
        a,b=float(np.interp(x,s.xs,s.belts)),s.top(x)-7
        return min(a,b)-3*max(0,1-abs(a-b)/12)**2*.5
    def width(s,x):
        """Plan view: nearly parallel sides, pulled in towards rounded corners."""
        w=s.half*(1-.05*max(0,x/s.front)**3-.035*max(0,x/s.back)**3)
        for end,reach in ((s.front,42),(s.back,26)):
            t=1-abs(end-x)/reach
            if t>0: w*=max(0,1-t**3.4)**(1/3.4)
        return w
    def low(s,x):
        z=s.floor+9*max(0,abs(x)/s.front-.88)
        for c in s.wheels:
            d=abs(x-c)
            if d<s.arch: z=max(z,TYRE+sqrt(s.arch**2-d*d))
        return z
    def at(s,x,k):
        """Point k of a half section, 0 at the sill and 1 on the centreline."""
        zb,b,t,w=s.low(x),s.belt(x),s.top(x),s.width(x)
        if k<.4:
            z=zb+(b-zb)*k/.4
        else:
            a=(k-.4)/.6*pi/2
            z=b+(t-b)*sin(a)**1.0
        mid=56
        if z<=b:
            y=w*(1-.075*max(0,(mid-z)/(mid-s.floor))**2-.045*max(0,(z-mid)/(b-mid+1))**2) if b>mid else w*(1-.075*max(0,(mid-z)/(mid-s.floor))**2)
        else:
            base=w*(.955 if b>mid else 1)
            h=z-b
            tall=max(0,min(1,(t-b-9)/20))
            side=base-tall*(3.2*(1-pow(2.718,-h/2.5))+s.tumble*h)
            q=min(1,h/(t-b))
            n=2.6+(s.square-2.6)*tall
            y=side*max(0,1-q**n)**(1/n) if k<1 else 0
        # Lean the nose and tail back above and below the bumpers.
        for end,sign,mid_z,up,down in ((s.front,1,50,.0085,.006),(s.back,-1,52,.0022,.005)):
            f=max(0,1-abs(end-x)/42)
            if f>0: x-=sign*f*(up if z>mid_z else down)*(z-mid_z)**2*(1-min(1,max(0,z-85)/30))
        return V((x,y,z))
    def build(s):
        part(s.name)
        stations=set(np.round(np.linspace(s.back+27,s.front-43,74),2))
        for i in range(17):
            t=max(0,1-(i/16)**3.4)**(1/3.4)
            stations|={s.front-42+42*t,s.back+26-26*t}
        for c in s.wheels:
            for i in range(29): stations.add(round(c+s.arch*cos(pi*i/28),2))
        stations=sorted(stations)
        stations=[x for i,x in enumerate(stations) if not i or x-stations[i-1]>1e-4]
        ks=[.4*i/12 for i in range(12)]+[.4+.6*(i/24)**1.15 for i in range(25)]
        rows=[]
        for x in stations:
            half=[s.at(x,k) for k in ks]
            rows.append([V((p.x,-p.y,p.z)) for p in half]+[p for p in reversed(half[:-1])])
        grid('r34:paint',rows,out=None)
        pts,faces,_,_=meshes[(s.name,'r34:paint')]
        # Point every face away from the middle of the car.
        for i,f in enumerate(faces):
            a,b,c=(pts[j] for j in f[:3]); n=(b-a).cross(c-a)
            if n.length<1e-6: a,b,c=(pts[j] for j in (f[0],f[2],f[3])); n=(b-a).cross(c-a)
            m=(a+c)/2
            if n.dot(m-V((m.x*.8,0,60)))<0: faces[i]=f[::-1]
        s.tree=BVHTree.FromPolygons(pts,faces)
        # Floor and wheel wells.
        box('car_trim',((s.front+s.back)/2,0,s.floor+5),(s.front-s.back-50,s.half*1.62,8),3)
        for c in s.wheels:
            for side in (-1,1):
                y=side*(s.half-3)
                arc=[(c+(s.arch+.2)*cos(a),TYRE+(s.arch+.2)*sin(a)) for a in [pi*(i/24*1.16-.08) for i in range(25)]]
                grid('car_trim',[[V((x,y-side*d,z)) for x,z in arc] for d in (0,30)],out=None)
                add('car_trim',[V((x,y-side*30,z)) for x,z in arc],[tuple(range(25))],out=side*Y)
                lip=[]
                for x,z in arc[2:-2]:
                    hit=s.tree.ray_cast(V((x,side*300,z+.7)),-side*Y)[0]
                    if hit: lip.append(hit+V((0,0,-.5)))
                if lip: line('car_trim',lip,.9,8)
    def cast(s,axis,sign,u,v):
        """Project from outside along an axis: 'x' takes (y,z), 'y' takes (x,z)."""
        if axis=='corner':
            # Lamps wrap around the corner: u keeps its meaning near the middle and turns into an angle.
            end,side,py=(s.front if sign>0 else -s.back),(1 if u>0 else -1),s.half-47
            a=1.1*(abs(u)-py)/(s.half-8-py)
            way=V((-sign*cos(a),-side*sin(a),0))
            start=V((sign*(end-50),side*py,v))-way*200
            hit,n,_,_=s.tree.ray_cast(start,way)
            return (None,None) if hit is None else (hit,-way)
        start=V((sign*400,u+.013,v)) if axis=='x' else V((u,sign*300,v))
        way=V((-sign,0,0)) if axis=='x' else V((0,-sign,0))
        hit,n,_,_=s.tree.ray_cast(start,way)
        if hit is None: return None,None
        return hit,(n if n.dot(way)<0 else -n)
    def patch(s,mat,axis,sign,outline,lift,step=5.):
        """A shape drawn from the side, front or back, laid on the skin."""
        bm=bmesh.new()
        f=bm.faces.new([bm.verts.new((a,b,0)) for a,b in outline])
        for k in (0,1):
            lo,hi=min(p[k] for p in outline),max(p[k] for p in outline)
            n=V((1-k,k,0))
            for i in range(1,int((hi-lo)/step)+1):
                bmesh.ops.bisect_plane(bm,geom=list(bm.verts)+list(bm.edges)+list(bm.faces),plane_co=n*(lo+i*step),plane_no=n)
        bmesh.ops.triangulate(bm,faces=list(bm.faces))
        bm.verts.index_update()
        pts=[]
        for v in bm.verts:
            hit,n=s.cast(axis,sign,v.co.x,v.co.y)
            if hit is None: hit,n=V((0,0,-50)),Z
            pts.append(hit+n*lift)
        faces=[tuple(v.index for v in f.verts) for f in bm.faces if not any(pts[v.index].z<-40 for v in f.verts)]
        bm.free()
        add(mat,pts,faces,True,None if axis=='corner' else sign*(X if axis=='x' else Y))
        if axis=='corner':
            pts_,polys,_,_=meshes[(group_(),mat)]
            for i in range(len(polys)-len(faces),len(polys)):
                f=polys[i];a,b,c=(pts_[j] for j in f)
                if (b-a).cross(c-a).dot(V((a.x*.5,a.y,0)))<0: polys[i]=f[::-1]
    def seam(s,axis,sign,points,r=.28,mat='car_seal'):
        fine=[]
        for a,b in zip(points,points[1:]):
            n=max(1,int(((a[0]-b[0])**2+(a[1]-b[1])**2)**.5/2.5))
            fine+=[(a[0]+(b[0]-a[0])*i/n,a[1]+(b[1]-a[1])*i/n) for i in range(n)]
        fine.append(points[-1])
        hits=[s.cast(axis,sign,*p)[0] for p in fine]
        hits=[h for h in hits if h is not None]
        if len(hits)>1: line(mat,hits,r,6)

def soften(points,r,n=6):
    """Round the corners of an outline."""
    out=[]
    for i,p in enumerate(points):
        p=V((*p,0));a=V((*points[i-1],0));b=V((*points[(i+1)%len(points)],0))
        k=min(r,(a-p).length*.48,(b-p).length*.48)
        a,b=p+(a-p).normalized()*k,p+(b-p).normalized()*k
        out+=[tuple(a.lerp(p,t/n).lerp(p.lerp(b,t/n),t/n))[:2] for t in range(n+1)]
    return out

def swell(outline,d):
    c=[sum(p[k] for p in outline)/len(outline) for k in (0,1)]
    lo=[max(abs(p[k]-c[k]) for p in outline) for k in (0,1)]
    return [tuple(c[k]+(p[k]-c[k])*(1+d/lo[k]) for k in (0,1)) for p in outline]

def mirrored(o): return [(-a,b) for a,b in reversed(o)]

def glaze(s,axis,sign,outline,r=5):
    o=soften(outline,r)
    s.patch('car_seal',axis,sign,swell(o,1.4),.22)
    s.patch('car_glass',axis,sign,o,.5)

def fit(s,side_glass,screen,rear,doors,lamp,tail,grille,cowl,handle_z):
    for side in (-1,1):
        for pane in side_glass: glaze(s,'y',side,pane)
        for d in doors: s.seam('y',side,d)
        lo=s.floor+8
        s.seam('y',side,[(s.wheels[0]-s.arch-3,lo),(s.wheels[1]+s.arch+3,lo)],1.1,'car_trim')
        for x in [d[0][0] for d in doors][:len(doors)]:
            pass
        # Mirror on a short stalk by the front window.
        x=cowl-12;z=s.belt(x)+7
        w=s.cast('y',side,x,z)[0]
        y=abs(w.y) if w else s.half*.8
        line('car_trim',[(x+2,side*(y-2),z-3),(x+1,side*(y+7),z-1)],1.6,10)
        rows=[]
        for t in range(9):
            a=pi*t/8; k=sin(a)**.55
            rows.append([V((x-3+8*cos(q)*k*(.55 if cos(q)<0 else 1),side*(y+13-9.5*cos(a)),z+2+6.4*k*sin(q))) for q in [tau*i/20 for i in range(20)]])
        grid('r34:paint',rows,True)
        add('car_glass',[V((x-6.3,side*(y+13)+7.6*cos(q),z+2+5*sin(q))) for q in [tau*i/20 for i in range(20)]],[tuple(range(20))],out=-X)
    glaze(s,'x',1,screen,7);glaze(s,'x',-1,rear,7)
    for o in (lamp,mirrored(lamp)):
        o=soften(o,4)
        s.patch('car_seal','corner',1,swell(o,.9),.25,3)
        s.patch('car_lens','corner',1,o,.6,3)
        c=[sum(p[k] for p in o)/len(o) for k in (0,1)]
        for dy in (-7,6):
            hit,n=s.cast('corner',1,c[0]+dy,c[1])
            if hit is not None: disc('car_bulb',hit+n*.4,n,4.3,.8,24)
    for o in (tail,mirrored(tail)):
        o=soften(o,3)
        s.patch('car_seal','corner',-1,swell(o,.8),.25,3)
        s.patch('car_tail','corner',-1,o,.6,3)
        # Turn signal and reversing lamp as a band across the cluster.
        zs=[p[1] for p in o];ys=[p[0] for p in o];mid=min(zs)+(max(zs)-min(zs))*.42
        s.patch('car_turn','corner',-1,[(min(ys)+2.5,mid),(max(ys)-2.5,mid),(max(ys)-2.5,mid+4.5),(min(ys)+2.5,mid+4.5)],.75,3)
    for o,mat in grille: s.patch(mat,'x',1,soften(o,2.5),.35,4)

def plate(s,sign,z):
    hit,n=s.cast('x',sign,0,z)
    box('car_trim',hit+X*sign*.4,(1.4,54,13.4),.4)
    box('car_plate',hit+X*sign*1.0,(1.2,52,11.4),.3)
    box('ocean',hit+X*sign*1.25+Y*(-23.5*sign),(.9,4,11))
    label('black',hit+X*sign*1.75+Y*2,'HEL-'+{'Hatch':'417','Saloon':'902','Estate':'655','Van':'138'}[s.name],8.2,-Y if sign>0 else Y)

def handles(s,xs,z):
    for side in (-1,1):
        for x in xs:
            hit,_=s.cast('y',side,x,z)
            box('r34:paint',hit+side*Y*1.2,(17,2.2,3),1)
            box('car_seal',hit+side*Y*.1,(12,1.4,4.4),.6)

def hatch():
    s=Shape('Hatch',[(-212,62),(-210,90),(-204,101),(-186,129),(-172,141),(-150,146.5),(-60,149),(0,148),(38,143.5),(60,134),(118,100),(150,95),(186,85),(204,74),(212,62)],
        [(-212,101),(212,93)],89,.36,(-128,131))
    s.build()
    fit(s,[[(-134,104),(-60,102.5),(-60,140),(-116,141),(-131,134)],[(-52,102.5),(77,99.5),(37,136),(6,140),(-52,140)]],
        [(-68,105),(68,105),(55,138),(-55,138)],[(-60,108),(60,108),(52,136),(-52,136)],
        [[(84,95),(84,52),(74,36),(-52,36),(-56,60),(-56,99)],[(-56,60),(-70,58),(-88,72),(-122,84),(-131,104)]],
        [(46,66),(82,66),(80,80),(44,75)],[(58,76),(84,74),(80,99),(62,101)],
        [([(-40,60),(40,60),(42,67),(-42,67)],'car_seal'),([(-52,30),(52,30),(46,42),(-46,42)],'car_trim')],112,88)
    handles(s,(-38,-104),88)
    plate(s,1,50);plate(s,-1,70)
    s.seam('x',-1,[(-66,100),(-62,58),(62,58),(66,100)])
    s.patch('car_trim','x',-1,soften([(-70,28),(70,28),(66,40),(-66,40)],4),.35)
    return s

def saloon(estate=False):
    rear=[(-236,62),(-234,94),(-227,106),(-204,137),(-188,145),(-120,148.5),(-30,148),(20,145)] if estate else \
        [(-236,62),(-234,92),(-224,103),(-190,106),(-160,109),(-108,136),(-80,143),(-30,146),(20,144.5)]
    s=Shape('Estate' if estate else 'Saloon',rear+[(46,137),(60,130),(114,99),(160,94),(204,84),(226,72),(236,60)],
        [(-236,101),(236,92)],91,.35,(-138,141))
    s.build()
    last=[[(-206,106),(-142,104),(-142,140),(-188,140)]] if estate else []
    back=[(-134,104),(-60,102.5),(-60,139),(-134,139.5)] if estate else [(-136,105),(-60,102.5),(-60,139),(-84,138),(-104,131)]
    fit(s,last+[back,[(-52,102.5),(75,100),(36,135),(6,138.5),(-52,139)]],
        [(-70,105),(70,105),(56,136),(-56,136)],[(-60,112),(60,112),(52,138),(-52,138)] if estate else [(-62,112),(62,112),(52,134),(-52,134)],
        [[(86,95),(86,52),(76,36),(-52,36),(-56,60),(-56,99)],[(-56,60),(-76,58),(-96,72),(-126,84),(-138,104)]],
        [(44,66),(84,67),(82,81),(42,76)],[(62,72),(86,72),(85,106),(72,110)] if estate else [(40,78),(86,76),(82,96),(42,98)],
        [([(-34,58),(34,58),(37,76),(-37,76)],'car_seal'),([(-58,30),(58,30),(50,42),(-50,42)],'car_trim')],110,88)
    for y in ((-1,1)): line('car_alloy',[s.cast('x',1,a,b)[0]+X*.4 for a,b in ((-34,67),(-17,67),(0,67),(17,67),(34,67))],.6,8)
    handles(s,(-38,-108),88)
    plate(s,1,48);plate(s,-1,66 if estate else 64)
    s.seam('x',-1,[(-66,100),(-62,56),(62,56),(66,100)])
    s.patch('car_trim','x',-1,soften([(-70,28),(70,28),(66,40),(-66,40)],4),.35)
    if estate:
        for side in (-1,1):
            rail=[]
            for x in range(-180,31,10):
                h=s.tree.ray_cast(V((x,side*56,300)),-Z)[0]; rail.append(h+Z*3.5)
            rail=[rail[0]-Z*3.5-X*4]+rail+[rail[-1]-Z*3.5+X*4]
            line('car_alloy',rail,1.3,10)
    return s

def van():
    s=Shape('Van',[(-245,60),(-244.5,150),(-242,184),(-228,195),(-100,198),(50,197),(92,190),(116,176),(176,119),(196,110),(228,97),(241,80),(245,60)],
        [(-245,112),(245,105)],96,.10,(-152,152),square=7)
    s.build()
    fit(s,[[(56,116),(134,114),(120,138),(92,168),(56,170)],[(-62,116),(46,116),(46,170),(-62,170)],[(-196,116),(-74,116),(-74,170),(-196,170)]],
        [(-78,124),(78,124),(70,174),(-70,174)],[(-66,118),(66,118),(66,172),(-66,172)],
        [[(141,110),(140,60),(112,46),(108,36),(52,36),(50,60),(50,176)],[(50,176),(-68,176),(-68,36),(52,36)]],
        [(52,76),(90,78),(88,100),(54,94)],[(80,70),(93,70),(92,128),(81,128)],
        [([(-44,80),(44,80),(48,92),(-48,92)],'car_seal'),([(-64,30),(64,30),(56,46),(-56,46)],'car_trim')],150,96)
    handles(s,(64,34),100)
    plate(s,1,56);plate(s,-1,66)
    s.seam('x',-1,[(-76,182),(-76,50),(76,50),(76,182),(-76,182)]);s.seam('x',-1,[(0,182),(0,50)])
    s.patch('car_trim','x',-1,soften([(-80,28),(80,28),(76,44),(-76,44)],4),.35)
    return s

def wheel():
    part('Wheel')
    lathe('rubber',(0,0,0),Y,[(-9.5,20.6),(-10.2,23.5),(-10.4,27.5),(-9.4,30.6),(-7.4,31.6),(7.4,31.6),(9.4,30.6),(10.4,27.5),(10.2,23.5),(9.5,20.6)],56)
    lathe('car_alloy',(0,0,0),Y,[(9.2,20.9),(9.9,20.6),(9.6,19.4),(6,18.6),(-9,18.8)],56)
    disc('car_disc',(0,1.5,0),Y,14.2,2,40)
    disc('car_seal',(0,-3,0),Y,18.8,2,40)
    for i in range(5):
        for off in (-.13,.13):
            a=i*tau/5+off
            d=V((cos(a),0,sin(a)));t=V((-sin(a),0,cos(a)))
            rows=[]
            for r,w,y in ((3,2.1,7.4),(8,1.7,8.2),(14,1.5,8.6),(19.6,2.1,8.8)):
                c=d*r
                rows.append([c+t*-w+Y*(y-3),c+t*-w*.8+Y*y,c+t*w*.8+Y*y,c+t*w+Y*(y-3)])
            grid('car_alloy',rows,out=Y)
    disc('car_alloy',(0,6.6,0),Y,5.2,2.4,32)
    disc('car_trim',(0,7.9,0),Y,2.9,.7,24)

shapes=[hatch(),saloon(),saloon(True),van()]
wheel()
for (_,material),(vertices,_,_,uvs) in meshes.items():
    if material=='r34:paint': uvs[:]=[((p.x+.37*p.y)/32,(p.z+.64*p.y)/32) for p in vertices]
if os.environ.get('PREVIEW'):
    from preview import preview
    out=os.environ['PREVIEW']
    for s in shapes:
        spots={'Wheel':[(c,y,TYRE) for c in s.wheels for y in (s.half-12,)]}
        for tag,eye in (('front',(560,430,150)),('back',(-560,430,190))):
            preview(f'{out}/{s.name}_{tag}.png',eye,(0,0,65),{s.name,'Wheel'},52,(960,600),spots)
else: export('Traffic')
