"""Original physically based wheel maps, generated without copying photos."""
from pathlib import Path
from math import pi
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

OUT=Path(__file__).parent/'Textures'
FONT=Path('C:/Windows/Fonts')
rng=np.random.default_rng(34018)

def save(array,name):
    Image.fromarray(np.uint8(np.clip(array,0,255))).save(OUT/('T_WHEEL_'+name+'.png'))

def normal(height,name,dx,dy):
    gy,gx=np.gradient(height)
    n=np.stack((-gx/dx,-gy/dy,np.ones_like(height)),axis=-1)
    n/=np.linalg.norm(n,axis=-1,keepdims=True)
    save((n*.5+.5)*255,name+'_N')

def roughness(values,name):
    save(values*255,name+'_R')

def sidewall():
    w=2048
    Y,X=np.mgrid[0:w,0:w].astype(np.float32)
    X=(X-(w-1)/2)*(65.32/w)
    Y=(Y-(w-1)/2)*(65.32/w)
    R=np.sqrt(X*X+Y*Y); A=np.arctan2(X,-Y)
    H=np.zeros_like(R)
    for center,amplitude,spread in [(23.28,.032,.09),(23.60,.022,.07),(24.4,.022,.15),
        (29.84,.022,.10),(30.17,.026,.13),(30.65,.035,.15),(31.1,.035,.09)]:
        H+=amplitude*np.exp(-.5*((R-center)/spread)**2)
    # Molded letters follow the curvature of the sidewall.
    marks=np.zeros_like(R)
    def arc(word,theta,span,radius,radial_height,font_size,face='arialbd.ttf'):
        nonlocal marks
        font=ImageFont.truetype(str(FONT/face),font_size)
        box=font.getbbox(word)
        stamp=Image.new('L',(box[2]-box[0]+12,box[3]-box[1]+12),0)
        ImageDraw.Draw(stamp).text((6-box[0],6-box[1]),word,font=font,fill=255)
        data=np.asarray(stamp)
        center=np.deg2rad(theta);width=np.deg2rad(span)
        angle=(A-center+pi)%(2*pi)-pi
        u=(angle/width+.5)*(stamp.width-1)
        v=(.5-(R-radius)/radial_height)*(stamp.height-1)
        mask=(u>=0)&(u<stamp.width)&(v>=0)&(v<stamp.height)
        marks[mask]=np.maximum(marks[mask],data[v[mask].astype(int),u[mask].astype(int)]/255.)
    arc('POTENZA',0,80,27.8,2.4,140)
    arc('245/40 ZR18',180,105,27.65,1.9,104)
    arc('RADIAL   TUBELESS',88,65,27.75,1.0,66)
    arc('RE040',-88,43,27.7,1.55,110)
    arc('EXTRA LOAD',142,39,25.25,.78,56)
    arc('MADE IN JAPAN',-145,40,25.3,.80,54)
    # Tiny shoulder mould ribs and indicators, kept subtle.
    dots=(np.cos(A*144)>0.94)&(R>30.8)&(R<31.18)
    H+=.046*np.asarray(Image.fromarray(np.uint8(marks*255)).filter(ImageFilter.GaussianBlur(1.25)))/255
    H+=dots*.018
    micro=rng.normal(0,.00115,(w,w)).astype(np.float32)
    H+=micro
    # Rubber dust and faint mould bands, without baked directional lighting.
    base=42+3*np.cos(R*2.7)+2.6*np.sin(A*6+R*.8)+rng.normal(0,1.5,(w,w))
    base+=marks*7+dots*3+3*np.exp(-.5*((R-30.5)/1.1)**2)
    save(np.stack([base*.99,base,base*1.018],axis=-1),'SIDE')
    normal(H,'SIDE',65.32/w,65.32/w)
    roughness(np.clip(.72+marks*.07+.035*np.cos(R*3)+rng.normal(0,.014,(w,w)),.55,.92),'SIDE')

