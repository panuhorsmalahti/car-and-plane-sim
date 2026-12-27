"""Helsinki Cathedral after Engel's plan: a Greek cross with four columned porticoes, a drum and dome
over the crossing, four corner towers and the broad flight of steps. Centimetres, the steps face -X."""
import sys, os
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from model import *

paint.update({
    'plaster': (.74,.735,.70,0,.78),
    'plaster_shade': (.60,.60,.575,0,.82),
    'granite': (.30,.285,.27,0,.8),
    'verdigris': (.115,.215,.185,.15,.5),
    'zinc': (.16,.19,.20,.35,.55),
    'gilt': (.83,.52,.13,.95,.24),
    'pane': (.012,.02,.028,.0,.08),
    'door': (.035,.05,.04,0,.5),
})
PLAIN,SHADE='plaster','plaster_shade'
BASE=420          # podium top
ARM,HALF=2700,1250            # reach of the arms and their half width
WALL=BASE+1750                # cornice of the arms
CORE=1500                     # half width of the raised centre
TOP=WALL+720

part('Body')

def spin(points,k):
    """Quarter turns about the centre."""
    out=[]
    for p in points:
        p=V(p)
        for _ in range(k): p=V((-p.y,p.x,p.z))
        out.append(p)
    return out

def turned(k,m,lo,hi):
    """Axis-aligned block given by two corners, turned k quarters."""
    a,b=spin([lo,hi],k)
    c=(a+b)/2; d=b-a
    box(m,c,(abs(d.x),abs(d.y),abs(d.z)))

def cornice(x0,x1,y0,y1,z,out=70,deep=130):
    for i,(o,h) in enumerate(((.25,.3),(.55,.3),(1,.4))):
        zz=z-deep+deep*sum((.3,.3,.4)[:i])
        box(PLAIN,((x0+x1)/2,(y0+y1)/2,zz+deep*h/2),(x1-x0+2*out*o,y1-y0+2*out*o,deep*h))

def column(p,h,r,m=PLAIN):
    """Corinthian: moulded base, slightly swelling shaft, bell with leaves, square abacus."""
    p=V(p)
    box(m,p+Z*r*.25,(r*2.9,r*2.9,r*.5))
    profile=[(r*.5,r*1.38),(r*.75,r*1.42),(r*.95,r*1.2),(r*1.1,r*1.26),(r*1.25,r*1.02)]
    top=h-r*2.7
    profile+=[(r*1.25+(top-r*1.25)*t,r*(1-.15*t**1.8)) for t in (.15,.35,.55,.75,1)]
    profile+=[(top+r*.1,r*.95),(top+r*.2,r*.86),(top+r*1.1,r*.95),(top+r*1.8,r*1.2),(top+r*2.25,r*1.45)]
    lathe(m,p,Z,profile,24)
    for tier,(z,out,n) in enumerate(((.25,1.12,8),(1.05,1.3,8))):
        for i in range(n):
            a=(i+tier*.5)*tau/n
            d=V((cos(a),sin(a),0));t=V((-sin(a),cos(a),0))
            w=r*.34
            leaf=[(z,.86),(z+.55,out*.93),(z+.95,out*1.08),(z+.82,out*1.2)]
            grid(m,[[p+Z*(top+r*q)+d*r*o-t*w*(1-j*.18),p+Z*(top+r*q)+d*r*(o+.09),p+Z*(top+r*q)+d*r*o+t*w*(1-j*.18)] for j,(q,o) in enumerate(leaf)],out=d)
    box(m,p+Z*(h-r*.22),(r*2.9,r*2.9,r*.44))

