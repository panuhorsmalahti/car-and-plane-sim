"""Generate the airframe, flight deck, landing gear and independently moving parts."""
import os, sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from model import *
import airframe
from airframe import NOSE,TAIL,AXIS,STEPS,WING,FIN,TAILPLANE,surface,angle_at,angle_across,belly,lower,under_wing,top

paint.update({
    'air_white': (.74,.755,.77,0,.26), 'air_grey': (.36,.375,.39,0,.30), 'air_gold': (.43,.25,.055,.35,.34),
    'air_blue': (.006,.017,.125,.05,.22), 'air_wing': (.40,.42,.44,.05,.36), 'air_cowl': (.60,.615,.63,.05,.27),
    'air_guard': (.215,.225,.24,.05,.44), 'air_line': (.17,.175,.18,0,.5), 'air_cove': (.05,.052,.055,0,.8), 'air_edge': (.62,.64,.67,.92,.20),
    'deck:glass': (.02,.03,.034,.0,.06,0,.035), 'air_lip': (.60,.62,.65,.94,.22), 'air_glass': (.004,.006,.009,0,.05), 'air_pane': (.008,.011,.015,0,.07), 'air_hot': (.17,.155,.14,.85,.42),
    'well': (.0012,.0013,.0015,0,.95), 'beacon_off': (.16,.004,.004,0,.12), 'beacon_on': (1.,.035,.02,0,.3,60),
})
hinges={}
S=lambda x,a,off=0.:V(surface(x,a,off))
def mirrored(x,a,side,off=0.):
    p=S(x,a,off); return V((p.x,side*p.y,p.z))
def tube(mat,rows,wrap=False,inside=False):
    """A skin around a row of sections, turned so that it faces away from their middles."""
    total=0
    n=len(rows[0])
    for r0,r1 in zip(rows,rows[1:]):
        centre=sum(r0,V((0,0,0)))/n
        for i in range(0,n-1,max(1,n//12)):
            a,b,c=r0[i],r0[i+1],r1[i+1]
            total+=(b-a).cross(c-a).dot(a-centre)
    if (total<0)!=inside: rows=[r[::-1] for r in rows]
    grid(mat,rows,wrap)
def span(a,b,n): return [a+(b-a)*i/n for i in range(n+1)]

# ---- Fuselage. White over grey with a gold line between them, which climbs towards the tail.
def cheat(x):
    k=max(0,min(1,(-700-x)/1354))
    return 17+k*k*(3-2*k)*132
def body(xs,name):
    part(name)
    lift=lambda x:4.4*min(1,(NOSE-x)/140)
    upper=[];lines=[[],[]];under=[]
    for x in xs:
        a=angle_at(x,cheat(x)); b=angle_at(x,cheat(x)-lift(x))
        upper.append([S(x,q) for q in span(a,pi-a,80)])
        for k,side in enumerate((1,-1)): lines[k].append([mirrored(x,q,side) for q in span(b,a,2)])
        under.append([S(x,q) for q in span(pi-b,tau+b,60)])
    tube('air_white',upper); tube('air_grey',under)
    for k,rows in enumerate(lines): grid('air_gold',rows,out=Y*(1 if k==0 else -1))
xs=[NOSE-d for d in STEPS]
# The nose is hidden from an eye on the flight deck, which sits inside a roomier shell of its own.
CUT=min(xs,key=lambda x:abs(x-1070))
body([x for x in xs if x>=CUT],'Windshield')
body([x for x in xs if x<=CUT],'Body')
# Auxiliary power unit exhaust in the end of the tail cone.
rim_=[S(TAIL,i*tau/48) for i in range(48)]
centre=sum(rim_,V((0,0,0)))/48
grid('alloy',[rim_,[centre+(p-centre)*.8-X*7 for p in rim_],[centre+(p-centre)*.52-X*10 for p in rim_]],True)
grid('black',[[centre+(p-centre)*.52-X*10 for p in rim_],[centre+(p-centre)*.46+X*14 for p in rim_],[centre+(p-centre)*.01+X*14 for p in rim_]],True)

def seam(points,side,mat='air_line',r=.34,off=.05):
    """A joint drawn over the skin through (x, height) corners."""
    fine=[]
    for a,b in zip(points,points[1:]):
        n=max(1,int(max(abs(b[0]-a[0])/12,abs(b[1]-a[1])/6)))
        fine+=[(a[0]+(b[0]-a[0])*i/n,a[1]+(b[1]-a[1])*i/n) for i in range(n)]
    line(mat,[mirrored(x,angle_at(x,z),side,off) for x,z in fine+[points[-1]]],r,6)
def hoop(x,r=.3): line('air_line',[S(x,q,.03) for q in span(0,tau,120)],r,6)
def frame(x,z,w,h,r,n=5):
    """Corners of a rounded opening."""
    out=[]
    for k,(dx,dz) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))):
        for q in span(k*pi/2,(k+1)*pi/2,n): out.append((x+dx*(w/2-r)+r*cos(q),z+dz*(h/2-r)+r*sin(q)))
    return out
def decal(mat,loop,side,off):
    add(mat,[mirrored(x,angle_at(x,z),side,off) for x,z in loop],[tuple(range(len(loop)))],out=side*Y)

part('Windshield')
hoop(1574,.36); hoop(1300)
part('Body')
for x in (800,250,-520,-1060,-1500,-1800): hoop(x)

# ---- Flight deck windows: three to a side, given as distance behind the nose and height or half width.
part('Windshield')
def corner(d,y=None,z=None):
    x=NOSE-d
    return x,angle_across(x,y) if y is not None else angle_at(x,AXIS+z)
