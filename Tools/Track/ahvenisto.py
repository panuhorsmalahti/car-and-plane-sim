"""Build the Ahvenisto circuit for the game from open map and survey data.

Layout: OpenStreetMap contributors (ODbL 1.0). Heights: National Land Survey of Finland,
Elevation model 2 m (CC BY 4.0). Run `python Tools/Track/ahvenisto.py` to write
Content/Tracks/Ahvenisto.track. Working units are metres, x north and y east."""
import io, json, os, struct, zlib
import numpy as np
from math import atan2, degrees, hypot, pi
from PIL import Image, ImageDraw

HERE=os.path.dirname(os.path.abspath(__file__))
SRC=json.load(open(os.path.join(HERE,'ahvenisto_osm.json')))
DEM=np.load(os.path.join(HERE,'ahvenisto_dem.npz'))['height'][::-1].astype(float)/100   # [north, east]
BASE=91.8                      # survey height placed on the flat world
ORIGIN=(-16000.,498000.)       # world centimetres of the south-west corner
SIZE=(830.,1000.)
CELL=2.5
ASPHALT,CONCRETE,WATER,WHITE,RED,GRASS,FOREST,YELLOW=8,9,10,5,4,13,14,11   # VehicleMesh::EPaint
flip=lambda g:np.array([(n,e) for e,n in g])

def dem(p):
    p=np.asarray(p,float)
    a=np.clip(p[...,0]/2-.5,0,DEM.shape[0]-1.001);b=np.clip(p[...,1]/2-.5,0,DEM.shape[1]-1.001)
    i,j=a.astype(int),b.astype(int);a-=i;b-=j
    return (DEM[i,j]*(1-a)*(1-b)+DEM[i,j+1]*(1-a)*b+DEM[i+1,j]*a*(1-b)+DEM[i+1,j+1]*a*b)-BASE
def smooth(x,a,b):
    t=np.clip((np.asarray(x,float)-a)/(b-a),0,1);return t*t*(3-2*t)
def blur(v,sigma,loop=True):
    r=int(sigma*4)+1;k=np.exp(-.5*(np.arange(-r,r+1)/sigma)**2);k/=k.sum()
    pad=[(r,r)]+[(0,0)]*(v.ndim-1);w=np.pad(v,pad,mode='wrap' if loop else 'edge')
    return np.apply_along_axis(lambda c:np.convolve(c,k,'valid'),0,w)
def spline(P,loop,step=.25):
    """Centripetal Catmull-Rom through the map nodes, resampled to one metre."""
    P=np.asarray(P,float)
    if loop: Q=np.vstack([P[-1:],P,P[:2]]);n=len(P)
    else: Q=np.vstack([2*P[:1]-P[1:2],P,2*P[-1:]-P[-2:-1]]);n=len(P)-1
    out=[]
    for i in range(n):
        a,b,c,d=Q[i:i+4];t1=hypot(*(b-a))**.5;t2=t1+hypot(*(c-b))**.5;t3=t2+hypot(*(d-c))**.5
        t=np.linspace(t1,t2,max(2,int(hypot(*(c-b))/step)),endpoint=False)[:,None]
        A=(t1-t)/t1*a+t/t1*b;B=(t2-t)/(t2-t1)*b+(t-t1)/(t2-t1)*c;C=(t3-t)/(t3-t2)*c+(t-t2)/(t3-t2)*d
        out.append((t2-t)/(t2-t1)*((t2-t)/t2*A+t/t2*B)+(t-t1)/(t2-t1)*((t3-t)/(t3-t1)*B+(t-t1)/(t3-t1)*C))
    out=np.vstack(out+([] if loop else [P[-1:]]))
    return resample(out,loop)
def resample(P,loop):
    Q=np.vstack([P,P[:1]]) if loop else P
    s=np.r_[0,np.cumsum(np.hypot(*np.diff(Q[:,:2],axis=0).T))]
    n=max(2,int(round(s[-1])));t=np.linspace(0,s[-1],n+1);t=t[:-1] if loop else t
    return np.stack([np.interp(t,s,Q[:,k]) for k in range(Q.shape[1])],1)
def tangents(P,loop):
    d=np.roll(P[:,:2],-1,0)-np.roll(P[:,:2],1,0) if loop else np.gradient(P[:,:2],axis=0)
    return d/np.hypot(*d.T)[:,None]
def inside(p,poly):
    p=np.asarray(p,float);x,y=p[...,0],p[...,1];c=np.zeros(x.shape,bool)
    for a,b in zip(poly,np.roll(poly,-1,0)):
        if a[1]==b[1]: continue
        c^=((a[1]>y)!=(b[1]>y))&(x<a[0]+(b[0]-a[0])*(y-a[1])/(b[1]-a[1]))
    return c

