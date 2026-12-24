"""Reference-based R34 GT-R cabin (dimensions in game centimetres)."""
from model import *

paint.update({
    'trim:r34dash': (.065,.062,.060,0,.62),
    'trim:r34vinyl': (.031,.030,.029,0,.53),
    'trim:r34carpet': (.018,.017,.017,0,.94),
    'trim:r34headliner': (.15,.145,.135,0,.85),
    'r34plastic': (.018,.017,.016,0,.45),
    'r34button': (.039,.038,.036,0,.52),
    'r34alloy': (.32,.30,.27,.68,.39),
    'r34needle': (.8,.014,.008,.05,.35,.2),
    'tex:R34_CLUSTER': (1,1,1,0,.42,.14),
    'tex:R34_CLOTH': (1,1,1,0,.88,0),
    'tex:R34_STACK': (1,1,1,0,.55,.06),
    'scr:R34_MFD': (1,1,1,0,.12,1.3,0),
})

def slab(m,center,right,up,size,r):
    rgt,upp=V(right).normalized(),V(up).normalized()
    n=rgt.cross(upp)
    pts,faces=bevel(tuple(size),r)
    add(m,[V(center)+rgt*p.x+upp*p.y+n*p.z for p in pts],faces,bool(r))

def cloth_grid(rows, repeats=(1,1), out=None):
    cols=len(rows[0]); n=len(rows)
    faces=[(j*cols+i,j*cols+i+1,(j+1)*cols+i+1,(j+1)*cols+i)
           for j in range(n-1) for i in range(cols-1)]
    add('tex:R34_CLOTH',[p for row in rows for p in row],faces,True,out,
        [(i/(cols-1)*repeats[0],j/(n-1)*repeats[1]) for j in range(n) for i in range(cols)])

