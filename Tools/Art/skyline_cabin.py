"""Reference-based R34 GT-R cabin (dimensions in game centimetres)."""
from model import *
from skyline_body import rounded

paint.update({
    'trim:r34dash': (.0165,.0165,.017,0,.68),
    'trim:r34vinyl': (.0135,.0135,.0138,0,.60),
    'trim:r34carpet': (.018,.017,.017,0,.94),
    'trim:r34mat': (.0085,.0085,.0088,0,.97),
    'trim:r34headliner': (.058,.056,.053,0,.9),
    'trim:r34plastic': (.0125,.0125,.0127,0,.54),
    'trim:r34suede': (.036,.0365,.0395,0,.95),
    'r34button': (.039,.038,.036,0,.52),
    'r34alloy': (.32,.30,.27,.68,.39),
    'r34needle': (.8,.014,.008,.05,.35,.2),
    'r34stitch': (.55,.012,.008,0,.6),
    'r34piping': (.17,.012,.012,0,.75),
    'r34satin': (.21,.205,.195,.72,.40),
    'r34pedal': (.13,.125,.12,.8,.48),
    'r34key': (.62,.62,.60,.9,.28),
    'r34lcd': (.27,.31,.20,0,.55,.10),
    'tex:R34_CLUSTER': (1,1,1,0,.42,.14),
    'tex:R34_CLOTH': (.62,.63,.66,0,.92,0),
    'tex:R34_STACK': (1,1,1,0,.55,.06),
    'scr:R34_MFD': (1,1,1,0,.12,1.3,0),
})
# The dyes lean cool, because the sun turns anything warmer tan where it falls on the trim.
for name in [n for n in paint if n.startswith('trim:r34')]+['tex:R34_CLOTH']:
    r,g,b,*rest=paint[name]
    paint[name]=(r*.93,g,b*1.09,*rest)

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

def profile(t,points):
    for (a,y),(b,z) in zip(points,points[1:]):
        if t<=b:
            k=max(0,(t-a)/(b-a))
            return y+(z-y)*k*k*(3-2*k)
    return points[-1][1]

def webbing(path,width=4.8):
    """Flat seat belt along a path, with faint woven edges."""
    pts=[V(p) for p in path]
    across=[]
    for i,p in enumerate(pts):
        along=(pts[min(i+1,len(pts)-1)]-pts[max(i-1,0)]).normalized()
        side=Y-along*along.y
        across.append(side.normalized()*width*.5)
    grid('black',[[p-a,p+a] for p,a in zip(pts,across)],smooth=False)
    for k in (-.72,.72):
        line('trim:r34plastic',[p+a*k+X*.08 for p,a in zip(pts,across)],.09,6)

def tongue(p):
    box('r34alloy',V(p)+X*.45,(.5,3.6,4.6),.22)
    box('black',V(p)+X*.75,(.15,2,1.5),.05)

def curve_through(points,steps_=8):
    """Closed Catmull-Rom outline through the given points."""
    out=[]; n=len(points)
    for i in range(n):
        p0,p1,p2,p3=(points[(i+o)%n] for o in (-1,0,1,2))
        for j in range(steps_):
            t=j/steps_
            out.append(tuple(.5*(2*p1[k]+(p2[k]-p0[k])*t+(2*p0[k]-5*p1[k]+4*p2[k]-p3[k])*t*t
                                 +(3*p1[k]-p0[k]-3*p2[k]+p3[k])*t*t*t) for k in (0,1)))
    return out

def upholster(rows,insert,out,repeats):
    """Split one seat surface into its smooth centre panel and dotted bolsters."""
    n=len(rows[0])
    faces={True:[],False:[]}
    for j in range(len(rows)-1):
        for i in range(n-1):
            faces[bool(insert(j/(len(rows)-1),(i+.5)/(n-1)*2-1))].append((j*n+i,j*n+i+1,(j+1)*n+i+1,(j+1)*n+i))
    # Shared corners, so that the foam is shaded as one soft shape.
    points=[p for row in rows for p in row]
    uvs=[(i/(n-1)*repeats[0],j/(len(rows)-1)*repeats[1]) for j in range(len(rows)) for i in range(n)]
    for plain,some in faces.items():
        used=sorted({k for f in some for k in f}); place={k:i for i,k in enumerate(used)}
        if some: add('trim:r34suede' if plain else 'tex:R34_CLOTH',[points[k] for k in used],[tuple(place[k] for k in f) for f in some],True,out,
                     None if plain else [uvs[k] for k in used])

def build_seat(cy):
    """GT-R bucket: winged backrest with belt openings and a bolstered base."""
    cols=[-1+i/20 for i in range(41)]
    def width(t):
        return profile(t,[(0,21),(.25,21.5),(.52,25.5),(.66,24),(.79,14.5),(.91,14),(1,10)])
    def wing(t,u):
        depth=profile(t,[(0,8),(.45,9.5),(.64,7),(.8,3),(1,1.5)])
        k=min(1,max(0,(abs(u)-.52)/.34))
        return depth*k*k*(3-2*k)-2.2*max(0,(abs(u)-.88)/.12)**2
    def back(t,u,offset=0):
        return V((-38.5-13*t+wing(t,u)+offset,cy+width(t)*u,45+68*t-2.5*max(0,(t-.92)/.08)*u*u))
    ts=[j/56 for j in range(57)]
    front=[[back(t,u) for u in cols] for t in ts]
    upholster(front,lambda t,u:abs(u)<.5 and t<.63,X,(3,5))
    rear=[[V((-49-12.5*t+.55*wing(t,u),cy+width(t)*u*.93,45+67*t-2.5*max(0,(t-.92)/.08)*u*u)) for u in cols] for t in ts]
    grid('trim:r34vinyl',rear,out=-X)
    for edge in (0,-1):
        grid('trim:r34suede',[[a[edge],(a[edge]+b[edge])*.5+Y*(1.1 if edge else -1.1),b[edge]] for a,b in zip(front,rear)],out=Y if edge else -Y)
    grid('trim:r34suede',[front[-1],[(a+b)*.5+Z*1.3 for a,b in zip(front[-1],rear[-1])],rear[-1]],out=Z)
    for u in (-.82,.82):
        line('r34piping',[back(t,u,.18) for t in ts[2:-4]],.14,6)
    for u in (-.5,.5):
        line('trim:r34vinyl',[back(t,u,.02) for t in ts[2:37]],.16,6)
    for t in (.14,.27,.40,.52,.63):
        line('trim:r34vinyl',[back(t,u,.02) for u in cols if abs(u)<=.5],.13,6)
    # Harness openings: flush ovals with a satin surround.
    for u in (-.42,.42):
        def lie(dy,dz,lift):
            t=.73+dz/68
            return back(t,u+dy/width(t),lift)
        rim=rounded(0,0,8.4,4,1.9);hole=rounded(0,0,6,1.9,.9)
        outer=[lie(y,z,.3) for y,z in rim];inner=[lie(y,z,.55) for y,z in hole]
        grid('r34satin',[outer,inner],True,out=X)
        add('black',[lie(y,z,.45) for y,z in hole],[tuple(range(len(hole)))],out=X)
    def base(j,u):
        x=-42+54*j
        k=min(1,max(0,(abs(u)-.55)/.33))
        side=profile(j,[(0,6.5),(.55,5.5),(.9,2.2),(1,.8)])*k*k*(3-2*k)
        z=40.6+side+1.8*sin(pi*min(1,max(0,(j-.55)/.45)))-3.2*max(0,(j-.9)/.1)**2-1.8*max(0,(abs(u)-.9)/.1)**2
        return V((x,cy+23.5*u,z))
    seat=[[base(j/36,u) for u in cols] for j in range(37)]
    upholster(seat,lambda j,u:abs(u)<.52 and j<.62,Z,(3,4))
    for edge in (0,-1):
        grid('trim:r34suede',[[row[edge],V((row[edge].x,row[edge].y,35))] for row in seat],out=Y if edge else -Y)
    for row,out in ((seat[0],-X),(seat[-1],X)):
        grid('trim:r34suede',[row,[V((p.x,p.y,35)) for p in row]],out=out)
    for u in (-.84,.84):
        line('r34piping',[base(j/36,u)+Z*.18 for j in range(2,35)],.14,6)
    for u in (-.52,.52):
        line('trim:r34vinyl',[base(j/36,u)+Z*.02 for j in range(1,23)],.16,6)
    line('trim:r34vinyl',[base(.62,u)+Z*.02 for u in cols if abs(u)<=.52],.16,6)