def gable(k,x,wide,z,rise,depth):
    """Pediment facing +X before the turn, with a recessed field and raking mouldings."""
    face=spin([(x,-wide,z),(x,wide,z),(x,0,z+rise)],k)
    out=spin([(1,0,0)],k)[0]
    add(PLAIN,face,[(0,1,2)],out=out)
    for a,b in (((-wide,z),(0,z+rise)),((wide,z),(0,z+rise))):
        n=V((0,-(b[1]-a[1]),b[0]-a[0])).normalized()
        if n.z<0: n=-n
        pts=[]
        for px in (x-20,x+95):
            for (y,zz),s in ((a,-1),(a,1),(b,1),(b,-1)): pts.append(V((px,y,zz))+n*(55 if s>0 else -45))
        pts=spin(pts,k)
        c=sum(pts,V((0,0,0)))/8
        for f in ((0,1,2,3),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)):
            add(PLAIN,[pts[i] for i in f],[(0,1,2,3)],out=sum((pts[i] for i in f),V((0,0,0)))/4-c)
    # Roof behind, falling to both eaves.
    for s in (-1,1):
        add('zinc',spin([(x+60,s*(wide+70),z+30),(x+60,0,z+rise+62),(x-depth,0,z+rise+62),(x-depth,s*(wide+70),z+30)],k),[(0,1,2,3)],out=Z)

def window(k,x,y,z,w,h,arched=True,hood=False,side=False):
    """Glazing in a moulded surround on a wall facing +X before the turn (or +Y when side)."""
    def at(d,u,v):
        return spin([(u,x+d,v) if side else (x+d,u,v)],k)[0]
    out=(at(1,0,0)-at(0,0,0))
    def outline(g):
        pts=[(y-w/2-g,z-g),(y+w/2+g,z-g)]
        if arched: pts+=[(y+(w/2+g)*cos(pi*i/12),z+h-w/2+(w/2+g)*sin(pi*i/12)) for i in range(13)]
        else: pts+=[(y+w/2+g,z+h+g),(y-w/2-g,z+h+g)]
        return pts
    inner,outer=outline(0),outline(26)
    n=len(inner)
    add('pane',[at(4,u,v) for u,v in inner],[tuple(range(n))],out=out)
    for i in range(n):
        j=(i+1)%n
        add(PLAIN,[at(24,*outer[i]),at(24,*outer[j]),at(24,*inner[j]),at(24,*inner[i])],[(0,1,2,3)],out=out)
        for ring_,sign in ((outer,1),(inner,-1)):
            a,b=ring_[i],ring_[j]
            add(PLAIN,[at(24,*a),at(24,*b),at(0,*b),at(0,*a)],[(0,1,2,3)],out=(at(0,(a[0]+b[0])/2-y,(a[1]+b[1])/2-z-h/2)-at(0,0,0))*sign)
    bars=[(y-w/6,None),(y+w/6,None)]
    for u,_ in bars:
        q=[at(9,u-4,z),at(9,u+4,z),at(9,u+4,z+h-(w*.12 if arched else 0)),at(9,u-4,z+h-(w*.12 if arched else 0))]
        add(PLAIN,q,[(0,1,2,3)],out=out)
    for i in range(1,int(h/130)):
        v=z+i*h/int(h/130)
        if arched and v>z+h-w/2: continue
        add(PLAIN,[at(9,y-w/2,v-4),at(9,y+w/2,v-4),at(9,y+w/2,v+4),at(9,y-w/2,v+4)],[(0,1,2,3)],out=out)
    a,b=at(0,y-w/2-45,z-52),at(42,y+w/2+45,z-26)
    box(PLAIN,(a+b)/2,(abs(a.x-b.x),abs(a.y-b.y),26))
    if hood:
        a,b=at(0,y-w/2-50,z+h+55),at(55,y+w/2+50,z+h+90)
        box(PLAIN,(a+b)/2,(abs(a.x-b.x),abs(a.y-b.y),35))