def build_side(s):
    # Sculpted door card with upholstered insert, recessed pull and pocket.
    box('trim:r34vinyl',(2,s*76,65),(151,7,41),3)
    box('trim:r34vinyl',(2,s*75,42),(151,7,25),2.7)
    line('trim:r34dash',[(-69,s*73,82),(-20,s*71,82),(35,s*71,81),(73,s*74,79)],2.3,14)
    rows=[]
    for j in range(13):
        t=j/12
        row=[]
        for i in range(25):
            u=i/24
            row.append((-62+112*u,s*(71.2-1.6*sin(pi*t)*sin(pi*u)),61+17*t+4*u))
        rows.append(row)
    cloth_grid(rows,(3,1),-s*Y)
    box('trim:r34vinyl',(-11,s*69,59),(98,10,5.4),2.3)
    box('r34plastic',(-2,s*66,60.9),(21,6,1.5),.6)
    box('black',(-2,s*66,61.7),(16,4,.32),.15)
    line('r34alloy',[(-9,s*65,62),(-2,s*65,62),(5,s*65,62)],.22)
    box('r34alloy',(51,s*70.5,73),(15,2.1,7),1.5)
    box('black',(51,s*69,73),(12,1.1,5),.95)
    line('r34alloy',[(46,s*68.2,72),(53,s*68.2,72),(55,s*68.1,75)],.8,12)
    box('black',(-24,s*71,43),(48,1.8,13),2.5)
    box('trim:r34vinyl',(-23,s*68,39),(52,5,7),2)
    disc('r34plastic',(60,s*70.1,43),Y,9.3,2,48)
    ring('trim:r34dash',(60,s*68.7,43),Y,8.9,.45,44)
    for x in range(-7,8,2):
        for z in range(-7,8,2):
            if x*x+z*z<57: disc('black',(60+x,s*68.9,43+z),Y,.45,.16,8)
    box('red',(-60,s*70,40),(7,1.6,3),.65)
    box('r34plastic',(35,s*66,61.8),(20,9,2),1)
    for x in (29,37,42):
        box('r34button',(x,s*66,63.2),(4.5,5,1.3),.45)
    if s>0:
        disc('r34button',(47,s*66,63),Z,2.1,1,22)
        box('r34alloy',(35,s*66,63.95),(2.4,.4,.15))
    # Cloth bucket seat with integral headrest and padded bolsters.
    cy=s*36
    box('r34plastic',(-20,cy,34),(59,48,8),3)
    for y in (cy-18,cy+18):
        box('r34alloy',(-20,y,29),(61,3,2),.4)
    box('trim:r34vinyl',(-19,cy,34.8),(59,45,6.8),3)
    rows=[]
    for j in range(23):
        x=-47+59*j/22
        rows.append([(x,cy+22*i/12,38.2+5.0*sin(pi*j/22)+5*(abs(i/12)**4)) for i in range(-12,13)])
    cloth_grid(rows,(2,2),Z)
    for edge in (rows[0],rows[-1]):
        grid('trim:r34vinyl',[[V(p),V((p[0],p[1],36.8))] for p in edge],out=X if edge is rows[-1] else -X)
    for side in (-1,1):
        line('trim:r34vinyl',[(-44,cy+side*22,40),(-29,cy+side*23,44),(-2,cy+side*22,43),(9,cy+side*19,40)],4,14)
        line('red',[(-43,cy+side*20,42),(-21,cy+side*19,44),(8,cy+side*17,41)],.105,5)
    box('trim:r34vinyl',(-44,cy,74),(12,45,65),5,(0,-.17,0))
    rows=[]
    for j in range(31):
        t=j/30; z=47+65*t
        width=19+6*sin(pi*t)-6*max(0,(t-.73)/.27)
        rows.append([(-38-12*t+4*(abs(i/12)**3),cy+width*i/12,z) for i in range(-12,13)])
    cloth_grid(rows,(2,3),X)
    for side in (-1,1):
        line('trim:r34vinyl',[(-38,cy+side*18,48),(-35,cy+side*22,68),(-39,cy+side*22,85),(-48,cy+side*15,108)],3.8,14)
        line('red',[(-34,cy+side*18,49),(-31,cy+side*20,70),(-36,cy+side*20,85),(-45,cy+side*14,107)],.12,6)
        box('r34alloy',(-47,cy+side*10,95),(2.1,8,3.8),.9)
        box('black',(-45.8,cy+side*10,95),(.6,6.1,2.3),.6)
    disc('r34plastic',(-42,s*(36+24),42),Y,4.1,2,32)
    box('red',(-20,s*13,45),(4,3.4,4),.6)
    line('trim:r34carpet',[(-61,s*72,111),(-56,s*69,67),(-29,s*65,37)],1.35)
    box('r34alloy',(-47,s*69,74),(4.8,2,7),.7)
    # Footwell mat and sill.
    box('trim:r34carpet',(25,cy,32),(59,45,1.5),.6)
    line('trim:r34vinyl',[(-4,cy-22,33),(51,cy-22,33),(51,cy+22,33),(-4,cy+22,33)],.55)
    box('r34alloy',(-1,s*77,30),(103,6,1.6),.5)
    line('trim:r34headliner',[(83,s*73,90),(24,s*59,130),(-76,s*59,130),(-143,s*70,98)],2.1,12)

def vent(y,z,w,h):
    box('r34plastic',(45,y,z),(4,w,h),1.1)
    box('black',(42.7,y,z),(1,w-1.6,h-1.5),.6)
    for i in range(5):
        box('r34button',(42,y,z+(i-2)*(h-2)/5),(1,w-2,.43),.12)
    box('r34alloy',(41.5,y,z),(1,3.1,.95),.25)