def build_door(s):
    """Door card moulded after the factory trim; the driver and passenger cards differ."""
    driver=s>0
    def at(x,z,d):
        # d is how far the trim stands in from the door skin.
        return V((x,s*(79-d),z))
    def span(x,a,b,soft):
        # 1 inside [a,b], easing to 0 over soft centimetres outside it.
        k=min(1,max(0,min(x-a+soft,b+soft-x)/soft))
        return k*k*(3-2*k)
    def curve(x,points):
        return profile((x+73)/149,[((a+73)/149,v) for a,v in points])
    def top(x): return curve(x,[(-73,90),(30,89.5),(60,87),(76,84)])
    def low(x): return curve(x,[(-73,63),(-68,60.5),(-64,59.5),(-36,60),(-10,61.5),(22,62),(53,62),(58,64),(76,64)])
    def high(x): return curve(x,[(-73,63),(-70,69),(-66,74),(-60,75.6),(-36,74.8),(-10,73.2),(22,70.8),(45,67.5),(53,66),(57,64.05),(76,64)])
    pad_end=30 if driver else 22
    def section(x):
        """(z,depth) control points from the sill up, grouped into bands of one finish."""
        pocket=span(x,11,48,3)
        pad=span(x,-64,pad_end,5)
        ledge=span(x,pad_end,61,4)*(1-pad)
        arm=max(pad,ledge*(.82 if driver else .45))
        seam=low(x)
        bottom=[(29,3),(31,5.6),(34,6.4),(40.5,6.2),(42,6.1-5*pocket),(47,6-4.8*pocket),
                (52.5,5.8-4.4*pocket),(54,5.6+.9*pocket*(1-arm))]
        rest=[(54,5.6+.9*pocket*(1-arm)),(54.8,5.6+4.4*arm),(56.2,5.6+6.2*pad+4*ledge*driver),
              # Always below the seam with the insert, or the top of the armrest folds back under itself.
              (min(59.2,seam-2.1),5.6+6.6*arm),(min(61.2,seam-.7),5.6+5.8*arm),(min(61.8,seam-.2),5.4+2.6*arm),(seam,5.3)]
        h=high(x);t=top(x)
        upper=[(h,5.4),(h+.5,6.6),(h+2,7.6),(max(h+3,80.5),9),(max(h+3.6,t-4.5),9.6),(t-1.8,8.2),(t-.4,4),(t,1.5)]
        return bottom,rest,upper
    def depth(x,z):
        pts=[p for band in section(x) for p in band]
        for (z0,d0),(z1,d1) in zip(pts,pts[1:]):
            if z0<=z<=z1 and z1>z0: return d0+(d1-d0)*(z-z0)/(z1-z0)
        return 6
    def on(x,z,lift=0): return at(x,z,depth(x,z)+lift)
    xs=sorted(set([-73+149*i/170 for i in range(171)]))
    columns=[section(x) for x in xs]
    for band in range(3):
        grid('trim:r34vinyl',[[at(x,z,d) for z,d in column[band]] for x,column in zip(xs,columns)],out=-s*Y)
    # The woven insert, slightly crowned inside its moulding.
    weave=[[at(x,low(x)+(high(x)-low(x))*j/10,5.3+.9*sin(pi*j/10)) for x in xs if -73<x<57] for j in range(11)]
    cloth_grid(weave,(9,.8),-s*Y)
    for edge in (low,high):
        line('trim:r34plastic',[at(x,edge(x),5.45) for x in xs if -72<x<57],.2,6)
    for edge in (xs[0],xs[-1]):
        ring_=[at(edge,29,0)]+[at(edge,z,d) for band in section(edge) for z,d in band]+[at(edge,top(edge),0)]
        add('trim:r34vinyl',ring_,[tuple(range(len(ring_)))],out=(1 if edge>0 else -1)*X)
    def plate(finish,outline,lift):
        add(finish,[on(x,z,lift) for x,z in outline],[tuple(range(len(outline)))],out=-s*Y)
    # Release handle: a bezel standing proud, its dark cup and the lever with its lock tab.
    bx,bz=36,74.6
    bezel=rounded(bx,bz,18,7.8,2.6);cup=rounded(bx,bz,14.6,5.4,1.8)
    n=len(bezel)
    outer=[at(x,z,depth(x,z)+.1) for x,z in bezel]
    lip=[at(bx+(x-bx)*.93,bz+(z-bz)*.9,depth(bx,bz)+1.7) for x,z in bezel]
    inner=[at(x,z,depth(bx,bz)+1.3) for x,z in cup]
    floor=[at(x,z,depth(x,z)+.25) for x,z in cup]
    grid('trim:r34plastic',[outer,lip],True,out=-s*Y)
    if len(cup)==n:
        grid('trim:r34plastic',[lip,inner],True,out=-s*Y)
    grid('black',[inner,floor],True)
    add('black',floor,[tuple(range(len(floor)))],out=-s*Y)
    base=depth(bx,bz)
    line('r34button',[at(bx-6,bz-.9,base+.6),at(bx-3.5,bz-1.1,base+1.55),at(bx+3,bz-1.1,base+1.55),at(bx+5.6,bz-.6,base+.7)],.85,14)
    box('r34button',at(bx+4.6,bz+1.25,base+.9),(3.2,1.1,2),.5)
    # Grip slot moulded into the top of the armrest.
    d=5.6+5.2
    box('trim:r34plastic',at(7,61.45,d),(16,2.6,.55),.25)
    box('black',at(7,61.75,d),(13.6,1.35,.3),.12)
    if driver:
        # Switch pack on the front ledge: mirror pad, fold and lock buttons, two window rockers.
        d=10.2
        box('trim:r34plastic',at(44,62.1,d-1.1),(27,6.4,1.1),.5)
        box('r34button',at(53,62.9,d-.9),(5.4,4.6,.7),.3)
        disc('black',at(53,63.45,d-.9),Z,1.55,.6,28)
        box('r34button',at(53,63.9,d-.9),(1.9,.55,.35),.12)
        box('r34button',at(53,63.9,d-.9),(.55,1.9,.35),.12)
        for y_,caption in ((d+.4,'\u25c0\u25b6'),(d-2.2,'LOCK')):
            box('r34button',at(47,62.95,y_),(2.8,2,.8),.35)
            label('white',at(47,63.42,y_),caption,.48,Y,X)
        for x,caption in ((40.5,'AUTO'),(35,'')):
            box('black',at(x,62.7,d-.9),(4.8,4.6,.45),.18)
            box('r34button',at(x,63.15,d-.9),(3.9,3.6,.9),.45,(0,-.09,0))
            box('r34alloy',at(x+1.75,63.45,d-.9),(.35,3,.45),.15)
            if caption: label('white',at(x-.4,63.68,d-.9),caption,.8,Y,X)
    else:
        # Curved pull handle running from the release bezel down into the armrest.
        path=[(44.5,79,.3),(44,75.5,2),(41.5,70,3.2),(36,64.5,2.9),(29,61,1.8),(21,59.5,.2)]
        rows=[]
        for i,(x,z,out_) in enumerate(path):
            a=path[max(i-1,0)];b=path[min(i+1,len(path)-1)]
            dx,dz=b[0]-a[0],b[1]-a[1]
            length=sqrt(dx*dx+dz*dz)
            ax,az=-dz/length,dx/length
            def point(k,lift): return at(x+ax*k,z+az*k,depth(x+ax*k,z+az*k)+lift)
            rise=max(.15,out_)
            rows.append([point(-3.3,-.2),point(-2.6,rise*.6),point(-1.5,rise),point(1.5,rise),point(2.6,rise*.6),point(3.3,-.2)])
        grid('trim:r34vinyl',rows,out=-s*Y)
        for row in (rows[0],rows[-1]):
            add('trim:r34vinyl',row,[tuple(range(len(row)))],out=-s*Y)
        box('trim:r34plastic',at(33,61.9,9),(7.5,5,1),.45)
        box('r34button',at(33,62.7,9),(3.6,2.7,.9),.4,(0,-.09,0))
    # Map pocket lip.
    line('trim:r34vinyl',[on(x,54,.25) for x in (9,14,30,44,50)],.55,10)
    # Round screw cap ahead of the insert.
    disc('trim:r34plastic',on(64,66.5,.2),Y,1.35,.5,28)
    # Speaker grille in the front lower corner.
    speaker=[(52,36),(68,36),(73.5,40),(74,49),(71,52.5),(55,52.5),(51,49),(50.5,40)]
    plate('trim:r34plastic',speaker,.18)
    line('trim:r34plastic',[on(x,z,.3) for x,z in speaker+speaker[:1]],.5,8)
    for i in range(34):
        for j in range(26):
            x=51.2+i*.68+(j%2)*.34;z=36.8+j*.6
            if x<73.2 and z<52 and abs(x-62.2)/11.4+abs(z-44.3)/14<1.28:
                disc('black',on(x,z,.24),Y,.21,.08,6)
    # Red courtesy reflector low at the rear.
    box('trim:r34plastic',on(-41.5,37.2,.25),(12,.9,5.8),1.3)
    box('red',on(-41.5,37.2,.75),(10.4,.7,4.4),1.1)

