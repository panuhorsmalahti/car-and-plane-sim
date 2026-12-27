"""Generate the airframe, flight deck, landing gear and independently moving parts."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from model import *

# Fuselage stations from tail to radome. Reserve separate panes for the flight deck.
stations=[(-2200,1,181),(-2170,21,181),(-2040,52,162),(-1870,95,142),
    (-1680,142,111),(-1520,172,94),(-1380,185,87),(-1270,188,85),(1250,188,85)]
# Nose rings, joined by a smooth curve so the skin has no visible facets.
RINGS=[(1160,188,85),(1250,188,85),(1340,187.4,85),(1410,182.6,82),(1460,173.5,76),
    (1525,153,59.5),(1590,129,39),(1635,109,25),(1675,87,16),(1708,62,11.5),(1732,36,9.5),(1744,16,9),(1748,1,9)]
for i in range(1,len(RINGS)-1):
    a,b,c=RINGS[i-1:i+2]; d=RINGS[min(i+2,len(RINGS)-1)]
    for k in range(1,7):
        t=k/6
        stations.append(tuple(.5*(2*b[n]+(c[n]-a[n])*t+(2*a[n]-5*b[n]+4*c[n]-d[n])*t*t+(3*b[n]-a[n]-3*c[n]+d[n])*t**3) for n in range(3)))
def ring_at(x): return min(range(len(stations)),key=lambda i:abs(stations[i][0]-x))
SIDE,GLASS,NOSE=ring_at(1410),ring_at(1460),ring_at(1635)

def fus(st,i,extra=0):
    x,r,z=st
    return V((x,(r+extra)*cos(i*tau/112),z+(r+extra)*1.045*sin(i*tau/112)))

# Keep normals continuous along longitudinal strips.
for start,end in [(0,SIDE),(SIDE,GLASS),(GLASS,NOSE),(NOSE,len(stations)-1)]:
    first=0
    while first<112:
        def finish(j):
            h=sin((j+.5)*tau/112)
            if (start==SIDE and .22<h<.84) or (start==GLASS and h>.22): return 'outer_skin'
            return 'alloy' if h<-.43 else 'ocean' if h<-.38 else 'jet'
        m=finish(first)
        last=first+1
        while last<112 and finish(last)==m: last+=1
        # The outer skin closes the space around the smaller interior shell.
        # Hide only this layer in the captain view to preserve the interior sightlines.
        outer = m=='outer_skin'
        part('Windshield' if outer else 'Body')
        grid('jet' if outer else m,[[fus(st,i) for i in range(first,last+1)] for st in stations[start:end+1]])
        first=last

part('Windshield')
# Nearly opaque: the flight deck sits further back than the real one.
paint['flight_glass']=(.006,.011,.016,.0,.05,0,.86)
# Project the three panes per side onto the tapered nose. Each corner is
# (longitudinal station, angle from the crown in radians).
def skin(x,angle,side,offset):
    for a,b in zip(stations,stations[1:]):
        if a[0]<=x<=b[0]:
            f=(x-a[0])/(b[0]-a[0])
            r=a[1]+f*(b[1]-a[1])+offset
            z=a[2]+f*(b[2]-a[2])
            return V((x,side*r*sin(angle),z+1.045*r*cos(angle)))
    raise ValueError(x)

for side in (-1,1):
    for tl,tr,bl,br in [
        ((1568,.026),(1522,.64),(1624,.034),(1562,.82)),
        ((1516,.67),(1446,.93),(1554,.86),(1452,1.22)),
        ((1439,.94),(1386,1.02),(1445,1.22),(1382,1.24))]:
        def pane(u,v,lift):
            x,t=[(1-v)*(a*(1-u)+b*u)+v*(c*(1-u)+d*u) for a,b,c,d in zip(tl,tr,bl,br)]
            return skin(x,t,side,lift)
        grid('flight_glass',[[pane(i/24,j/16,.65) for i in range(25)] for j in range(17)],
             out=Z+side*Y+X*.6)
        for fixed in (0,1):
            for horizontal in (True,False):
                edge=[pane(i/24,fixed,.72) if horizontal else pane(fixed,i/24,.72) for i in range(25)]
                line('rubber',edge,1.65,8)
                line('alloy',[q+V((.5,side*.8,1.15)) for q in edge],.55,8)
part('Body')
for k in (3,5,8,ring_at(1675)):
    line('alloy',[fus(stations[k],i,.44) for i in range(113)],.57)
# Pressure bulkhead and equipment floor.
disc('leather',(1322,0,85),X,177,6)
box('grey',(1440,0,22),(223,243,5),2)
for s in (-1,1):
    for i in range(41):
        x=1190-i*59.4
        if abs(x+86)<45 or abs(x-38)<45: continue
        for finish,y,w,h in [('alloy',187.2,28,39),('screen',188.35,24,35)]:
            # Rounded window surrounds set into both sides of the cabin.
            pts=[V((x+w*.48*cos(j*tau/20),s*y,100+h*.48*sin(j*tau/20))) for j in range(20)]
            add(finish,pts,[tuple(range(20))],out=s*Y)
        line('sky',[(x-7,s*188.6,111),(x+6,s*188.6,111)],.87,4)
    for x in (-1280,-86,38,1280):
        over=abs(x)<500
        w,h=(54,110) if over else (88,184)
        for finish,offset in [('alloy',1.25),('jet',2.2)]:
            rows=[]
            for j in range(19):
                a=(j/18-.5)*h/196
                z=85+196*sin(a)
                rows.append([(x+k*(w/2-(offset-1)*3),s*(188*cos(a)+offset),z) for k in (-1,1)])
            if finish=='jet': rows=rows[1:-1]
            grid(finish,rows,out=Y*s)
        box('screen',(x,s*190,103),(20,2,27),.9)
        box('red',(x,s*190,62),(25,1.8,3))
        label('navy',(x,s*190.7,140),'EXIT',7,Y.cross(Z)*s)
    # Large titles conform to the upper curve of the hull.
    for j,ch in enumerate('UNITED'):
        label('ocean',(800+s*(j-2.5)*91,s*169,176),ch,111,s*X,Z*.88-Y*s*.47)
    label('navy',(-1030,s*188,65),'N35204',23,s*X)
    for j in range(5):
        box('red' if j%2==0 else 'jet',(-865,s*188.2,57+3*j),(32,1,3))
    box('navy',(-865+s*9,s*188.85,66),(14,1,9))

def foil(finish,stations,normal):
    # Rounded leading edge and thin trailing edge at each span station.
    rows=[]
    for p,chord,thick in stations:
        rows.append([V(p)-X*chord*(1-cos(i*tau/40))*.5+normal*thick*sin(i*tau/40)*(1+.45*cos(i*tau/40)) for i in range(40)])
    grid(finish,rows,True)
    add(finish,rows[-1],[tuple(range(40))])
    line('silver',[V(p) for p,c,t in stations],3.7)
    for j in (14,17,26):
        line('alloy',[row[j]+normal*(.45 if j<20 else -.45) for row in rows],.64)

foil('ocean',[((-1100,0,216),943,37),((-1500,0,350),546,30),
              ((-1780,0,895),266,11),((-1804,0,920),224,7)],Y)
for s in (-1,1):
    # Globe meridians and parallels following the tapered fin.
    for k in range(-3,4):
        for meridian in (False,True):
            pts=[]
            for i in range(-15,16):
                a=i*pi/30
                u,v=208*sin(a),k*68*cos(a)
                dx,dz=(v,u) if meridian else (u,v)
                x=-1832+dx*.84-dz*.24
                z=594+dz
                pts.append((x,s*(26-.036*(z-594)),z))
            line('sky' if k%2 else 'jet',pts,3.8,6)
    wing=[((360,95*s,-26),884,54),((89,608*s,-15),595,34),
        ((-472,1580*s,61),223,12),((-528,1690*s,81),158,8)]
    foil('jet',wing,Z)
    foil('ocean',[((-528,1690*s,81),158,8),((-549,1740*s,132),131,6),
        ((-602,1790*s,311),60,3)],Y*s)
    foil('jet',[((-1420,55*s,165),515,27),((-1900,701*s,294),174,7)],Z)
    for y in (470,890,1300):
        p=V((-440-.13*y,s*y,-89+.075*y))
        lathe('jet',p,X,[(-117,2),(-61,15),(34,21),(142,9),(153,1)],24)
    disc('red' if s<0 else 'green',(-540,s*1691,82),Z,7,10)
    # Turbofan core, bypass duct, intake lip and spinner.
    p=V((230,575*s,-151))
    box('alloy',p+V((-54,0,95)),(264,36,142),16)
    lathe('ocean',p,X,[(-162,77),(-102,94),(-55,103),(48,106),(131,102),(158,98)],72)
    lathe('silver',p,X,[(146,100),(159,99),(167,96),(169,90),(164,86),(147,85)],72)
    lathe('rim',p,X,[(148,85),(72,83),(35,77)],72)
    for a,r in [(-90,98),(69,105),(140,101)]:
        ring('alloy',p+X*a,X,r,.9)
    lathe('alloy',p,X,[(-245,4),(-226,22),(-173,41),(-95,53)],56)
    lathe('rim',p,X,[(-199,44),(-191,54),(-105,70)],56)
    ring('black',p-X*162,X,65,11)
    disc('black',p+X*52,X,82,6)
    part('Fan')
    if s<0:
        for i in range(24):
            a=i*tau/24
            rows=[]
            for j in range(7):
                t=a+.42*(j/6)**1.4
                r=15+11*j
                rows.append([(84+q*25-7*sin(j*.45),r*cos(t+q*.27),r*sin(t+q*.27)) for q in (0,1)])
            grid('rim',rows)
        lathe('alloy',(0,0,0),X,[(77,21),(110,19),(130,11),(136,1)])
        line('white',[(136-5*i/36,i*.24*cos(i*.2),i*.24*sin(i*.2)) for i in range(36)],.8,6)
    part('Body')

part('Gear')
for p,r in [(V((1340,0,-280)),42),(V((-240,-287,-275)),55),(V((-240,287,-275)),55)]:
    disc('silver',p+Z*121,Z,10,242)
    disc('ivory',p+Z*156,Z,14,148)
    line('alloy',[p+Z*60,p+Z*185-X*98],7)
    for s in (-1,1):
        q=p+s*22*Y
        lathe('rubber',q,Y,[(-18,r*.55),(-18,r*.84),(-14,r*.96),(-9,r),(9,r),(14,r*.96),(18,r*.84),(18,r*.55)])
        disc('silver',q,Y,r*.56,37)
        disc('rim',q,Y,r*.38,39)
        disc('ivory',q,Y,r*.19,40)
        for j in range(8):
            disc('black',q+V((r*.45*cos(j*pi/4),s*19,r*.45*sin(j*pi/4))),Y,2,1,8)
part('Body')

# Detailed 737-800 NG flight deck modelled from the N35204 reference photo.
import os
if os.environ.get('PREVIEW'):
    from preview import preview
    for tag,eye in (('head',(3300,150,150)),('side',(2250,-1250,190)),('quarter',(2500,900,260))):
        preview(os.environ['PREVIEW']+f'/nose_{tag}.png',(eye[0],eye[1],eye[2]+300),(1500,0,430),{'Body','Windshield'},70,(960,600),{'Body':[(0,0,330)],'Windshield':[(0,0,330)]})
    sys.exit()
from cockpit import build_cockpit
build_cockpit()
export('Airliner')