def build_dashboard():
    # Curved full-width dash pad, shaped over instrument binnacle.
    for left,right in ((-75,-17),(17,75)):
        rows=[]
        for i in range(21):
            y=left+(right-left)*i/20
            crest=1.5*(1-(abs(y)/75)**2)
            rows.append([(49,y,64),(48,y,75+crest),(48,y,82+crest),(54,y,88+crest),(65,y,91+crest),(89,y,88)])
        grid('trim:r34dash',rows,out=Z)
    for y in (-46,46):
        box('trim:r34vinyl',(57,y,61),(24,57,20),4)
    # Continuous top of the dash behind the MFD, visible through the windshield.
    grid('trim:r34dash',[[(50,y,88),(61,y,91),(76,y,91),(89,y,88)] for y in range(-19,20,2)],out=Z)
    for y in (-17.0,17.0):
        line('trim:r34dash',[(49,y,48),(43,y,66),(43,y,80),(44,y,91)],2.5,12)
    box('trim:r34dash',(48,-40,72),(8,60,20),3.7)
    line('r34plastic',[(43,-66,66),(43,-14,66)],.28)
    box('r34plastic',(42.6,-40,68),(1,10,2.5),.6)
    label('r34button',(46,-40,84),'SRS AIRBAG',1.25)
    # Brushed instrument face and binnacle hood. The silver plate sits behind red needles.
    box('r34plastic',(49,34,86),(20,47,19),6)
    # A shaped face and a shallow hood with a thin edge blend into the dash pad.
    contour=[(10,80),(10,87),(15,91),(22,96),(46,96),(53,91),(58,87),(58,80)]
    points=[(37.65,y,z) for y,z in contour]
    add('tex:R34_CLUSTER',points,[tuple(range(len(points)))],out=-X,
        uvs=[((y-10)/48,(97-z)/20) for y,z in contour])
    hood=[(37.8,34+25*cos(i*pi/40),82+16*sin(i*pi/40)) for i in range(41)]
    line('r34plastic',hood,.72,12)
    rows=[]
    for p in hood:
        rows.append([V(p),V((40.5,p[1],p[2]+.65)),V((47,p[1],p[2]+1.1)),
                     V((55,p[1],p[2]-max(0,p[2]-91)*.75))])
    grid('trim:r34dash',rows,out=Z)
    for y,z,r in [(15,85,4.25),(27,88.3,7.15),(42,88.3,7.15),(53.5,85,4.25)]:
        ring('r34plastic',(37.4,y,z),X,r,.42,64)
        disc('r34plastic',(36.95,y,z),X,.7,.65,24)
    # Odometer window occupies bottom of speedometer.
    box('r34plastic',(37.05,42,83.5),(.7,8.8,2.45),.4)
    box('r34alloy',(36.62,42,83.5),(.12,7.8,1.65),.23)
    # Needle geometry is pivot-local and used for all four dials.
    for name,length in [('Tach',6.3),('Speed',6.3),('Fuel',3.65),('Coolant',3.65),('Oil',1.8)]:
        part(name)
        line('r34needle',[(0,0,-1.05),(0,0,length*.75),(0,0,length)],.13,8)
        disc('r34plastic',(0,0,0),X,.64,.65,24)
        part('Body')
    # MFD sits in a hood above air outlets, with factory-style screen surround.
    box('trim:r34dash',(50,-2,90),(19,29,15),5.4)
    line('trim:r34vinyl',[(37.1,-15,85),(37.1,-15,95),(37.1,-12,98),(37.1,10,98),(37.1,13,95),(37.1,13,85)],.85,12)
    box('r34plastic',(39,-2,91),(4,26,14),1.7)
    texplane('scr:R34_MFD',(36.85,-3.3,91),Y,Z,19.5,10.8,out=-X)
    ring('r34alloy',(36.7,9,91),X,1.67,.37,32)
    disc('r34button',(36.5,9,91),X,1.3,.7,24)
    for i,title in enumerate(('DISP','RETURN','MENU','MODE')):
        y=-11.1+i*5.2
        box('r34button',(36.9,y,84.6),(1,4.6,1.5),.35)
        label('white',(36.32,y,84.6),title,.7)
    for y in (-63,63): vent(y,76,9,15)
    vent(-8,77.5,12,8);vent(5,77.5,12,8)
    box('r34button',(42,13.3,77.5),(1.2,4,6.8),.7)
    label('red',(41.32,13.3,77.6),'!',1.7)
    # Radio, climate controls and bezel slope into the centre console.
    stack_up=V((.15,0,.989)).normalized()
    stack_n=-Y.cross(stack_up)
    c=V((40,0,60))
    slab('r34alloy',c-stack_n*1.1,Y,stack_up,(30,28,2.6),1.2)
    texplane('tex:R34_STACK',c+stack_n*.23,Y,stack_up,27.2,25.9,out=stack_n)
    for z in (5,2,-4,-7):
        for y in (-9,-4,1,6):
            slab('r34button',c+Y*y+stack_up*z+stack_n*.4,Y,stack_up,(4,1.35,.8),.24)
    for z in (4,-5):
        disc('r34alloy',c+stack_up*z+Y*10+stack_n*.7,stack_n,1.5,1.1,28)
    box('r34plastic',(12,0,49),(67,26,13),4)
    box('r34alloy',(15,0,56),(28,22,2.3),1.3)
    box('black',(15,0,57.4),(15,13,1.4),2)
    # Leather gaiter and pivot-local gear lever.
    lathe('trim:r34vinyl',(15,0,57),Z,[(0,6.2),(1,5.6),(2.5,4.1),(3.8,4.5),(6,2.5)],40)
    part('GearLever')
    line('r34alloy',[(0,0,0),(-2,0,8)],.95,12)
    lathe('trim:r34vinyl',(-2,0,8),Z,[(-1,1.6),(0,2.2),(2.1,2.4),(3.5,1.9),(4.1,.2)],32)
    disc('r34alloy',(-2,0,11.8),Z,1.6,.6,28)
    label('black',(-2,0,12.14),'1 3 5',.62,Y,X)
    label('black',(-2.8,0,12.14),'2 4 6',.62,Y,X)
    part('Body')
    box('trim:r34vinyl',(-25,0,57),(32,22,6),2.4)
    line('red',[(-38,10,59),(-25,10,59),(-11,10,59)],.14)
    part('Handbrake')
    line('trim:r34vinyl',[(0,0,0),(15,0,1.5)],1.55,14)
    line('red',[(2,-.8,1.5),(11,-.8,2.2)],.11)
    disc('r34alloy',(15.8,0,1.5),X,.69,1.3,16)
    part('Body')
    box('r34plastic',(37,34,72),(22,13,8),3)
    for side in (-1,1):
        line('r34plastic',[(33,34,79),(25,34+side*17,82)],1,10)
        box('r34button',(24,34+side*16,82),(5,4,2.4),.65)
        label('white',(21.2,34+side*16,82),'AUTO' if side<0 else 'OFF',.7)
    for y,w,h in ((22,5,11),(34,5,11),(46,4,14)):
        box('r34alloy',(48,y,43),(2.3,w,h),.65,(0,-.22,0))
        for z in range(40,47,2): box('black',(46.4,y,z),(.6,w-1,.38),.1)

