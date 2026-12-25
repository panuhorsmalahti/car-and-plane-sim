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
    # Arial has no transport or climate symbols.
    face=ImageFont.truetype(str(FONT/'seguisym.ttf'),size) if any(ord(c)>0x2000 for c in string) else font(size)
    d.text(xy,string,font=face,fill=fill,anchor=anchor)
def save(im,name):
    im.convert('RGB').save(OUT/('T_R34_'+name+'.png'))

scale=40
W,H=48*scale,20*scale
rng=np.random.default_rng(34)
# Fine vertical brushed aluminum grain with natural low-frequency variation.
grain=rng.normal(0,15,(1,W,1))+rng.normal(0,1.3,(H,W,1))
arr=np.uint8(np.clip(np.array([168,165,158])[None,None,:]+grain,0,255))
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
dial(27,88.3,7.15,-138,138,list(range(11)),'x1000r/min',50,40)
dial(42,88.3,7.15,-138,138,list(range(0,181,20)),'km/h',45)
dial(15,85,4.25,145,35,['C','H'],'TEMP',6)
dial(53.5,85,4.25,-135,-35,['E','F'],'FUEL',6)
# Oil-pressure inset in the lower tachometer.
cx,cy=pt(27,83.8)
d.rounded_rectangle((cx-111,cy-65,cx+111,cy+81),radius=40,fill=(16,16,18),outline=(43,42,42),width=3)
for i in range(9):
    a=radians(-128-i*104/8)
    d.line(((cx+76*sin(a),cy-76*cos(a)),(cx+61*sin(a),cy-61*cos(a))),fill=(210,209,207),width=3)
# Oil can pictogram, then the factory pressure unit.
d.polygon([(cx-30,cy-44),(cx-8,cy-44),(cx-2,cy-36),(cx+12,cy-42),(cx+28,cy-48),(cx+31,cy-44),(cx+8,cy-24),(cx-30,cy-24)],outline=(220,220,216),width=3)
d.line((cx-24,cy-52,cx-12,cy-52),fill=(220,220,216),width=3); d.line((cx-18,cy-52,cx-18,cy-44),fill=(220,220,216),width=3)
text(d,(cx+66,cy-30),'kg/cm\u00b2',17)
text(d,(cx,cy+52),'4',23)
text(d,(cx+90,cy+47),'8',21)
text(d,(cx-90,cy+47),'0',21)
# Water temperature and fuel pictograms, odometer caption.
x,z=pt(15,86.7)
d.line((x,z-30,x,z+8),fill=(225,225,220),width=6); d.ellipse((x-8,z+2,x+8,z+18),fill=(225,225,220))
for k in (-26,-16,-6): d.line((x,z+k,x+14,z+k),fill=(225,225,220),width=4)
for k in (20,31): d.line([(x-24+8*i,z+k+(4 if i%2 else -1)) for i in range(7)],fill=(225,225,220),width=3)
x,z=pt(52.6,86.6)
d.rounded_rectangle((x-18,z-24,x+8,z+22),radius=4,outline=(225,225,220),width=4)
d.rectangle((x-12,z-17,x+2,z-4),fill=(225,225,220))
d.line((x+8,z-6,x+18,z+2,x+18,z+16,x+24,z+16,x+24,z-14,x+14,z-22),fill=(225,225,220),width=3)
text(d,pt(46.6,83.5),'ODO',20,fill=(30,32,28))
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
dots=np.maximum(0,np.cos(x*2*np.pi/16)*np.cos(y*2*np.pi/16))**3*58
value=68+weave+dots+rng.normal(0,2,(w,w))
save(Image.fromarray(np.uint8(np.clip(np.stack([value,value,value+2],axis=2),0,255))),'CLOTH')
# Centre stack face, 24 x 18 cm at 40 px/cm, matched to the dealer photo.
scale=40
im=Image.new('RGB',(960,720),(20,20,21));d=ImageDraw.Draw(im)
white=(222,222,218);lcd_ink=(34,42,30)
def area(y,z,w,h):
    return ((y+12-w/2)*scale,(9-z-h/2)*scale,(y+12+w/2)*scale,(9-z+h/2)*scale)
def spot(y,z):return ((y+12)*scale,(9-z)*scale)
def key(y,z,w,h,caption='',size=20,led=False):
    box=area(y,z,w,h)
    d.rounded_rectangle(box,radius=7,fill=(34,34,36),outline=(8,8,9),width=4)
    d.line((box[0]+8,box[1]+5,box[2]-8,box[1]+5),fill=(92,90,88),width=2)
    text(d,spot(y,z),caption,size,white)
    if led:d.ellipse((box[0]+9,spot(y,z)[1]-5,box[0]+19,spot(y,z)[1]+5),fill=(150,235,70))
def screen(y,z,w,h,caption,size):
    d.rounded_rectangle(area(y,z,w,h),radius=9,fill=(112,124,100),outline=(5,6,5),width=7)
    text(d,spot(y,z),caption,size,lcd_ink)