def dome(p,r,rise,ribs,lantern):
    """Raised dome with gilt ribs, a lantern, a ball and a cross."""
    p=V(p)
    prof=[(rise*sin(a),r*cos(a)**.92) for a in [pi/2*i/28*.93 for i in range(29)]]
    lathe('verdigris',p,Z,prof,72)
    for i in range(ribs):
        a=i*tau/ribs
        line('verdigris',[p+V((cos(a)*(q+r*.004),sin(a)*(q+r*.004),z)) for z,q in prof],r*.017,6)
    ring('gilt',p+Z*r*.03,Z,r*1.005,r*.022,72)
    z=prof[-1][0]; q=prof[-1][1]
    lathe(PLAIN,p,Z,[(z-r*.02,q*1.5),(z+r*.05,q*1.5),(z+r*.05,q*1.1),(z+lantern*.55,q*1.05),(z+lantern*.55,q*1.45),(z+lantern*.62,q*1.45)],32)
    for i in range(8):
        a=(i+.5)*tau/8; d=V((cos(a),sin(a),0));t=V((-sin(a),cos(a),0))
        add('pane',[p+d*q*1.12+t*s_*q*.24+Z*(z+h) for s_,h in ((-1,lantern*.12),(1,lantern*.12),(1,lantern*.46),(-1,lantern*.46))],[(0,1,2,3)],out=d)
    lathe('verdigris',p,Z,[(z+lantern*(.62+.38*sin(a)),q*1.35*cos(a)+.5) for a in [pi/2*i/10 for i in range(11)]],32)
    z+=lantern
    b=q*.42
    lathe('gilt',p,Z,[(z+b*(1-cos(a))-b*.1,b*sin(a)+.3) for a in [pi*i/14 for i in range(15)]],28)
    z+=b*1.9
    h=r*.62
    box('gilt',p+Z*(z+h/2),(h*.07,h*.09,h))
    box('gilt',p+Z*(z+h*.66),(h*.07,h*.62,h*.09))

def statue(p,h):
    """Robed apostle in zinc."""
    p=V(p)
    box(PLAIN,p+Z*30,(120,120,60))
    lathe('zinc',p+Z*60,Z,[(0,h*.17),(h*.1,h*.165),(h*.45,h*.13),(h*.68,h*.155),(h*.8,h*.12),(h*.835,h*.05),(h*.86,h*.055),(h*.9,h*.075),(h*.95,h*.07),(h,h*.01)],18)

# Podium and the broad steps down to the square.
for i in range(3): box('granite',(0,0,70+i*140),(2*(ARM+560-i*45),2*(ARM+560-i*45),140))
RISE=BASE/28
for i in range(28):
    out=ARM+470+(28-i)*52
    box('granite',(-out/2-900,0,RISE*(i+.5)),(out-1800,4300,RISE))
for s in (-1,1):
    box('granite',(-ARM-1250,s*2250,BASE*.35),(1600,240,BASE*.7))
    box('granite',(-ARM-2120,s*2250,BASE*.42),(320,320,BASE*.84),6)

# Body: the cross and the raised centre.
for k in (0,1):
    lo,hi=(-ARM+430,-HALF,BASE),(ARM-430,HALF,WALL)
    turned(k,PLAIN,lo,hi)
    turned(k,SHADE,(lo[0]-14,lo[1]-14,BASE),(hi[0]+14,hi[1]+14,BASE+150))