# --- the racing surface ---------------------------------------------------------------
class Road:
    def __init__(self,P,half,z,bank,loop):
        self.P,self.half,self.z,self.bank,self.loop=P,half,z,bank,loop
        self.T=tangents(P,loop);self.R=np.stack([-self.T[:,1],self.T[:,0]],1);self.n=len(P)
        self.use=np.ones(self.n,bool)          # points that shape the ground
    def at(self,i,lat,dz=0):
        i=np.asarray(i)%self.n if self.loop else np.asarray(i);lat=np.asarray(lat,float)
        q=self.P[i]+self.R[i]*lat[...,None]
        return np.concatenate([q,(self.z[i]+self.bank[i]*lat+dz)[...,None]],-1)
    def nearest(self,q,only=None):
        """Index, signed offset to the right and distance of the closest centreline point."""
        q=np.asarray(q,float).reshape(-1,2);ids=np.arange(self.n) if only is None else np.flatnonzero(only)
        best=np.empty(len(q),int)
        for k in range(0,len(q),4000):
            d=((q[k:k+4000,None]-self.P[ids][None])**2).sum(-1);best[k:k+4000]=ids[d.argmin(1)]
        v=q-self.P[best]
        return best,(v*self.R[best]).sum(1),np.hypot(*v.T)

P=blur(spline(flip(SRC['lap'][:-1]),True),4.)
P=resample(P,True)
# The first map node is on the back straight; count from the line beside the pit shelter.
start=int(np.argmin(np.hypot(P[:,0]-(6765855-6765360),P[:,1]-(360371-359740))))
P=np.roll(P,-start,0)
T=tangents(P,True);R=np.stack([-T[:,1],T[:,0]],1);N=len(P);S=np.arange(N)
# Mapped asphalt edges cover the esses and the north straight. Elsewhere 10 m, 13 m by the pits.
half=np.full(N,5.);shift=np.zeros(N);edge=flip(SRC['edge'])
def reach(p,d):
    best=99
    for a,b in zip(edge,edge[1:]):
        e=b-a;det=e[0]*d[1]-d[0]*e[1]
        if abs(det)<1e-9: continue
        r=a-p;t=(e[0]*r[1]-r[0]*e[1])/det;u=(d[0]*r[1]-r[0]*d[1])/det
        if 0<=u<=1 and t>0: best=min(best,t)
    return best
for i in range(N):
    a,b=reach(P[i],R[i]),reach(P[i],-R[i])
    if a<12 and b<12 and 7<a+b<15: half[i]=np.clip((a+b)/2,4.5,6.5);shift[i]=(a-b)/2
near_pit=(S<110)|(S>N-120);half[near_pit]=6.5
half=blur(half,8);shift=blur(shift,8)
P=resample(np.column_stack([P+R*shift[:,None],half]),True);half=P[:,2];P=P[:,:2]
N=len(P);S=np.arange(N);T=tangents(P,True);R=np.stack([-T[:,1],T[:,0]],1)
length=np.hypot(*(np.roll(P,-1,0)-P).T).sum()

# The lap passes over itself. The survey is bare ground, so the bridge has to be restored.
d=np.hypot(P[:,None,0]-P[None,:,0],P[:,None,1]-P[None,:,1])
gap=np.abs(S[:,None]-S[None]);gap=np.minimum(gap,N-gap);d[gap<200]=1e9
upper,lower=sorted(np.unravel_index(d.argmin(),d.shape))
z=np.mean([dem(P+R*k) for k in (-3,-1.5,0,1.5,3)],0)
bank=(dem(P+R*4)-dem(P-R*4))/8
SPAN=19
gone=np.abs(S-upper)<=SPAN
for v in (z,bank): v[gone]=np.interp(S[gone],S[~gone],v[~gone])
z=blur(z,6);bank=np.clip(blur(bank,12),-.07,.07)
track=Road(P,half,z,bank,True)
bridge=np.abs(S-upper)<=SPAN-2
track.use=~bridge
heading=np.unwrap(np.arctan2(T[:,1],T[:,0]));turn=(np.roll(heading,-1)-np.roll(heading,1))/2
turn=(turn+pi/2)%pi-pi/2;turn=blur(turn,4)
print('Lap %.0f m, heights %.1f to %.1f m (%.1f m), steepest %.1f%%, tightest %.0f m, width %.1f-%.1f m'%(length,z.min()+BASE,z.max()+BASE,np.ptp(z),100*np.abs(np.gradient(z)).max(),1/np.abs(turn).max(),2*half.min(),2*half.max()))
print('Bridge at %d m, over %d m, %.1f m apart'%(upper,lower,z[upper]-z[lower]))

