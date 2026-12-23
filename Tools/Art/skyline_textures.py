"""Original R34 graphics drawn from proportions in the reference library."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import numpy as np
from math import sin,cos,radians

OUT=Path(__file__).parent/'Textures'
FONT=Path('C:/Windows/Fonts')
def font(size):
    return ImageFont.truetype(str(FONT/'arial.ttf'),size)
def text(d,xy,string,size,fill=(218,218,216),anchor='mm'):
    d.text(xy,string,font=font(size),fill=fill,anchor=anchor)
def save(im,name):
    im.convert('RGB').save(OUT/('T_R34_'+name+'.png'))

scale=40
W,H=48*scale,20*scale
rng=np.random.default_rng(34)
# Fine vertical brushed aluminum grain with natural low-frequency variation.
grain=rng.normal(0,8,(1,W,1))+rng.normal(0,1.3,(H,W,1))
arr=np.uint8(np.clip(np.array([91,88,85])[None,None,:]+grain,0,255))
im=Image.fromarray(arr);d=ImageDraw.Draw(im)
def pt(y,z): return ((y-10)*scale,(97-z)*scale)
def dial(y,z,r,start,end,labels,units,divisions,red_from=999):
    cx,cy=pt(y,z); radius=r*scale
    d.ellipse((cx-radius,cy-radius,cx+radius,cy+radius),fill=(19,19,21),outline=(57,56,56),width=5)
    def p(a,rr):
        a=radians(a);return (cx+rr*sin(a),cy-rr*cos(a))
    for k in range(divisions+1):
        a=start+(end-start)*k/divisions
        major=k%(divisions//(len(labels)-1))==0
        color=(186,27,17) if k>=red_from else (220,216,215)
        d.line((p(a,radius-7),p(a,radius-(34 if major else 17))),fill=color,width=5 if major else 3)
    for i,lab in enumerate(labels):
        text(d,p(start+(end-start)*i/(len(labels)-1),radius*.74),str(lab),int(radius*.135))
    text(d,(cx,cy+radius*.17),units,int(radius*.097))
    for sign in (-1,1):
        x=cx+sign*radius*.24
        d.ellipse((x-5,cy+4,x+5,cy+14),fill=(56,56,58),outline=(9,9,10))
        d.line((x-3,cy+6,x+3,cy+12),fill=(16,16,16),width=2)
dial(27,88.3,7.15,-138,138,list(range(11)),'x1000 r/min',50,40)
dial(42,88.3,7.15,-138,138,list(range(0,181,20)),'km/h',45)
dial(15,85,4.25,145,35,['C','H'],'TEMP',6)
dial(53.5,85,4.25,-135,-35,['E','F'],'FUEL',6)
# Oil-pressure inset in the lower tachometer.
cx,cy=pt(27,83.8)
d.rounded_rectangle((cx-111,cy-65,cx+111,cy+81),radius=40,fill=(16,16,18),outline=(43,42,42),width=3)
for i in range(9):
    a=radians(-128-i*104/8)
    d.line(((cx+76*sin(a),cy-76*cos(a)),(cx+61*sin(a),cy-61*cos(a))),fill=(210,209,207),width=3)
text(d,(cx,cy-37),'OIL',22)
text(d,(cx+90,cy+47),'8',21)
text(d,(cx-90,cy+47),'0',21)
# Dark surround masks the outer plate for a sculpted binnacle shape.
mask=Image.new('L',(W,H),0); md=ImageDraw.Draw(mask)
md.polygon([pt(y,z) for y,z in [(10,82),(10,89),(19,90),(22,95),(32,95),(35,93),(39,95),(48,95),(51,90),(58,89),(58,81),(49,80),(34,80),(22,80),(10,81)]],fill=255)
dark=Image.new('RGB',(W,H),(15,15,16))
im=Image.composite(im,dark,mask)
save(im,'CLUSTER')
# Fine woven graphite cloth, repeated across seat and door geometry.
w=512
y,x=np.mgrid[:w,:w]
weave=(np.cos(x*2*np.pi/8)*np.cos(y*2*np.pi/8)+1)*5
dots=np.maximum(0,np.cos(x*2*np.pi/16)*np.cos(y*2*np.pi/16))**5*17
value=73+weave+dots+rng.normal(0,2,(w,w))
save(Image.fromarray(np.uint8(np.clip(np.stack([value,value,value+2],axis=2),0,255))),'CLOTH')
im=Image.new('RGB',(1088,1036),(27,27,28));d=ImageDraw.Draw(im)
for y in (16,417,818):
    d.rounded_rectangle((14,y,1074,min(y+390,1030)),radius=14,fill=(35,35,36),outline=(100,96,92),width=3)
def center(y,z):return ((y+13.6)*40,(12.95-z)*40)
def lcd(y,z,w,h,caption):
    x,zp=center(y,z);d.rounded_rectangle((x-w*20,zp-h*20,x+w*20,zp+h*20),radius=7,fill=(89,98,79),outline=(11,12,10),width=5)
    text(d,(x,zp),caption,25,fill=(28,35,25))
lcd(-1,10,19,2.1,'AUTO   22.0 C')
lcd(-5,-1,7,2.1,'FM  95.7')
for y,z,caption in [(-9,6.6,'FRONT'),(-4,6.6,'MODE'),(1,6.6,'AUTO'),(6,6.6,'OFF'),(-9,3.8,'REAR'),(-4,3.8,'FAN'),(1,3.8,'A/C'),(6,3.8,'RECIRC'),(-9,-2.7,'1'),(-4,-2.7,'2'),(1,-2.7,'3'),(6,-2.7,'TAPE'),(-9,-5.7,'4'),(-4,-5.7,'5'),(1,-5.7,'6'),(6,-5.7,'FM/AM')]:
    text(d,center(y,z),caption,19)
text(d,center(0,-10.7),'NISSAN  DIGITAL AUDIO',21)
save(im,'STACK')
im=Image.new('RGB',(720,400),(4,7,12));save(im,'MFD')
