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

# Instrument face, 45 x 21 cm. Dial centres and outline match skyline_cabin.py.
scale=60
W,H=45*scale,21*scale
rng=np.random.default_rng(34)
# Fine vertical brushed aluminium grain with natural low-frequency variation.
grain=rng.normal(0,13,(1,W,1))+rng.normal(0,2,(H,W,1))
arr=np.uint8(np.clip(np.array([150,148,143])[None,None,:]+grain,0,255))
im=Image.fromarray(arr);d=ImageDraw.Draw(im)
INK=(228,228,226);RED=(200,32,22)
def din(size): 
    face=ImageFont.truetype(str(FONT/'bahnschrift.ttf'),size)
    return face
def pt(y,z): return ((y-13)*scale,(100-z)*scale)
def mark(xy,string,size,fill=INK,slant=.14):
    # The factory numerals lean slightly.
    box=din(size).getbbox(string,anchor='mm')
    pad=size
    tile=Image.new('L',(box[2]-box[0]+2*pad,box[3]-box[1]+2*pad),0)
    ImageDraw.Draw(tile).text((tile.width/2,tile.height/2),string,font=din(size),fill=255,anchor='mm')
    tile=tile.transform(tile.size,Image.AFFINE,(1,slant,-slant*tile.height/2,0,1,0),Image.BICUBIC)
    im.paste(fill,(int(xy[0]-tile.width/2),int(xy[1]-tile.height/2)),tile)
def face(y,z,r):
    cx,cy=pt(y,z);R=r*scale
    d.ellipse((cx-R-7,cy-R-7,cx+R+7,cy+R+7),fill=(74,73,72))
    d.ellipse((cx-R,cy-R,cx+R,cy+R),fill=(13,13,15))
    d.ellipse((cx-R*.97,cy-R*.97,cx+R*.97,cy+R*.97),fill=(25,25,28))
    def p(a,k):
        a=radians(a);return (cx+k*R*sin(a),cy-k*R*cos(a))
    return cx,cy,R,p
def tick(p,a,k0,k1,w,fill=INK): d.line((p(a,k0),p(a,k1)),fill=fill,width=w)
def screws(cx,cy,R):
    for sign in (-1,1):
        x=cx+sign*R*.29
        d.ellipse((x-9,cy-9,x+9,cy+9),fill=(12,12,13),outline=(60,60,62),width=2)
# Rev counter: the first three thousand are squeezed together, as on the car.
def rev(k): return -127+14.7*k if k<3 else -83+29.9*(k-3)
cx,cy,R,p=face(27.9,89,6.3)
for i in range(0,51):
    k=i/5
    if k<3 and i%5 and i not in (2,7,12): continue
    major=i%5==0
    tick(p,rev(k),.84 if major else .895,.965,9 if major else 5,RED if k>=8 else INK)
for k in range(11):
    mark(p(rev(k),.76 if k<3 else .70),str(k),44 if k<3 else 74)
mark((cx,cy-R*.32),'x1000r/min',40)
screws(cx,cy,R)
# Oil pressure in the lower part of the same dial.
ox,oy=pt(27.9,86.4)
for i in range(9):
    a=radians(-128-i*13)
    k0,k1=(2.0 if i%4==0 else 2.25)*scale,2.62*scale
    d.line(((ox+k1*sin(a),oy-k1*cos(a)),(ox+k0*sin(a),oy-k0*cos(a))),fill=INK,width=6 if i%4==0 else 4)
for y,z,t in ((-2.35,-.55,'0'),(0,-1.55,'4'),(2.35,-.55,'8')): mark((ox+y*scale,oy-z*scale),t,46)
d.line([(ox-26,oy+16),(ox-12,oy+24),(ox+16,oy+24),(ox+36,oy+10)],fill=INK,width=4)
d.line([(ox-12,oy+24),(ox-12,oy+40),(ox+14,oy+40),(ox+20,oy+24)],fill=INK,width=4)
text(d,(ox+84,oy+12),'kg/cm\u00b2',22,INK)
# Speedometer with the shield around the trip display.
cx,cy,R,p=face(43.1,89,6.3)
for i in range(0,37):
    major=i%2==0 and (i//2)%2==0
    tick(p,-125+250*i/36,.82 if major else .87 if i%2==0 else .91,.965,9 if major else 5)
for v in range(0,181,20): mark(p(-125+250*v/180,.655),str(v),66)
mark((cx,cy-R*.32),'km/h',40)
screws(cx,cy,R)
sx,sy=pt(43.1,84.75)
d.polygon([(sx-215,sy-62),(sx+215,sy-62),(sx+190,sy+30),(sx+130,sy+82),(sx-130,sy+82),(sx-190,sy+30)],fill=(9,9,10),outline=(66,66,68))
d.rectangle((sx-190,sy-50,sx+190,sy+50),fill=(118,126,104))
# Water temperature and fuel.
cx,cy,R,p=face(17.65,84.2,3.35)
for a in (35,62.5,90,117.5,145): tick(p,a,.80 if a in (35,145) else .86,.95,8 if a in (35,145) else 5)
mark(p(28,.62),'H',58);mark(p(152,.62),'C',58)
x,z=cx+8,cy-R*.34
d.line((x,z-34,x,z+6),fill=INK,width=7);d.ellipse((x-9,z,x+9,z+18),fill=INK)
for k in (-30,-19,-8): d.line((x,z+k,x+16,z+k),fill=INK,width=4)
for k in (22,33): d.line([(x-28+8*i,z+k+(4 if i%2 else -2)) for i in range(8)],fill=INK,width=4)
cx,cy,R,p=face(53.35,84.2,3.35)
for a in (-135,-110,-85,-60,-35): tick(p,a,.80 if a in (-135,-35) else .86,.95,8 if a in (-135,-35) else 5)
mark(p(-28,.62),'F',58);mark(p(-150,.62),'E',58)
x,z=cx-2,cy-R*.38
d.rounded_rectangle((x-20,z-26,x+8,z+24),radius=4,outline=INK,width=5)
d.rectangle((x-13,z-18,x+1,z-5),fill=INK)
d.line((x+8,z-6,x+18,z+2,x+18,z+17,x+26,z+17,x+26,z-14,x+15,z-24),fill=INK,width=4)
im=im.resize((W//2*2,H//2*2))
save(im,'CLUSTER')
# Fine woven graphite cloth, repeated across seat and door geometry.
w=512
y,x=np.mgrid[:w,:w]
weave=(np.cos(x*2*np.pi/8)*np.cos(y*2*np.pi/8)+1)*5
dots=np.maximum(0,np.cos(x*2*np.pi/16)*np.cos(y*2*np.pi/16))**3*40
value=60+weave+dots+rng.normal(0,2,(w,w))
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
