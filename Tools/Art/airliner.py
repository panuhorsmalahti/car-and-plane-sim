"""Generate the airframe, flight deck, landing gear and independently moving parts."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from model import *

from airframe import stations,belly,under_wing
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
paint['well']=(.0012,.0013,.0015,0,.95)
paint['beacon_off']=(.16,.004,.004,0,.12)
paint['beacon_on']=(1.,.035,.02,0,.3,60)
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

# Landing gear, each leg about its own hinge. GearRig.cpp swings the parts: the nose leg forwards between
# two doors, the main legs inwards, each with a door that closes the gap under the wing.
NOSE_HINGE,MAIN_HINGE=V((1340,0,-45)),V((-240,287,-40))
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

part('NoseGear')
leg(235,9,-1,24)
for s in (-1,1): wheel(V((0,s*14,-235)),42,9.5,s)
line('jet',[(8,0,-120),(60,0,-14)],5,14)
for s in (-1,1): disc('silver',(11,s*9,-95),X,6.5,5,24); disc('white',(13.6,s*9,-95),X,5.4,1,24)
FRONT,BACK,HALF=1634,1322,30
xs=[BACK+(FRONT-BACK)*k/26 for k in range(27)]
part('Body')
# The open bay: a dark patch on the belly, covered by the closed doors.
grid('well',[[V((x,y,belly(x,y)-.4)) for y in [HALF*k/6 for k in range(-6,7)]] for x in xs],out=-Z)
for s,name in ((-1,'NoseDoorL'),(1,'NoseDoorR')):
    part(name)
    hinge=V((BACK,s*HALF,belly(BACK,HALF)))
    shell('alloy','ivory',xs,[s*HALF*k/6 for k in range(7)][::-1],lambda x,y:V((x,y,belly(x,y)-1))-hinge,2.2,-Z)
    for k in range(1,6):
        x=BACK+(FRONT-BACK)*k/6
        line('ivory',[V((x,s*y,belly(x,y)+1.6))-hinge for y in (3,10,17,24,28)],1.2,6)
    print(name,'hinge',tuple(round(v,3) for v in hinge),'to',(FRONT,s*HALF,round(belly(FRONT,HALF),3)))
for s,name in ((-1,'MainGearL'),(1,'MainGearR')):
    part(name)
    leg(235,14,-1,40)
    for k in (-1,1): wheel(V((0,k*22,-235)),55,17.5,k)
    line('jet',[(0,-s*10,-105),(0,-s*62,-8)],6,14)
    line('jet',[(8,0,-100),(52,0,-6)],4.5,14)
    # Door along the leg; flush under the wing when that is up.
    shell('jet','ivory',[-22-128*k/12 for k in range(13)],[-31+62*k/8 for k in range(9)],
          lambda z,x:V((x,s*(MAIN_HINGE.z-under_wing(-240+x,287+z)+1.8),z)),2.4,Y*s)
    for z in (-50,-115): line('ivory',[(0,s*8,z),(0,s*(MAIN_HINGE.z-under_wing(-240,287+z)-1),z)],2.4,10)
    part('Body')
    grid('well',[[V((-240+x,s*y,under_wing(-240+x,y)-.7)) for x in [-29+58*k/8 for k in range(9)]] for y in [135+132*k/14 for k in range(15)]],out=-Z)
    # Round well for the wheel, which a 737 leaves open: the outer wheel closes it.
    def on_belly(r,a,lift):
        x,y=-240+r*cos(a),s*58+r*sin(a)
        return V((x,y,belly(x,y)-lift))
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
for z,up in ((85+1.045*188,1),(85-1.045*188,-1)):
    at=V((120,0,z))
    lathe('alloy',at-Z*up,Z*up,[(0,13),(2.2,12.4),(3.2,9.6)],36)
    for name,finish,grow in (('Body','beacon_off',0),('BeaconLit','beacon_on',.25)):
        part(name)
        lathe(finish,at+Z*up*1.6,Z*up,[((8.5+grow)*sin(k*pi/20),max(.01,(8.4+grow)*cos(k*pi/20))) for k in range(11)],32)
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