def tread():
    # Long texture axis spans one tire circumference, short axis spans width.
    w,h=2048,512
    a,y=np.meshgrid(np.arange(w)*2*pi/w,np.linspace(-11.2,11.2,h))
    grain=rng.normal(0,2.3,(h,w))
    wear=36+7*np.exp(-(y/7.8)**4)+2.0*np.cos(a*58+.36*y)+grain
    save(np.stack([wear,wear,wear*1.012],axis=-1),'TREAD')
    height=rng.normal(0,.0018,(h,w))+.004*np.cos(a*185+2*y)+.002*np.cos(y*62)
    normal(height,'TREAD',2*pi*32.66/w,22.4/h)
    roughness(np.clip(.76+.05*(abs(y)/11.2)**2+rng.normal(0,.022,(h,w)),.62,.92),'TREAD')

def rotor():
    w=1024
    y,x=np.mgrid[:w,:w]
    R=np.hypot(x-(w-1)/2,y-(w-1)/2)*37/w
    a=np.arctan2(y-(w-1)/2,x-(w-1)/2)
    # Concentric machining and friction wear, with fine irregular grooves.
    scratches=3.2*np.sin(R*37)+2.2*np.sin(R*61)+1.1*np.sin(R*84)
    ox=10*np.exp(-((R-9.15)/.45)**2)+10*np.exp(-((R-16.05)/.25)**2)
    value=132+scratches-ox+3*np.sin(a*7)+rng.normal(0,1.2,(w,w))
    save(np.stack([value+2,value,value-4],axis=-1),'ROTOR')
    normal(.00065*np.sin(R*42)+.00046*np.sin(R*72),'ROTOR',37/w,37/w)
    roughness(np.clip(.30+scratches*.010+ox*.008,.22,.58),'ROTOR')

def cap():
    w=512
    im=Image.new('RGB',(w,w),(10,11,12))
    d=ImageDraw.Draw(im)
    d.ellipse((9,9,w-9,w-9),outline=(142,145,145),width=10)
    d.ellipse((20,20,w-20,w-20),outline=(32,33,34),width=5)
    font=ImageFont.truetype(str(FONT/'arialbd.ttf'),162)
    d.text((w/2,179),'GT',font=font,anchor='mm',fill=(222,224,225),stroke_width=2,stroke_fill=(85,85,87))
    font=ImageFont.truetype(str(FONT/'arialbd.ttf'),218)
    d.text((w/2,325),'R',font=font,anchor='mm',fill=(169,13,16),stroke_width=8,stroke_fill=(220,221,222))
    im.save(OUT/'T_WHEEL_CAP.png')
sidewall()
tread()
rotor()
cap()

def noise(size,cells):
    """Tileable value noise."""
    small=rng.random((cells,cells)).astype(np.float32)
    tiled=np.tile(small,(3,3))
    big=np.asarray(Image.fromarray(tiled,mode='F').resize((size*3,size*3),Image.BICUBIC))
    return big[size:2*size,size:2*size]-.5

def suspension_metal():
    w=1024
    grain=noise(w,256)*.7+noise(w,512)*.5
    blotch=noise(w,8)+noise(w,32)*.5
    grime=np.clip(noise(w,6)+noise(w,24)*.6,0,1)
    # Sand-cast aluminium, dulled by road film.
    base=150+grain*30+blotch*24-grime*46
    save(np.stack([base*1.01,base,base*.975],axis=-1),'SUSPCAST')
    normal(grain*.010+noise(w,96)*.012,'SUSPCAST',9/w,9/w)
    roughness(np.clip(.44+grime*.30+grain*.08,.30,.82),'SUSPCAST')
    # Chip-resistant black coating with orange peel and pale dust.
    dust=grime*34
    base=19+blotch*5+dust
    save(np.stack([base*1.04,base,base*.95],axis=-1),'SUSPSTEEL')
    normal(noise(w,128)*.006+grain*.0012,'SUSPSTEEL',9/w,9/w)
    roughness(np.clip(.36+grime*.42+grain*.05,.28,.86),'SUSPSTEEL')
suspension_metal()
