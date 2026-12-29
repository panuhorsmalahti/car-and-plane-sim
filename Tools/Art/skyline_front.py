"""BNR34 front end. One skin wraps the nose from wheel arch to wheel arch, and the
bumper, grille mask, lamps, wing tips and bonnet edge are all cut from it.

u runs around the plan curve in cm from the centreline, z is height."""
from model import *
from bisect import bisect_right
from math import exp
from mathutils.geometry import delaunay_2d_cdt
from skyline_body import P,K,curve,steps,rounded,flank,belt,inside,RADIUS,AXLE

ARCH=133.25+RADIUS          # front edge of the wheel opening
FRONT=221.           # foremost point of the bumper; the lip reaches 222
SEAM=57.3            # bumper to wing joint

def smooth(x,a,b):
    t=max(0.,min(1.,(x-a)/(b-a)))
    return t*t*(3-2*t)

def make_plan():
    # Setback from the foremost point against half width.
    points=[(3.6,-42),(.9,-20),(0,0),(.9,20),(3.6,42),(7.4,57),(13.2,69),(20.3,77.2),(29,82.7),(39,86.1),(FRONT-ARCH,88.2),(62,88.6)]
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

def along(y):
    """Distance around the nose at which the plan reaches this half width."""
    for i,(a,b) in enumerate(zip(PLAN,PLAN[1:])):
        if b.y>=y: return LENGTH[i]+(LENGTH[i+1]-LENGTH[i])*(y-a.y)/(b.y-a.y)
    return END

def skin(u,z,off=0.):
    s=-1 if u<0 else 1
    w=min(abs(u),END)
    i=min(max(0,bisect_right(LENGTH,w)-1),len(PLAN)-2)
    t=(w-LENGTH[i])/(LENGTH[i+1]-LENGTH[i])
    p=PLAN[i].lerp(PLAN[i+1],t)
    d=(PLAN[i+1]-PLAN[i]).normalized()
    # Meet the wing panel exactly where the wheel arch starts.
    width=1+(flank(ARCH,max(25,min(z,belt(ARCH))))/88.2-1)*smooth(w,.5*END,END)
    x,y=FRONT-p.x,p.y*width
    # Carry the flare over the wheel on into the nose before the plan takes over.
    k=1-smooth(x,ARCH,ARCH+17)
    if k: y+=(flank(x,max(25,min(z,belt(x))))-y)*k
    return V((x+d.y*off,s*min(89.25,y+d.x*off),z))

U1=along(43.5)       # lamp inner edge
U2=along(74.3)       # bonnet corner above the lamp
U3=along(80.8)       # lamp outer edge

def lamp_top(u): return curve(abs(u),[(U1,68.7),(U1+9,70.4),(U1+22,72.6),(U2,74.0),(U3,74.2)])
def lamp_bottom(u): return 57.9+.7*smooth(abs(u),U1,U3)

def bumper_top(u): return lamp_bottom(u)-.45+(SEAM-lamp_bottom(u)+.45)*smooth(abs(u),U3-8,U3-1.5)

def lens_off(u,z):
    """The lens rakes back with height and comes flush with the wing at its outer end."""
    u=abs(u)
    return (-3.9-.58*(z-58))*(1-.72*smooth(u,U1+24,U3+3))

def bonnet_edge(u):
    a=abs(u)
    t=smooth(a,U1-3,U1+2)
    z=(70.6-1.3*(a/U1)**2)*(1-t)+(lamp_top(a)+.45)*t
    off=-9.4*(1-t)+(lens_off(a,lamp_top(a))-.5)*t
    return skin(u,z,off)

def wing_off(u,z):
    return lens_off(u,z)*(1-smooth(abs(u),U3,END))