for side in (-1,1):
    # Level across the top; the side panes come to a point below, under the post between them. All edges are straight.
    for front,(tl,tr,bl,br) in ((True,((3.4,63),(83,66),(3.4,34),(94,33))),
                                (False,((263,67),(309,68),(232,29),(294,10))),(False,((319,68),(361,68),(305,12),(369,36)))):
        def pane(u,v,lift):
            a,z=[(1-v)*(p*(1-u)+q*u)+v*(r*(1-u)+s*u) for p,q,r,s in zip(tl,tr,bl,br)]
            z+=AXIS
            if not front: return mirrored(NOSE-a,angle_at(NOSE-a,z),side,lift)
            # Seen from ahead: where the skin is this high at this width.
            lo,hi=100.,420.
            for _ in range(24):
                d=(lo+hi)/2; wide,middle,half=airframe.ring(NOSE-d)
                if a<wide and middle+half*sqrt(1-(a/wide)**2)>z: hi=d
                else: lo=d
            return mirrored(NOSE-hi,angle_at(NOSE-hi,z),side,lift)
        rows=[[pane(i/20,j/14,.5) for i in range(21)] for j in range(15)]
        grid('air_glass',rows,out=Z+side*Y+X*.6)
        edge=rows[0]+[r[-1] for r in rows[1:]]+rows[-1][-2::-1]+[r[0] for r in rows[-2::-1]]
        line('alloy',edge,1.25,8)
    # Wipers parked upright beside the centre post, and the pitot probes below the windows.
    line('black',[mirrored(NOSE-164,angle_across(NOSE-164,20),side,2.2),mirrored(NOSE-172,angle_across(NOSE-172,15),side,2.6),mirrored(NOSE-193,angle_across(NOSE-193,10),side,2.4)],.9,8)
    for d,z in ((190,-29),(190,-63)) if side>0 else ((190,-29),):
        p=mirrored(NOSE-d,angle_at(NOSE-d,AXIS+z),side)
        n=(mirrored(NOSE-d,angle_at(NOSE-d,AXIS+z),side,1)-p)
        line('air_edge',[p,p+n*9+X*3,p+n*11+X*10,p+n*11+X*26],1.1,10)

# ---- Doors, exits and cabin windows.
part('Body')
def opening(x,z,w,h,side):
    part('Windshield' if x>CUT else 'Body')
    loop=frame(x,z,w,h,13)
    seam(loop+loop[:1],side,'air_line',.5)
def pane_(x,z,w,h,side):
    # Rows across the oval, so that the glass is shaded as smoothly as the skin around it.
    for mat,a,b,off in (('air_edge',w+4.4,h+4.4,.22),('air_pane',w,h,.42)):
        rows=[]
        for q in span(-pi/2,pi/2,14):
            u=a/2*max(.03,abs(cos(q)))**.62; v=b/2*(abs(sin(q))**.86)*(1 if q>0 else -1)
            rows.append([mirrored(x+k*u,angle_at(x+k*u,z+v),side,off) for k in (-1,-.5,0,.5,1)])
        grid(mat,rows,out=side*Y)
EXITS=(-157,-58)
for side in (-1,1):
    for x in (1192,-1536):
        opening(x,AXIS+26,86,176,side)
        pane_(x+(6 if x>0 else -6),AXIS+62,16,22,side)
        p=mirrored(x-side*0,angle_at(x,AXIS+16),side,.8)
        box('air_line',mirrored(x+26,angle_at(x+26,AXIS+18),side,.3),(17,1.6,5),.6)
        decal('red',frame(x,AXIS+44,22,2.6,.8),side,.3)
    for x in EXITS:
        opening(x,AXIS+38,54,100,side)
        decal('red',frame(x,AXIS+82,16,2.4,.8),side,.3)
    part('Body')
    for i in range(47):
        x=984-i*50.8
        if any(abs(x-e)<34 for e in EXITS) or i==19: continue
        pane_(x,AXIS+40,23,34,side)
    for x in EXITS: pane_(x,AXIS+40,23,34,side)
    # Service panels; the hold doors are on the right.
    for x,z,w,h in ((770,-98,122,88),(-980,-84,122,84)) if side>0 else ((820,-60,44,44),(420,-96,60,50)):
        loop=frame(x,AXIS+z,w,h,8); seam(loop+loop[:1],side)

def wrapped(mat,text,x,z,height,side,weight=0.,spacing=1.,stretch=1.,off=.45):
    """Lettering bent over the skin; it reads towards the nose on the right and the tail on the left."""
    pts,faces=heavy_letters(text,weight,spacing)
    out=[]
    for v in pts:
        px=x+side*v.x*height*stretch
        wide,_,half=airframe.ring(px)
        a0=angle_at(x,z)
        out.append(mirrored(px,a0+v.y*height/((wide*abs(sin(a0)))**2+(half*cos(a0))**2)**.5,side,off))
    add(mat,out,faces,out=side*Y+Z*.3)
for side in (-1,1):
    wrapped('air_blue','UNITED',598,AXIS+106,97,side,.03,1.14,1.13)
    wrapped('air_blue','N35204',-1310,AXIS-88,43,side,.012,1.05,1.05)
    wrapped('air_blue','0204',-1450,AXIS+108,17,side)
    # Flag with its field towards the nose.
    for j in range(7): decal('red' if j%2==0 else 'air_white',frame(-1335,AXIS+98+j*3.1,42,3.1,.02,1),side,.4)
    decal('air_blue',frame(-1322.5,AXIS+111,17,13,.02,1),side,.6)
    # Alliance star aft of the flight deck.
    part('Windshield')
    for k in range(5):
        a=pi/2+k*tau/5
        c=lambda r,t:(1312+r*cos(t),AXIS+58+r*sin(t))
        decal('air_line',[c(19,a),c(8,a+.62),c(4.6,a),c(8,a-.62)],side,.4)
    part('Body')