def build_side(s):
    build_door(s)
    # Cloth bucket seat with integral headrest and padded bolsters.
    cy=s*36
    box('trim:r34plastic',(-20,cy,34),(59,48,8),3)
    for y in (cy-18,cy+18):
        box('r34alloy',(-20,y,29),(61,3,2),.4)
    build_seat(cy)
    shield=[(-49,35),(-48,44),(-43,48.5),(-37,47),(-31,41),(-14,38),(6,37),(9,34),(7,29.5),(-44,29.5)]
    faces=[[V((x,s*(36+y),z)) for x,z in shield] for y in (22.6,25.2)]
    add('trim:r34plastic',faces[1],[tuple(range(len(shield)))],out=s*Y)
    grid('trim:r34plastic',faces,True)
    disc('trim:r34plastic',(-41.5,s*(36+26.4),40),Y,3.3,2.6,32)
    ring('r34button',(-41.5,s*(36+27.8),40),Y,2.3,.2,32)
    box('black',(-22,s*(36+25.4),34.6),(11,.5,3.4),.2)
    box('r34button',(-22,s*(36+26.3),34.6),(8,1.6,1.6),.6)
    box('red',(-20,s*13,45),(4,3.4,4),.6)
    webbing([(-61,s*71.5,111),(-58.5,s*70,89),(-56,s*68.5,67),(-43,s*66.5,52),(-29,s*65,37)])
    tongue((-56.4,s*68.4,70))
    box('r34alloy',(-47,s*69,74),(4.8,2,7),.7)
    # Footwell mat and sill.
    # The pile is woven into raised diamonds, all of one piece with the mat.
    def pile(x,y):
        edge=min(1,(x+4.4)/1.2,(54.4-x)/1.2,(22.4-abs(y-cy))/1.2)
        return 32.75+.34*max(0,cos(pi*(x+y)/3.4)*cos(pi*(x-y)/3.4))**.7*max(0,edge)
    grid('trim:r34mat',[[V((x,y,pile(x,y))) for y in [cy-22.4+44.8*j/104 for j in range(105)]]
                        for x in [-4.4+58.8*i/136 for i in range(137)]],out=Z)
    box('r34alloy',(2,cy+s*13,32.9),(4.2,9,.9),.12)
    label('black',(2.9,cy+s*13,33.4),'GT',2.0,Y,X)
    label('red',(.9,cy+s*13,33.4),'R',2.4,Y,X)
    border=[(x,y,32.6) for x,y in rounded(25,cy,59,45,3)]
    line('trim:r34vinyl',border+border[:1],.6,10)
    box('r34alloy',(-1,s*77,30),(103,6,1.6),.5)

def vent(y,z,w,h):
    box('trim:r34plastic',(45,y,z),(4,w,h),1.1)
    bezel=rounded(y,z,w+1.6,h+1.6,2.4)
    line('trim:r34dash',[(43.4,a,b) for a,b in bezel+bezel[:1]],.85,10)
    box('black',(42.7,y,z),(1,w-1.6,h-1.5),.6)
    for i in range(5):
        box('r34button',(42,y,z+(i-2)*(h-2)/5),(1,w-2,.43),.12)
    box('r34alloy',(41.5,y,z),(1,3.1,.95),.25)

