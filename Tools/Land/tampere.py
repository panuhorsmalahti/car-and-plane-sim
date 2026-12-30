"""Build Tampere-Pirkkala airport, the 20 km around it and the country between it and Helsinki, from the maps download.py fetched.

Writes Content/Land/Tampere.land (read by Land.cpp), Content/Land/Pirkkala.field (Pirkkala.cpp) and pictures for land_assets.py.
Metres in the game's axes, x north and y east. The runway is the surveyed one of the Finnish AIP, laid on an even slope between its ends."""
import glob,json,os,struct,zlib
import numpy as np
from PIL import Image,ImageDraw
from scipy import ndimage as nd
from shapely.geometry import LineString,Polygon,Point,box
from shapely.ops import unary_union
import shapely
import helsinki as land
from helsinki import DATUM,HOME,ROOT,CLASS,smooth,waters,bed,normals,cut,write_tiles,pave,sample,raise_houses,rtin
from rasters import Raster,to_game,geographic
X0,Y0,CELL,SIDE=114240.,-76360.,10.,2048            # around the airport
OX,OY,OCELL,OSIDE=0.,-120000.,80.,2048              # all the way from Helsinki
HX,HY,HS=-46480.,-34480.,81920.                     # what Helsinki.land covers
A06,A24=[np.array(to_game(*geographic(a+b/60+c/3600,d+e/60+f/3600))) for a,b,c,d,e,f in ((61,24,32.12,23,34,53.71),(61,25,9.73,23,37,37.95))]
Z06,Z24=391.4*.3048-DATUM,367.5*.3048-DATUM
LONG=np.hypot(*(A24-A06));U=(A24-A06)/LONG;V=np.array([-U[1],U[0]])
plane=lambda x,y:Z06+(Z24-Z06)*np.clip(((x-A06[0])*U[0]+(y-A06[1])*U[1])/LONG,-.25,1.25)
local=lambda q:np.c_[(q-A06)@U,(q-A06)@V]
lonlat=lambda g:np.array(to_game(*geographic(np.array([p['lat'] for p in g]),np.array([p['lon'] for p in g])))).T
def load(name): return json.load(open(os.path.join(ROOT,name),encoding='utf-8'))['elements']

def rounded(q,reach=22.):
    """Corners cut back along both sides and rounded off."""
    for share in (1.,.45,.22):
        out=[q[0]]
        for a,b,c in zip(q[:-2],q[1:-1],q[2:]):
            u,v=a-b,c-b;m,n=np.hypot(*u),np.hypot(*v)
            if m<.5 or n<.5 or abs(u[0]*v[1]-u[1]*v[0])<.03*m*n: out.append(b);continue
            out+=[b+u*min(.34,reach*share/m),b+v*min(.34,reach*share/n)]
        q=np.array(out+[q[-1]])
    return q
def airfield(places):
    """Asphalt, concrete, taxi lines and lights, in the runway's own measures: metres from the threshold of 06, and to the right of the centreline."""
    lines,aprons=[],[]
    for e in places:
        kind=e['tags'].get('aeroway')
        if 'geometry' not in e: 
            if kind=='apron': aprons+=[Polygon(local(lonlat(m['geometry']))).buffer(0) for m in e.get('members',()) if len(m.get('geometry',()))>3]
            continue
        q=local(lonlat(e['geometry']))
        if q[:,0].max()<-500 or q[:,0].min()>3400 or abs(q[:,1].mean())>1100: continue
        if kind=='apron' and len(q)>3: aprons.append(Polygon(q).buffer(0))
        if kind in('taxiway','parking_position') and len(q)>1: lines.append((kind,e['tags'].get('ref',''),LineString(rounded(q))))
    runway=box(-60,-30,LONG+60,30)
    pads=unary_union([Polygon([(-30,-30),(110,-30),(90,41),(-10,41)]),Polygon([(LONG-110,-30),(LONG+30,-30),(LONG+10,41),(LONG-90,41)])])
    taxi=unary_union([l.buffer(11.5 if k=='taxiway' else 9) for k,_,l in lines])
    stands=unary_union([a.buffer(1) for a in aprons])
    return runway,pads,taxi,stands,lines