# Belly fairing around the wing box and the main wheels.
grid('air_grey',[[V(airframe.fairing(x,q)) for q in span(0,pi,56)] for x in span(660,-740,56)],out=-Z)

# ---- Lifting surfaces.
class Foil:
    """Builds skins for one side of a surface, cutting away the parts that move."""
    def __init__(self,shape,side,upright=False): self.s,self.side,self.up=shape,side,upright
    def p(self,y,f,face,off=0.):
        """face is 1 for the upper (or right) skin and -1 for the other."""
        s=self.s.at(y); h=self.s.half(y,f)+off
        return V((self.s.x(y,f),face*h,y)) if self.up else V((self.s.x(y,f),self.side*y,s[4]+face*h))
    def out(self,face): return Y*face if self.up else Z*face
    def skin(self,mat,ys,fs,face,off=0.):
        grid(mat,[[self.p(y,f,face,off) for f in fs] for y in ys],out=self.out(face))
    def wall(self,mat,ys,f,k0=-1.,k1=1.,out=-X):
        grid(mat,[[self.p(y,f,-1).lerp(self.p(y,f,1),(k+1)/2) for k in (k0,k1)] for y in ys],out=out)
    def rib(self,mat,y,f0,f1,out):
        fs=[fine(f0+(f1-f0)*i/16,f0,f1) for i in range(17)]
        grid(mat,[[self.p(y,f,-1),self.p(y,f,1)] for f in fs],out=out)
    def seam(self,points,face,r=.3): line('air_line',[self.p(y,f,face,.05) for y,f in points],r,6)
def fine(f,a,b): return f
def bunch(a,b,n):
    """Chord stations gathered towards the leading edge."""
    return [a+(b-a)*(1-cos(pi/2*i/n)) for i in range(n+1)]
def outwards(foil): return (Z if foil.up else Y*foil.side)

# Where the fixed parts go. The wings, with the engines on them, are apart from the body: they bend (WingFlex.h).
HOME='Body'
def mover(name,foil,mat,y0,y1,f0,cover=None,n=14,edge=.45):
    """A surface with a rounded nose at f0, hinged there. cover hides the front of its upper skin under a shroud."""
    ys=span(y0,y1,n)
    mid=lambda y,f:(foil.p(y,f,1)+foil.p(y,f,-1))/2
    a,b=mid(y0,f0+.02),mid(y1,f0+.02)
    hinges[name]=a; hinges[name+'Axis']=(b-a)
    part(name)
    rows=[]
    for y in ys:
        row=[]
        for f in reversed(span(f0+.05,1,12)): row.append(foil.p(y,f,1)-a)
        c,u=mid(y,f0+.05),(foil.p(y,f0+.05,1)-foil.p(y,f0+.05,-1))/2
        depth=foil.s.at(y)[2]*.05
        for q in span(0,pi,10)[1:-1]: row.append(c+u*cos(q)+X*depth*sin(q)-a)
        for f in span(f0+.05,1,12): row.append(foil.p(y,f,-1)-a)
        rows.append(row)
    tube(mat,rows)
    for row,out in ((rows[0],-outwards(foil)),(rows[-1],outwards(foil))): add(mat,row,[tuple(range(len(row)))],out=out)
    part(HOME)

def panel(name,foil,mat,y0,y1,f0,f1,face=1):
    """A plate lying in the skin, hinged along its front edge."""
    a,b=foil.p(y0,f0,face,.35),foil.p(y1,f0,face,.35)
    hinges[name]=a; hinges[name+'Axis']=b-a
    part(name)
    ys,fs=span(y0,y1,10),span(f0,f1,6)
    top_=[[foil.p(y,f,face,.35)-a for f in fs] for y in ys]; low=[[p-foil.out(face)*1.6 for p in r] for r in top_]
    grid(mat,top_,out=foil.out(face)); grid('air_cove',low,out=-foil.out(face))
    border=lambda k:k[0]+[q[-1] for q in k[1:-1]]+k[-1][::-1]+[q[0] for q in k[-2:0:-1]]
    grid(mat,[border(top_),border(low)],True,smooth=False)
    count=round((y1-y0)/125)
    for k in range(1,count):
        y=y0+(y1-y0)*k/count
        line('air_line',[foil.p(y,f,face,.4)-a for f in fs],.45,6)
    part(HOME)