def build_passenger_dash():
    """Rounded passenger moulding with its airbag lid and glovebox."""
    section=[(60,49),(52,51),(49.5,58),(48.5,63.5),(46.5,65),(43.5,68.5),(42.8,74),(43.6,80),(46.5,84.5),(51,88),(58,90.3),(72,91),(89,88)]
    ys=[-75+58*i/40 for i in range(41)]
    def swell(y):
        return 1.4*sin(pi*(y+75)/58)
    grid('trim:r34dash',[[V((x-swell(y)*(1 if 60<z<90 else 0),y,z)) for y in ys] for x,z in section],out=-X+Z)
    def on(y,z,lift=.12):
        for (x0,z0),(x1,z1) in zip(section,section[1:]):
            if z0<=z<=z1 and z1>z0:
                return V((x0+(x1-x0)*(z-z0)/(z1-z0)-swell(y)-lift,y,z+lift*.4))
        return V((72,y,z))
    def seam(shape,lift,width):
        # Short steps, so that a long edge follows the bulge instead of cutting through it.
        points=[]
        for (y0,z0),(y1,z1) in zip(shape,shape[1:]+shape[:1]):
            n=max(1,int(sqrt((y1-y0)**2+(z1-z0)**2)/1.5))
            points+=[on(y0+(y1-y0)*k/n,z0+(z1-z0)*k/n,lift) for k in range(n)]
        line('trim:r34plastic',points+points[:1],width,6)
    seam(rounded(-40,85.6,34,8.4,2.4),.05,.16)
    # Lettering moulded into the lid: every corner lies on its surface.
    pts,faces=fine_letters('SRS AIRBAG',.5)
    add('r34button',[on(-32+1.05*v.x,82.6+1.05*v.y,.035) for v in pts],faces,out=-X+Z*.4)
    seam(rounded(-41,57,40,11,3),.08,.2)
    box('trim:r34plastic',on(-38,60.5,.7),(1.4,9,2.4),.6)
    for i in range(7):
        y=-67+i*1.5
        line('r34button',[on(y,88.2,.25),on(y+1.6,89.8,.25)],.22,6)
    outline_=rounded(-62.5,89,12.5,3.2,1)
    line('trim:r34plastic',[on(y,z,.3) for y,z in outline_+outline_[:1]],.35,8)

def build_console():
    """Tapered tunnel console with the flat satin shift surround."""
    stations=[(-42,12.5,54),(-10,12.8,54.6),(0,13,55.8),(32,13,55.8),(46,13,55)]
    rows=[]
    for x,w,top in stations:
        rows.append([V((x,y,z)) for y,z in ((-w-4,32),(-w-2,45),(-w,top-2),(-w+1.6,top),(w-1.6,top),(w,top-2),(w+2,45),(w+4,32))])
    grid('trim:r34plastic',rows,out=Z,smooth=False)
    for row,out in ((rows[0],-X),(rows[-1],X)):
        add('trim:r34plastic',row,[tuple(range(len(row)))],out=out)
    # Satin plate: a continuous frame around the gaiter opening.
    outer=rounded(15.25,0,31.5,22,3.2)
    inner=rounded(15,0,18.4,14,2.6)
    top=[V((x,y,56.9)) for x,y in outer];hole=[V((x,y,56.9)) for x,y in inner]
    for i in range(len(top)):
        j=(i+1)%len(top)
        add('r34satin',[top[i],top[j],hole[j],hole[i]],[(0,1,2,3)],out=Z)
        add('r34satin',[top[i],top[j],top[j]-Z*1.2,top[i]-Z*1.2],[(0,1,2,3)],out=(top[i]+top[j])*.5-V((15,0,56.9)))
    box('black',(15,0,56),(18,14,.6),.2)
    line('trim:r34plastic',hole+hole[:1],.35,8)
    # Rubber-lined tray ahead of the armrest.
    box('r34button',(-5,0,54.9),(8,17,.6),.25)
    box('black',(-5,0,55.25),(6,14.5,.2),.08)

def build_armrest():
    xs=[-40,-38.5,-35,-20,-13,-10.5,-9.5]
    heights=[57,59.4,60.4,60.2,59.4,58,56]
    widths=[8.5,10,10.8,10.8,10.2,9.2,8]
    rows=[]
    for x,z,w in zip(xs,heights,widths):
        rows.append([V((x,y*w,zz)) for y,zz in ((-1,53),(-1.02,z-2.2),(-.9,z-.6),(-.65,z),(0,z+.25),
                                               (.65,z),(.9,z-.6),(1.02,z-2.2),(1,53))])
    grid('trim:r34vinyl',rows,out=Z)
    for row,out in ((rows[0],-X),(rows[-1],X)):
        add('trim:r34vinyl',row,[tuple(range(len(row)))],out=out)
    for column in (2,6):
        line('r34piping',[row[column]+Z*.1 for row in rows],.13,6)

def hood(arch,lip,inside,back,thick,crown):
    """Padded cowl around an instrument opening.

    The skin starts at the instrument face, turns over a soft lip towards the driver and
    sweeps forward until it dips under the dash top. arch holds y and z; lip gives x."""
    cy=sum(p.y for p in arch)/len(arch)
    low=min(p.z for p in arch);high=max(p.z for p in arch)
    rows=[]
    for p in arch:
        k=((p.z-low)/(high-low))
        out=V((0,(p.y-cy)/(max(q.y for q in arch)-cy)*(1-k*.6),.15+k)).normalized()
        x=lip(k)
        row=[V((inside,p.y,p.z))-out*.5]
        row+=[V((x+(inside-x)*(1-t),p.y,p.z)) for t in (.3,.6,.85)]
        # Half round lip.
        for i in range(9):
            a=pi*i/8
            row.append(V((x-thick*sin(a),p.y,p.z))+out*thick*(1-cos(a)))
        top=row[-1]
        # The crown runs under the dash top; the flanks stop just inside its face.
        w=min(1,k*1.5)**1.5
        end=V((50+(back-50)*w,p.y+out.y*(1.5+1.5*w),p.z*(1-w)+90.2*w))
        for i in range(1,17):
            t=i/16
            q=top.lerp(end,t)
            q.z+=crown*sin(pi*t)*w
            row.append(q)
        rows.append(row)
    grid('trim:r34dash',rows,out=Z)

# Cluster: the plate, its four dials and the pivots shared with SkylineBody.cpp.
CLUSTER_X=42.6
DIALS=((17.65,84.2,3.35),(27.9,89,6.3),(43.1,89,6.3),(53.35,84.2,3.35))