# Satin surround behind the two audio units.
d.rounded_rectangle(area(0,-3.0,24,11.8),radius=18,fill=(141,136,126),outline=(190,186,176),width=4)
grain=np.random.default_rng(7).normal(0,6,(1,960,1))
im=Image.fromarray(np.uint8(np.clip(np.asarray(im).astype(float)+grain,0,255)));d=ImageDraw.Draw(im)
# Automatic climate control.
screen(-1.4,7.4,14.6,2.2,'1:12     \u2724  \u2934  32.0 \u00b0C',34)
text(d,spot(7.3,7.6),'PUSH',18,white);text(d,spot(7.3,6.9),'AMB',18,white)
for y,z,c,led in [(-9.6,5.0,'FRONT',False),(-9.6,3.6,'REAR',False),(-6.4,5.0,'FAN \u2227',False),(-6.4,3.6,'\u2228',False),
                  (-2.6,5.0,'MODE',False),(-2.6,3.6,'A/C',True),(1.2,5.0,'AUTO',False),(1.2,3.6,'OFF',False),
                  (4.9,5.0,'\u2941',False),(4.9,3.6,'\u2942',True)]:
    key(y,z,3.5 if abs(y)<4 else 2.8,1.15,c,21,led)
x,z=spot(9.3,4.9)
d.arc((x-88,z-88,x+88,z+88),130,270,fill=(40,100,220),width=10)
d.arc((x-88,z-88,x+88,z+88),270,410,fill=(214,40,30),width=10)
# PLL tuner and cassette deck.
d.rounded_rectangle(area(0,.0,21.2,5.7),radius=8,fill=(19,19,21),outline=(6,6,7),width=5)
screen(-7.6,1.6,5.2,1.7,'FM ST  79.5',30)
d.rounded_rectangle(area(1.0,1.6,10.4,1.7),radius=5,fill=(9,9,10),outline=(78,77,74),width=3)
text(d,spot(1.0,1.6),'FULL LOGIC CONTROL DECK',18,white)
key(8.2,1.6,1.7,1.1,'\u23cf',24)
text(d,spot(-7.6,.35),'PLL SYNTHESIZED TUNER',17,white)
for i,c in enumerate(('1 \u25c0\u25c0','2 PROG','3 \u25b6\u25b6','TAPE')):
    key(-3.4+i*2.9,-.6,2.5,1.0,c,19)
for i,c in enumerate(('4 |\u25c0\u25c0','5  \u2015','6 \u25b6\u25b6|','FM/AM')):
    key(-3.4+i*2.9,-1.9,2.5,1.0,c,19)
for i,c in enumerate(('\u2228','SOUND','\u2227')):
    key(-9.0+i*2.0,-1.7,1.8,.95,c,17)
text(d,spot(8.9,.35),'VOL',19,white);text(d,spot(8.9,-2.45),'ON\u00b7OFF',17,white)
# Single-disc CD player.
d.rounded_rectangle(area(0,-5.9,21.2,5.3),radius=8,fill=(19,19,21),outline=(6,6,7),width=5)
d.rounded_rectangle(area(-.6,-4.5,15,.55),radius=8,fill=(2,2,3),outline=(86,85,82),width=3)
text(d,spot(.8,-5.35),'8/12cm COMPATIBLE CD PLAYER',18,white)
text(d,spot(-9.3,-4.4),'DISC',18,white)
key(8.6,-4.5,1.4,1.0,'\u23cf',22)
screen(-6.4,-6.9,5.4,1.7,'',24)
text(d,spot(-7.3,-8.15),'NISSAN',26,(214,222,236))
text(d,spot(-10,-6.6),'COMPACT',15,white);text(d,spot(-10,-7.1),'disc',24,white)
key(-1.6,-6.7,1.5,1.5,'RPT',17)
for i,c in enumerate(('|\u25c0\u25c0','\u25b6\u25b6|')):key(2+i*2.6,-6.3,2.3,1.0,c,19)
for i,c in enumerate(('\u25c0\u25c0','\u25b6\u25b6')):key(2+i*2.6,-7.6,2.3,1.0,c,19)
key(8.4,-7.0,2.1,2.1,'PLAY\nSTOP',19)
save(im,'STACK')
im=Image.new('RGB',(720,400),(4,7,12));save(im,'MFD')
# Tileable pebbled leather height, one tile covering 4 x 4 cm.
def pebbles(size,count,seed):
    r=np.random.default_rng(seed)
    cell=size/count
    points=(np.stack(np.mgrid[:count,:count],axis=-1)+r.uniform(.1,.9,(count,count,2)))*cell
    yy,xx=np.mgrid[:size,:size]
    nearest=np.full((2,size,size),1e9)
    cy,cx=(yy//cell).astype(int),(xx//cell).astype(int)
    for dy in (-1,0,1):
        for dx in (-1,0,1):
            p=points[(cy+dy)%count,(cx+dx)%count]
            wrap_y=(cy+dy)//count*size; wrap_x=(cx+dx)//count*size
            d=np.hypot(yy-p[...,0]-wrap_y,xx-p[...,1]-wrap_x)
            nearest=np.sort(np.concatenate([nearest,d[None]]),axis=0)[:2]
    return np.clip((nearest[1]-nearest[0])/(cell*.55),0,1)**.6
height=.75*pebbles(512,22,5)+.25*pebbles(512,64,9)
save(Image.fromarray(np.uint8(height*255)),'GRAIN')
