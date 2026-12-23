"""Generate the Skyline, its suspension-local wheel mesh and cabin instruments."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from model import *
paint['r34mirrorbase']=(.013,.014,.017,0,.46)

def profile(x,s):
    d=abs(abs(x)-133.25)
    arch=sqrt(max(0,37.5**2-d*d))
    end=max(0,abs(x)-208)/21
    w=86.4+3.1*max(0,1-(d/64)**2)-end**2*6
    top=86-max(0,x-45)*.073-3*end**2+max(0,-x-117)*.031
    base=14 if not arch else 33+arch
    return [(x,s*(w-1.6),base),(x,s*w,base+1.6),(x,s*(w+.15),base+(top-base)*.46),
            (x,s*w,top-5),(x,s*(w-.9),top-2),(x,s*(w-4),top),
            (x,s*(w-10),top+.6)]

stations=sorted(set([-229,229,-146,92]+list(range(-228,229,4))+
    [s*(133.25+37.5*cos(i*pi/40)) for i in range(41) for s in (-1,1)]))
for s in (-1,1):
    grid('blue',[profile(x,s) for x in stations],out=s*Y)
    for x in (-133.25,133.25):
        rim=[(x+37.7*cos(t*pi/48),s*(89.7-1.1*cos(t*pi/48)**2),33+37.7*sin(t*pi/48)) for t in range(49)]
        line('blue',rim,1.08)
        grid('rubber',[[V(p),V(p)-Y*s*27] for p in rim])
    box('blue',(0,86*s,16),(186,9,10),2)
    box('carbon',(0,87*s,11.4),(188,10,2.4),.7)
    line('navy',[(-92,s*87.7,23),(0,s*86.8,24),(90,s*87.7,23)],.48)
    for x in (-54,74):
        line('black',[(x,s*87,22),(x,s*86.9,66),(x-2,s*86,82),(x-4,s*78,86)],.32)
    box('navy',(-41,s*86.6,72),(17,1.5,4.2),.7)
    box('blue',(-41,s*87.6,72.7),(15,1.6,2.1),.7)
    # Rails, rubber seals and glass.
    a,b,c,d=V((-146,s*76,86)),V((92,s*76,86)),V((24,s*61,131)),V((-76,s*61,131))
    panel('tint',a,b,c,d,s*Y)
    panel('blue',a,(-103,s*76.5,86),(-58,s*62,132),d,s*Y)
    panel('black',(-57,s*76.6,86),(-50,s*76.6,86),(-43,s*61.7,131),(-51,s*61.7,131),s*Y)
    line('black',[a,b,c,d,a],1.85)
    line('blue',[b,c,d,a],2.65)
    line('leather',[b-s*Y*2,c-s*Y*2,d-s*Y*2],2.15)
    line('r34mirrorbase',[(61,s*77,86),(63,s*89,92)],1.9,12)
    box('blue',(63,s*94,95),(13,20,11),4.8)
    box('r34mirrorbase',(56.8,s*94,95),(1.2,17.1,8.8),.54)
    box('silver',(56.08,s*94,95),(.2,15.2,7.0),.09)
    box('amber',(88,s*88.9,61),(7,1.7,3),.8)
    # Twin tail lamps with concentric reflectors.
    for y,r in [(s*39,8.5),(s*64,10.6)]:
        disc('navy',(-229.6,y,67),X,r+1.5,4)
        disc('red',(-232,y,67),X,r,1)
        disc('black',(-232.6,y,67),X,r*.55,.6)
        ring('red',(-233,y,67),X,r*.81,1)
        ring('chrome',(-232.9,y,67),X,r*.53,.34)
        for i in range(20):
            a=i*tau/20
            disc('red',(-233.3,y+r*.71*cos(a),67+r*.71*sin(a)),X,.65,.6,8)
    box('blue',(-199,s*65,100),(15,4,28),1.8,(0,.24,0))
    box('blue',(-202,s*81,115),(33,3,11),1.4)
    box('red',(-229.6,s*66,29),(2,20,3.8),.9)
    # Projector housings, turn signals and lower brake cooling ducts.
    box('black',(228,s*54,61),(7,52,15),3)
    for y in (s*42,s*58):
        disc('chrome',(231,y,61),X,6.1,2.8)
        disc('glass',(232.6,y,61),X,4.8,1.6)
        ring('led',(233,y,61),X,4.6,.45)
    box('amber',(231,s*73,61),(2,7,10),.9)
    box('glass',(233.8,s*54,61),(1,50,14),.45)
    box('black',(229,s*62,32),(5,30,17),2.2)
    for h in range(26,41,4):
        box('rim',(231.8,s*62,h),(1,28,1))
    line('navy',[(92,57*s,84),(143,54*s,80.8),(202,45*s,76.4),(224,42*s,73.4)],.42)

# Crown the panels across the centre line.
for start,end in [(-229,-146),(92,229)]:
    rows=[]
    for i in range(26):
        x=start+(end-start)*i/25
        _,w,z=profile(x,1)[-1]
        rows.append([(x,w*j/14,z+1.8*(1-(j/14)**2)) for j in range(-14,15)])
    grid('blue',rows,out=Z)
grid('blue',[[(x,j*62/16,131.6+3.2*(1-(j/16)**2)+1.2*sin((x+76)*pi/100))
    for j in range(-16,17)] for x in range(-76,25,5)],out=Z)
for a,b in [(92,24),(-146,-76)]:
    rows=[]
    for i in range(13):
        t=i/12
        rows.append([(a+(b-a)*t+(1 if a>0 else -1)*4*(1-(j/12)**2)*sin(pi*t),
            j/12*(76-15*t),86+45*t+2.6*(1-(j/12)**2)) for j in range(-12,13)])
    grid('glass' if a>0 else 'tint',rows,out=Z)
    for edge in (rows[0],rows[-1]): line('black',edge,1.5)
box('rubber',(0,0,24),(418,114,19),5)
box('blue',(-222,0,50),(14,162,72),6.2)
box('blue',(218,0,46),(17,163,52),2.6)
box('blue',(220,0,43),(18,162,58),7.8)
box('blue',(-200,0,115),(29,162,4),1.9,(0,.07,0))
box('carbon',(-212,0,116),(7,159,2),.9)
box('navy',(-229.25,0,48),(2,151,1.3),.5)
box('navy',(-229.7,0,37),(3,62,18),1.4)
box('white',(-231.5,0,37),(1,49,11),.4)
box('ocean',(-232,22,37),(.4,4,10))
label('black',(-232.3,0,37),'HEL-034',10,Y)
label('silver',(-230.6,0,53),'S K Y L I N E',4,Y)
label('chrome',(-230.6,0,69),'GT',6,Y)
label('red',(-230.6,0,64),'R',8,Y)
box('carbon',(-219,0,15),(24,159,9),3.7)
for y in range(-38,49,14): box('rim',(-225,y,12),(18,1.6,9),.65)
lathe('chrome',(-229,-56,19),X,[(-9,6.2),(-9,7),(8,7)])
disc('black',(-236,-56,19),X,6.1,1)
for z,w,h in [(60,52,13),(33,78,23)]:
    box('black',(229,0,z),(5,w,h),2.3)
    for j in range(-int(w/2)+2,int(w/2),3): box('rim',(231.6,j,z),(1,.42,h-1))
    for j in range(-int(h/2)+2,int(h/2),3): box('alloy',(232,0,z+j),(1,w-2,.35))
box('carbon',(222,0,14),(22,168,4),1.7)
label('red',(233,0,60),'R',10,-Y)
for y in [-32,32]:
    line('rubber',[(92,y-24,88),(92,y,89),(92,y+24,88)],.63)

# Detailed cabin and independent steering, instrument and control pivots.
from skyline_cabin import build_cabin, build_steering
build_cabin()
box('r34plastic',(36,0,119),(4,21,6),1.6)
box('black',(33.9,0,119),(.25,19.7,5.3))
line('black',[(36,0,119),(38,0,130)],.8)
build_steering()
part('Wheel')
# Axial section with rounded shoulders, tread grooves and alloy lip.
profile=[(-12,22),(-12.4,27),(-12.2,30),(-11.5,31.8),(-10,32.6)]
for y in (-7,-2.5,2.5,7):
    profile.extend([(y-.64,32.66),(y-.5,31.9),(y+.5,31.9),(y+.64,32.66)])
lathe('rubber',(0,0,0),Y,profile+[(10,32.6),(11.5,31.8),(12.2,30),(12.4,27),(12,22)],88)
lathe('rim',(0,0,0),Y,[(-11,21),(-11,23),(12,23),(12.65,22.2),(12,20.8),(-11,21)],72)
ring('silver',(0,12.5,0),Y,22.45,.38)
disc('alloy',(0,7,0),Y,17.4,1.4)
disc('black',(0,8,0),Y,8,.5)
for i in range(60):
    a=tau*i/60
    for r in (13,15.3):
        disc('black',(r*cos(a),7.8,r*sin(a)),Y,.38,.16,7)
    for s in (-1,1):
        p=V((32.6*cos(a),s*9,32.6*sin(a)))
        box('black',p,(.18,5.6,.37),0,(.39*s,-a,0))
for i in range(6):
    a=tau*i/6
    box('rim',(13*cos(a),12,13*sin(a)),(18,3.8,4.5),1.45,(0,-a,0))
disc('rim',(0,12.5,0),Y,6.5,3.6)
disc('chrome',(0,14.4,0),Y,3,.6)
for i in range(5):
    disc('black',(4.7*cos(tau*i/5),14.6,4.7*sin(tau*i/5)),Y,.96,1.1,10)
export('Skyline')