def build_binnacle():
    """Deep cowl over a dark back plate, with the brushed face standing proud of it."""
    def rim(a,w=22,h=19.4):
        c,q=cos(a),sin(a)
        return V((0,35.5-w*(1 if c>0 else -1)*abs(c)**.72,80+h*abs(q)**.72))
    arch=[rim(pi*i/96) for i in range(97)]
    hood(arch,lambda k:41.2-8.2*min(1,k*1.6)**.8,CLUSTER_X+.9,74,.85,2.2)
    back=[V((CLUSTER_X+.5,p.y,p.z)) for p in arch]
    add('trim:r34plastic',back,[tuple(range(len(back)))],out=-X)
    # Sill below the face, curving down to the knee panel.
    grid('trim:r34dash',[[V((x,y,z)) for y in [13+45*i/20 for i in range(21)]] for x,z in
        ((CLUSTER_X+.6,80.6),(41.4,80.3),(39.6,79.8),(38.9,78.8),(39.6,77.4),(43,75),(49,71),(49,60))],out=Z-X)
    from r34_cluster import plate
    outline=plate()
    points=[V((CLUSTER_X,y,z)) for y,z in outline]
    add('tex:R34_CLUSTER',points,[tuple(range(len(points)))],out=-X,uvs=[((y-13)/45,(100-z)/21) for y,z in outline])
    grid('r34alloy',[points,[p+X*.6 for p in points]],True)
    for y,z,r in DIALS:
        # A fine dark bezel, and the hub cap in front of the needle.
        lathe('trim:r34plastic',(CLUSTER_X,y,z),-X,[(-.05,r+.16),(.16,r+.1),(.2,r),(.03,r-.1)],96)
        hub=.8 if r>5 else .52
        lathe('trim:r34plastic',(CLUSTER_X,y,z),-X,[(0,hub*.7),(.62,hub*.7),(.66,hub),(.95,hub*.93),(1.02,hub*.7),(1.04,.01)],40)
    # Trip reset stalk.
    lathe('trim:r34plastic',(CLUSTER_X,49.4,82.6),V((-1,0,.05)),[(0,.3),(2.2,.3),(2.25,.42),(3.4,.42),(3.5,.3),(3.52,.01)],20)
    # Trip display in its shield at the bottom of the speedometer.
    box('r34lcd',(CLUSTER_X-.06,43.1,84.75),(.1,6.1,1.5),.04)
    # Needles are pivot-local. Tapered blades with a short tail behind the cap.
    for name,length,start,wide in [('Tach',5.25,-1.45,.13),('Speed',5.25,-1.45,.13),('Fuel',2.6,-.95,.09),('Coolant',2.6,-.95,.09),('Oil',2.55,.55,.08)]:
        part(name)
        tip=wide*.38
        blade=[(start,wide),(0,wide),(length-.12,tip),(length,tip*.3)]
        face=[(-.1,w,z) for z,w in blade]+[(-.1,-w,z) for z,w in reversed(blade)]
        base=[(.1,y*1.3,z) for _,y,z in face]
        add('r34needle',face,[tuple(range(len(face)))],out=-X)
        grid('r34needle',[face,base],True,smooth=False)
        part('Body')