FACE=[(16,-1.8),(19,-.7),(22,-.7),(26,-1.5),(31,-2.2),(37,-1.9),(42,-.6),(46,0),(50.5,0),(54,-.55)]
MASK=[(50,0),(54,-.55),(57,-1.9),(61,-4.2),(65,-6.5),(68,-8.2),(71,-10.)]
UPRIGHT=[(36.4,.0),(37.2,.25),(39.4,.9),(40.0,1.),(40.6,.95),(43.5,.45),(48,.0)]
DUCT_IN,DUCT_OUT=(U1-.6,U1+4.6),(along(76.6),along(79.6))
def blade(u): return 24.2+5.2*smooth(u,along(77),END)
def bumper_off(u,z):
    u=abs(u)
    off=curve(min(z,54),FACE)
    # Roll over the top of the bumper onto the ledge under the lamp and wing.
    if z>53:
        t=min(1,(z-53)/(SEAM-53))
        off+=(wing_off(u,58)+.35-off)*(1-sqrt(max(0,1-t*t)))
    # Above the ledge the grille mask keeps its rake right up to the lamp.
    mask=1-smooth(u,U1-7,U1-.5)*(1-smooth(z,55,57.8)) if u<U1 else 0
    if z>50: off=off*(1-mask)+curve(z,MASK)*mask
    window=smooth(z,19,25)*(1-smooth(z,52,59))
    # A bevelled frame round the mouth: it rises to a crease and falls away towards the lamps.
    off+=1.5*window*curve(u,UPRIGHT)
    # Duct below the indicator: a hard upper lip and outer end, and a floor that slopes out to the lip.
    channel=smooth(u,*DUCT_IN)*(1-smooth(u,*DUCT_OUT))
    off-=3.1*channel*(1-smooth(z,38.7,40.1))*smooth(z,24.2,28.8)
    # The blade along the foot of the corner, sweeping up to the wheel.
    crest=blade(u)
    off+=1.25*smooth(u,along(76),along(83))*max(0,1-abs(z-crest)/(1.3 if z>crest else 5.))
    # Vertical scoop ahead of the wheel.
    lead=END-25+.34*(z-28)
    off-=2.9*smooth(u,lead,lead+1.7)*(1-smooth(u,lead+4,END-1))*smooth(z,crest+.4,crest+3.6)*(1-smooth(z,43,53))
    return off*(1-smooth(u,END-7,END))

def fillet(points,radii,n=7):
    """Round the corners of a polygon."""
    pts=[V(p) for p in points]
    if not isinstance(radii,(list,tuple)): radii=[radii]*len(pts)
    out=[]
    for i,p in enumerate(pts):
        a,b=pts[i-1]-p,pts[(i+1)%len(pts)]-p
        r=min(radii[i],a.length*.48,b.length*.48)
        a,b=p+a.normalized()*r,p+b.normalized()*r
        for t in steps(0,1,n): out.append((1-t)**2*a+2*t*(1-t)*p+t*t*b)
    return out

def divide(loop,limit=1.6):
    out=[]
    for a,b in zip(loop,loop[1:]+loop[:1]):
        a,b=V(a),V(b)
        n=max(1,int((b-a).length/limit)+1)
        out.extend(tuple(a.lerp(b,i/n)) for i in range(n))
    clean=[out[0]]
    for p in out[1:]:
        if (V(p)-V(clean[-1])).length>.04: clean.append(p)
    if (V(clean[-1])-V(clean[0])).length<.04: clean.pop()
    return clean

def shrink(loop,by):
    c=sum((V(p) for p in loop),V((0,0)))/len(loop)
    lo=[min(p[i] for p in loop) for i in (0,1)]
    hi=[max(p[i] for p in loop) for i in (0,1)]
    k=[1-2*by/(b-a) for a,b in zip(lo,hi)]
    return [(c.x+(p[0]-c.x)*k[0],c.y+(p[1]-c.y)*k[1]) for p in loop]