# --- pit lane, paddock and access road ------------------------------------------------
Q=blur(spline(flip(SRC['pit']),False),3.,False)
i,lat,_=track.nearest(Q)
# Leave and rejoin over the full width of the track edge.
n=len(Q);t=np.arange(n);pin=np.maximum(1-smooth(t,0,45),smooth(t,n-46,n-1))
want=np.maximum(lat,half[i]+5.5);lat=want*(1-pin)+(half[i]+-1.5)*pin
Q=resample(track.P[i]+track.R[i]*blur(lat,5.,False)[:,None],False)
Q=resample(blur(Q,3.,False),False)
i,lat,dist=track.nearest(Q)
flat=track.z[i]+track.bank[i]*lat
mix=smooth(np.abs(lat)-half[i],1.5,8)
pz=blur(flat*(1-mix)+dem(Q)*mix,5.,False)
near=np.abs(lat)<half[i]+3.2;pz[near]=np.minimum(pz[near],flat[near]-.012)
pit=Road(Q,np.full(len(Q),3.2),pz,np.zeros(len(Q)),False)
local=lambda n,e:np.array([n-6765360.,e-359740.])
PADDOCK=np.array([local(6765742,360387),local(6765742,360492),local(6765862,360437),local(6765862,360382)])
g=np.stack(np.meshgrid(np.linspace(0,1,30),np.linspace(0,1,30),indexing='ij'),-1)
quad=lambda u,v:(PADDOCK[0]*(1-v)+PADDOCK[1]*v)*(1-u)+(PADDOCK[3]*(1-v)+PADDOCK[2]*v)*u
pts=np.array([quad(u,v) for u,v in g.reshape(-1,2)])
plane=np.linalg.lstsq(np.c_[pts,np.ones(len(pts))],dem(pts),rcond=None)[0]
paddock_z=lambda q:np.asarray(q)@plane[:2]+plane[2]
def world(x,y): return np.array([(x-ORIGIN[0])/100,(y-ORIGIN[1])/100])
cross=int(np.argmin(np.hypot(*(P-local(6765757,360529)).T)))
gate=P[cross];inn=quad(.12,.93)
side=(gate-inn)/hypot(*(gate-inn));outer=gate+side*42
knots=[world(-33900,598500),world(-26000,598500),world(-12000,598500),world(4000,598500),outer+[-32,150],outer+[-6,75],outer,gate+side*18,gate,gate-side*14,inn]
A=resample(blur(spline(knots,False),5.,False),False)
A[0]=knots[0]
i,lat,dist=track.nearest(A);k=int(dist.argmin());an=len(A);t=np.arange(an)
goal=track.z[i]+track.bank[i]*lat
az=np.full(an,.013);ramp=k-265
az=.013+(track.z[cross]-.013)*smooth(t,ramp,k-16)
az[k-16:]=track.z[cross]
near=dist<half[i]+4;az=np.where(dist<half[i]+7,goal,az)
end=an-1;tail=t>k+12;az[tail]=np.interp(t[tail],[k+12,end-6,end],[az[k+12],paddock_z(A[end-6]),paddock_z(A[end])])
az=blur(az,4.,False);az[:max(0,ramp)]=.013
az=np.where(dist<half[i]+3,goal-.012,az)
access=Road(A,np.full(an,3.6),az,np.zeros(an),False)

# --- ground -----------------------------------------------------------------------------
nx,ny=int(SIZE[0]/CELL)+1,int(SIZE[1]/CELL)+1
G=np.stack(np.meshgrid(np.arange(nx)*CELL,np.arange(ny)*CELL,indexing='ij'),-1);flatG=G.reshape(-1,2)
H=dem(flatG)
border=np.minimum.reduce([flatG[:,0],flatG[:,1],SIZE[0]-flatG[:,0],SIZE[1]-flatG[:,1]])
H=np.maximum(H,.1)*smooth(border,0,125)-.05*(1-smooth(border,0,20))
pond=np.zeros(len(flatG),bool)
for w in SRC['water']: pond|=inside(flatG,flip(w))
ti,tl,td=track.nearest(flatG,track.use)
pi_,pl,pd=pit.nearest(flatG);ai,al,ad=access.nearest(flatG)
def settle(H,road,i,lat,d,full,fade,drop):
    lat=np.clip(lat,-(road.half[i]+2),road.half[i]+2)
    w=1-smooth(d-road.half[i],full,fade)
    return H+(road.z[i]+road.bank[i]*lat-drop-H)*w
H=settle(H,access,ai,al,ad,2.,13.,.12)
ins=inside(flatG,PADDOCK);c=PADDOCK.mean(0)
pads=np.array([c+(p-c)*(1+4/hypot(*(p-c))) for p in PADDOCK])
H=np.where(inside(flatG,pads),paddock_z(flatG)-.12,H)
H=settle(H,pit,pi_,pl,pd,1.5,7.,.12)
H=settle(H,track,ti,tl,td,2.5,10.,.14)
dry=td-half[ti]>3
H=np.where(pond&dry,np.minimum(H,.12),H)
H=np.maximum(H,np.where(border<6,-.06,.02))
H=H.reshape(nx,ny)
def ground(q):
    """Height on the rendered triangles, which split each cell from corner to corner."""
    q=np.asarray(q,float);a=np.clip(q[...,0]/CELL,0,nx-1.001);b=np.clip(q[...,1]/CELL,0,ny-1.001)
    i,j=a.astype(int),b.astype(int);a=a-i;b=b-j
    h00,h10,h01,h11=H[i,j],H[i+1,j],H[i,j+1],H[i+1,j+1]
    return np.where(a>=b,h00+(h10-h00)*a+(h11-h10)*b,h00+(h11-h01)*a+(h01-h00)*b)