FLAPS=(('FlapIn',196,512,.72),('FlapOut',640,1196,.67))
AILERON=(1232,1600,.75)
SLAT=(652,1660,.135,.055)
SHROUD=.80
GUARD=(.16,.575)
for side,tag in ((-1,'L'),(1,'R')):
    HOME='Wing'; part(HOME)
    w=Foil(WING,side)
    # Fixed skin between spanwise cuts, each with the flap, aileron or nothing behind it.
    cuts=[(0,196,None),(196,512,FLAPS[0]),(512,640,None),(640,1196,FLAPS[1]),(1196,1232,None),(1232,1600,AILERON),(1600,1716,None)]
    for y0,y1,moving in cuts:
        ys=span(y0,y1,max(3,int((y1-y0)/40)))
        if y0<608<y1: ys=sorted(ys+[608])
        flap=moving in FLAPS
        up=SHROUD if flap else moving[2] if moving else 1.
        low=moving[3] if flap else moving[2] if moving else 1.
        # Bare grey protective finish over the wing box, lighter paint ahead of it and behind.
        if 230<=y1 and y0<1600:
            w.skin('air_wing',ys,bunch(.06,GUARD[0],8),1); w.skin('air_wing',ys,span(GUARD[1],up,8),1); w.skin('air_guard',ys,span(*GUARD,12),1)
        else: w.skin('air_wing',ys,bunch(.06,up,22),1)
        w.skin('air_wing',ys,bunch(.05,low,20),-1)
        nose=[]
        for y in ys: nose.append([w.p(y,f,1) for f in (.06,.045,.03,.018,.009,.003,0)]+[w.p(y,f,-1) for f in (.003,.009,.018,.03,.05)])
        tube('air_edge',nose)
        if moving:
            # The cove the surface comes out of.
            grid('air_cove',[[w.p(y,up,1),w.p(y,up,1)-Z*w.s.half(y,up)*.35,w.p(y,low-.005,1)-Z*w.s.half(y,low)*.45,w.p(y,low,-1)] for y in ys],out=-X)
            for y,out in ((y0,outwards(w)),(y1,-outwards(w))): w.rib('air_cove',y,low,1.,out)
    for name,y0,y1,f in FLAPS: mover(name+tag,w,'air_wing',y0+2,y1-2,f)
    mover('Aileron'+tag,w,'air_wing',AILERON[0]+2,AILERON[1]-2,AILERON[2])
    panel('Spoiler'+tag,w,'air_wing',664,1172,.60,SHROUD-.004)
    panel('GroundSpoiler'+tag,w,'air_wing',262,478,.62,SHROUD-.004)
    # Slats wrap the leading edge outboard of the engine.
    a,b=w.p(SLAT[0],SLAT[2],1),w.p(SLAT[1],SLAT[2],1)
    hinges['Slat'+tag]=a; hinges['Slat'+tag+'Axis']=b-a
    part('Slat'+tag)
    rows=[]
    for y in span(SLAT[0],SLAT[1],24):
        fs=[SLAT[2]*(1-cos(pi/2*(1-i/12))) for i in range(13)]
        shell=[w.p(y,f,1,.5) for f in fs]+[w.p(y,SLAT[3]*(1-cos(pi/2*i/8)),-1,.5) for i in range(1,9)]
        rows.append([p-a for p in shell])
    tube('air_edge',rows)
    inner=[[p+(w.p(y,.09,1)-V((0,0,w.s.half(y,.09)))-a-p)*.09 for p in r] for r,y in zip(rows,span(SLAT[0],SLAT[1],24))]
    tube('air_cove',inner,False,True)
    for k in (1,2,3):
        i=k*6; line('air_line',[p*1. for p in rows[i]],.5,6)
    part(HOME)
    # Panel joints and the walkway limits on the upper skin.
    for f in (.16,.58): w.seam([(y,f) for y in span(200,1700,40)],1)
    for f in (.17,.60): w.seam([(y,f) for y in span(200,1700,40)],-1)
    for y in (420,860,1100,1340): w.seam([(y,f) for f in span(.17,.57,12)],-1)
    for y in (300,420,540,700,860,1020,1180,1340,1500): w.seam([(y,f) for f in span(.17,.57,10)],1,.22)
    for y,f in ((1240,.66),(1416,.68)): w.seam([(y,.585),(y,f+.06)],1,.22)
    # Oval covers of the fuel tanks, one in every bay underneath.
    for k in range(20):
        y=690+k*47; s_=WING.at(y)
        loop=[(y+13*cos(q),.36+21*sin(q)/s_[2]) for q in span(0,tau,14)]
        w.seam(loop,-1,.28)
    # Flap track fairings. The rear of each belongs to the flap and drops with it.
    for y in (434,690,944):
        flap=FLAPS[0] if y<600 else FLAPS[1]
        s_=WING.at(y); start=.34; split=flap[3]+.02; reach=1.+(72/s_[2])
        def section(f,deep):
            t=(f-start)/(reach-start)
            # A canoe: blunt in front, fullest past the middle, drawn out to a point behind the flap.
            r=max(.02,sin(pi*min(1,t*1.5)/2)**.62*max(0,1-max(0,(t-.42)/.58)**1.9)**.85)
            under=w.p(y,min(f,1.),-1).z
            c=V((WING.x(y,f),side*y,under+(3 if f<1 else 3+(f-1)*30)))
            return [c+Y*23*r*cos(q)-Z*(deep*r*sin(q) if sin(q)>0 else 2*r*sin(q)) for q in span(0,tau,24)[:-1]]
        rows=[section(f,48) for f in span(start,split,12)]
        tube('air_wing',rows,True)
        part(flap[0]+tag); o=hinges[flap[0]+tag]
        rows=[[p-o for p in section(f,48)] for f in span(split+.004,reach-.002,16)]
        tube('air_wing',rows,True); add('air_cove',rows[0],[tuple(range(24))],out=X)
        part(HOME)
    # Blended winglet: the tip curves up through eighty degrees.
    tip=WING.at(1716)
    path=[]
    for k in range(11):
        q=1.36*k/10; path.append((1716+62*sin(q),tip[4]+62*(1-cos(q))+.1*62*sin(q),q))
    y_,z_,q_=path[-1]
    for k in range(1,9): path.append((y_+cos(q_)*170*k/8,z_+sin(q_)*192*k/8,q_))
    length=[0.]
    for a,b in zip(path,path[1:]): length.append(length[-1]+sqrt((a[0]-b[0])**2+(a[1]-b[1])**2))
    rows=[]
    for (y,z,q),l in zip(path,length):
        k=l/length[-1]
        lead=tip[1]-l*(.50+.36*min(1,k*2.2)); chord=160-98*k**.8; thick=8.5-5.6*k
        n=V((0,-side*sin(q),cos(q)))
        rows.append([V((lead,side*y,z))-X*chord*(1-cos(i*tau/40))*.5+n*thick*sin(i*tau/40)*(1+.45*cos(i*tau/40)) for i in range(40)])
    tube('air_wing',rows[:4],True); tube('air_blue',rows[3:],True); add('air_blue',rows[-1],[tuple(range(40))],out=Z)
    line('air_edge',[(r[0]) for r in rows],1.2,8)
    HOME='Body'; part(HOME)
    # Root fairing: closes the corner between the wing and the body.
    for face in (1,-1):
        rows=[]
        for f in bunch(0,.99,44):
            base=w.p(216,f,face,.3)
            rise=(5+30*sin(pi*min(1,f*1.6+.08)/2)*(1-f)**.5) if face>0 else 4+6*sin(pi*f)
            wall=mirrored(base.x,max(-1.45,min(1.2,angle_at(base.x,base.z+face*rise))),side,.4)
            rows.append([base,base.lerp(wall,.45)-Z*face*rise*.17,base.lerp(wall,.78)-Z*face*rise*.12,wall])
        grid('air_grey',rows,out=Z*face+Y*side*.4)

    # Tailplane and elevator.
    t=Foil(TAILPLANE,side)
    ys=span(20,717,18); el=(74,690,.70)
    def fixed(foil,mat,ys,cut,y0,y1):
        for a,b,f in ((ys[0],y0,1.),(y0,y1,cut),(y1,ys[-1],1.)):
            if b-a<.5: continue
            part_=span(a,b,max(2,int((b-a)/40)))
            rows=[[foil.p(y,q,1) for q in reversed(bunch(0,f,18))]+[foil.p(y,q,-1) for q in bunch(0,f,18)[1:]] for y in part_]
            tube(mat,rows)
            if f<1: foil.wall('air_cove',part_,f)
        for y,out in ((y0,outwards(foil)),(y1,-outwards(foil))): foil.rib('air_cove',y,cut,1.,out)
        end=[foil.p(ys[-1],q,1) for q in reversed(bunch(0,1,18))]+[foil.p(ys[-1],q,-1) for q in bunch(0,1,18)[1:]]
        add(mat,end,[tuple(range(len(end)))],out=outwards(foil))
        line('air_edge',[foil.p(y,0,1) for y in ys],2.2,10)
    fixed(t,'air_wing',ys,el[2],el[0],el[1])
    mover('Elevator'+tag,t,'air_wing',el[0]+1.5,el[1]-1.5,el[2])