box(PLAIN,(0,0,(WALL+TOP)/2),(2*CORE,2*CORE,TOP-WALL))
box(PLAIN,(0,0,(BASE+WALL)/2),(2*CORE,2*CORE,WALL-BASE))
box(SHADE,(0,0,BASE+75),(2*CORE+28,2*CORE+28,150))
cornice(-CORE,CORE,-CORE,CORE,TOP,60,120)
cornice(-CORE,CORE,-CORE,CORE,WALL,60,120)
box('zinc',(0,0,TOP+20),(2*CORE+60,2*CORE+60,40))
for k in range(4):
    # Entablature all the way round each arm, then the portico.
    a,b=spin([(CORE,-HALF,0),(ARM,HALF,0)],k)
    x0,x1=sorted((a.x,b.x));y0,y1=sorted((a.y,b.y))
    box(PLAIN,((x0+x1)/2,(y0+y1)/2,WALL-190),(x1-x0,y1-y0,380))
    cornice(x0,x1,y0,y1,WALL,75,130)
    for j in range(6):
        y=-1060+424*j
        p=spin([(ARM-110,y,BASE)],k)[0]
        column(p,WALL-BASE-380,72)
    for y in (-1060,-636,-212,212,636,1060):
        turned(k,PLAIN,(ARM-432,y-70,BASE),(ARM-408,y+70,WALL-380))
    gable(k,ARM-6,HALF+20,WALL,520,ARM-CORE+60)
    # Doors and windows behind the columns, windows along the flanks.
    for y in (-848,-424,0,424,848):
        if y==0:
            window(k,ARM-430,y,BASE+20,230,560,False,True)
        else: window(k,ARM-430,y,BASE+260,170,420)
        window(k,ARM-430,y,BASE+880,150,260,False)
    for side_k in (k,):
        for sgn in (1,):
            for x in (1780,2080):
                window(side_k,HALF,x,BASE+260,170,440,side=True)
                window(side_k,HALF,x,BASE+900,150,260,False,side=True)
        for x in (-1780,-2080):
            window(side_k,HALF,x,BASE+260,170,440,side=True)
            window(side_k,HALF,x,BASE+900,150,260,False,side=True)
    for y in (-900,0,900): window(k,CORE,y,WALL+170,200,330,y==0)
    # Apostles over the ends and corners of the pediments.
    for y,z in ((-HALF-10,WALL+10),(HALF+10,WALL+10),(0,WALL+590)):
        statue(spin([(ARM-30,y,z)],k)[0],330 if y else 360)
    # Corner towers with their own small domes.
    q=spin([(CORE-420,CORE-420,TOP)],k)[0]
    box(PLAIN,q+Z*260,(760,760,520))
    for x_,y_ in ((1,0),(-1,0),(0,1),(0,-1)):
        d=V((x_,y_,0));t=V((-y_,x_,0))
        arch=[(-95,60),(95,60)]+[(95*cos(pi*i/10),330+95*sin(pi*i/10)) for i in range(11)]
        add('pane',[q+d*383+t*u+Z*v for u,v in arch],[tuple(range(len(arch)))],out=d)
        for s in (-1,1):
            box(PLAIN,q+d*388+t*s*(150)+Z*250,(40 if x_ else 70,40 if y_ else 70,440))
            box(PLAIN,q+d*388+t*s*(330)+Z*250,(40 if x_ else 70,40 if y_ else 70,440))
    cornice(q.x-380,q.x+380,q.y-380,q.y+380,TOP+560,50,90)
    lathe(PLAIN,q+Z*(TOP*0),Z,[(560,330),(640,330),(640,345),(665,345),(665,300)],48)
    dome(q+Z*660,310,390,12,170)
# Central drum: square plinth, windows between twelve pairs of pilasters and engaged columns.
box(PLAIN,(0,0,TOP+130),(2*980,2*980,260))
cornice(-980,980,-980,980,TOP+290,40,70)
z0=TOP+290
lathe(PLAIN,(0,0,z0),Z,[(0,900),(90,900),(90,850),(110,790),(1060,790),(1060,880),(1110,880),(1110,910),(1170,940),(1215,940),(1215,850),(1330,840)],96)
for i in range(16):
    a=(i+.5)*tau/16; d=V((cos(a),sin(a),0)); t=V((-sin(a),cos(a),0))
    column(d*835+Z*(z0+90),970,42)
    a=i*tau/16; d=V((cos(a),sin(a),0)); t=V((-sin(a),cos(a),0))
    arch=[(-78,230),(78,230)]+[(78*cos(pi*j/10),760+78*sin(pi*j/10)) for j in range(11)]
    big=[(u*1.28,v+(20 if v>300 else -22)) for u,v in arch]
    add(SHADE,[d*794+t*u+Z*(z0+v) for u,v in big],[tuple(range(13))],out=d)
    add('pane',[d*797+t*u+Z*(z0+v) for u,v in arch],[tuple(range(13))],out=d)
dome((0,0,z0+1330),835,1010,24,430)
if os.environ.get('PREVIEW'):
    from preview import preview
    out=os.environ['PREVIEW']
    preview(out+'/church_a.png',(-15000,-4500,1100),(0,0,2700),{'Body'},50)
    preview(out+'/church_b.png',(-6500,-5200,700),(0,0,2300),{'Body'},30)
else: export('Cathedral')