def dig(q,clear):
    """Lower any ground still showing through a paved surface."""
    q=q.reshape(-1,3)
    i=np.minimum((q[:,0]/CELL).astype(int),nx-2);j=np.minimum((q[:,1]/CELL).astype(int),ny-2)
    a,b=q[:,0]/CELL-i,q[:,1]/CELL-j
    # Corners of the triangle each point lies on, with their shares of its height.
    mid=np.where(a>=b,1,0);corner=[(i,j),(i+mid,j+1-mid),(i+1,j+1)]
    share=np.stack([1-np.maximum(a,b),np.abs(a-b),np.minimum(a,b)]);power=(share**2).sum(0)
    for _ in range(200):
        over=share[0]*H[corner[0]]+share[1]*H[corner[1]]+share[2]*H[corner[2]]-(q[:,2]-clear)
        if over.max()<=1e-4: return
        # The smallest change that brings the point down.
        cut=np.zeros_like(H)
        for at_,part in zip(corner,share): np.maximum.at(cut,at_,np.maximum(over,0)*part/power)
        H[:]=H-cut
    print('Ground still %.3f m proud'%over.max())
def carpet(road,ids,extra=.6):
    l=np.linspace(-1,1,11);ids=np.asarray(ids)
    return np.stack([road.at(ids,x*(road.half[ids]+extra)) for x in l],1)
dig(carpet(access,np.arange(ramp+5,an)),.04)
gx=np.array([quad(u,v) for u in np.linspace(0,1,70) for v in np.linspace(0,1,60)])
dig(np.c_[gx,paddock_z(gx)],.04)
dig(carpet(pit,np.arange(len(Q))),.04)
dig(carpet(track,S[~bridge],1.2),.04)
dig(carpet(track,S[bridge],1.),.06)

# --- geometry ---------------------------------------------------------------------------
MESH={}
def emit(paint,solid,verts,quads,up=None):
    """Shared-vertex patch with smooth normals. Faces turn to agree with `up`."""
    verts=np.asarray(verts,float).reshape(-1,3);quads=np.asarray(quads,int)
    if not len(quads): return
    tri=quads if quads.shape[1]==3 else np.vstack([quads[:,[0,1,2]],quads[:,[0,2,3]]])
    a,b,c=(verts[tri[:,k]] for k in range(3));n=np.cross(b-a,c-a)
    ok=np.hypot(np.hypot(n[:,0],n[:,1]),n[:,2])>1e-7;tri,n=tri[ok],n[ok]
    ref=np.array([0,0,1.]) if up is None else np.asarray(up,float)
    wrong=(n@ref)<0;tri[wrong]=tri[wrong][:,[0,2,1]];n[wrong]*=-1
    N_=np.zeros_like(verts)
    for k in range(3): np.add.at(N_,tri[:,k],n)
    used=np.unique(tri);index=np.full(len(verts),-1);index[used]=np.arange(len(used))
    N_=N_[used]/np.linalg.norm(N_[used],axis=1)[:,None]
    MESH.setdefault((paint,solid),[]).append((verts[used],N_,index[tri][:,[0,2,1]]))     # engine winding
def lattice(rows):
    r,c=rows.shape[:2];i=np.arange((r-1)*c).reshape(r-1,c)[:,:-1].ravel()
    return np.stack([i,i+c,i+c+1,i+1],1)
def runs(mask,loop):
    """Consecutive index runs; a loop may wrap past its end."""
    n=len(mask);out=[];i=0
    if mask.all(): return [np.arange(n+1) if loop else np.arange(n)]
    off=int(np.argmin(mask)) if loop else 0;m=np.roll(mask,-off)
    while i<n:
        if m[i]:
            j=i
            while j<n and m[j]: j+=1
            if j-i>1: out.append(np.arange(i,j)+off)
            i=j
        else: i+=1
    return out
def ribbon(road,ids,lats,dz,paint,solid=True,up=None):
    ids=np.asarray(ids);k=ids%road.n if road.loop else ids
    rows=np.stack([road.at(ids,l(k) if callable(l) else np.full(len(k),float(l)),h) for l,h in zip(lats,dz)],1)
    emit(paint,solid,rows,lattice(rows),up)
def across(road,m): return [(lambda k,f=f:road.half[k]*f) for f in np.linspace(-1,1,m)]