def build_cabin():
    for s in (-1,1): build_side(s)
    box('trim:r34carpet',(0,0,30),(174,151,3),1)
    box('trim:r34vinyl',(-87,0,53),(10,143,45),4)
    box('trim:r34vinyl',(-110,0,40),(49,140,13),5)
    for s in (-1,1):
        texplane('tex:R34_CLOTH',(-110,s*33,47.0),Y,X,59,42,out=Z)
        texplane('tex:R34_CLOTH',(-81.7,s*33,56),Y,Z,59,32,out=X)
    from skyline_body import roof
    roof('trim:r34headliner',-1.6)
    box('trim:r34headliner',(18,0,128),(13,15,2.5),1)
    box('ivory',(18,0,126.6),(8,10,.5),.45)
    for s in (-1,1):
        box('trim:r34headliner',(19,s*32,127.8),(15,43,2.4),1.1,(0,-.12,0))
    build_dashboard()

def build_steering():
    part('Steering')
    ring('trim:r34vinyl',(0,0,0),X,16.2,1.65,96)
    for a in (0,pi,-pi/2):
        direction=Y*cos(a)+Z*sin(a)
        box('trim:r34vinyl',direction*10,(4.5,13,6),2.2,(a,0,0))
    rings=[]
    for x,scale in ((-.4,1.0),(-2.2,.96),(-4.1,.81),(-4.55,.65),(-4.65,.18)):
        row=[]
        for i in range(49):
            a=tau*i/48
            radius=1-.17*max(0,-sin(a))
            row.append((x,8.7*scale*radius*cos(a),7.3*scale*sin(a)))
        rings.append(row)
    grid('trim:r34vinyl',rings,out=-X)
    disc('trim:r34vinyl',(-4.66,0,0),X,1.6,.15,24)
    disc('r34alloy',(-4.7,0,1.3),X,3.2,.6,48)
    disc('r34plastic',(-5.1,0,1.3),X,2.7,.45,40)
    label('white',(-5.35,0,2.0),'GT',1.7)
    label('r34needle',(-5.36,0,.15),'R',2.45)
    label('r34button',(-4.3,0,-4.25),'SRS',1.2)
    for i in range(128):
        a=i*tau/128
        if abs(sin(a))<.16 or sin(a)<-.965:continue
        box('r34needle',(-1.3,15.0*cos(a),15.0*sin(a)),(.17,.43,.13),.04,(a+.6,0,0))
    part('Body')