def build_dashboard():
    # Curved full-width dash pad, shaped over instrument binnacle.
    for left,right in ((17,75),):
        rows=[]
        for i in range(21):
            y=left+(right-left)*i/20
            crest=1.5*(1-(abs(y)/75)**2)
            rows.append([(49,y,64),(48,y,75+crest),(48,y,82+crest),(54,y,88+crest),(65,y,91+crest),(89,y,88)])
        grid('trim:r34dash',rows,out=Z)
    box('trim:r34vinyl',(57,46,61),(24,57,20),4)
    build_passenger_dash()
    # Continuous top of the dash behind the MFD, visible through the windshield.
    grid('trim:r34dash',[[(50,y,88),(61,y,91),(76,y,91),(89,y,88)] for y in range(-19,20,2)],out=Z)
    # Flat centre surround whose cheeks turn back into the dash on each side.
    box('trim:r34plastic',(45.5,-.9,71),(5,30,44),1.6)
    for side in (-1,1):
        rows=[]
        for j in range(21):
            z=49+45*j/20
            lean=2.2*max(0,(z-78)/16)
            cheek=((42.5,13.4),(40.6,14.4),(41.2,16),(45,17.2),(52,18)) if side<0 else ((42.5,12.4),(40.6,13),(41,14),(44,14.7),(52,15))
            rows.append([V((x+lean,side*y,z)) for x,y in cheek])
        grid('trim:r34dash',rows,out=side*Y)
    build_binnacle()
    # MFD sits in a hood above air outlets, with factory-style screen surround.
    def pod(a):
        # Rounded trapezoid, open at the bottom.
        c,q=cos(a),sin(a)
        z=83+16.2*abs(q)**.42
        return V((0,-1.6-(15.6-1.5*(z-83)/16)*(1 if c>0 else -1)*abs(c)**.42,z))
    hood([pod(pi*i/72) for i in range(73)],lambda k:36.2-1.2*k,39.5,70,.95,1.1)
    box('trim:r34plastic',(39,-2,91),(4,26,14),1.7)
    texplane('scr:R34_MFD',(36.85,-3.3,91),Y,Z,19.5,10.8,out=-X)
    ring('r34alloy',(36.7,9,91),X,1.67,.37,32)
    disc('r34button',(36.5,9,91),X,1.3,.7,24)
    for i,title in enumerate(('DISP','RETURN','MENU','MODE')):
        y=-11.1+i*5.2
        box('r34button',(36.9,y,84.6),(1,4.6,1.5),.35)
        label('white',(36.32,y,84.6),title,.7)
    vent(63,76,9,15);vent(-61.5,75,11,17)
    vent(-8,77.5,12,8);vent(5,77.5,12,8)
    box('r34button',(42,13.3,77.5),(1.2,4,6.8),.7)
    box('trim:r34plastic',(41.35,13.3,77.5),(.5,2.7,2.7),1.2)
    triangle=[(41.02,13.3,78.3),(41.02,14.05,77.05),(41.02,12.55,77.05),(41.02,13.3,78.3)]
    line('r34needle',triangle,.13,6)
    for z in (75.0,80.1):
        for y in (12.2,13.3,14.4):
            disc('black',(41.35,y,z),X,.2,.12,10)
    # Multifunction display extras: TV button and the legends by the dial.
    disc('r34button',(36.6,7.9,94.4),X,.55,.6,20)
    label('white',(36.25,7.9,94.4),'TV',.42)
    label('white',(36.7,10.3,94.3),'PUSH',.5)
    label('white',(36.7,10.3,93.5),'ENTER/RESET',.42)
    label('white',(36.7,9,96.4),'REV.',.5)
    # Ignition barrel right of the column, with its key and ring.
    disc('trim:r34plastic',(31,43,72.5),X,2.1,3,32)
    ring('r34alloy',(29.4,43,72.5),X,1.15,.22,32)
    box('r34key',(28.4,43,72.5),(2,.28,.9),.1)
    box('trim:r34plastic',(27,43,72.3),(1.2,1.1,2.6),.5)
    ring('r34key',(26.6,43,69.9),X,1.05,.09,32)
    # Switch bank under the right-hand vent: headlamp leveller and blanking plates.
    box('trim:r34plastic',(43,61,66.5),(3,19,4.6),1)
    for y in (54.6,59.2):
        box('r34button',(41.3,y,66.5),(.6,3.9,2.6),.25)
    disc('r34button',(40.9,67,66.5),X,1.35,.9,28)
    box('white',(40.4,67,67.3),(.05,.14,.7))
    for i,title in enumerate('0123'):
        label('white',(41.45,64.3+i*.0,68.1-i*1.05),title,.55)
    # Climate panel, tape radio and CD player in the satin surround.
    stack_up=V((.12,0,.993)).normalized()
    stack_n=-Y.cross(stack_up)
    c=V((40,0,65.6))
    slab('trim:r34plastic',c-stack_n*1.3,Y,stack_up,(26,18.8,2.6),1.1)
    texplane('tex:R34_STACK',c+stack_n*.12,Y,stack_up,24,18,out=stack_n)
    for y,z,r in ((9.3,4.9,1.65),(8.9,-1.1,1.0)):
        p=c+Y*y+stack_up*z
        disc('r34button',p+stack_n*.35,stack_n,r*1.18,.5,36)
        disc('r34alloy',p+stack_n*.95,stack_n,r,1.2,36)
        box('black',p+stack_n*1.6+stack_up*r*.55,(.1,.22,r*.7))
    # Lower satin panel: cigarette lighter and the ashtray lid.
    box('r34satin',(35.5,0,56.2),(9.5,23,1.5),.7)
    ring('r34satin',(35.5,-7,57.0),Z,2.45,.42,40)
    disc('black',(35.5,-7,57.05),Z,2.1,.2,40)
    disc('trim:r34plastic',(35.5,-7,57.6),Z,1.3,1.1,32)
    ring('r34alloy',(35.5,-7,58.15),Z,.95,.12,32)
    lid=rounded(35.3,3.4,7.4,12.8,.9)
    line('black',[(x,y,57.0) for x,y in lid+lid[:1]],.16,6)
    box('r34satin',(35.3,3.4,57.3),(6.9,12.3,.8),.35)
    box('r34satin',(32.5,3.4,57.95),(1,11.4,.7),.3)
    box('black',(33.25,3.4,57.72),(.3,10.8,.06))
    build_console()
    part('GearLever')
    line('r34alloy',[(0,0,0),(-2,0,8)],.85,12)
    boot=[(-5.2,6.4),(-4.2,5.9),(-2.8,4.4),(-1.2,3.9),(.6,3.2),(2.4,2.6),(4.2,1.9),(6.2,1.45)]
    rows=[[V((-.25*max(0,z)+r*cos(i*tau/40)*(1+.05*sin(i*tau/8+z)),r*sin(i*tau/40)*(1+.05*sin(i*tau/8+z)),z))
           for i in range(40)] for z,r in boot]
    grid('trim:r34vinyl',rows,True)
    for i in range(4):
        a=i*tau/4+tau/8
        line('trim:r34plastic',[V((-.25*max(0,z)+(r+.08)*cos(a),(r+.08)*sin(a),z)) for z,r in boot],.11,6)
    disc('black',(-3.9,0,-1.2),(-1,0,.35),.55,.45,16)
    lathe('trim:r34vinyl',(-1.5,0,6),Z,[(-.2,1.2),(0,1.55),(.9,1.55),(1.1,1.1)],28)
    centre=V((-2,0,10.6))
    lower=[(-3.4,1.25),(-2.6,1.45),(-1.4,1.78),(0,2.12),(1.2,2.3)]
    seam_,reach,girth=1.2,2.6,2.3
    def radius(h):
        if h>seam_: return girth*sqrt(max(0,1-((h-seam_)/reach)**2))
        return profile((h+3.4)/4.6,[((a+3.4)/4.6,r) for a,r in lower])
    def crown(x,y): return seam_+reach*sqrt(max(0,1-(x*x+y*y)/girth**2))
    heights=[-3.4+4.6*j/18 for j in range(19)]+[seam_+reach*sin(j*pi/36) for j in range(1,18)]+[seam_+reach-.0005]
    grid('trim:r34vinyl',[[centre+V((radius(h)*cos(i*tau/48),radius(h)*sin(i*tau/48),h)) for i in range(48)]
                          for h in heights],True)
    # The satin strip wraps over the top at a constant width, lying flush on the leather.
    def strap(s,y,lift):
        """s runs up the front, over the crown and down the back, 0 at the very top."""
        a=abs(s);side=1 if s>0 else -1
        if a<1.75:
            q=V((s,y,crown(s,y)))
            n=V((s/girth**2,y/girth**2,(q.z-seam_)/reach**2)).normalized()
        else:
            h=crown(1.75,0)-(a-1.75)
            r=radius(h)
            x=side*sqrt(max(0,r*r-y*y))
            q=V((x,y,h)); n=V((x,y,.25)).normalized()
        return centre+q+n*lift
    ss=[-6.9+13.8*i/92 for i in range(93)]
    def half(s): return .98-.16*max(0,(abs(s)-3)/3.9)
    band=[[strap(s,w*half(s),.05 if abs(w)<.99 else -.05) for w in (-1,-.96,-.7,-.35,0,.35,.7,.96,1)] for s in ss]
    grid('r34alloy',band,out=None)
    def print_on(text,h,s0,y0):
        # Engraved legend: every point of the lettering sits on the strip.
        pts,faces=fine_letters(text,.25)
        add('black',[strap(s0+v.y*h,y0+v.x*h,.065) for v in pts],faces,out=Z-X*.4)
    # Shift pattern on the crown, tilted towards the driver.
    mid=-.55
    for y,mark in zip((-.52,-.13,.26),'135'): print_on(mark,.42,mid+.72,y)
    for y,mark in zip((-.52,-.13,.26,.65),'246R'): print_on(mark,.42,mid-.72,y)
    def rule(a,b,w=.035):
        rows=[]
        for i in range(9):
            s_,y=a[0]+(b[0]-a[0])*i/8,a[1]+(b[1]-a[1])*i/8
            across=(0,w) if a[1]==b[1] else (w,0)
            rows.append([strap(s_-across[0],y-across[1],.065),strap(s_+across[0],y+across[1],.065)])
        grid('black',rows,out=Z-X*.4)
    for y in (-.52,-.13,.26): rule((mid-.36,y),(mid+.36,y))
    rule((mid,-.52),(mid,.65));rule((mid-.36,.65),(mid,.65))
    print_on('GT-R',.55,-4.6,0)
    part('Body')
    build_armrest()
    lathe('trim:r34vinyl',(-12,9,54),V((.75,0,.65)),[(-4,3.0),(-2,3.4),(1,2.4),(4,1.75),(5,1.6)],28)
    part('Handbrake')
    # Leather boot gathered at the grip, then the stitched handle and release.
    boot=[(-1.5,4.3,-1.4),(1.5,3.7,-.3),(4.5,2.5,.45),(7,1.7,.7)]
    rows=[[V((x,r*cos(i*tau/32)*(1+.07*sin(i*tau*5/32+x)),z+r*.8*sin(i*tau/32))) for i in range(32)] for x,r,z in boot]
    grid('trim:r34vinyl',rows,True)
    ring('trim:r34plastic',(7,0,.7),X,1.7,.25,32)
    lathe('trim:r34vinyl',(7,0,.7),V((1,0,.1)),[(0,1.3),(1,1.55),(7,1.45),(9.5,1.62),(10.2,1.3),(10.3,.1)],32)
    for i in range(12):
        x=8+i*.68
        for side in (-1,1):
            box('r34piping',(x,side*.3,.1*(x-7)+2.22),(.11,.62,.08),.02,(0,0,side*.75))
    disc('r34alloy',(17.6,0,1.76),V((1,0,.1)),.72,1.1,24)
    part('Body')
    box('trim:r34plastic',(37,34,72),(22,13,8),3)
    shroud=[(20,3.6,3.4,77),(21,5.6,5.0,76.8),(25,7.4,6.2,76),(31,8,6.4,74.4),(40,7.6,6,72.5)]
    rows=[]
    for x,ry,rz,z in shroud:
        ring_=[]
        for i in range(40):
            c,q=cos(i*tau/40),sin(i*tau/40)
            # Squared-off oval, as the two moulded halves are.
            ring_.append(V((x,34+ry*abs(c)**.7*(1 if c>0 else -1),z+rz*abs(q)**.7*(1 if q>0 else -1))))
        rows.append(ring_)
    grid('trim:r34plastic',rows,True)
    add('trim:r34plastic',rows[0],[tuple(range(40))],out=-X)
    line('black',[(x,34+ry+.05,z) for x,ry,rz,z in shroud[1:]],.12,6)
    for side,title,mode in ((-1,'WIPER','MIST  OFF  INT  LO  HI'),(1,'LIGHT','OFF  \u2600  AUTO')):
        start=V((25,34+side*6.5,78));end=V((23,34+side*15,80.4))
        axis=(end-start).normalized()
        lathe('trim:r34plastic',start,axis,[(0,1.7),(2,1.15),((end-start).length,1.25)],24)
        lathe('r34button',end,axis,[(0,1.25),(.5,1.75),(5.6,1.62),(6.1,1.2),(6.15,.02)],32)
        for d in (1.0,4.4):
            ring('black',end+axis*d,axis,1.72,.07,32)
        label('white',end+axis*2.7+V((-1.76,0,.2)),title,.48)
        label('white',end+axis*2.7+V((-1.6,0,-.65)),mode,.24)
    build_pedals()

