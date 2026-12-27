"""Outline of the brushed instrument face, shared by the printed texture and the mesh."""
from math import hypot

# (y, z, corner radius) in cabin centimetres, read from the cluster photograph.
CORNERS=[(13.9,80.9,.5),(14.15,88.2,.6),(20.3,88.4,1.4),(22.2,94.3,1.6),(30.3,96.3,.5),(31.2,94.6,.6),
    (39.8,94.6,.6),(40.7,96.3,.5),(48.8,94.3,1.6),(50.7,88.4,1.4),(56.85,88.2,.6),(57.1,80.9,.5)]


def plate(n=8):
    out=[]
    for i,(y,z,r) in enumerate(CORNERS):
        (ay,az,_),(by,bz,_)=CORNERS[i-1],CORNERS[(i+1)%len(CORNERS)]
        la,lb=hypot(ay-y,az-z),hypot(by-y,bz-z)
        k=min(r*1.3,la*.45,lb*.45)
        a=(y+(ay-y)*k/la,z+(az-z)*k/la); b=(y+(by-y)*k/lb,z+(bz-z)*k/lb)
        for j in range(n+1):
            t=j/n
            out.append(tuple(a[c]*(1-t)**2+2*(y,z)[c]*t*(1-t)+b[c]*t*t for c in (0,1)))
    return out
