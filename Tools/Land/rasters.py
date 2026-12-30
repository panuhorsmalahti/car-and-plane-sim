"""The downloaded maps, resampled to the game's axes: x north and y east in metres, on true north."""
import glob,os
import numpy as np,tifffile
from scipy.ndimage import map_coordinates
ROOT=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','Saved','Land')
# Helsinki Airport in EPSG:3067 lies on the middle of the game's runway.
EAST,NORTH=387498.92,6688475.32
HERE=(1500.,6400.)
TURN=np.radians(1.7705)                    # the map grid's north against true north here
BOXES={(10,'n'):(366000,6659000,409000,6703000),(20,'n'):(366000,6659000,409000,6703000),(20,'w'):(344000,6637000,431000,6725000),(50,'w'):(344000,6637000,431000,6725000),
    (10,'t'):(306000,6801000,332000,6826000),(20,'t'):(306000,6801000,332000,6826000),(50,'f'):(256000,6680000,436000,6860000)}
def to_map(x,y):
    x,y=np.asarray(x,float)-HERE[0],np.asarray(y,float)-HERE[1]
    return EAST+x*np.sin(TURN)+y*np.cos(TURN),NORTH+x*np.cos(TURN)-y*np.sin(TURN)
def to_game(e,n):
    e,n=np.asarray(e,float)-EAST,np.asarray(n,float)-NORTH
    return HERE[0]+e*np.sin(TURN)+n*np.cos(TURN),HERE[1]+e*np.cos(TURN)-n*np.sin(TURN)
def geographic(lat,lon):
    """WGS84 degrees to EPSG:3067."""
    a,f,k,middle=6378137.,1/298.257222101,.9996,np.radians(27);n=f/(2-f);A=a/(1+n)*(1+n*n/4+n**4/64)
    al=(n/2-2*n*n/3+5*n**3/16,13*n*n/48-3*n**3/5,61*n**3/240);e=(f*(2-f))**.5
    p,l=np.radians(lat),np.radians(lon)-middle;t=np.sinh(np.arctanh(np.sin(p))-e*np.arctanh(e*np.sin(p)))
    x,y=np.arctan2(t,np.cos(l)),np.arctanh(np.sin(l)/np.sqrt(1+t*t))
    return (500000+A*k*(y+sum(c*np.cos(2*j*x)*np.sinh(2*j*y) for j,c in enumerate(al,1))),
            A*k*(x+sum(c*np.sin(2*j*x)*np.cosh(2*j*y) for j,c in enumerate(al,1))))
class Raster:
    def __init__(self,name,step,area='n'):
        self.step=step;self.x0,y0,x1,self.y1=BOXES[(step,area)];self.data=None
        for path in glob.glob(os.path.join(ROOT,'%s_%d_??.tif'%(name,step))):
            with tifffile.TiffFile(path) as f: part=f.asarray();corner=f.pages[0].tags['ModelTiepointTag'].value[3:5]
            if self.data is None: self.data=np.zeros((round((self.y1-y0)/step),round((x1-self.x0)/step))+part.shape[2:],part.dtype)
            i,j=round((self.y1-corner[1])/step),round((corner[0]-self.x0)/step);a,b=max(0,-i),max(0,-j)
            view=self.data[max(i,0):max(i,0)+part.shape[0]-a,max(j,0):max(j,0)+part.shape[1]-b]
            view[...]=part[a:a+view.shape[0],b:b+view.shape[1]]
    def at(self,x,y,order=1):
        e,n=to_map(x,y);c=[(self.y1-n)/self.step-.5,(e-self.x0)/self.step-.5]
        d=self.data
        if d.ndim==2: return map_coordinates(d.astype(np.float32) if order else d,c,order=order,mode='nearest')
        return np.stack([map_coordinates(d[...,k].astype(np.float32),c,order=order,mode='nearest') for k in range(d.shape[2])],-1)