def build_pedals():
    for name,w,h in (('PedalClutch',6.4,6.6),('PedalBrake',7.6,6.6),('PedalThrottle',4.6,11.5)):
        part(name)
        line('trim:r34plastic',[(0,0,0),(-2.5,0,-7),(-7.2,0,-16)],.85,10)
        tilt=(0,-.42,0)
        box('r34pedal',(-8,0,-17),(1.1,w,h),.45,tilt)
        normal=V((-cos(.42),0,-sin(.42)));up=V((-sin(.42),0,cos(.42)))
        rows=int(h/2.1);cols=int(w/1.9)
        for i in range(rows):
            for j in range(cols):
                p=V((-8,0,-17))+normal*.68+up*((i-(rows-1)/2)*1.9)+Y*((j-(cols-1)/2)*1.7)
                box('black',p,(.3,1.15,1.15),.12,tilt)
    part('Body')

def build_rear_seat():
    """Factory two-place bench: scooped seats beside a raised centre section."""
    cols=[-1+i/30 for i in range(61)]
    def hump(y,low,high,height):
        k=min(1,max(0,(high-abs(y))/(high-low))); return height*k*k*(3-2*k)
    def side(y,low,high,height):
        k=min(1,max(0,(abs(y)-low)/(high-low))); return height*k*k*(3-2*k)
    def width(t):
        return profile(t,[(0,44),(.45,45),(.7,57),(1,55)])
    def back(t,u,lift=0):
        y=width(t)*u
        pad=2.6*profile(t,[(0,0),(.68,0),(.80,1),(1,1)])*hump(abs(y)-22,8,14,1)
        return V((-110-19*t+hump(y,6,13,3.2)+side(y,34,42,4)+pad+lift,y,45+48*t))
    def base(j,u,lift=0):
        y=44*u
        z=41.5+hump(y,7,14,4.5)+side(y,33,42,4.5)+2.2*sin(pi*min(1,max(0,(j-.45)/.55)))-3.5*max(0,(j-.88)/.12)**2
        return V((-111+37*j,y,z+lift))
    ts=[j/48 for j in range(49)]
    rows=[[back(t,u) for u in cols] for t in ts]
    upholster(rows,lambda t,u:.25<abs(u)<.74,X,(6,3))
    seat=[[base(j/24,u) for u in cols] for j in range(25)]
    upholster(seat,lambda j,u:.25<abs(u)<.74 and j<.7,Z,(6,2.5))
    grid('trim:r34suede',[seat[-1],[V((v.x,v.y,31)) for v in seat[-1]]],out=X)
    # Parcel shelf from door to door, turned up under the rear window.
    grid('trim:r34headliner',[[V((x,y,z)) for y in [-74+148*i/24 for i in range(25)]] for x,z in ((-126,92.4),(-138,93.2),(-149,94),(-152.5,95.4),(-154,97.6))],out=Z)
    grid('trim:r34vinyl',[rows[-1],[V((-132,v.y,92.6)) for v in rows[-1]]],out=Z)
    for edge in (0,-1):
        grid('trim:r34vinyl',[[row[edge],V((-135,row[edge].y,row[edge].z))] for row in rows],out=Y if edge else -Y)
        grid('trim:r34vinyl',[[row[edge],V((row[edge].x,row[edge].y,31))] for row in seat],out=Y if edge else -Y)
    for sign in (-1,1):
        for t in (.12,.25,.38,.52,.68):
            line('trim:r34vinyl',[back(t,sign*(.267+.466*i/12),.02) for i in range(13)],.14,6)
        for j in (.18,.36,.54,.7):
            line('trim:r34vinyl',[base(j,sign*(.267+.466*i/12),.02) for i in range(13)],.14,6)
        line('r34piping',[back(t,sign*9.5/width(t),.15) for t in ts],.13,6)
        line('r34piping',[base(j/24,sign*9.5/44,.15) for j in range(25)],.13,6)
        # Outer belts with their tongues, and the buckle stalks beside the hump.
        belt=[]
        for i in range(13):
            t=1-.9*i/12
            y=sign*(47-8*i/12)
            p=back(t,y/width(t))
            belt.append(V((p.x+.9,y,p.z)))
        webbing(belt)
        tongue(belt[6])
        box('trim:r34plastic',belt[0]+X*.6,(2,6,2.6),.8)
        box('black',(-101,sign*12,46),(5,3.6,4),.7)
        box('red',(-101,sign*12,48.2),(2.6,2.4,.8),.3)