# ---- Fin with its long fillet, rudder and the globe.
f=Foil(FIN,1,True)
RUDDER=(292,968,.70)
fixed(f,'air_blue',span(268,992,18),RUDDER[2],RUDDER[0],RUDDER[1])
mover('Rudder',f,'air_blue',RUDDER[0]+1.5,RUDDER[1]-1.5,RUDDER[2])
rows=[]
for k in range(25):
    x=-1192-420*k/24
    lead=(x+1192)/-420
    # A straight ramp from the crown, bending up where it meets the leading edge.
    z=top(x)+airframe.monotone(-x,[(1192,0),(1358,45),(1511,93),(1612,142)],1)
    h=1.2+12*lead
    rows.append([(x,-h-11*lead,top(x)-3),(x,-h*1.05,top(x)+5*lead),(x,-h*.8,z-(z-top(x))*.4),(x,-h*.35,z-1.5*lead),(x,0,z),
                 (x,h*.35,z-1.5*lead),(x,h*.8,z-(z-top(x))*.4),(x,h*1.05,top(x)+5*lead),(x,h+11*lead,top(x)-3)])
grid('air_white',rows,out=Z)

GLOBE=(-1741.6,390.3,268.2)
CIRCLES=(24.5,46.5,66,89)
def globe():
    """Gold stripes fan out from a pole by the leading edge and white circles run round it, cut off by the fin and the body.
    The limb, the pole and the circles were measured on the photograph of N35204."""
    CX,CZ,R=GLOBE
    pole=V(((-1721-CX)/R,(601-CZ)/R,0)); pole.z=sqrt(1-pole.x**2-pole.y**2)
    east=V((-pole.y,pole.x,0)).normalized(); south=east.cross(pole)
    def flat(away,lon):
        p=pole*cos(away)+(east*cos(lon)+south*sin(lon))*sin(away)
        return (CX+R*p.x,CZ+R*p.y) if p.z>0 else None
    # The edges of the sheet, each a straight line a*x+b*z+c>0.
    def edge(q,sign):
        z0,z1=280.,700.; x0,x1=FIN.x(z0,q),FIN.x(z1,q); k=(x1-x0)/(z1-z0)
        return sign,-sign*k,sign*(k*z0-x0)
    floor=(0,1,-(top(-1700)+4))
    zones=((False,(edge(.02,-1),edge(RUDDER[2]-.012,1),floor)),(True,(edge(RUDDER[2]+.045,-1),edge(.985,1),floor)))
    def cut(poly,line_):
        a,b,c_=line_; out=[]
        side=[a*x+b*z+c_ for x,z in poly]
        for k,p in enumerate(poly):
            q,s0,s1=poly[k-1],side[k-1],side[k]
            if (s0>0)!=(s1>0): t=s0/(s0-s1); out.append((q[0]+(p[0]-q[0])*t,q[1]+(p[1]-q[1])*t))
            if s1>0: out.append(p)
        return out
    def put(mat,cells,off):
        for cell in cells:
            if None in cell: continue
            for rudder,lines in zones:
                poly=cell
                for l in lines:
                    if len(poly)>2: poly=cut(poly,l)
                if len(poly)<3 or abs(sum(p[0]*q[1]-q[0]*p[1] for p,q in zip(poly,poly[1:]+poly[:1])))<.05: continue
                part('Rudder' if rudder else 'Body')
                o=hinges['Rudder'] if rudder else V((0,0,0))
                for face in (1,-1):
                    pts=[V((x,face*(FIN.half(z,max(.001,min(.999,(FIN.at(z)[1]-x)/FIN.at(z)[2])))+off),z))-o for x,z in poly]
                    add(mat,pts,[tuple(range(len(pts)))],out=Y*face)
        part('Body')
    deg=pi/180
    for m in range(0,360,15):
        away=span(7*deg,112*deg,42); lon=span((m-3.9)*deg,(m+3.9)*deg,3)
        put('air_gold',[[flat(a,c),flat(a,d),flat(b,d),flat(b,c)] for a,b in zip(away,away[1:]) for c,d in zip(lon,lon[1:])],.25)
    def ribbon(points,width):
        cells=[]
        for a,b in zip(points,points[1:]):
            if a is None or b is None: continue
            dx,dz=b[0]-a[0],b[1]-a[1]; l=max(1e-6,sqrt(dx*dx+dz*dz)); nx,nz=-dz/l*width,dx/l*width
            cells.append([(a[0]-nx,a[1]-nz),(b[0]-nx,b[1]-nz),(b[0]+nx,b[1]+nz),(a[0]+nx,a[1]+nz)])
        put('air_white',cells,.45)
    for l in CIRCLES: ribbon([flat(l*deg,q) for q in span(0,tau,140)],1.9)
    ribbon([(CX+R*cos(q),CZ+R*sin(q)) for q in span(0,tau,200)],2.4)
