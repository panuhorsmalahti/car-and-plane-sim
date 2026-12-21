"""Generate the airframe, flight deck, landing gear and independently moving parts."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from model import *

# Fuselage stations from tail to radome. Reserve separate panes for the flight deck.
stations=[(-2200,1,181),(-2170,21,181),(-2040,52,162),(-1870,95,142),
    (-1680,142,111),(-1520,172,94),(-1380,185,87),(-1270,188,85),
    (1250,188,85),(1340,187,85),(1410,182,82),(1460,173,76),
    (1525,153,59),(1590,131,38),(1630,117,26),(1660,100,18),
    (1700,84,12),(1730,62,11),(1745,35,11),(1750,1,11)]

def fus(st,i,extra=0):
    x,r,z=st
    return V((x,(r+extra)*cos(i*tau/112),z+(r+extra)*1.045*sin(i*tau/112)))

# Keep normals continuous along longitudinal strips.
for start,end in [(0,10),(10,12),(12,15),(15,len(stations)-1)]:
    first=0
    while first<112:
        def finish(j):
            h=sin((j+.5)*tau/112)
            if (start==10 and .43<h<.83) or (start==12 and h>.43): return 'glass'
            return 'alloy' if h<-.43 else 'ocean' if h<-.38 else 'jet'
        m=finish(first)
        last=first+1
        while last<112 and finish(last)==m: last+=1
        grid(m,[[fus(st,i) for i in range(first,last+1)] for st in stations[start:end+1]])
        first=last
for i in [8,28,48]:
    line('grey',[fus(st,i,1) for st in stations[10:16]],3.4)
for k in (10,15):
    line('grey',[fus(stations[k],i,1) for i in range(8,49)],3.)
for k in (3,5,8,16):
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
    label('navy',(-1030,s*188,65),'N738UA',23,s*X)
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

# Deck, glare shield, primary displays, navigation displays and controls.
box('grey',(1460,0,199),(184,226,14),5)
box('leather',(1550,0,189),(25,178,11),3)
line('grey',[(1550,0,189),(1596,0,130)],3.5)
box('panel',(1516,0,81),(54,226,79),7)
box('leather',(1514,0,126),(70,226,10),4)
box('grey',(1484,0,124),(9,185,10),1.2)
box('grey',(1421,0,53),(142,39,58),4)
box('black',(1410,0,152),(7,5,116),1.7)
for s in (-1,1):
    box('leather',(1357,55*s,92),(21,54,94),8)
    box('suede',(1392,55*s,57),(61,56,19),6)
    box('suede',(1353,55*s,143),(19,39,23),7)
    line('grey',[(1436,152*s,98),(1500,126*s,124),(1543,92*s,177),(1557,76*s,192)],4)
    line('leather',[(1436,152*s,95),(1500,126*s,119),(1553,81*s,116),(1600,0,111)],4)
    line('black',[(1543,92*s,177),(1557,76*s,192),(1557,0,193)],4)
    # Radio stack and mode controls.
    for j in range(6):
        y=(j*13+12)*s
        disc('black',(1478,y,124),X,2.7,4.2,20)
        disc('ivory',(1475,y,124),X,1.96,2.7,20)
        box('black',(1473.6,y,125),(.35,.34,1.4))
        label('white',(1479,y,128),['IAS','HDG','ALT','V/S','VOR','BARO'][j],1.45)
    for j in range(2):
        y=s*(38+28*j)
        box('black',(1485,y,101),(12,27.8,29.3),1.7)
        box('screen',(1478.8,y,101),(1,25.9,25.8),.4)
        for k in (-1,1):
            for l in (-1,1):
                disc('alloy',(1478.3,y+12.7*k,101+13.5*l),X,.41,.38,8)
        if j==1:
            # Printed attitude index and fixed aircraft symbol over the moving horizon.
            for k in (-1,1):
                box('amber',(1476,y+k*4,101),(.24,4,.34))
                box('amber',(1476,y+k*2.15,100.48),(.24,.34,1.2))
            box('amber',(1476,y,101),(.24,.5,.5))
            label('green',(1477,y,112),'SPD    FD    ALT',1.45)
            for k in (-1,1):
                box('grey',(1477,y+k*10.15,101),(.46,4.5,18.3))
                for tick in range(-4,5):
                    box('white',(1476.6,y+k*8.46,101+tick*2),(.15,.83,.12))
                box('black',(1476.45,y+k*10.2,101),(.16,5.25,2.7))
            label('cyan',(1477,y,90),'KT          FT',1.32)
        else:
            for r in (3.4,6.8,10.2):
                ring('grey',(1477.8,y,99),X,r,.089)
            for k in range(36):
                a=k*tau/36
                box('white',(1477.6,y+10.2*sin(a),99+10.2*cos(a)),(.14,.11,.73),0,(-a,0,0))
            line('green',[(1477,y-5,94),(1477,y-1,98),(1477,y+1,104),(1477,y+6,107)],.12)
            line('pink',[(1476.8,y,93),(1476.8,y,108)],.14)
            label('cyan',(1477.6,y,112),'EFHK     MAP',1.55)
            label('white',(1477,y,98),'A',2.4)
    # Side panels and annunciator caps.
    for col in range(3):
        for row in range(4):
            y=(85+col*6)*s
            z=94+row*6
            box('black',(1488,y,z),(4,5.4,5.4),.84)
            box('green' if col==1 else 'grey',(1485.91,y,z),(1,4,2.1),.34)
    for k in range(3):
        box('black',(1476,s*(12+6*k),115),(6,5.3,4),.65)
        box('amber' if k==1 else 'grey',(1472.95,s*(12+6*k),115),(.54,4.4,3),.2)
    line('leather',[(1452,s*61,37),(1456,s*61,100)],3)
    line('alloy',[(1416,6*s,82),(1412,6*s,103)],1.8)
    disc('ivory',(1412,s*6,103),Y,3.8,9)
    for j in range(5):
        box('black',(1388+j*4,12*s,82),(2.6,5,.9))
box('black',(1485,0,101),(12,33,30),1.6)
box('screen',(1478,0,101),(3,30,27),.8)
for y in (-7,7):
    for z in (96,107):
        ring('white',(1476,y,z),X,4,.14)
        for i in range(11):
            angle=(-125+25*i)*pi/180
            box('white',(1475.8,y+3.45*sin(angle),z+3.45*cos(angle)),(.12,.12,.59),0,(-angle,0,0))
        label('green',(1475,y,z-1.6),'N1' if z>100 else ('FLAP' if y<0 else 'GEAR'),1.4)
label('white',(1475,-5,90),'FUEL   KG',1.5)
for y,title in zip((-50,-28,-6,16),('IAS','HDG','ALT','V/S')):
    box('screen',(1477,y,135),(5,18,5),.7)
    label('white',(1473.8,y,139),title,1.7)
part('Needle')
line('green',[(0,0,0),(0,0,3.3)],.15)
disc('white',(0,0,0),X,.25,.25,12)
part('Horizon')
box('horizon',(0,0,4.35),(.18,15.2,8.7))
box('earth',(0,0,-4.35),(.18,15.2,8.7))
for i in range(-4,5):
    box('white',(-.25,0,i*1.72),(.14,14 if i==0 else 4.6 if i%2==0 else 2.4,.15))
part('Yoke')
line('leather',[(0,-14,5),(0,-14,-4),(0,-11,-7),(0,11,-7),(0,14,-4),(0,14,5)],1.55,14)
box('carbon',(0,0,-4),(6,11,10),1.8)
for k in (-1,1):
    box('leather',(0,k*14,4),(5.4,4.9,6.2),1.6)
    box('red',(-2.2,k*14,5),(2,2,2),.7)
label('silver',(-3.1,0,-3),'738',2.9)
export('Airliner')