ribbon(track,np.arange(N+1),across(track,7),[0]*7,ASPHALT)
ribbon(pit,np.arange(len(Q)),across(pit,5),[0]*5,ASPHALT)
ribbon(access,np.arange(an),across(access,5),[0]*5,ASPHALT)
u=np.linspace(0,1,41);v=np.linspace(0,1,31)
rows=np.array([[np.r_[quad(a,b),paddock_z(quad(a,b))-.02] for b in v] for a in u]);emit(ASPHALT,True,rows,lattice(rows))

# Where another paved surface meets the track there is no verge, kerb or barrier.
def paved(q,skip=None,margin=0.):
    q=np.asarray(q,float).reshape(-1,2);hit=np.zeros(len(q),bool)
    for r in (pit,access):
        if r is skip: continue
        i,l,d=r.nearest(q);hit|=d<r.half[i]+margin
    big=np.array([c+(p-c)*(1+margin/hypot(*(p-c))) for p in PADDOCK])
    return hit|inside(q,big)
edges={}
for s in (-1,1):
    free=~paved(track.at(S,s*(half+1.6))[:,:2],margin=.3)&~bridge
    edges[s]=free
    for ids in runs(free,True):
        ribbon(track,ids,[lambda k,s=s:s*half[k],lambda k,s=s:s*(half[k]+1.),lambda k,s=s:s*(half[k]+4.)],[0,-.025,-.6],GRASS)
for road in (pit,access):
    for s in (-1,1):
        q=road.at(np.arange(road.n),s*(road.half+1.));i,l,d=track.nearest(q[:,:2])
        free=(d>half[i]+.6)&(q[:,2]>.2)&~inside(q[:,:2],PADDOCK)
        for ids in runs(free,False):
            ribbon(road,ids,[lambda k,s=s:s*road.half[k],lambda k,s=s:s*(road.half[k]+.7),lambda k,s=s:s*(road.half[k]+2.6)],[0,-.02,-.5],GRASS)

# Ground, darker under the trees.
clear=np.zeros(len(flatG),bool)
for w in SRC['open']: clear|=inside(flatG,flip(w))
infield=np.array([quad(a,b) for a,b in ((-.75,-.12),(-.75,1.15),(0,1.06),(1.7,1.1),(1.7,-.05))])
clear|=inside(flatG,infield)
wood=(td-half[ti]>13)&~clear&(pd>12)&(ad>11)&~pond&(border>4)&~ins
i=np.arange(nx-1)[:,None]*ny+np.arange(ny-1)[None];i=i.ravel()
tris=np.vstack([np.stack([i,i+ny,i+ny+1],1),np.stack([i,i+ny+1,i+1],1)])
verts=np.c_[flatG,H.ravel()]
dark=wood[tris].all(1)
full=np.cross(verts[tris[:,1]]-verts[tris[:,0]],verts[tris[:,2]]-verts[tris[:,0]]);full*=np.sign(full[:,2:])
smoothn=np.zeros_like(verts)
for k in range(3): np.add.at(smoothn,tris[:,k],full)
smoothn/=np.linalg.norm(smoothn,axis=1)[:,None]
for paint,pick in ((FOREST,dark),(GRASS,~dark)):
    tri=tris[pick];used=np.unique(tri);index=np.full(len(verts),-1);index[used]=np.arange(len(used))
    a,b,c_=(verts[tri[:,k]] for k in range(3));w=np.cross(b-a,c_-a)[:,2]<0;tri[w]=tri[w][:,[0,2,1]]
    MESH.setdefault((paint,True),[]).append((verts[used],smoothn[used],index[tri][:,[0,2,1]]))
level=.42;cells=pond.reshape(nx,ny);wet=cells[:-1,:-1]|cells[1:,:-1]|cells[:-1,1:]|cells[1:,1:]
c4=np.argwhere(wet);w=[];f=[]
for a,b in c4: f.append(range(len(w),len(w)+4));w+=[(a*CELL,b*CELL,level),((a+1)*CELL,b*CELL,level),((a+1)*CELL,(b+1)*CELL,level),(a*CELL,(b+1)*CELL,level)]
emit(WATER,False,w,np.array([list(x) for x in f]))

# Kerbs inside every corner and outside its exit, in two metre blocks.
def grow(m,back,ahead): return np.any([np.roll(m,k) for k in range(-back,ahead+1)],0)
kerb={1:np.zeros(N,bool),-1:np.zeros(N,bool)}
for s in (-1,1):
    bend=grow((s*turn)>1/105,4,4)
    kerb[s]|=bend
    kerb[-s]|=grow(bend&~np.roll(bend,-1),6,22)
    kerb[-s]|=grow(bend&~np.roll(bend,1),16,2)&((s*turn)<1/105)