globe()

# ---- Engines: CFM56-7B with its flattened intake.
ENGINE=V((230,575,-112))
hinges['Fan']=ENGINE
def squash(t,r,a):
    """The cowl is flat underneath at the front, where the gearbox moved to its sides."""
    k=max(0,min(1,(t+130)/220)); k=k*k*(3-2*k)
    c,s=cos(a),sin(a)
    y=r*c*(1+.035*k); z=r*s
    if s<0: z*=1-.115*k*min(1,-s*1.3); y*=1+.045*k*(-s)*(1-(-s)**6)
    return y,z
def cowl(mat,o,profile,n=96):
    grid(mat,[[o+V((t,*squash(t,r,i*tau/n))) for i in range(n)] for t,r in profile],True)
for side in (-1,1):
    part('Wing')
    o=V((ENGINE.x,side*ENGINE.y,ENGINE.z))
    cowl('air_cowl',o,[(-152,79.5),(-140,83.5),(-105,92),(-60,99.5),(-10,104),(45,106),(100,105),(136,101.5),(150,99)])
    cowl('air_lip',o,[(150,99),(158,96),(164,92.6),(168,88.6),(169,85.4),(167,82.2),(161,79.8),(151,78.4),(138,78)])
    cowl('air_cowl',o,[(138,78),(110,78.6),(88,79.5)]); cowl('alloy',o,[(88,79.5),(60,80),(34,80)])
    for t,r in ((-60,99.6),(60,106.05),(150,99.1)): line('air_line',[o+V((t,*squash(t,r+.1,i*tau/96))) for i in range(97)],.32,6)
    for a in (-pi/2,.32,pi-.32): line('air_line',[o+V((t,*squash(t,r+.1,a))) for t,r in ((60,106),(30,105.6),(0,104.4),(-30,102.5),(-60,99.6))],.3,6)
    # Fan duct, core cowl, nozzle and plug.
    lathe('air_cove',o,X,[(-152,79.5),(-151,77.5),(-120,79),(-60,80)],64)
    disc('black',o-X*62,X,80,4,48)
    lathe('air_hot',o,X,[(-62,60),(-120,57),(-165,50),(-205,41),(-207,38.5),(-190,38)],56)
    lathe('air_hot',o,X,[(-190,26),(-205,24),(-232,14),(-250,5),(-254,.5)],40)
    disc('black',o-X*191,X,38,3,40)
    disc('black',o+X*50,X,80,6,48)
    # Pylon: leaves the crown of the cowl, passes over the leading edge and tapers out below the wing.
    y=ENGINE.y; rows=[]
    for x,wide,up,down in ((338,.6,-9,-20),(300,7,-5,-30),(240,12,-3,-45),(170,15.5,-1,-55),(106,17,-2,-62),(62,17,-6,-75),(20,17,None,-92),(-60,16,None,-108),(-130,13,None,-104),(-190,9,None,-92),(-240,4,None,-84),(-275,.6,None,-78)):
        if up is None: up=under_wing(x,y)+6
        down=min(down,up-3)
        m=(up+down)/2; h=(up-down)/2
        rows.append([V((x,side*y+wide*(abs(cos(q))**.6)*(1 if cos(q)>0 else -1),m+h*(abs(sin(q))**.6)*(1 if sin(q)>0 else -1))) for q in span(0,tau,28)[:-1]])
    tube('air_cowl',rows,True)
    # Strake on the inboard shoulder of the cowl.
    q=pi/2+side*.72
    base=[o+V((t,*squash(t,r,q))) for t,r in ((112,103.6),(78,105.6),(40,105.9))]
    peak=o+V((44,*squash(44,126,q)))
    for flip in (1,-1): add('air_cowl',base+[peak],[(0,1,2,3)],out=Y*side*flip)
    part('Fan')
    if side<0:
        for i in range(24):
            a=i*tau/24
            rows=[]
            for j in range(9):
                t=a+.5*(j/8)**1.4; r=14+65*j/8
                rows.append([(84+q*24-9*sin(j*.36),r*cos(t+q*(.36-.012*j)),r*sin(t+q*(.36-.012*j))) for q in (0,.5,1)])
            grid('rim',rows); grid('rim',[r[::-1] for r in rows])
        lathe('black',(0,0,0),X,[(77,21),(108,19.5),(124,13),(133,5.5),(136,.5)])
        line('white',[(136.2-13*(i/36)**1.7,(1+i*.33)*cos(i*.17),(1+i*.33)*sin(i*.17)) for i in range(37)],.95,6)
    part('Body')