def triangles(shape,step=80.):
    """Of a shape with holes, cut into squares so that none grows long."""
    out=[];a,b,c,d=shape.bounds
    for x in np.arange(np.floor(a/step)*step,c,step):
        for y in np.arange(np.floor(b/step)*step,d,step):
            bit=shape.intersection(box(x,y,x+step,y+step))
            if bit.is_empty or bit.area<.05: continue
            for t in shapely.constrained_delaunay_triangles(bit).geoms:
                q=np.array(t.exterior.coords)[:3]
                if (q[1]-q[0])[0]*(q[2]-q[0])[1]-(q[1]-q[0])[1]*(q[2]-q[0])[0]<0: q=q[[0,2,1]]
                out.append(q)
    return np.array(out,np.float32)
def main():
    out=[];P=lambda f,*a:out.append(struct.pack('<'+f,*a));A=lambda a:out.append(a.tobytes())
    G=np.meshgrid(X0+CELL*np.arange(SIDE+1),Y0+CELL*np.arange(SIDE+1),indexing='ij')
    O=np.meshgrid(OX+OCELL*np.arange(OSIDE+1),OY+OCELL*np.arange(OSIDE+1),indexing='ij')
    dem=Raster('tre_km10',10,'t');wide=Raster('far_km10',50,'f');cor=Raster('tre_corine',10,'t');corw=Raster('far_corine',50,'f')
    for r in (dem,wide): r.data=np.where((r.data<-50)|(r.data>400)|~np.isfinite(r.data),.24,r.data)
    h=dem.at(*G).astype(np.float32);H=wide.at(*O).astype(np.float32);kind=cor.at(*G,0).astype(np.uint8);K=corw.at(*O,0).astype(np.uint8)
    places=load('tre_places.json');runway,pads,taxi,stands,lines=airfield(places)
    paved=unary_union([runway,pads,taxi,stands])
    cell=lambda x,y:(np.clip(((np.asarray(x)-X0)/CELL+.5).astype(int),0,SIDE),np.clip(((np.asarray(y)-Y0)/CELL+.5).astype(int),0,SIDE))
    inside=lambda x,y,m=0:(x>X0+m)&(x<X0+SIDE*CELL-m)&(y>Y0+m)&(y<Y0+SIDE*CELL-m)
    def paint(shape):
        im=Image.new('1',(SIDE+1,SIDE+1));pen=ImageDraw.Draw(im)
        for g in getattr(shape,'geoms',[shape]):
            for ring,ink in [(g.exterior,1)]+[(i,0) for i in g.interiors]:
                q=np.array(ring.coords);q=A06+q[:,:1]*U+q[:,1:2]*V;pen.polygon([((y-Y0)/CELL,(x-X0)/CELL) for x,y in q],ink)
        return np.array(im)
    # The main field lies on the runway's plane; the military aprons to the south keep their own height, on an even surface.
    core=paint(unary_union([paved.intersection(box(-400,-460,3300,240)),box(-400,-160,LONG+400,160)]).buffer(18))
    away=nd.distance_transform_edt(~core)*CELL;hard=paint(paved.buffer(10));near=nd.distance_transform_edt(~hard)*CELL
    print('runway %.1f m, heading %.2f, ends %.1f and %.1f m; survey there %.1f and %.1f'%(LONG,np.degrees(np.arctan2(U[1],U[0])),Z06,Z24,*(h[tuple(int(c) for c in cell(*p))]-DATUM for p in (A06,A24))))
    level=waters(h,kind,CELL);LEVEL=waters(H,K,OCELL);level[near<60]=np.nan
    h,reach,dry=bed(h,level,CELL);H,REACH,DRY=bed(H,LEVEL,OCELL)
    print('lakes %d'%nd.label(level>0)[1])
    h-=DATUM;H-=DATUM;level-=DATUM;LEVEL-=DATUM
    soft=nd.gaussian_filter(h,4);w=smooth(near/70);h=h*w+soft*(1-w);w=smooth(away/260);h=h*w+plane(*G)*(1-w)
    lift=lambda q:nd.map_coordinates(h,[(q[:,0]-X0)/CELL,(q[:,1]-Y0)/CELL],order=1,mode='nearest')
    # --- roads
    ways=[];seen=set()
    for e in load('tre_roads.json'):
        t=e['tags'];name=t['highway'];link=name.endswith('_link')
        if e['id'] in seen or t.get('tunnel') in ('yes','covered') or t.get('area')=='yes': continue
        seen.add(e['id']);k,wide_=CLASS[name.replace('_link','')];one=t.get('oneway')=='yes' or name=='motorway' or t.get('junction')=='roundabout'
        if link: k,wide_=max(k,2),6.
        elif not one: wide_={0:14,1:11}.get(k,wide_)
        elif k>1: wide_=6.5 if t.get('lanes','2')!='1' else 4.5
        q=sample(lonlat(e['geometry']));ok=inside(q[:,0],q[:,1],30)&~hard[cell(q[:,0],q[:,1])];d=np.diff(np.r_[False,ok,False].astype(int))
        for a,b in zip(np.flatnonzero(d==1),np.flatnonzero(d==-1)):
            if b-a>1: ways.append([k,wide_,bool(one or link),t.get('bridge') not in (None,'no'),q[a:b]])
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
                i,j=cell(q[:,0],q[:,1]);i,j=np.clip(i+di,0,SIDE),np.clip(j+dj,0,SIDE);d=np.hypot(X0+i*CELL-q[:,0],Y0+j*CELL-q[:,1]);m=np.clip((half+9-d)/9,0,1)
                np.add.at(burn,(i,j),m*(z-.1));np.add.at(mass,(i,j),m)
    m=np.clip(mass,0,1)*np.isnan(level)*(near>25);h=np.where(mass>0,h*(1-m)+burn/np.maximum(mass,1e-6)*m,h).astype(np.float32)
    # --- the mesh
    scale=np.ones_like(h);scale[mass>.3]=2.;scale[(reach>0)&(reach<30)|(dry>0)&(dry<30)]=4.;scale[reach>120]=.2;scale[near<40]=60
    edge=np.zeros_like(scale,bool);edge[0]=edge[-1]=True;edge[:,0]=edge[:,-1]=True
    T,h=rtin(h,scale,1.9,land.TILE);print('triangles',len(T))
    # The wide land dips under what is drawn finer, so that no gap shows along the seam.
    def under(a,b,s,deep):
        d=np.minimum(np.minimum(O[0]-a,a+s-O[0]),np.minimum(O[1]-b,b+s-O[1]));return np.clip(d/(2*OCELL),0,1)*deep
    H=H-under(HX,HY,HS,14)-under(X0,Y0,SIDE*CELL,12);SC=np.ones_like(H);SC[(REACH>0)&(REACH<160)|(DRY>0)&(DRY<160)]=2.5;SC[REACH>500]=.1
    LEVEL=np.where((under(HX,HY,HS,1)>0)|(under(X0,Y0,SIDE*CELL,1)>0),np.nan,LEVEL)
    W,H=rtin(H,SC,9.,128);mid=(OX+OCELL*W[:,0::2].mean(1),OY+OCELL*W[:,1::2].mean(1))
    hidden=lambda a,b,s:(mid[0]>a+3*OCELL)&(mid[0]<a+s-3*OCELL)&(mid[1]>b+3*OCELL)&(mid[1]<b+s-3*OCELL)
    W=W[~(hidden(HX,HY,HS)|hidden(X0,Y0,SIDE*CELL))];print('outer triangles',len(W))
    P('4s',b'LND2');P('f',DATUM);P('ff',SIDE*CELL,OCELL*128);P('i',0)
    tiles=[];cut(tiles,T,h,level,reach,CELL,X0,Y0,land.TILE);inner=len(tiles);cut(tiles,W,H,LEVEL,REACH,OCELL,OX,OY,128);write_tiles(P,A,tiles,inner)
    pave(P,A,ways,lift)
    # --- buildings, but for the terminal that has a model of its own
    keep=[];have=set()
    for f in ('tre_houses_0.json','tre_houses_1.json'):
        for e in load(f):
            if e['id'] in have or len(e.get('geometry',()))<4: continue
            have.add(e['id']);q=lonlat(e['geometry']);m=q.mean(0);t=e['tags'];b=t['building']
            if not inside(m[0],m[1],60) or not np.isnan(level[tuple(int(v) for v in cell(*m))]): continue
            s=local(m[None])[0]
            if abs(s[0]-2098)<20 and abs(s[1]+403)<20: continue
            try: floors=int(float(t.get('building:levels','0')))
            except ValueError: floors=0
            keep.append((q,({'apartments':103,'industrial':106,'warehouse':106,'hangar':106,'retail':104,'commercial':104,'office':104,'school':105,'airport_terminal':104}.get(b,101),floors,0,0)))
    raise_houses(P,A,keep,lift)
    # --- trees
    built=Image.new('1',(SIDE+1,SIDE+1));pen=ImageDraw.Draw(built)
    for k,wide_,one,bridge,q,z_ in ways: pen.line([((b-Y0)/CELL,(a-X0)/CELL) for a,b in q],1,3 if k<3 else 2)
    built=np.array(built);cover=Raster('tre_latvuspeitto',20,'t');cover.data=np.where(cover.data>100,0,cover.data);tall=Raster('tre_kasvillisuudenkorkeus',20,'t');tall.data=np.where(tall.data>=250,0,tall.data)
    n=int(SIDE*CELL/64);F=np.meshgrid(X0+64*(np.arange(n)+.5),Y0+64*(np.arange(n)+.5),indexing='ij');grow=[(-16,-16),(-16,16),(16,-16),(16,16)]
    mean=lambda r:np.mean([r.at(F[0]+a,F[1]+b) for a,b in grow],0);canopy,height=mean(cover),mean(tall)/10;vol=[]
    for name in ('mvmimanty','mvmikuusi','mvmikoivu'):
        r=Raster('tre_'+name,20,'t');r.data=np.where((r.data<0)|(r.data>2000),-1,r.data);v=r.data.astype(np.float32);ok=v>=0
        r.data=v[tuple(nd.distance_transform_edt(~ok,return_distances=False,return_indices=True))];vol.append(mean(r))
    main_=np.argmax(np.array(vol)*np.array([1,1,1.5])[:,None,None],0);ci=cell(F[0],F[1]);street=nd.uniform_filter(built.astype(np.float32),5)[ci]
    s=local(np.c_[F[0].ravel(),F[1].ravel()]);strip=((np.abs(s[:,1])<230)&(s[:,0]>-1100)&(s[:,0]<LONG+1100)).reshape(n,n)
    free=~strip&(near[ci]>70)&np.isnan(level[ci])&(dry[ci]>25);wood=np.zeros((n,n),np.uint8);forest=(kind[ci]>=23)&(kind[ci]<=28)
    dense=free&((canopy>33)|forest&(canopy>22))&(street<.12);thin=free&~dense&(canopy>13)&(street<.35)
    wood[dense]=main_[dense]+1;wood[thin]=np.where(main_[thin]==1,2,main_[thin])+5;wood|=(np.clip(np.round((height-6)/14*7),0,7).astype(np.uint8)<<4);wood[(wood&15)==0]=0
    P('i',n);A(wood);print('groves %d dense, %d thin'%(dense.sum(),thin.sum()))
    names=[(e['tags'].get('name',''),*to_game(*geographic(e['lat'],e['lon'])),{'city':0,'town':1}.get(e['tags']['place'],2 if e['tags']['place'] in('suburb','village') else 3)) for e in places if e['type']=='node' and 'place' in e['tags']]
    names=[q for q in names if q[0] and inside(q[1],q[2])];P('i',len(names))
    for a,x,y,r in names: b=a.encode()[:60];P('ffii',x,y,r,len(b));out.append(b)
    raw=b''.join(out);path=os.path.join(HOME,'Content','Land')
    with open(os.path.join(path,'Tampere.land'),'wb') as f: f.write(struct.pack('<i',len(raw))+zlib.compress(raw,9))
    print('%.1f MB, %.1f packed'%(len(raw)/1e6,os.path.getsize(os.path.join(path,'Tampere.land'))/1e6))
    # --- the airport's surfaces
    field=[];p=lambda f,*a:field.append(struct.pack('<'+f,*a));p('6f',*A06,Z06,*A24,Z24)
    concrete=stands.difference(unary_union([runway,pads]));asphalt=unary_union([pads,taxi]).difference(unary_union([runway,concrete]))
    shapes=(triangles(asphalt),triangles(concrete),triangles(unary_union([pads,taxi,stands]).buffer(5).difference(unary_union([pads,taxi,stands,runway.buffer(3)]))))
    for t in shapes:
        z=lift(A06+t.reshape(-1,2)[:,:1]*U+t.reshape(-1,2)[:,1:]*V);p('i',len(t));field.append(np.c_[t.reshape(-1,2),z].astype(np.float32).tobytes())
    print('field: %d + %d + %d triangles'%tuple(len(t) for t in shapes))
    rows=[]
    for k,ref,l in lines:
        l=l.difference(box(-60,-22,LONG+60,22)) if k=='taxiway' else l
        for g in getattr(l,'geoms',[l]):
            if g.length>4: q=np.array(g.simplify(.05).coords);rows.append((k=='taxiway',ref,q))
    p('i',len(rows))
    for a,ref,q in rows: z=lift(A06+q[:,:1]*U+q[:,1:]*V);p('ii',int(a),len(q));field.append(np.c_[q,z].astype(np.float32).tobytes())
    # Blue lamps every 30 m along the edges of the taxiways in use.
    rim=unary_union([taxi,pads]).difference(unary_union([runway.buffer(1),stands])).intersection(box(-400,-420,3300,460));lamps=[]
    for g in getattr(rim,'geoms',[rim]):
        for ring in [g.exterior,*g.interiors]:
            for s_ in np.arange(0,ring.length,30.):
                q=ring.interpolate(s_)
                if abs(q.y)>33 and stands.distance(q)>4: lamps.append((q.x,q.y))
    q=np.array(lamps);z=lift(A06+q[:,:1]*U+q[:,1:]*V);p('i',len(q));field.append(np.c_[q,z].astype(np.float32).tobytes());print(len(q),'taxiway lamps')
    with open(os.path.join(path,'Pirkkala.field'),'wb') as f: f.write(b''.join(field))
    # --- the pictures
    os.makedirs(os.path.join(HOME,'Intermediate','Land'),exist_ok=True);r=np.random.default_rng(3)
    photo=Raster('tre_sentinel2-rgb',10,'t');photow=Raster('far_sentinel2-rgb',50,'f')
    for name,ras,x_,y_,step,n_ in (('T_LandPirkkala',photo,X0,Y0,10,2048),('T_LandFar',photow,OX,OY,40,4096)):
        g_=np.meshgrid(x_+step*(np.arange(n_)+.5),y_+step*(np.arange(n_)+.5),indexing='ij');c=ras.at(*g_)/10000*1.25
        if step==10:
            # Grass where the picture shows the real asphalt a little beside ours.
            over=np.clip(1.35-near[:-1,:-1]/45,0,1)[...,None];rough=sum(a*nd.zoom(r.normal(size=(n_//k+2,n_//k+2)).astype(np.float32),k,order=1)[:n_,:n_] for k,a in ((64,.10),(16,.07),(4,.05)))
            c=c*(1-over)+np.array([.084,.125,.036])*(1+rough[...,None])*over
        wet=(reach[:n_,:n_]>0).astype(np.float32) if step==10 else np.kron(REACH[:OSIDE,:OSIDE]>0,np.ones((2,2))).astype(np.float32)
        wet=nd.gaussian_filter(wet,.6)[...,None];c=c*(1-wet)+np.array([.022,.072,.115])*wet
        c=np.clip(c,0,1);c=np.where(c<.0031308,c*12.92,1.055*c**(1/2.4)-.055);Image.fromarray((c.transpose(1,0,2)*255+.5).astype('u1')).save(os.path.join(HOME,'Intermediate','Land',name+'.jpg'),quality=93,subsampling=0)
if __name__=='__main__': main()