for s in (-1,1):
    on=kerb[s]&edges[s]
    for ids in runs(on,True):
        if len(ids)<8: continue
        for a in range(0,len(ids)-1,2):
            part=ids[a:a+3]
            if len(part)<2: continue
            ribbon(track,part,[lambda k,s=s:s*(half[k]-.02),lambda k,s=s:s*(half[k]+.22),lambda k,s=s:s*(half[k]+.95),lambda k,s=s:s*(half[k]+1.05)],
                [.002,.035,.05,-.12],RED if (a//2)%2 else WHITE)

# Paint: edge lines, the chequered line, grid slots and the pit exit line.
PAINT=.012
for s in (-1,1):
    ribbon(track,np.arange(N+1),[lambda k,s=s:s*(half[k]-.28),lambda k,s=s:s*(half[k]-.13)],[PAINT]*2,WHITE,False)
def patch(road,s0,s1,l0,l1,paint=WHITE):
    a=[];k0=np.linspace(s0,s1,max(2,int(abs(s1-s0))+1))
    base=np.floor(k0).astype(int);fr=k0-base
    for lat in (l0,l1): a.append(road.at(base,np.full(len(k0),lat))*(1-fr)[:,None]+road.at(base+1,np.full(len(k0),lat))*fr[:,None])
    rows=np.stack(a,1);rows[...,2]+=PAINT;emit(paint,False,rows,lattice(rows))
for a in range(3):
    for b in range(-6,6):
        patch(track,-.75+a*.5,-.25+a*.5,b,b+1,WHITE if (a+b)%2 else 2)
for slot in range(12):
    s0=-6-slot*8;l=-3.1 if slot%2==0 else 3.1
    patch(track,s0,s0+.18,l-1.3,l+1.3)
    for q in (-1.3,1.18): patch(track,s0-1.2,s0,l+q,l+q+.12)
for bay in range(14):
    q0=quad(.30+bay*.045,.62);q1=quad(.30+bay*.045,.76);n_=(q1-q0)/hypot(*(q1-q0));o=np.array([-n_[1],n_[0]])*.06
    emit(WHITE,False,[np.r_[q,paddock_z(q)-.02+PAINT] for q in (q0-o,q1-o,q1+o,q0+o)],[[0,1,2,3]])

# Bridge: soffit, edge beams and abutment walls beside the lower road.
ids=np.arange(upper-SPAN,upper+SPAN+1)
for s in (-1,1):
    ribbon(track,ids,[lambda k,s=s:s*half[k],lambda k,s=s:s*(half[k]+.75)],[.0,.0],CONCRETE)
    side_=track.R[upper]*s
    ribbon(track,ids,[lambda k,s=s:s*(half[k]+.75)]*2,[.0,-.75],CONCRETE,True,np.r_[side_,0])
ribbon(track,ids,[lambda k:-(half[k]+.75),lambda k:half[k]+.75],[-.75,-.75],CONCRETE,True,(0,0,-1))

# --- things standing on the ground -----------------------------------------------------
BOX=[]
KIND=dict(rail=0,post=1,concrete=2,dark=3,white=4,red=5,glass=6,tyre=7,blue=8)
def box(kind,p,size,yaw=0,pitch=0,roll=0): BOX.append((KIND[kind],*p,*size,pitch,yaw,roll))
# Guard rails stand five metres off, and further back outside the corners.
sectors=np.zeros(N,int)
for s in (-1,1):
    outside=blur((np.clip(-s*turn,0,1/40)*40),14)
    off=half+4.6+5.5*outside
    pinch=1-smooth(np.abs(S-upper),SPAN+1,SPAN+17)
    off=off*(1-pinch)+(half+.55)*pinch
    q=track.at(S,s*off)
    on_deck=np.abs(S-upper)<=SPAN
    top=np.where(on_deck,q[:,2],ground(q[:,:2]))
    # Leave out what would stand on another stretch of the lap, judged at the rail's own height:
    # beside the bridge the ground climbs from the lower road to the upper one.
    dd=np.hypot(q[:,None,0]-P[None,:,0],q[:,None,1]-P[None,:,1]);dd[gap[:, :N]<60]=1e9
    other=((dd<half[None]+3.)&(np.abs(top[:,None]-z[None])<3.2)).any(1)
    ok=~other&~paved(q[:,:2],margin=1.4)
    # A barrier across the pit lane mouth or the crossing would close it.
    for ids in runs(ok,True):
        step=ids[::4]
        for a,b in zip(step,step[1:]):
            a,b=a%N,b%N
            p0,p1=np.r_[q[a,:2],top[a]],np.r_[q[b,:2],top[b]];v=p1-p0;L=np.linalg.norm(v)
            if abs(v[2])>.24*L: continue
            if abs(a-lower)<30 and abs(v[2]/L-(z[b]-z[a])/4)>.1: continue   # stop short of the abutments
            yaw,pitch=degrees(atan2(v[1],v[0])),degrees(atan2(v[2],hypot(*v[:2])))
            box('rail',(p0+p1)/2+[0,0,.52],(L+.06,.09,.62),yaw,pitch)
            box('post',p0+[0,0,.36],(.12,.14,.95),yaw)
            tight=-s*turn[a]
            if tight>1/75 and not on_deck[a]:
                for f in np.arange(0,1,.65/L):
                    p=p0+v*f-np.r_[track.R[a]*s*.5,0]
                    box('tyre',p+[0,0,.42],(.62,.62,.84))
# Pit wall on the start straight.
for a in range(-52,46,3):
    k=a%N;mid=track.at(k,half[k]+2.)
    i,l,d=pit.nearest(mid[None,:2])
    if d[0]<4.: continue
    b=track.at(k+3,half[(k+3)%N]+2.);v=b-mid
    box('concrete',(mid+b)/2+[0,0,.35],(np.linalg.norm(v)+.05,.25,1.),degrees(atan2(v[1],v[0])),degrees(atan2(v[2],hypot(*v[:2]))))
# Start gantry.
TEXT=[]
yaw=degrees(atan2(*T[0][::-1]))
for s in (-1,1):
    p=track.at(0,s*(half[0]+1.5));g_=float(ground(p[:2]))
    box('white',(p[0],p[1],p[2]+3.),(.35,.35,6.8),yaw)
c0=track.at(0,0.)
box('blue',c0+[0,0,6.],(.5,2*half[0]+3.4,1.25),yaw)
for back in (0,180):
    f=np.r_[T[0],0]*(-.27 if back==0 else .27)
    TEXT.append((*(c0+f+[0,0,6.]),yaw+180-back,.8,'AHVENISTO'))
# Brake markers before the slowest corners.
slow=[];score=np.abs(turn)
for k in np.argsort(-score):
    if score[k]<1/42 or len(slow)>=7: break
    if all(min(abs(k-j),N-abs(k-j))>110 for j in slow): slow.append(k)
for k in slow:
    s=-1 if turn[k]>0 else 1
    entry=k
    while score[entry%N]>1/90: entry-=1
    for m in (100,50):
        a=(entry-m)%N;p=track.at(a,s*(half[a]+3.2));y=degrees(atan2(*T[a][::-1]))
        if paved(p[None,:2],margin=1.)[0] or abs(a-upper)<SPAN+6 or abs(a-lower)<14: continue
        h=float(ground(p[:2]))
        box('white',(p[0],p[1],h+1.),(.06,1.05,.85),y);box('post',(p[0],p[1],h+.4),(.08,.08,.9),y)
        TEXT.append((*(np.r_[p[:2],h+1.]-np.r_[T[a],0]*.05),y+180,.62,str(m)))
# Pit shelter and race control from the mapped footprints.
def frame(poly):
    q=flip(poly)[:-1];e=np.roll(q,-1,0)-q;k=np.hypot(*e.T).argmax();d=e[k]/hypot(*e[k]);o=np.array([-d[1],d[0]])
    a,b=q@d,q@o;return d*(a.min()+a.max())/2+o*(b.min()+b.max())/2,np.ptp(a),np.ptp(b),degrees(atan2(d[1],d[0])),d,o
for poly in SRC['buildings']:
    m,a,b,y,d,o=frame(poly)
    where=m+[6765360,359740]
    if hypot(where[0]-6765845,where[1]-360391)<12:
        toward=pit.P[pit.nearest(m[None])[0][0]]-m;o=o if o@toward>0 else -o
        m=m+(-o)*1.5;b=7.;h=float(paddock_z(m)) if inside(m[None],pads)[0] else float(ground(m))
        box('dark',(*m,h+3.7),(a+1,b+1.6,.25),y)
        box('concrete',(*(m-o*(b/2)),h+1.8),(a,.2,3.7),y)
        for f in np.linspace(-.5,.5,int(a/5)+1): box('concrete',(*(m+d*a*f),h+1.8),(.2,b,3.7),y)
        TEXT.append((*(m+o*(b/2+.85)),h+3.72,degrees(atan2(o[1],o[0])),.24,'HAMEENLINNA   PIT'))
    elif hypot(where[0]-6765719,where[1]-360444)<12:
        h=float(ground(m))
        box('concrete',(*m,h+3.4),(a,b,7.8),y);box('glass',(*m,h+5.6),(a+.1,b+.1,1.3),y);box('glass',(*m,h+1.9),(a+.1,b+.1,1.2),y);box('dark',(*m,h+7.4),(a+.8,b+.8,.3),y)
# Trees: pine on the esker, birch by the water.
rng=np.random.default_rng(1967);TREE=[]
want=15000;q=np.c_[rng.uniform(6,SIZE[0]-6,want),rng.uniform(6,SIZE[1]-6,want)]
i,l,d=track.nearest(q);j=(np.round(q[:,0]/CELL).astype(int)*ny+np.round(q[:,1]/CELL).astype(int))
keep=wood[j]&(d>half[i]+14+rng.uniform(0,5,want));q=q[keep];h=ground(q)
hall=np.array([frame(b)[0] for b in SRC['buildings']]);far=np.hypot(q[:,None,0]-hall[None,:,0],q[:,None,1]-hall[None,:,1]).min(1)>16
q,h=q[far],h[far]
for p,g_ in zip(q,h):
    kind=rng.choice(3,p=(.62,.2,.18) if g_>6 else (.3,.28,.42))
    TREE.append((kind,*p,g_-.15,rng.uniform(9,19),rng.uniform(0,360)))

# --- checks and output -------------------------------------------------------------------
worst=(ground(carpet(track,S,0)[...,:2])-carpet(track,S,0)[...,2]).max()
assert worst<0,'ground shows through the track by %.2f m'%worst
# Nothing solid may reach into the space a car needs above the road.
for b in BOX:
    c,size,turned=np.array(b[1:4]),np.array(b[4:7]),np.radians(b[8]);u=np.array([np.cos(turned),np.sin(turned)])
    for f in np.linspace(-.5,.5,9):
        p=c[:2]+u*size[0]*f;near=np.flatnonzero(np.hypot(*(P-p).T)<half-.05);tilt=f*size[0]*np.tan(np.radians(b[7]))
        assert not ((c[2]+tilt+size[2]/2>z[near]+.15)&(c[2]+tilt-size[2]/2<z[near]+2.5)).any(),('on the road',b,near[:3])
assert abs(np.ptp(z)-32)<1.5 and 2750<length<2880
head=z[upper]-.75-z[lower];assert head>3.2,head
def cm(p): p=np.array(p,float)*100;p[...,0]+=ORIGIN[0];p[...,1]+=ORIGIN[1];return p
out=os.path.join(HERE,'..','..','Content','Tracks','Ahvenisto.track')
with io.BytesIO() as f:
    f.write(b'TRK1'+struct.pack('<i',len(MESH)))
    total=0
    for (paint,solid),parts in MESH.items():
        n=0;V,M,I=[],[],[]
        for a,b,c in parts: V.append(cm(a));M.append(b);I.append(c+n);n+=len(a)
        V,M,I=np.vstack(V),np.vstack(M),np.vstack(I);total+=len(I)
        f.write(struct.pack('<4i',paint,solid,len(V),I.size)+V.astype('<f4').tobytes()+M.astype('<f4').tobytes()+I.astype('<i4').tobytes())
    f.write(struct.pack('<i',N)+np.c_[cm(np.c_[P,z]),half*100].astype('<f4').tobytes())
    f.write(struct.pack('<i',len(BOX)))
    for b in BOX: f.write(struct.pack('<i9f',b[0],*cm(b[1:4]),*(x*100 for x in b[4:7]),*b[7:]))
    f.write(struct.pack('<i',len(TREE)))
    for t_ in TREE: f.write(struct.pack('<i5f',int(t_[0]),*cm(t_[1:4]),t_[4]*100,t_[5]))
    f.write(struct.pack('<i',len(TEXT)))
    for t_ in TEXT: f.write(struct.pack('<5f32s',*cm(t_[:3]),t_[3],t_[4]*100,t_[5].encode()))
    f.write(struct.pack('<2i',upper,lower))
    raw=f.getvalue();open(out,'wb').write(struct.pack('<i',len(raw))+zlib.compress(raw,9))
# The pit lane from the lap and back to it, for pit stops: x, y, z in centimetres every metre.
np.savetxt(out.replace('Ahvenisto.track','AhvenistoPit.csv'),cm(np.c_[pit.P,pit.z]),'%.1f',',')
print('%d triangles, %d boxes, %d trees, %d brake zones, %.1f MB'%(total,len(BOX),len(TREE),len(slow),os.path.getsize(out)/1e6))
if os.environ.get('PREVIEW'):
    k=1.6;gy,gx=np.gradient(H,CELL);sh=np.clip(.55+(gx-gy)*.7,.1,1)
    im=Image.fromarray((np.stack([sh*(.45+.2*~wood.reshape(nx,ny)),sh*.75,sh*.4],-1)*255).astype('uint8')[::-1]).resize((int(SIZE[1]*k),int(SIZE[0]*k)),1);dr=ImageDraw.Draw(im)
    X=lambda p:(p[1]*k,(SIZE[0]-p[0])*k)
    for r,cl in ((access,(180,180,180)),(pit,(90,160,255)),(track,(40,40,45))): dr.line([X(p) for p in r.P]+([X(r.P[0])] if r.loop else []),fill=cl,width=int(2*r.half.mean()*k))
    dr.polygon([X(p) for p in PADDOCK],outline=(255,255,0))
    for b in BOX:
        p=X(b[1:3]);dr.point(p,fill={0:(255,255,255),7:(255,0,255)}.get(b[0],(255,160,0)))
    for a in range(0,N,100): dr.text(X(P[a]),'%d %.0f'%(a,z[a]),fill=(255,255,0))
    im.save(os.environ['PREVIEW'])