# ---- Antennas, drain masts and the satellite dome.
def blade(x,z,up,size,mat='air_white'):
    rows=[[V((x-size*(.55*k+(1.-.45*k)*(1-cos(q))/2),1.5*(1-.5*k)*sin(q),z+up*size*.8*k)) for q in span(0,tau,16)[:-1]] for k in (0,.5,1)]
    tube(mat,rows,True); add(mat,rows[-1],[tuple(range(16))],out=Z*up)
blade(700,top(700)-1,1,46); blade(-1010,top(-1010)-1,1,30)
blade(560,belly(560,0)+1,-1,40,'air_grey'); blade(-780,belly(-780,0)+1,-1,44,'air_grey'); blade(900,belly(900,0)+1,-1,22,'air_grey')
grid('air_white',[[V((-510+95*cos(k*pi/20),34*sin(k*pi/20)**.6*cos(q),top(-510)-2+27*sin(k*pi/20)**.6*sin(q))) for q in span(0,pi,20)] for k in range(21)],out=Z)
for side in (-1,1):
    # Landing lights set into the wing roots, and navigation lights ahead of the winglets.
    p=mirrored(352,angle_at(352,-72),side)
    disc('air_edge',(336,side*212,-70),X,13,3,28); disc('white',(338,side*212,-70),X,11,1.2,28)
    part('Wing')
    disc('red' if side<0 else 'green',(WING.at(1690)[1]+1,side*1690,WING.at(1690)[4]),X,3.4,4,16)
    for y in (1240,1330,1420,1510):
        q=WING.x(y,1); line('black',[(q+1,side*y,WING.at(y)[4]),(q-17,side*y,WING.at(y)[4]-1)],.35,5)
    part('Body')

# Landing gear, each leg about its own hinge. GearRig.cpp swings the parts: the nose leg forwards between
# two doors, the main legs inwards, each with a door that closes the gap under the wing.
NOSE_HINGE,MAIN_HINGE=V((1340,0,-25)),V((-240,287,-30))
def wheel(p,r,half,side):
    lathe('rubber',p,Y,[(-half,r*.55),(-half,r*.84),(-half*.78,r*.96),(-half*.5,r),(half*.5,r),(half*.78,r*.96),(half,r*.84),(half,r*.55)],56)
    for k in (-.45,-.15,.15,.45): ring('black',p+Y*half*k,Y,r*.996,.5,56)
    lathe('silver',p,Y,[(side*half*q,r*k) for q,k in ((.2,.001),(.2,.2),(.35,.42),(.98,.5),(.98,.57),(.7,.58))],40)
    lathe('silver',p,Y,[(-side*half*q,r*k) for q,k in ((.5,.001),(.5,.5),(.98,.57))],40)
    lathe('alloy',p,Y,[(side*half*.15,r*.17),(side*half*.95,r*.17),(side*half*1.05,r*.13),(side*half*1.05,.001)],28)
    for j in range(10):
        a=j*tau/10
        disc('black',p+V((r*.31*cos(a),side*half*.32,r*.31*sin(a))),Y,r*.05,half*.12,10)
def leg(length,r,links,width):
    """Oleo leg hanging from the hinge with its polished piston, scissor links and axle."""
    lathe('jet',(0,0,0),Z,[(-length*.62,.01),(-length*.62,r*.9),(-length*.6,r*1.12),(-length*.56,r*1.12),(-length*.54,r),(-4,r),(0,r*1.2),(r,r*1.2),(r,.01)],32)
    lathe('chrome',(0,0,0),Z,[(-length+4,r*.62),(-length*.6,r*.62)],28)
    disc('jet',(0,0,0),X if width<20 else Y,r*1.15,r*3.4,24)
    lathe('jet',(0,0,-length),Z,[(-r,.01),(-r,r*.8),(r*1.5,r*.95),(r*1.7,r*.62)],24)
    disc('silver',(0,0,-length),Y,r*.55,width*2,24)
    knee=V((links*r*3.1,0,-length*.77))
    for end in (V((links*r*.8,0,-length*.57)),V((links*r*.7,0,-length+r))):
        for k in (-1,1): line('jet',[end+Y*k*r*.55,knee+Y*k*r*.28],r*.2,10)
        disc('silver',end,Y,r*.26,r*1.6,14)
    disc('silver',knee,Y,r*.26,r*1.1,14)
    line('black',[(-links*r*1.1,r*.3,-6),(-links*r*1.15,r*.3,-length*.6),(-links*r*.8,r*.3,-length*.8),(-links*r*.7,r*.5,-length+3)],1,8)
def shell(outer,inner,rows,columns,surface,thick,away):
    """A curved door panel: its outer skin, the inner one and the edge between them."""
    skins=[[[surface(r,c)+away*t for c in columns] for r in rows] for t in (0,-thick)]
    grid(outer,skins[0],out=away); grid(inner,skins[1],out=-away)
    border=lambda k:k[0]+[q[-1] for q in k[1:-1]]+k[-1][::-1]+[q[0] for q in k[-2:0:-1]]
    grid(outer,[border(skins[0]),border(skins[1])],True,smooth=False)