def sheet(mat,outline,holes,off,du=1.9,dz=1.25,skin=skin,creases=(),finer=0):
    """Triangulate a cut-out region of the skin. Triangle edges follow the creases, so they stay sharp.

    Each finer pass halves the edges across which the surface bends, so that highlights end in clean lines."""
    loops=[divide(outline)]+[divide(h) for h in holes]
    points,edges=[],[]
    for loop in loops:
        start=len(points)
        points.extend(loop)
        edges.extend((start+i,start+(i+1)%len(loop)) for i in range(len(loop)))
    for crease in creases:
        start=len(points)
        points.extend(tuple(p) for p in crease)
        edges.extend((start+i,start+i+1) for i in range(len(crease)-1))
    border=list(points)
    lo=[min(p[i] for p in loops[0]) for i in (0,1)]
    hi=[max(p[i] for p in loops[0]) for i in (0,1)]
    cells={}
    for p in border: cells.setdefault((int(p[0]//1),int(p[1]//1)),[]).append(p)
    def clear(p):
        i,j=int(p[0]//1),int(p[1]//1)
        return all((V(p)-V(q)).length>.6 for a in (-1,0,1) for b in (-1,0,1) for q in cells.get((i+a,j+b),()))
    for u in steps(lo[0],hi[0],max(2,int((hi[0]-lo[0])/du))):
        for z in steps(lo[1],hi[1],max(2,int((hi[1]-lo[1])/dz))):
            q=(u,z)
            if inside(q,loops[0]) and not any(inside(q,h) for h in loops[1:]) and clear(q): points.append(q)
    coords,_,faces,*_=delaunay_2d_cdt([V(p) for p in points],edges,[],0,.001)
    def within(c): return inside(c,loops[0]) and not any(inside(c,h) for h in loops[1:])
    def place(p): return skin(p[0],p[1],off(p[0],p[1]))
    for _ in range(finer):
        added,seen=[],set()
        for tri in faces:
            if not within(sum((coords[i] for i in tri),V((0,0)))/3): continue
            for i,j in zip(tri,tri[1:]+tri[:1]):
                key=(min(i,j),max(i,j))
                if key in seen: continue
                seen.add(key)
                a,b=place(coords[i]),place(coords[j])
                if (b-a).length<.3: continue
                m=(coords[i]+coords[j])/2
                # How far the true surface lies from the flat edge, against its length.
                if (place(m)-(a+b)/2).length>max(.006,.012*(b-a).length): added.append(m)
        if not added: break
        points.extend(tuple(p) for p in added)
        coords,_,faces,*_=delaunay_2d_cdt([V(p) for p in points],edges,[],0,.001)
    verts=[place(p) for p in coords]
    def upright(p):
        h=.04
        n=(place((p[0]+h,p[1]))-place((p[0]-h,p[1]))).cross(place((p[0],p[1]+h))-place((p[0],p[1]-h)))
        return n if n.dot(skin(p[0],p[1],1)-skin(p[0],p[1],0))>0 else -n
    kept=[]
    for tri in faces:
        c=sum((coords[i] for i in tri),V((0,0)))/3
        if not inside(c,loops[0]) or any(inside(c,h) for h in loops[1:]): continue
        a,b,d=(verts[i] for i in tri)
        if (b-a).cross(d-a).length<1e-4: continue
        # Face away from the car on the nose and round the corners alike.
        if (b-a).cross(d-a).dot(skin(c.x,c.y,1)-skin(c.x,c.y,0))<0: tri=tri[::-1]
        kept.append(tuple(tri))
    first=faces_of(mat)
    add(mat,verts,kept,True)
    if finer:
        # Taken a little inside each face, so that a crease keeps a side of its own on either face.
        def corners(i,_):
            c=sum((coords[k] for k in kept[i]),V((0,0)))/3
            return [upright(coords[k].lerp(c,min(.5,.12/max(1e-6,(c-coords[k]).length)))) for k in kept[i]]
        shade(mat,first,corners)
    return loops

def recess(loop,off,depth,mat=P,skin=skin,inward=-X):
    """Fold the edge of an opening back into the car."""
    lip=[skin(u,z,off(u,z)) for u,z in loop]
    middle=sum(lip,V((0,0,0)))/len(lip)
    rows=[]
    for p in lip:
        rows.append([p+(middle-p)*k+inward*d for k,d in ((0,0),(.012,.35),(.018,1.),(.03,depth*.5),(.04,depth))])
    rows.append(rows[0])
    grid(mat,rows)

def edge(loop,off,r=.22,mat=K,skin=skin):
    pts=[skin(u,z,off(u,z)) for u,z in loop]
    line(mat,pts+[pts[0]],r,8)

def bonnet_height(x,y,half):
    """Bonnet crown with a raised centre between two creases."""
    v=min(1.2,abs(y)/half)
    centre=curve(x,[(88,91),(107,89.7),(130,87.4),(151,84.7),(170,81.6),(187,78.4),(200,75.4),(211,72.2),(216,70.4)])
    crown=2.9-1.3*smooth(x,120,205)
    crease=62-20*(x-88)/122
    lift=1.15*smooth(x,88,112)
    return centre-crown*v*v-lift*smooth(abs(y),crease-1.4,crease+4.2)

def bonnet():
    front=[bonnet_edge(U2*i/60) for i in range(-60,61)]
    # Resample so a crease column lands on the inner lamp corner.
    corner=abs(front[-1].y)
    rows=[]
    n=46
    ends=[p.z-bonnet_height(p.x,p.y,corner) for p in front]
    for j in range(n+1):
        t=j/n
        t=1-(1-t)**1.25
        row=[]
        for p,gap in zip(front,ends):
            v=p.y/corner
            x=88+(p.x-88)*t
            y=v*(76+(corner-76)*t)
            half=76+(corner-76)*t
            row.append(V((x,y,bonnet_height(x,y,half)+gap*t**5)))
        rows.append(row)
    grid(P,rows,out=Z)
    # Rolled front edge and the shadow gap beneath it.
    grid(P,[[p,p+X*.25-Z*.35,p+X*.1-Z*.9,p-X*1.5-Z*1.2] for p in front],out=X)
    line(K,[p-X*.5-Z*1.0 for p in front],.42,8)
    for s in (-1,1):
        seam=[row[-1 if s>0 else 0] for row in rows]
        inner=[p for p in seam if p.x<ARCH]
        k=(ARCH-inner[-1].x)/(seam[len(inner)].x-inner[-1].x)
        join=inner[-1].lerp(seam[len(inner)],k)
        wing=[]
        for e in inner+[join]:
            side=V((e.x,s*flank(e.x,belt(e.x)),belt(e.x)))
            wing.append([e,e.lerp(side,.3)+Z*.65,e.lerp(side,.64)+Z*.8,side])
        grid(P,wing,out=Z)
        wing_tip(s,[join]+[p for p in seam if p.x>ARCH+.3])
        line(K,[p-Z*.05 for p in seam],.21,10)
        line(K,[V((88,s*76,88)),V((88,s*68,90)),V((88,0,91))],.3,10)
        disc('r34:lip',V((103,s*30,bonnet_height(103,30,76)+.1)),Z,.75,.7,20)
        pivot=V((86,s*49,90))
        disc(K,pivot,Z,1.55,1.1)
        tip=V((85,s*17,91))
        line('r34:lip',[pivot,V((83,s*34,91.4)),tip],.48,10)
        line(K,[V((84,s*45,91)),tip,V((85,s*3,91.2))],.35,10)
    grid('r34:lip',[[V((x,y,87.6+2.3*(1-(y/76)**2))) for y in steps(-76,76,40)] for x in (80,88)],out=Z)

def lamp_loop():
    top=[(u,lamp_top(u)) for u in steps(U1+1.2,U3-1.5,14)]
    outer=[(U3+1.2,68),(U3+1.4,62.5),(U3-1.5,lamp_bottom(U3))]
    bottom=[(u,lamp_bottom(u)) for u in steps(U3-8,U1+.7,10)]
    pts=top+outer+bottom
    radii=[.3]*len(pts)
    radii[0]=.8;radii[-1]=.8
    radii[13]=1.;radii[14]=3.4
    radii[15]=3.;radii[16]=3.;radii[17]=2.4
    return divide(fillet(pts,radii,5),1.2)
LAMP=lamp_loop()

def wing_tip(s,seam):
    """Wing ahead of the wheel arch, wrapped forward to the lamp."""
    # The part of the lamp outline facing the wing, from the bonnet corner down.
    start=min(range(len(LAMP)),key=lambda i:abs(LAMP[i][0]-U2)+(0 if LAMP[i][1]>70 else 99))
    rim=[]
    for i in range(start,len(LAMP)):
        u,z=LAMP[i]
        if rim and z<60 and u<U3-1.: break
        rim.append((u,z))
    top=belt(ARCH)
    # Meet the points of the side panel one to one, so the two shade as a single pressing.
    heights=[z for z in steps(AXLE,top,24) if z>SEAM+.6][::-1]+[SEAM+.1]
    n=len(heights)-1
    rows=[]
    total=[0.]
    for a,b in zip(rim,rim[1:]): total.append(total[-1]+(V(b)-V(a)).length)
    for j in range(n+1):
        t=(top-heights[j])/(top-heights[-1])
        d=total[-1]*t
        i=min(max(0,bisect_right(total,d)-1),len(rim)-2)
        u,z=V(rim[i]).lerp(V(rim[i+1]),(d-total[i])/(total[i+1]-total[i]))
        if j==n: z=SEAM+.1
        zb=heights[j]
        row=[]
        for q in steps(0,1,32):
            uu=END+(u+.35-END)*q
            zz=zb+(z-zb)*smooth(q,0,1)
            row.append(skin(s*uu,zz,wing_off(uu,zz)*smooth(q,0,.8)))
        rows.append(row)
    grid(P,rows,out=s*Y+X*.3)
    # Crown between the bonnet joint and the top of the tip.
    crest=rows[0]
    def at(points,t):
        f=t*(len(points)-1)
        i=min(int(f),len(points)-2)
        return points[i].lerp(points[i+1],f-i)
    patch=[]
    for t in steps(0,1,32):
        a,b=at(seam,t),at(crest,t)
        lift=Z*(1-t*t)
        patch.append([a,a.lerp(b,.3)+lift*.65,a.lerp(b,.64)+lift*.8,b])
    grid(P,patch,out=Z)
    # Fold the wing in behind the lamp edge.
    grid(P,[[r[-1],r[-1]-X*.5-s*Y*.5,r[-1]-X*1.6-s*Y*2.2] for r in rows])
    line(K,[V((p.x,max(-89.06,min(89.06,p.y)),p.z)) for p in (skin(s*u,SEAM,wing_off(u,58)+.05) for u in steps(U3-1,END,18))]
         +[V((x,s*(min(89.06,flank(x,SEAM)+.05)),SEAM)) for x in steps(ARCH-.5,162.2,8)],.2,8)

def diamonds(w,h,pitch=3.1,rise=1.75):
    """Expanded metal: wide diamonds, as segments clipped to a centred rectangle."""
    slope=rise/pitch
    for sign in (-1,1):
        reach=w/2+h/slope/2
        for k in steps(-reach,reach,int(2*reach/pitch)):
            ends=[]
            for zz in (-h/2,h/2): ends.append((k+sign*zz/slope,zz))
            (y0,z0),(y1,z1)=ends
            lo,hi=0.,1.
            for a,b in ((y0,y1),):
                d=b-a
                t0,t1=sorted(((-w/2-a)/d,(w/2-a)/d))
                lo,hi=max(lo,t0),min(hi,t1)
            if hi-lo>.02:
                yield [(y0+(y1-y0)*t,z0+(z1-z0)*t) for t in (lo,hi)]

def mesh_screen(x,y,z,w,h):
    for strand in diamonds(w,h): line('r34:mesh',[(x,y+a,z+b) for a,b in strand],.1,5)

# Badge outlines measured from the grille photograph, y down.
LETTER_G=[(640,340),(480,340),(456,349),(442,368),(439,388),(444,410),(458,423),(480,429),(640,429),(640,370),(548,370),(548,392),(588,392),(588,406),(502,406),(490,399),(486,386),(490,370),(502,363),(640,363)]
LETTER_T=[(655,340),(850,340),(850,363),(784,363),(784,429),(728,429),(728,363),(655,363)]
LETTER_R=[(460,450),(758,450),(792,457),(815,474),(824,500),(822,532),(808,558),(772,576),(818,622),(850,622),(850,652),(738,652),(650,574),(574,574),(574,602),(596,622),(596,652),(460,652),(460,622),(486,602),(486,482),(460,466)]
HOLE_R=[(566,490),(738,490),(746,498),(748,510),(746,522),(738,530),(566,530)]

def plate(mat,outline,hole,frame,back,front):
    """Flat letter with thickness. frame maps photo pixels and a depth to space."""
    loops=[outline]+([hole] if hole else [])
    points,edges=[],[]
    for loop in loops:
        start=len(points)
        points.extend(loop)
        edges.extend((start+i,start+(i+1)%len(loop)) for i in range(len(loop)))
    coords,_,faces,*_=delaunay_2d_cdt([V(p) for p in points],edges,[],0,.01)
    kept=[]
    for tri in faces:
        c=sum((coords[i] for i in tri),V((0,0)))/3
        if inside(c,outline) and not (hole and inside(c,hole)): kept.append(tuple(tri))
    out=frame(0,0,1)-frame(0,0,0)
    add(mat,[frame(p[0],p[1],front) for p in coords],kept,out=out)
    for loop in loops:
        grid(mat,[[frame(p[0],p[1],front),frame(p[0],p[1],back)] for p in loop+loop[:1]],smooth=False)

def grow(loop,by):
    """Offset an outline by its corner normals."""
    pts=[V(p) for p in loop]
    area=sum(a.x*b.y-b.x*a.y for a,b in zip(pts,pts[1:]+pts[:1]))
    side=1 if area>0 else -1
    out=[]
    for i,p in enumerate(pts):
        a,b=(p-pts[i-1]).normalized(),(pts[(i+1)%len(pts)]-p).normalized()
        n=V((a.y+b.y,-a.x-b.x))
        n=n.normalized() if n.length>1e-6 else V((a.y,-a.x))
        out.append(tuple(p+n*side*by))
    return out

def emblem(x,y,z,sign,scale):
    """GT-R badge: chrome GT over a red R with a chrome edge."""
    cm=7.1*scale/411
    def frame(px,py,d):
        return V((x+sign*d,y-sign*(px-645)*cm,z-(py-496)*cm))
    for letter,hole in ((LETTER_G,None),(LETTER_T,None),(LETTER_R,HOLE_R)):
        plate(K,grow(letter,11),None,frame,-.5,.08)
        plate('r34:badge',letter,hole,frame,0,.42)
    plate('r34:red',grow(LETTER_R,-7),grow(HOLE_R,7),frame,.3,.5)

def lamp(s):
    loop=[(s*u,z) for u,z in LAMP]
    sheet('r34:lens',loop,[],lens_off,1.6,1.4)
    pts=[skin(u,z,lens_off(u,z)-.1) for u,z in loop]
    line(K,pts+[pts[0]],.36,10)
    def reflector(u,z,w,h,r): return [(s*(u+a),z+b) for a,b in rounded(0,0,w,h,r,12)]
    a,b,c=U1+10.4,U1+26.,U3-3.9
    bowls=[(a,63.9,reflector(a,63.9,12.6,9.6,4.7),6.4),(b,65.2,reflector(b,65.2,13.6,11.6,5.7),7.4),
           (c,66.,reflector(c,66.,5.2,8.2,2.5),2.6)]
    box(K,skin(s*U1,66.5,-15.5),(5,3.2,4),.3)          # closes the corner behind bonnet, mask and lamp
    # Smoked housing with an opening for each reflector.
    bezel=lambda u,z:lens_off(u,z)-1.9
    sheet('r34:bezel',shrink(loop,.35),[r for _,_,r,_ in bowls],bezel,1.8,1.4)
    grid('r34:bezel',[[skin(u,z,lens_off(u,z)-.2),skin(p,q,bezel(p,q)-.02)] for (u,z),(p,q) in zip(loop+loop[:1],shrink(loop,.36)+shrink(loop,.36)[:1])])
    for index,(u,z,rim,depth) in enumerate(bowls):
        # A satin ring stands out around each reflector.
        c0=(s*u,z)
        rows=[]
        for k,up in ((1.0,-.9),(1.0,.55),(1.025,.75),(1.09,.75),(1.125,.55),(1.14,-.1)):
            if index==2: k=1+(k-1)*1.3
            ring_=[(c0[0]+(p-c0[0])*k,min(max(z+(q-z)*k,lamp_bottom(u)+.35),lamp_top(p)-.35)) for p,q in rim]
            rows.append([skin(p,q,bezel(p,q)+up) for p,q in ring_])
        grid('r34:satin',rows,True)
        # Pillow facets, each a small mirror of its own, so that the bowl glitters like cut glass.
        lo,hi=min(p for p,_ in rim),max(p for p,_ in rim)
        low,high=min(q for _,q in rim),max(q for _,q in rim)
        def bowl(p,q,out_=0.):
            k=min(1,(abs((p-s*u)/((hi-lo)/2))**2.4+abs((q-z)/((high-low)/2))**2.4)**(1/2.4))
            return skin(p,q,bezel(p,q))-X*(depth*(1-k**2.4)-out_)
        def height(p):
            zs=[]
            for (p0,q0),(p1,q1) in zip(rim,rim[1:]+rim[:1]):
                if (p0<=p)!=(p1<=p): zs.append(q0+(q1-q0)*(p-p0)/(p1-p0))
            return (min(zs),max(zs)) if len(zs)>1 else (z,z)
        columns,tiers=((9,5),(10,6),(4,6))[index]
        def cell(i,j):
            p=lo+.02+(hi-lo-.04)*i/columns
            a0,a1=height(p)
            return p,a0+(a1-a0)*j/tiers
        for i in range(columns):
            for j in range(tiers):
                corners=[[bowl(*cell(i+e/2,j+f/2),.34 if e==f==1 else 0) for f in range(3)] for e in range(3)]
                grid('r34:reflector' if (i+j)%3 else ('lamp:mainbowl','lamp:dipbowl','lamp:side')[index]+('R' if s>0 else 'L'),corners,out=X)
        centre=skin(s*u,z,bezel(s*u,z))
        back=centre-X*depth
        if index==1:
            # Dipped beam: glass burner behind a shield.
            lathe('r34:chrome',back,X,[(0,1.9),(.8,1.9),(1.,1.5)],32)
            lathe('lamp:dip'+('R' if s>0 else 'L'),back+X*1.,X,[(t*2.3,1.45*sqrt(max(.01,1-t*t))) for t in steps(0,1,8)],32)
        elif index==0:
            lathe('lamp:main'+('R' if s>0 else 'L'),back,X,[(0,1.5),(2.2,1.5),(2.6,1.1),(2.7,.01)],28)
            ring('r34:chrome',back+X*2.2,X,1.5,.16,32)
        else:
            lathe('lamp:side'+('R' if s>0 else 'L'),back,X,[(0,1.),(1.1,1.),(1.7,.6),(1.9,.01)],24)

def nose():
    arch=[(END,z) for z in steps(16.4,SEAM,30)]
    top=[(u,SEAM) for u in steps(END,U3-1.5,14)]+[(u,bumper_top(u)) for u in steps(U3-3,U1+.2,22)]
    side=[(U1-.15,z) for z in steps(58.2,67.6,8)]
    half=arch+top+side
    crown=[(u,70.1-1.3*(abs(u)/U1)**2) for u in steps(U1-.8,-U1+.8,46)]
    outline=[(u,16.4) for u in steps(-END,END,120)][:-1]+half+crown+[(-u,z) for u,z in reversed(half)][:-1]
    grille=fillet([(-35.5,54.9),(35.5,54.9),(34.6,64.),(-34.6,64.)],1.3)
    intake=fillet([(-36.6,22.8),(36.6,22.8),(37.,41.4),(-37.,41.4)],[2.2,2.2,1.4,1.4])
    holes=[grille,intake]
    signals=[]
    slots=[]
    for s in (-1,1):
        def cut(points,r):
            loop=[(s*along(y),z) for y,z in points]
            return fillet(loop if s>0 else loop[::-1],r)
        signals.append(cut([(62.6,41.6),(74.0,41.9),(73.6,49.2),(62.4,49.)],1.2))
        slots.append(cut([(47.,28.),(75.5,29.6),(74.4,36.2),(47.,35.6)],[1.6,1.2,1.4,1.4]))
        slots.append(cut([(48.,18.7),(74.,19.2),(73.,23.),(48.,23.)],.9))
    creases=[]
    near,far=U1-1,along(80)
    # Top and foot of the recess around the upper slot.
    for s in (-1,1):
        for z in (38.7,39.1,39.4,39.7,40.1,24.2,25.1,26.,27.,27.9,28.8): creases.append([(s*(near+(far-near)*i/40),z) for i in range(41)])
    for s in (-1,1):
        # Both sides of the scoop ahead of the wheel.
        for shift in (0,.6,1.1,1.7): creases.append([(s*(END-25+.34*(z-28)+shift),z) for z in steps(32,52,18)])
        for u in (39.4,40.,40.6): creases.append([(s*u,z) for z in steps(19,54.2,26)])
        # Ends of the duct, and the crest and shoulder of the blade.
        for u in steps(*DUCT_OUT,3): creases.append([(s*u,z) for z in steps(29.4,38.2,8)])
        for up in (0,.45,.9,1.3,1.75,2.3,2.9,3.6): creases.append([(s*u,blade(u)+up) for u in steps(along(77.5),END-.6,30)])
    loops=sheet(P,outline,holes+signals+slots,bumper_off,1.25,1.,creases=creases,finer=4)
    # Top of the bumper, folded in under the lamp.
    for s in (-1,1):
        ledge=[]
        for u in steps(U1+.1,U3+6,30):
            z=bumper_top(u)
            o=bumper_off(u,z)
            ledge.append([skin(s*u,z,o),skin(s*u,z+.15,o-.8),skin(s*u,z+.25,o-3.4)])
        grid(P,ledge,out=Z)
        cheek=[]
        for z in steps(57.4,68.6,14):
            p=skin(s*(U1-.15),z,bumper_off(U1-.15,z))
            cheek.append([p,p-X*.5-s*Y*.02,p-X*7-s*Y*.1])
        grid(P,cheek,out=s*Y)
    grille,intake=loops[1:3]
    signals,slots=loops[3:5],loops[5:]
    recess(grille,bumper_off,8.5)
    recess(intake,bumper_off,6.5)
    for loop in slots: recess(loop,bumper_off,4.5)
    # Screens stand well back in their openings.
    box(K,(206.6,0,59.4),(1,76,12))
    mesh_screen(208.,0,59.4,70,9.2)
    box(K,(207.6,0,32),(1,78,21))
    for z in steps(24,40.5,11): box('r34:lip',(209.2,0,z),(2,73,.55),.12)
    mesh_screen(211.6,0,32.1,72.8,18.4)
    emblem(209.4,0,59.5,1,1.12)
    for loop in slots:
        lo=[min(p[i] for p in loop) for i in (0,1)]
        hi=[max(p[i] for p in loop) for i in (0,1)]
        rim=[skin(u,z,bumper_off(u,z))-X*4.4 for u,z in loop]
        add(K,rim,[tuple(range(len(rim)))],out=X)
        cu,cz=(lo[0]+hi[0])/2,(lo[1]+hi[1])/2
        for a,b in diamonds(hi[0]-lo[0],hi[1]-lo[1]):
            pts=[V(a).lerp(V(b),t)+V((cu,cz)) for t in steps(0,1,4)]
            line('r34:mesh',[skin(p.x,p.y,bumper_off(p.x,cz))-X*3.9 for p in pts],.09,5)
    for s,loop in zip((-1,1),signals):
        middle=[sum(p[i] for p in loop)/len(loop) for i in (0,1)]
        recess(loop,bumper_off,1.4,inward=skin(*middle,-1)-skin(*middle,0))
        inner=shrink(loop,.35)
        glass=lambda u,z:bumper_off(u,z)-.55
        sheet('lamp:turn'+('R' if s>0 else 'L'),inner,[],glass,1.2,1.2)
        edge(inner,glass,.16)
        lo,hi=min(p[0] for p in inner),max(p[0] for p in inner)
        for u in steps(lo+.6,hi-.6,14):
            line('r34:clear',[skin(u,z,glass(u,z)+.04) for z in (42.6,45.3,48.2)],.05,5)
    for s in (-1,1): lamp(s)
    # Black lip, following the bumper round to the wheel arch at the clearance datum.
    rows=[]
    for u in steps(-END,END,120):
        fade=1-smooth(abs(u),END-24,END)
        row=[skin(u,z,o*(fade if o>0 else 1)) for o,z in ((-2.6,17.2),(-.9,16.7),(-.3,15.9),(.35,15.),(.95,14.2),(1.,13.5),(.55,13.))]
        p=row[-1]
        row.append(V((p.x-20,p.y*.86,13.)))
        rows.append(row)
    grid('r34:lip',rows,out=X)
    # Number plate on its bracket.
    box('r34:lip',(218.9,0,35.3),(3,46,12.6),.7)
    box('ivory',(221.,0,35.3),(.8,44,11.4),.37)
    box('ocean',(221.45,20,35.3),(.1,3.5,10.8))
    label('black',(221.55,0,35.3),'HEL-034',8,-Y)
    for y in (-15,15): disc('r34:chrome',(221.6,y,39.7),X,.38,.2,16)