def build_rear_trim():
    """Quarter trim beside the rear seat, with its upholstered insert."""
    for s in (-1,1):
        def top(x):return interp_z(x,[(-150,93),(-100,93),(-70,90)])
        def interp_z(x,points):return profile((x+150)/80,[((a+150)/80,b) for a,b in points])
        xs=[-150+80*i/20 for i in range(21)]
        grid('trim:r34vinyl',[[V((x,s*y,z)) for x in xs] for y,z in ((60,48),(65,62),(67,78),(68,88))]
             +[[V((x,s*69,top(x))) for x in xs],[V((x,s*75,top(x)+.5)) for x in xs]],out=-s*Y)
        insert=curve_through([(-131,70),(-124,81),(-108,85),(-93,83),(-87,77),(-94,69),(-112,66),(-124,66)])
        add('tex:R34_CLOTH',[(x,s*65.4,z) for x,z in insert],[tuple(range(len(insert)))],out=-s*Y,
            uvs=[((x+131)/15,(z-66)/15) for x,z in insert])
        line('trim:r34vinyl',[(x,s*65.6,z) for x,z in insert+insert[:1]],0.55,10)

def build_cabin():
    for s in (-1,1): build_side(s)
    box('trim:r34carpet',(0,0,30),(174,151,3),1)
    build_rear_seat()
    build_rear_trim()
    from skyline_body import roof,rise,window_lines,HEAD
    # Pillars and roof sides are lined, with the padding a little inside the steel.
    for s in (-1,1):
        front_top,rear_top,outside=window_lines(s)
        rail=rear_top+[front_top[0]]+front_top[1:]
        grid('trim:r34headliner',[[a+Y*s*.25,a-Y*s*.9,a.lerp(b,.3)-Y*s*2.5-Z*.3,a.lerp(b,.75)-Y*s*2.3-Z*1.2,b-Y*s*1.4-Z*1.9] for a,b in zip(rail,outside)],out=-s*Y)
    roof('trim:r34headliner',-1.6)
    def ceiling(x,y):
        t=(x+83)/110
        return HEAD+4.1+rise(t)-4.1*(y/(60+2.6*sin(pi*t)))**2-1.6
    for side in (-1,1):
        outline_=rounded(17.5,side*29,14,38,4.5)
        low=[V((x,y,ceiling(x,y)-1.5)) for x,y in outline_]
        high=[V((x,y,ceiling(x,y)+.1)) for x,y in outline_]
        add('trim:r34headliner',low,[tuple(range(len(low)))],out=-Z)
        grid('trim:r34headliner',[low,high],True)
        line('trim:r34plastic',low+low[:1],.22,6)
        line('trim:r34plastic',[(24.5,side*y,ceiling(24.5,y)-1.6) for y in (11,45)],.5,8)
        box('trim:r34plastic',(24.5,side*47.5,ceiling(24.5,47.5)-1),(3,3.6,1.8),.6)
    box('trim:r34plastic',(17,0,ceiling(17,0)-.8),(11,13,1.8),.8)
    box('ivory',(17,0,ceiling(17,0)-1.8),(6.5,8.5,.5),.22)
    build_dashboard()

def wheel_pad(outline,front,back,swell=.9):
    """Extruded soft pad facing the driver; outline is (y,z) in the wheel plane."""
    def spline(p0,p1,p2,p3,t):
        return tuple(.5*(2*p1[k]+(p2[k]-p0[k])*t+(2*p0[k]-5*p1[k]+4*p2[k]-p3[k])*t*t
                         +(3*p1[k]-p0[k]-3*p2[k]+p3[k])*t*t*t) for k in (0,1))
    count=len(outline)
    outline=[spline(*(outline[(i+o)%count] for o in (-1,0,1,2)),j/5) for i in range(count) for j in range(5)]
    cy=sum(p[0] for p in outline)/len(outline);cz=sum(p[1] for p in outline)/len(outline)
    def ring_(x,k):
        return [V((x,cy+(y-cy)*k,cz+(z-cz)*k)) for y,z in outline]
    rows=[ring_(back,.88),ring_((back+front)/2,1.0),ring_(front+.5,.97),ring_(front,swell)]
    n=len(outline)
    for a,b in zip(rows,rows[1:]):
        for i in range(n):
            j=(i+1)%n
            mid=(a[i]+a[j])*.5-V((a[i].x,cy,cz))
            add('trim:r34vinyl',[a[i],a[j],b[j],b[i]],[(0,1,2,3)],True,mid-X*.3)
    add('trim:r34vinyl',rows[-1],[tuple(range(n))],out=-X)

def build_steering():
    part('Steering')
    ring('trim:r34vinyl',(0,0,0),X,16.2,1.6,128)
    # Moulded thumb rests in the upper quarters.
    for centre in (.42,pi-.42):
        arc=[V((0,16.05*cos(a),16.05*sin(a))) for a in [centre-.3+.6*i/16 for i in range(17)]]
        for i,p in enumerate(arc[:-1]):
            line('trim:r34vinyl',[p,arc[i+1]],1.55+.38*sin(pi*(i+.5)/16),16)
    for s_ in (-1,1):
        wheel_pad([(s_*y,z) for y,z in [(6.5,3.4),(10,2.3),(15.4,1.7),(15.4,-3.2),(11,-3.9),(6.5,-5.6)]],-2.0,1.0)
    wheel_pad([(-5.4,-5.5),(5.4,-5.5),(3.5,-9.5),(3.3,-15.6),(-3.3,-15.6),(-3.5,-9.5)],-2.0,.8)
    wheel_pad([(-8.6,4.6),(-5,7.0),(0,7.6),(5,7.0),(8.6,4.6),(8.2,-.8),(6,-5.4),(3.2,-7.2),(-3.2,-7.2),(-6,-5.4),(-8.2,-.8)],
              -4.3,-.4,.86)
    disc('r34alloy',(-4.6,0,.6),X,3.45,.55,64)
    disc('trim:r34plastic',(-5.0,0,.6),X,2.75,.45,56)
    for i in range(8):
        a=i*tau/8+.39
        disc('black',(-4.92,3.1*cos(a),.6+3.1*sin(a)),X,.14,.12,10)
    label('white',(-5.3,0,1.45),'GT',1.55)
    label('r34needle',(-5.31,0,-.45),'R',2.35)
    label('r34button',(-2.04,0,-10.3),'SRS',1.15)
    label('r34button',(-2.04,0,-11.7),'AIRBAG',.75)
    # Red stitching along the inner seam of the leather rim.
    for i in range(190):
        a=i*tau/190
        y,z=cos(a),sin(a)
        if (abs(y)>.9 and -.22<z<.14) or (z<-.96):continue
        box('r34stitch',(-.75,14.62*y,14.62*z),(.08,.34,.07),.02,(a+.9,0,0))
    part('Body')