hinges['NoseGear']=NOSE_HINGE; hinges['MainGearR']=MAIN_HINGE; hinges['MainGearL']=V((MAIN_HINGE.x,-MAIN_HINGE.y,MAIN_HINGE.z))
part('NoseGear')
leg(198,9,-1,24)
for s in (-1,1): wheel(V((0,s*14,-198)),42,9.5,s)
line('jet',[(8,0,-105),(60,0,-14)],5,14)
for s in (-1,1): disc('silver',(11,s*9,-85),X,6.5,5,24); disc('white',(13.6,s*9,-85),X,5.4,1,24)
FRONT,BACK,HALF=1600,1322,30
xs=[BACK+(FRONT-BACK)*k/26 for k in range(27)]
part('Body')
hinges['NoseDoorAxis']=V((FRONT,HALF,belly(FRONT,HALF)))-V((BACK,HALF,belly(BACK,HALF)))
# The open bay: a dark patch on the belly, covered by the closed doors.
grid('well',[[V((x,y,belly(x,y)-.4)) for y in [HALF*k/6 for k in range(-6,7)]] for x in xs],out=-Z)
for s,name in ((-1,'NoseDoorL'),(1,'NoseDoorR')):
    part(name)
    hinge=V((BACK,s*HALF,belly(BACK,HALF)))
    shell('alloy','ivory',xs,[s*HALF*k/6 for k in range(7)][::-1],lambda x,y:V((x,y,belly(x,y)-1))-hinge,2.2,-Z)
    for k in range(1,6):
        x=BACK+(FRONT-BACK)*k/6
        line('ivory',[V((x,s*y,belly(x,y)+1.6))-hinge for y in (3,10,17,24,28)],1.2,6)
    hinges[name]=hinge
for s,name in ((-1,'MainGearL'),(1,'MainGearR')):
    part(name)
    leg(180,14,-1,40)
    for k in (-1,1): wheel(V((0,k*22,-180)),55,17.5,k)
    line('jet',[(0,-s*10,-88),(0,-s*62,-8)],6,14)
    line('jet',[(8,0,-84),(52,0,-6)],4.5,14)
    # Door along the leg; flush under the wing when that is up.
    shell('jet','ivory',[-22-98*k/12 for k in range(13)],[-31+62*k/8 for k in range(9)],
          lambda z,x:V((x,s*(MAIN_HINGE.z-lower(-240+x,287+z)+1.8),z)),2.4,Y*s)
    for z in (-45,-95): line('ivory',[(0,s*8,z),(0,s*(MAIN_HINGE.z-lower(-240,287+z)-1),z)],2.4,10)
    part('Body')
    grid('well',[[V((-240+x,s*y,lower(-240+x,y)-.7)) for x in [-29+58*k/8 for k in range(9)]] for y in [166+101*k/14 for k in range(15)]],out=-Z)
    # Round well for the wheel, which a 737 leaves open: the outer wheel closes it.
    def on_belly(r,a,lift):
        x,y=-240+r*cos(a),s*107+r*sin(a)
        return V((x,y,lower(x,y)-lift))
    def round_patch(finish,r0,r1,lift):
        grid(finish,[[on_belly(r0+(r1-r0)*k/4,i*tau/48,lift) for i in range(48)] for k in range(5)],True,out=-Z)
    round_patch('well',.5,56,.4)
    ring_=[on_belly(57,i*tau/48,.3) for i in range(49)]
    line('alloy',ring_,1.1,8)
    part('WheelsUp')
    for finish,r0,r1,lift in (('rubber',31,54,1.2),('silver',9,31,.9),('alloy',.5,9,1.6)): round_patch(finish,r0,r1,lift)
    for j in range(10):
        a=j*tau/10
        disc('black',on_belly(18,a,1.2),Z,2.4,.8,10)
part('Body')

# Anti-collision lights over and under the middle of the fuselage. The lit lens is a part of its own.
for z,up in ((285,1),(lower(120,0),-1)):
    at=V((120,0,z))
    lathe('alloy',at-Z*up,Z*up,[(0,13),(2.2,12.4),(3.2,9.6)],36)
    for name,finish,grow in (('Body','beacon_off',0),('BeaconLit','beacon_on',.25)):
        part(name)
        lathe(finish,at+Z*up*1.6,Z*up,[((8.5+grow)*sin(k*pi/20),max(.01,(8.4+grow)*cos(k*pi/20))) for k in range(11)],32)
part('Body')

def write_hinges():
    """The game places the moving parts by these."""
    text=['// Written by Tools/Art/airliner.py. Hinges and hinge lines of the 737, in centimetres.','#pragma once','','#include "CoreMinimal.h"','','namespace AirframeHinge','{']
    for name in sorted(hinges):
        value=hinges[name].normalized() if name.endswith('Axis') else hinges[name]
        text.append('    inline const FVector %s(%s);'%(name,', '.join('%.4f'%v for v in value)))
    (root/'Source/SimulationGame/AirframeHinges.h').write_text('\n'.join(text+['}',''])) if not os.environ.get('PREVIEW') else None

# Detailed 737-800 NG flight deck modelled from the N35204 reference photo.
if os.environ.get('PREVIEW'):
    from preview import preview
    import math
    where={}
    for name,at in hinges.items():
        if not name.endswith('Axis'): where[name]=[(at.x,at.y,at.z)]
    where['Fan'].append((ENGINE.x,-ENGINE.y,ENGINE.z))
    layers={'Body','Wing','Windshield'}|set(where)
    where={k:[(x,y,z+265) for x,y,z in v] for k,v in where.items()}
    for k in ('Body','Wing','Windshield'): where[k]=[(0,0,265)]
    out=os.environ['PREVIEW']
    for tag,eye,to,lens in (('side',(2700,5200,420),(-250,0,380),50),('front',(5200,0,300),(0,0,380),58),('nose',(2500,900,420),(1450,0,330),45),('rear',(-4600,-3300,700),(-500,0,480),50),
            ('top',(1200,-2600,3400),(-350,0,250),45),('under',(900,-1500,40),(-150,-250,230),32),('engine',(850,1300,200),(180,560,160),42),('tail',(-1700,2600,900),(-1750,0,620),50)):
        if os.environ.get('ONLY') and tag not in os.environ['ONLY'].split(','): continue
        preview(f'{out}/air_{tag}.png',eye,to,layers,lens,(1200,760),where)
    sys.exit()
write_hinges()
from cockpit import build_cockpit
build_cockpit()
export('Airliner')
