"""Build the land around the airport from the maps download.py fetched.

Writes Content/Land/Helsinki.land for the game (Land.cpp reads it) and the pictures land_assets.py imports. Metres, x north, y east.
The airport, the home, the circuit and the lake road are the game's own: around them the real land levels out to height 0."""
import glob,json,os,struct,sys,zlib
from concurrent.futures import ProcessPoolExecutor
import numpy as np
from PIL import Image,ImageDraw
from scipy import ndimage as nd
from shapely.geometry import LineString,Polygon,MultiPolygon,box
from shapely.ops import split
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from rasters import Raster,to_game,geographic,ROOT
HOME=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')
X0,Y0,CELL,SIDE=-26000.,-14000.,10.,4096          # the detailed square
OX,OY,OCELL,OSIDE=-46480.,-34480.,40.,2048       # and the coarser land around it
TILE=256
DATUM=38.                                        # metres above the sea where the airport stands
smooth=lambda t:(lambda t:t*t*(3-2*t))(np.clip(t,0,1))

# --- the game's own ground ------------------------------------------------------------
def own():
    """Cells of 40 m, true where the game's own ground stays."""
    n=SIDE*10//400*1;n=int(SIDE*CELL/40);m=np.zeros((n,n),bool)
    cx=X0+40*np.arange(n)+20;cy=Y0+40*np.arange(n)+20;gx,gy=np.meshgrid(cx,cy,indexing='ij')
    def rect(a,b,c,d): m[(gx>a)&(gx<b)&(gy>c)&(gy<d)]=True
    def way(P,wide):
        for x,y in P: 
            i0,j0=int((x-wide-X0)//40),int((y-wide-Y0)//40);k=int(wide//20)+3
            s=np.s_[i0:i0+k,j0:j0+k];m[s]|=(gx[s]-x)**2+(gy[s]-y)**2<wide*wide
    rect(-620,720,-760,80);rect(-420,3440,6000,6620);rect(-420,1500,5850,6100)
    rect(-1420,-470,5810,6330);rect(-620,-200,6100,6330);rect(-1160,-340,6120,6330)
    rect(-200,720,4940,6010)
    y=np.arange(320,6101,10.);t=(y-320)/5780;s=np.sin(t*np.pi)
    way(np.c_[-340*(.5-.5*np.cos(t*np.pi))+s*s*(137*np.sin(4*np.pi*t)+47*np.sin(8*np.pi*t)),y][::4],150)
    m[((gx-445)/500)**2+((gy-3980)/720)**2<1]=True
    K=np.array([(-966,6243.5),(-1350,6250),(-1710,6300),(-2140,5980),(-2740,5910),(-3100,5560),(-3460,5630),(-3980,5250),(-4290,5150),(-4610,5150)])
    for i in range(9):
        a,b=K[i],K[i+1];u=b-a if i==0 else (b-K[i-1])/2;v=b-a if i==8 else (K[i+2]-a)/2;t=np.linspace(0,1,24)[:,None]
        way((2*t**3-3*t**2+1)*a+(t**3-2*t**2+t)*u+(3*t**2-2*t**3)*b+(t**3-t**2)*v,130)
    r=np.hypot((gx+5200)/(590+130),(gy-5150)/(815+130));m[r<1]=True
    # The circuit's access road.
    rect(-360,60,5940,6030)
    return m
def rectangles(mask):
    """The fewest cells first: runs along y, stretched over the rows that repeat them."""
    out=[];open_={}
    for i in range(mask.shape[0]+1):
        row=np.r_[False,mask[i],False].astype(np.int8) if i<mask.shape[0] else np.zeros(mask.shape[1]+2,np.int8)
        d=np.diff(row);runs=set(zip(np.flatnonzero(d==1).tolist(),np.flatnonzero(d==-1).tolist()))
        for r in [r for r in open_ if r not in runs]: out.append((open_.pop(r),i,*r))
        for r in runs: open_.setdefault(r,i)
    return [(X0+40*a,X0+40*b,Y0+40*c,Y0+40*d) for a,b,c,d in out]

# --- triangles ------------------------------------------------------------------------
def rtin(h,error_scale,tolerance,tile):
    """Right-angled triangles, split wherever the land leaves them by more than the tolerance. No cracks, and none crosses a tile."""
    n=h.shape[0]-1;err=np.zeros_like(h,np.float32);step=1
    while step<n:
        s=step;w=2*s
        for axis in (0,1):                       # the middles of edges
            a,b=(slice(s,None,w),slice(0,None,w))[::1 if axis==0 else -1]
            here=h[a,b];lo=h[0:n:w,::w] if axis==0 else h[::w,0:n:w];hi=h[w::w,::w] if axis==0 else h[::w,w::w]
            e=np.abs(here-(lo+hi)/2)*error_scale[a,b]
            if s>1:
                q=s//2;pad=np.pad(err,q,constant_values=0)
                for di in (-q,q):
                    for dj in (-q,q):
                        i=np.arange(n+1)[a]+di+q;j=np.arange(n+1)[b]+dj+q;e=np.maximum(e,pad[np.ix_(i,j)])
            if s>=tile: e[:]=1e9
            err[a,b]=e
        c=slice(s,None,w);a,b=np.meshgrid(np.arange(n//w),np.arange(n//w),indexing='ij');even=(a+b)%2==0
        p=h[0:n:w,0:n:w]+h[w::w,w::w];q=h[w::w,0:n:w]+h[0:n:w,w::w]
        e=np.abs(h[c,c]-np.where(even,p,q)/2)*error_scale[c,c]
        idx=np.arange(s,n,w)
        for di,dj in ((-s,0),(s,0),(0,-s),(0,s)): e=np.maximum(e,err[np.ix_(idx+di,idx+dj)])
        if w>tile: e[:]=1e9
        err[c,c]=e;step=w
    # What the triangles make of every point of the grid.
    m=h.copy();step=n
    while step>1:
        s=step//2;c=slice(s,None,step)
        a,b=np.meshgrid(np.arange(n//step),np.arange(n//step),indexing='ij');even=(a+b)%2==0
        mean=np.where(even,m[0:n:step,0:n:step]+m[step::step,step::step],m[step::step,0:n:step]+m[0:n:step,step::step])/2
        m[c,c]=np.where(err[c,c]>tolerance,h[c,c],mean)
        # The middles of this square's edges halve lines between its corners.
        for e,v in (((c,slice(0,None,step)),(m[0:n:step,::step]+m[step::step,::step])/2),((slice(0,None,step),c),(m[::step,0:n:step]+m[::step,step::step])/2)):
            m[e]=np.where(err[e]>tolerance,h[e],v)
        step=s
    live=[np.array([[0,0,n,n,n,0],[n,n,0,0,0,n]],np.int32)];done=[]
    T=live[0]                                    # hypotenuse a-b, right angle c
    while len(T):
        ax,ay,bx,by,cx,cy=T.T;mx,my=(ax+bx)//2,(ay+by)//2
        last=np.abs(ax-cx)+np.abs(ay-cy)<=1;go=~last
        go[go]&=err[mx[go],my[go]]>tolerance
        done.append(T[~go]);S=T[go];mx,my=mx[go],my[go]
        T=np.concatenate([np.c_[S[:,4],S[:,5],S[:,0],S[:,1],mx,my],np.c_[S[:,2],S[:,3],S[:,4],S[:,5],mx,my]])
    return np.concatenate(done),m

# --- buildings ------------------------------------------------------------------------
def boxes(job):
    """A footprint as up to eight upright boxes."""
    ring,info=job
    try: shape=Polygon(ring).buffer(0)
    except Exception: return []
    if isinstance(shape,MultiPolygon): shape=max(shape.geoms,key=lambda g:g.area)
    if shape.is_empty or shape.area<28: return []
    shape=Polygon(shape.exterior).simplify(.6)
    def fit(p): r=p.minimum_rotated_rectangle;return r if r.geom_type=='Polygon' else None
    parts=[];todo=[(shape,0)]
    while todo:
        p,deep=todo.pop();r=fit(p)
        if r is None or p.area<14: continue
        if deep<3 and p.area<.80*r.area and p.area>90:
            c=np.array(p.exterior.coords)[:-1]
            if p.exterior.is_ccw is False: c=c[::-1]
            a,b=c-np.roll(c,1,0),np.roll(c,-1,0)-c;reflex=np.flatnonzero(a[:,0]*b[:,1]-a[:,1]*b[:,0]<-1e-6)
            best=None
            for i in reflex[:14]:
                for d in (a[i],b[i]):
                    d=d/max(np.hypot(*d),1e-6)*500
                    try: bits=[g for g in split(p,LineString([c[i]-d,c[i]+d])).geoms if g.area>1]
                    except Exception: continue
                    if len(bits)<2: continue
                    waste=sum(fit(g).area if fit(g) is not None else 0 for g in bits)
                    if best is None or waste<best[0]: best=(waste,bits)
            if best and best[0]<.95*r.area: todo+=[(g,deep+1) for g in best[1]];continue
        q=np.array(r.exterior.coords);u,v=q[1]-q[0],q[2]-q[1];L,W=np.hypot(*u),np.hypot(*v)
        if L<W: u,L,W=v,W,L
        if W<2.5: continue
        s=(p.area/r.area)**.5 if deep==0 and p.area<.8*r.area else 1
        m=q[:4].mean(0);parts.append((m[0],m[1],np.degrees(np.arctan2(u[1],u[0]))%180,L*s,W*s)+info)
    return parts

def waters(h,kind,cell):
    sea=(h<.3)&((kind==49)|(kind>=44)&(kind<=48));lab,n=nd.label(sea|(kind==49)&(h<1));size=nd.sum_labels(np.ones_like(h),lab,np.arange(n+1))
    sea=(size>3e5/cell**2*10)[lab]&(lab>0);lake=(kind==48)&~nd.binary_dilation(sea,iterations=2)&(h>=.3)
    level=np.full(h.shape,np.nan,np.float32);level[sea]=0.
    lab,n=nd.label(lake)
    if n:
        ids=np.arange(1,n+1);z=nd.median(h,lab,ids);big=nd.sum_labels(np.ones_like(h),lab,ids)*cell*cell>9000
        for k,(z_,s) in enumerate(zip(z,nd.find_objects(lab)),1):
            if not big[k-1]: continue
            # The lake is as level as the survey found it: what lies within a hand of the middle of the class.
            grow=tuple(slice(max(0,a.start-6),a.stop+6) for a in s);body=lab[grow]==k
            near=nd.binary_dilation(body,iterations=5)&(np.abs(h[grow]-z_)<.12)
            bits,_=nd.label(near|body&(h[grow]<z_+.3));keep=np.unique(bits[body&(bits>0)])
            if len(keep): level[grow][np.isin(bits,keep)&np.isnan(level[grow])]=z_
    return level
def bed(h,level,cell):
    wet=~np.isnan(level);d=nd.distance_transform_edt(wet)*cell
    near=nd.distance_transform_edt(~wet,return_indices=True);z=level[tuple(near[1])]
    dry=near[0]*cell
    h=np.where(wet,z-np.minimum(7,.25+.06*d),np.maximum(h,z+np.minimum(.35,.12+.012*dry)*(dry<60)-1e3*(dry>=60)))
    return h.astype(np.float32),d.astype(np.float32),dry.astype(np.float32)
def normals(h,cell):
    gx_,gy_=np.gradient(nd.gaussian_filter(h,1.),cell);l=np.sqrt(1+gx_**2+gy_**2);return -gx_/l,-gy_/l
def cut(tiles,T,h,level,reach,cell,x0,y0,tile):
    nx,ny=normals(h,cell);key=(T[:,0::2].min(1)//tile)*1000+T[:,1::2].min(1)//tile;order=np.argsort(key,kind='stable');T=T[order];key=key[order]
    for k,s,e in zip(*np.unique(key,return_index=True),np.r_[np.unique(key,return_index=True)[1][1:],len(key)]):
        t=T[s:e];i0,j0=k//1000*tile,k%1000*tile;v=t.reshape(-1,3,2).reshape(-1,2);ids,back=np.unique(v[:,0]*10000+v[:,1],return_inverse=True)
        i,j=ids//10000,ids%10000;f=back.reshape(-1,3);assert len(ids)<65536
        # Wound so that they face up in Unreal's left-handed axes.
        a,b,c=[np.c_[i[f[:,q]],j[f[:,q]]] for q in range(3)];turn=(b-a)[:,0]*(c-a)[:,1]-(b-a)[:,1]*(c-a)[:,0]
        f=np.where((turn>0)[:,None],f[:,[0,2,1]],f)
        z=h[i,j]
        # Water lies over every triangle that dips below it.
        L=np.full(len(f),np.nan,np.float32);wetv=level[i,j]
        for q in range(3): L=np.fmax(L,wetv[f[:,q]])
        pool=np.flatnonzero(~np.isnan(L)&(z[f].min(1)<L));wf=f[pool];wl=L[pool]
        pairs=wf.reshape(-1).astype(np.int64)*4000003+np.round(np.repeat(wl,3)*100).astype(np.int64)+2000000
        wid,first,wback=np.unique(pairs,return_index=True,return_inverse=True)
        tiles.append((cell,x0+i0*cell,y0+j0*cell,i-i0,j-j0,z,nx[i,j],ny[i,j],f,wf.reshape(-1)[first],np.repeat(wl,3)[first],reach[i,j][wf.reshape(-1)[first]],wback.reshape(-1)))
def write_tiles(P,A,tiles,inner):
    P('i',len(tiles));P('i',inner);total=0
    for cell_,x,y,i,j,z,nx,ny,f,wv,wl,wr,wi in tiles:
        P('fffiiii',cell_,x,y,len(i),f.size,len(wv),wi.size);total+=len(i)
        A(i.astype('<u2'));A(j.astype('<u2'));A(np.round(z*100).astype('<i2'));A(np.round(nx*127).astype('i1'));A(np.round(ny*127).astype('i1'));A(f.astype('<u2'))
        A(wv.astype('<u2'));A(np.round(wl*100).astype('<i2'));A(np.clip(wr,0,255).astype('u1'));A(wi.astype('<u2'))
    print(len(tiles),'tiles',total,'corners')
def pave(P,A,ways,lift):
    P('i',len(ways));laid=[];knots={}
    for k,wide_,one,bridge,q,z in ways:
        # A road runs on a low bank, clear of the coarser triangles beside it.
        if not bridge:
            d=np.gradient(q,axis=0);d=np.c_[-d[:,1],d[:,0]]/np.maximum(np.hypot(*d.T),1e-6)[:,None]*wide_/2
            ground=np.maximum(np.maximum(lift(q-d),lift(q+d)),lift(q));z=np.maximum(z,ground)
            if len(q)>4: z=np.maximum(nd.gaussian_filter1d(z,1.5,mode='nearest'),ground)
            # Creases of the ground between the points must not come through.
            T4=np.arange((len(q)-1)*4+1)/4;I4=np.arange(len(q));q4=np.c_[np.interp(T4,I4,q[:,0]),np.interp(T4,I4,q[:,1])];d4=np.c_[np.interp(T4,I4,d[:,0]),np.interp(T4,I4,d[:,1])]
            over=np.maximum(np.maximum(lift(q4-d4*1.05),lift(q4+d4*1.05)),lift(q4))-np.interp(T4,I4,z);piece=np.zeros(len(q)-1)
            for n in range(4): piece=np.maximum(piece,over[n:-1:4][:len(piece)])
            piece=np.maximum(piece,np.maximum(over[1::4][:len(piece)],over[4::4][:len(piece)]));piece=np.maximum(piece,0)
            z=z+np.maximum(np.r_[piece,0],np.r_[0,piece])+.08
        laid.append((k,wide_,one,bridge,q,z))
        for e in (0,-1): c=tuple(np.round(q[e]).astype(int));knots[c]=max(knots.get(c,-1e9),z[e])
    for k,wide_,one,bridge,q,z in laid:
        # Roads that meet do so at one height.
        run=np.r_[0,np.cumsum(np.hypot(*np.diff(q,axis=0).T))]
        for e,s in ((0,run),(-1,run[-1]-run)): z=z+(knots[tuple(np.round(q[e]).astype(int))]-z[e])*np.clip(1-s/min(25,max(run[-1],1)),0,1)
        # Straight pieces need few points.
        keep=[0];
        for n in range(1,len(q)-1):
            a=keep[-1];d=q[n+1]-q[a];L=np.hypot(*d);r=np.arange(a+1,n+1);t=((q[r]-q[a])@d)/max(L*L,1e-6)
            off=np.abs(d[0]*(q[r]-q[a])[:,1]-d[1]*(q[r]-q[a])[:,0])/max(L,1e-6);dz=np.abs(z[r]-(z[a]+(z[n+1]-z[a])*t))
            if off.max()>.12 or dz.max()>.05 or L>(48 if k<5 else 90): keep.append(n)
        keep.append(len(q)-1);q,z=q[keep],z[keep]
        P('BBBBi',k,int(one),int(bridge),int(round(wide_*10)),len(q));A(np.round(q*20).astype('<i4'));A(np.round(z*100).astype('<i2'))
    print('roads %.0f km'%sum(np.hypot(*np.diff(w[4],axis=0).T).sum()/1e3 for w in ways))
def sample(q,step=8.):
    s=np.r_[0,np.cumsum(np.hypot(*np.diff(q,axis=0).T))];n=max(1,int(np.ceil(s[-1]/step)));t=np.linspace(0,s[-1],n+1)
    return np.c_[np.interp(t,s,q[:,0]),np.interp(t,s,q[:,1])]
def raise_houses(P,A,keep,lift):
    with ProcessPoolExecutor(6) as pool: parts=[p for r in pool.map(boxes,keep,chunksize=400) for p in r]
    B=np.array(parts,float);print(len(keep),'kept,',len(B),'boxes')
    x,y,yaw,L,W,use,floors,face,year=B.T;area=L*W;dice=np.random.default_rng(7).random(len(B))
    # What the register leaves out: small houses have one or two storeys, sheds one, halls are tall for their one.
    small=(area<230)&np.isin(use,(101,102,0,107,999999999))|(area<160)
    floors=np.where(floors>0,floors,np.where(small,1+(area>70)*(dice<.62),np.where(area>1500,2,np.where(area>500,2+(dice<.4),2))))
    shed=(area<45)&(use!=103)
    high=np.where(shed,2.6,np.where((use==106)|(area>2500)&(floors<3),np.clip(5+area**.5*.05,6,14),floors*3.05+.6))
    gable=(floors<=3)&(W<16)&(area<700)&~((use==104)&(dice<.6)|(use==106))&~((year>1958)&(year<1978)&(dice<.55)|(year<1958)&(floors>3))
    skin=np.where(use==106,5,np.where(small|shed,(dice*997%1*3).astype(int),np.where(face==3,4,3+(dice*311%1<.33))))      # 0-2 timber, 3 plaster, 4 brick, 5 sheet
    # Stand on the lowest corner.
    c,s=np.cos(np.radians(yaw)),np.sin(np.radians(yaw));z=np.full(len(B),1e9);top=np.full(len(B),-1e9)
    for a in (-.5,0,.5):
        for b in (-.5,0,.5):
            q=lift(np.c_[x+c*L*a-s*W*b,y+s*L*a+c*W*b]);z=np.minimum(z,q);top=np.maximum(top,q)
    high=high+np.clip(top-z,0,5)*.8
    rec=np.zeros(len(B),np.dtype([('x','<i4'),('y','<i4'),('z','<i2'),('yaw','<u2'),('l','<u2'),('w','<u2'),('h','<u2'),('kind','u1'),('skin','u1')]))
    rec['x'],rec['y'],rec['z']=np.round(x*20),np.round(y*20),np.round(z*100);rec['yaw']=np.round(yaw/180*65535);rec['l'],rec['w'],rec['h']=np.round(L*20),np.round(W*20),np.round(high*50)
    rec['kind'],rec['skin']=gable,skin;rec=rec[np.lexsort((rec['y']//51200,rec['x']//51200))]
    P('i',len(rec));A(rec)
CLASS={'motorway':(0,10.5),'trunk':(1,9.5),'primary':(2,8.5),'secondary':(3,8),'tertiary':(4,7),'unclassified':(5,6),'residential':(6,5.5)}

def main():
    out=[];P=lambda f,*a:out.append(struct.pack('<'+f,*a));A=lambda a:out.append(a.tobytes())
    gx=X0+CELL*np.arange(SIDE+1);gy=Y0+CELL*np.arange(SIDE+1);G=np.meshgrid(gx,gy,indexing='ij')
    O=np.meshgrid(OX+OCELL*np.arange(OSIDE+1),OY+OCELL*np.arange(OSIDE+1),indexing='ij')
    dem=Raster('km10',10);wide=Raster('km10',50,'w');cor=Raster('corine',10);corw=Raster('corine',20,'w')
    for r in (dem,wide): r.data[(r.data<-50)|~np.isfinite(r.data)]=.24
    h=dem.at(*G).astype(np.float32);H=wide.at(*O).astype(np.float32);kind=cor.at(*G,0).astype(np.uint8);K=corw.at(*O,0).astype(np.uint8)
    core=own();c10=np.zeros((SIDE+1,SIDE+1),bool)
    c10[:-1,:-1]=np.kron(core,np.ones((4,4),bool))
    # The edge of the last cell belongs to it too.
    c10[1:]|=c10[:-1].copy();c10[:,1:]|=c10[:,:-1].copy()
    away=nd.distance_transform_edt(~c10)*CELL
    ring=(away>200)&(away<450);print('land round the core %.1f m above the sea, 5-95%%: %s'%(np.median(h[ring]),np.percentile(h[ring],[5,95])))
    # --- water
    level=waters(h,kind,CELL);LEVEL=waters(H,K,OCELL)
    level[away<470]=np.nan
    h,reach,dry=bed(h,level,CELL);H,REACH,DRY=bed(H,LEVEL,OCELL)
    print('water %.0f km2, lakes %d'%((~np.isnan(level)).mean()*(SIDE*CELL/1e3)**2,nd.label(level>0)[1]))
    h-=DATUM;H-=DATUM;level-=DATUM;LEVEL-=DATUM
    w=smooth(away/460);h=h*w-.03*(1-w)
    # --- roads
    places=json.load(open(os.path.join(ROOT,'places.json'),encoding='utf-8'))['elements']
    lonlat=lambda e:np.array(to_game(*geographic(np.array([p['lat'] for p in e['geometry']]),np.array([p['lon'] for p in e['geometry']])))).T
    airport=max((lonlat(e) for e in places if e['tags'].get('aeroway')=='aerodrome' and 'geometry' in e),key=lambda p:Polygon(p).area)
    def paint(poly,grow=0):
        im=Image.new('1',(SIDE+1,SIDE+1));ImageDraw.Draw(im).polygon([((y-Y0)/CELL,(x-X0)/CELL) for x,y in poly],1);m=np.array(im)
        return nd.binary_dilation(m,iterations=grow) if grow else m
    field=paint(airport,6)
    cell=lambda x,y:(np.clip(((np.asarray(x)-X0)/CELL+.5).astype(int),0,SIDE),np.clip(((np.asarray(y)-Y0)/CELL+.5).astype(int),0,SIDE))
    inside=lambda x,y,m=0:(x>X0+m)&(x<X0+SIDE*CELL-m)&(y>Y0+m)&(y<Y0+SIDE*CELL-m)
    ways=[];seen=set()
    lift=lambda q:nd.map_coordinates(h,[(q[:,0]-X0)/CELL,(q[:,1]-Y0)/CELL],order=1,mode='nearest')
    closed=away<25
    for f in sorted(glob.glob(os.path.join(ROOT,'roads_*.json'))):
        for e in json.load(open(f,encoding='utf-8'))['elements']:
            t=e['tags'];name=t['highway'];link=name.endswith('_link')
            if e['id'] in seen or t.get('tunnel') in ('yes','covered') or t.get('area')=='yes': continue
            seen.add(e['id']);k,wide_=CLASS[name.replace('_link','')]
            one=t.get('oneway')=='yes' or name=='motorway' or t.get('junction')=='roundabout'
            if link: k,wide_=max(k,2),6.
            elif not one: wide_={0:14,1:11}.get(k,wide_)
            elif k>1: wide_=6.5 if t.get('lanes','2')!='1' else 4.5
            q=sample(lonlat(e));ok=inside(q[:,0],q[:,1],30)&~closed[cell(q[:,0],q[:,1])]&~field[cell(q[:,0],q[:,1])]
            d=np.diff(np.r_[False,ok,False].astype(int))
            for a,b in zip(np.flatnonzero(d==1),np.flatnonzero(d==-1)):
                if b-a>1: ways.append([k,wide_,bool(one or link),t.get('bridge') not in (None,'no'),q[a:b]])
    # Join the game's own roads to the nearest real ones.
    ends=np.array([(*p,k) for k,w_,o,b,q in ways if 2<k<6 and not b for p in q])
    for at,way in (((-504,-280),(-1,0)),((456,-280),(1,0)),((-5790,5150),(-1,0))):
        d=ends[:,:2]-at;far=np.hypot(*d.T);good=(d@np.array(way)>.55*far)&(far>470)&(far<4000)&(np.isnan(level[cell(ends[:,0],ends[:,1])]))
        g=ends[good][np.argmin(far[good]),:2];a=np.array(at,float);u=np.array(way,float);L=np.hypot(*(g-a));t=np.linspace(0,1,60)[:,None]
        c1,c2=a+u*L*.45,g-u*L*.12;q=(1-t)**3*a+3*(1-t)**2*t*c1+3*(1-t)*t*t*c2+t**3*g
        ways.append([4,7.,False,False,sample(q)]);print('joined',at,'to',g.round(),'%.0f m'%L)
    burn=np.zeros_like(h);mass=np.zeros_like(h)
    for w_ in ways:
        k,wide_,one,bridge,q=w_;z=lift(q);n=len(q)
        if bridge: z=np.linspace(z[0],z[-1],n)
        elif k<5 and n>6: z=nd.gaussian_filter1d(z,3.5,mode='nearest')
        w_.append(z.astype(np.float32))
        if bridge or k>4: continue
        half=wide_/2+3
        for di in range(-2,3):
            for dj in range(-2,3):
                i,j=cell(q[:,0],q[:,1]);i,j=np.clip(i+di,0,SIDE),np.clip(j+dj,0,SIDE)
                d=np.hypot(X0+i*CELL-q[:,0],Y0+j*CELL-q[:,1]);m=np.clip((half+9-d)/9,0,1)
                np.add.at(burn,(i,j),m*(z-.1));np.add.at(mass,(i,j),m)
    m=np.clip(mass,0,1)*(np.isnan(level))*w
    h=np.where(mass>0,h*(1-m)+burn/np.maximum(mass,1e-6)*m,h).astype(np.float32)
    # --- the mesh
    scale=np.ones_like(h);scale[mass>.3]=2.;scale[(reach>0)&(reach<30)|(dry>0)&(dry<30)]=4.;scale[reach>120]=.2
    scale*=np.where(w<.999,1.5,1)
    # Below the game's own ground lies nothing to be seen.
    under=nd.binary_erosion(c10,np.ones((3,3)));h=np.where(under,-.8,h)
    scale[under]=0;edge=c10&~under
    scale[edge]=40
    T,h=rtin(h,scale,1.9,TILE);print('triangles',len(T))
    SC=np.ones_like(H);SC[(REACH>0)&(REACH<100)|(DRY>0)&(DRY<100)]=3;SC[REACH>400]=.1
    U,H=rtin(H,SC,6.,128)
    mid=(U[:,0::2].mean(1),U[:,1::2].mean(1));a=int((X0-OX)/OCELL);b=int((Y0-OY)/OCELL);n=int(SIDE*CELL/OCELL)
    U=U[~((mid[0]>a)&(mid[0]<a+n)&(mid[1]>b)&(mid[1]<b+n))];print('outer triangles',len(U))
    P('4s',b'LND1');P('f',DATUM)
    R=rectangles(core);P('i',len(R));A(np.array(R,np.float32));print('own ground: %d rectangles, %.1f km2'%(len(R),core.sum()*.0016))
    tiles=[]
    cut(tiles,T,h,level,reach,CELL,X0,Y0,TILE);inner=len(tiles);cut(tiles,U,H,LEVEL,REACH,OCELL,OX,OY,128)
    write_tiles(P,A,tiles,inner)
    # --- roads, lying on the triangles
    pave(P,A,ways,lift)
    # --- buildings
    jobs=[];mark=Image.new('1',(SIDE+1,SIDE+1));pen=ImageDraw.Draw(mark)
    for f in sorted(glob.glob(os.path.join(ROOT,'hsy_*.json'))):
        for a in json.load(open(f,encoding='utf-8'))['features']:
            p=a['properties'];use=p['kayttark'] or 0;floors=p['kerrosten_lkm'] or 0
            shape=a['geometry']
            for poly in ([] if not shape else shape['coordinates'] if shape['type']=='MultiPolygon' else [shape['coordinates']] if shape['type']=='Polygon' else []):
                q=np.array(to_game(*np.array(poly[0])[:,:2].T)).T
                jobs.append((q,(use,floors if 0<floors<60 else 0,p['julkisivu'] or 0,p['kavu'] or 0)))
                pen.polygon([((y-Y0)/CELL,(x-X0)/CELL) for x,y in q],1)
    known=nd.binary_dilation(np.array(mark),iterations=3);count=len(jobs);have=set()
    for f in sorted(glob.glob(os.path.join(ROOT,'houses_*.json'))):
        for e in json.load(open(f,encoding='utf-8'))['elements']:
            if e['id'] in have or len(e.get('geometry',()))<4: continue
            have.add(e['id']);q=lonlat(e);m=q.mean(0)
            if known[tuple(int(c) for c in cell(*m))]: continue
            t=e['tags'];b=t['building']
            try: floors=int(float(t.get('building:levels','0')))
            except ValueError: floors=0
            jobs.append((q,({'apartments':103,'industrial':106,'warehouse':106,'retail':104,'commercial':104,'office':104,'school':105}.get(b,101),floors,0,0)))
    road=np.zeros((SIDE+1,SIDE+1),bool)
    print(count,'surveyed buildings,',len(jobs)-count,'from OpenStreetMap',flush=True)
    keep=[]
    for q,info in jobs:
        m=q.mean(0)
        if inside(m[0],m[1],60):
            c=tuple(int(v) for v in cell(*m))
            if away[c]>45 and not field[c] and np.isnan(level[c]): keep.append((q,info))
    raise_houses(P,A,keep,lift)
    # --- trees
    built=Image.new('1',(SIDE+1,SIDE+1));pen=ImageDraw.Draw(built)
    for k,wide_,one,bridge,q,z_ in ways: pen.line([((b-Y0)/CELL,(a-X0)/CELL) for a,b in q],1,3 if k<3 else 2)
    built=np.array(built)
    cover=Raster('latvuspeitto',20);cover.data=np.where(cover.data>100,0,cover.data);tall=Raster('kasvillisuudenkorkeus',20);tall.data=np.where(tall.data>=250,0,tall.data)
    n=int(SIDE*CELL/64);tx=X0+64*(np.arange(n)+.5);ty=Y0+64*(np.arange(n)+.5);F=np.meshgrid(tx,ty,indexing='ij')
    grow=[(-16,-16),(-16,16),(16,-16),(16,16)]
    mean=lambda r:np.mean([r.at(F[0]+a,F[1]+b) for a,b in grow],0)
    canopy,height=mean(cover),mean(tall)/10
    vol=[]
    for name in ('mvmimanty','mvmikuusi','mvmikoivu'):
        r=Raster(name,20);r.data=np.where((r.data<0)|(r.data>2000),-1,r.data);v=r.data.astype(np.float32);ok=v>=0
        # Towns have no forest inventory: take the nearest that has.
        near=nd.distance_transform_edt(~ok,return_distances=False,return_indices=True);r.data=v[tuple(near)];vol.append(mean(r))
    main_=np.argmax(np.array(vol)*np.array([1,1,1.5])[:,None,None],0)
    ci=cell(F[0],F[1]);street=nd.uniform_filter(built.astype(np.float32),5)[ci]
    # Where the real airport lies: woods, meadows and fields like those around it, but none below the approaches of the game's runway.
    airport_=nd.binary_dilation(field[ci],iterations=2);r=np.random.default_rng(11);patch=lambda k:nd.zoom(r.normal(size=(n//k+3,n//k+3)),k,order=3)[:n,:n]
    wild=patch(9)+.6*patch(4);birch=patch(6)
    clear=(np.abs(F[1]-6400)<260)&(F[0]>-1500)&(F[0]<4600)
    canopy=np.where(airport_,np.where((wild>.05)&~clear,45,np.where((wild>-.12)&~clear,20,0)),canopy);height=np.where(airport_,13+2*birch,height)
    main_=np.where(airport_,np.where(birch>.5,2,np.where(birch>-.4,1,0)),main_)
    free=(away[ci]>50)&np.isnan(level[ci])&(dry[ci]>25)
    wood=np.zeros((n,n),np.uint8);forest=(kind[ci]>=23)&(kind[ci]<=28);dense=free&((canopy>33)|forest&(canopy>22))&(street<.12);thin=free&~dense&(canopy>13)&(street<.35)
    wood[dense]=main_[dense]+1;wood[thin]=np.where(main_[thin]==1,2,main_[thin])+5
    wood|=(np.clip(np.round((height-6)/14*7),0,7).astype(np.uint8)<<4)
    wood[(wood&15)==0]=0
    P('i',n);A(wood);print('groves %d dense, %d thin; pine %.0f%% spruce %.0f%% birch %.0f%%'%(dense.sum(),thin.sum(),*[100*(main_[dense]==k).mean() for k in range(3)]))
    names=[(e['tags'].get('name',''),*to_game(*geographic(e['lat'],e['lon'])),e['tags']['place']) for e in places if e['type']=='node']
    names=[(a,x_,y_,{'city':0,'town':1}.get(p,2 if p in('suburb','village') else 3)) for a,x_,y_,p in names if a and inside(x_,y_) and away[tuple(int(v) for v in cell(x_,y_))]>200]
    P('i',len(names))
    for a,x_,y_,r in names: b=a.encode()[:60];P('ffii',x_,y_,r,len(b));out.append(b)
    # --- the ground from above: the satellite's picture, with grass where the game has its own ground and where the real airport lies
    Image.MAX_IMAGE_PIXELS=None;photo=Raster('sentinel2-rgb',10);photow=Raster('sentinel2-rgb',20,'w');turf=np.array([.084,.125,.036]);r=np.random.default_rng(3)
    os.makedirs(os.path.join(HOME,'Intermediate','Land'),exist_ok=True)
    for name,ras,x_,y_,step,n_ in (('T_LandPhoto',photo,X0,Y0,10,4096),('T_LandWide',photow,OX,OY,40,2048)):
        g_=np.meshgrid(x_+step*(np.arange(n_)+.5),y_+step*(np.arange(n_)+.5),indexing='ij');c=ras.at(*g_)/10000*1.25
        if step==10:
            over=np.clip(1-away[:-1,:-1]/170,0,1);over=np.maximum(over,nd.gaussian_filter(field[:-1,:-1].astype(np.float32),4))
            rough=sum(a*nd.zoom(r.normal(size=(n_//k+2,n_//k+2)).astype(np.float32),k,order=1)[:n_,:n_] for k,a in ((64,.10),(16,.07),(4,.05)))
            green=nd.zoom((((wood&15)>0)&((wood&15)<5)&airport_).astype(np.float32),6.4,order=1)[:n_,:n_]
            green=np.pad(green,((0,n_-green.shape[0]),(0,n_-green.shape[1])),mode='edge')[...,None]
            c=c*(1-over[...,None])+(turf*(1-green)+np.array([.022,.043,.018])*green)*(1+rough[...,None])*over[...,None]
        # Water is darker than its woods from above: a little blue tells them apart on the map.
        wet=nd.gaussian_filter(((reach if step==10 else REACH)[:n_,:n_]>0).astype(np.float32),.6)[...,None];c=c*(1-wet)+np.array([.022,.072,.115])*wet
        c=np.clip(c,0,1);c=np.where(c<.0031308,c*12.92,1.055*c**(1/2.4)-.055)
        # Across is north, down is east.
        Image.fromarray((c.transpose(1,0,2)*255+.5).astype('u1')).save(os.path.join(HOME,'Intermediate','Land',name+'.jpg'),quality=93,subsampling=0)
    raw=b''.join(out);path=os.path.join(HOME,'Content','Land');os.makedirs(path,exist_ok=True)
    with open(os.path.join(path,'Helsinki.land'),'wb') as f: f.write(struct.pack('<i',len(raw))+zlib.compress(raw,9))
    print('%.1f MB, %.1f packed'%(len(raw)/1e6,os.path.getsize(os.path.join(path,'Helsinki.land'))/1e6))
    np.savez_compressed(os.path.join(ROOT,'built.npz'),field=field,away=away.astype(np.float32),kind=kind,level=level,h=h,canopy=canopy)
if __name__=='__main__': main()
