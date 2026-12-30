"""Fetch the open data the land around Helsinki and Tampere-Pirkkala is made from, into Saved/Land (about 600 MB, not kept in git).

Heights, sea and canopy: GeoCubes Finland (National Land Survey, Finnish Environment Institute, Natural Resources Institute).
Satellite picture: Copernicus Sentinel-2 mosaic 2022, also from GeoCubes. Buildings: Helsinki Region Environmental Services.
Roads, and buildings outside the capital region: OpenStreetMap. Run again to resume."""
import gzip,json,os,sys,time,urllib.error,urllib.parse,urllib.request
from concurrent.futures import ThreadPoolExecutor
ROOT=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','Saved','Land')
CUBE='https://vm0160.kaj.pouta.csc.fi/geocubes/clip/%d/%s/bbox:%d,%d,%d,%d/%d'
HSY='https://kartta.hsy.fi/geoserver/wfs?service=WFS&version=2.0.0&request=GetFeature&typeNames=asuminen_ja_maankaytto:pks_rakennukset_paivittyva&outputFormat=application/json&srsName=EPSG:3067&sortBy=vtj_prt&count=10000&startIndex=%d&propertyName=geom,kerrosten_lkm,kayttark,julkisivu,rakennusaine,kavu'
OVERPASS='https://overpass-api.de/api/interpreter'
NEAR=(366000,6659000,409000,6703000)       # the detailed square, EPSG:3067
WIDE=(344000,6637000,431000,6725000)
def get(url,data=None):
    for wait in (3,15,45,90,0):
        try:
            ask=urllib.request.Request(url,data,{'User-Agent':'terrain-builder/1.0','Accept-Encoding':'gzip'})
            with urllib.request.urlopen(ask,timeout=300) as r:
                raw=r.read();return gzip.decompress(raw) if r.headers.get('Content-Encoding')=='gzip' else raw
        except (urllib.error.URLError,TimeoutError,ConnectionError) as error:
            print(url[:90],error,flush=True)
            if not wait: raise
            time.sleep(wait)
def fetch(job):
    name,url,data=job;path=os.path.join(ROOT,name)
    if os.path.exists(path): return
    raw=get(url,data)
    with open(path+'.part','wb') as f: f.write(raw)
    os.replace(path+'.part',path);print(name,len(raw)//1024,'KB',flush=True)
jobs=[]
def cube(layer,year,step,box,parts=2,prefix=''):
    x0,y0,x1,y1=box
    for i in range(parts):
        for j in range(parts):
            a=[x0+(x1-x0)*i//parts,y0+(y1-y0)*j//parts,x0+(x1-x0)*(i+1)//parts,y0+(y1-y0)*(j+1)//parts]
            jobs.append((prefix+'%s_%d_%d%d.tif'%(layer,step,i,j),CUBE%(step,layer,*a,year),None))
cube('km10',2018,10,NEAR,4);cube('km10',2018,50,WIDE,1)
cube('sentinel2-rgb',2022,10,NEAR,4);cube('sentinel2-rgb',2022,20,WIDE,4)
cube('corine',2018,10,NEAR,2);cube('corine',2018,20,WIDE,1)
for layer,year in (('latvuspeitto',2022),('mvmikuusi',2015),('mvmimanty',2015),('mvmikoivu',2015),('kasvillisuudenkorkeus',2022)): cube(layer,year,20,NEAR,2)
for start in range(0,160000,10000): jobs.append(('hsy_%06d.json'%start,HSY%start,None))
osm=[]
S,N,W,E=60.04,60.47,24.55,25.36
def ask(name,query):
    osm.append((name,OVERPASS,urllib.parse.urlencode({'data':'[out:json][timeout:280][maxsize:900000000];'+query+'out geom qt;'}).encode()))
for k in range(4):
    a,b=S+(N-S)*k/4,S+(N-S)*(k+1)/4
    ask('roads_%d.json'%k,'way["highway"~"^(motorway|trunk|primary|secondary|tertiary|unclassified|residential)(_link)?$"](%f,%f,%f,%f);'%(a,W,b,E))
# What HSY does not cover: north and east of Vantaa.
for k in range(3): ask('houses_%d.json'%k,'way["building"](%f,%f,%f,%f);'%(60.33+.14*k/3,W,60.33+.14*(k+1)/3,E))
ask('houses_3.json','way["building"](60.04,25.2,60.33,%f);'%E)
ask('places.json','(way["aeroway"~"^(aerodrome|runway|taxiway|apron)$"](%f,%f,%f,%f);node["place"~"^(city|town|suburb|village|island|quarter)$"](%f,%f,%f,%f););'%((S,W,N,E)*2))
# The country between Helsinki and Tampere, and the square around Tampere-Pirkkala airport.
FAR=(256000,6680000,436000,6860000);PIRKKALA=(306000,6801000,332000,6826000)
cube('km10',2018,50,FAR,4,'far_');cube('sentinel2-rgb',2022,50,FAR,4,'far_');cube('corine',2018,50,FAR,4,'far_')
cube('km10',2018,10,PIRKKALA,4,'tre_');cube('sentinel2-rgb',2022,10,PIRKKALA,4,'tre_');cube('corine',2018,10,PIRKKALA,2,'tre_')
for layer,year in (('latvuspeitto',2022),('mvmikuusi',2015),('mvmimanty',2015),('mvmikoivu',2015),('kasvillisuudenkorkeus',2022)): cube(layer,year,20,PIRKKALA,2,'tre_')
S,N,W,E=61.32,61.53,23.38,23.84
ask('tre_roads.json','way["highway"~"^(motorway|trunk|primary|secondary|tertiary|unclassified|residential)(_link)?$"](%f,%f,%f,%f);'%(S,W,N,E))
for k in range(2): ask('tre_houses_%d.json'%k,'way["building"](%f,%f,%f,%f);'%(S,W+(E-W)*k/2,N,W+(E-W)*(k+1)/2))
ask('tre_places.json','(way["aeroway"](%f,%f,%f,%f);relation["aeroway"](%f,%f,%f,%f);node["aeroway"="parking_position"](%f,%f,%f,%f);node["place"~"^(city|town|suburb|village|island|quarter)$"](%f,%f,%f,%f););'%((S,W,N,E)*4))
if __name__=='__main__':
    os.makedirs(ROOT,exist_ok=True)
    with ThreadPoolExecutor(5) as cubes, ThreadPoolExecutor(1) as slow:
        for done in [cubes.map(fetch,jobs),slow.map(fetch,osm)]: pass
        cubes.shutdown();slow.shutdown()
    missing=[j[0] for j in jobs+osm if not os.path.exists(os.path.join(ROOT,j[0]))]
    print('missing',missing);sys.exit(bool(missing))
