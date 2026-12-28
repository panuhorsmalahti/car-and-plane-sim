"""Shape of the 737-800, shared by the airframe, the flight deck and the landing gear.

Fuselage and tail were scaled from the photograph of N35204 in References and Boeing's overall dimensions:
39.5 m long, 35.8 m span over the winglets, a body 3.76 m wide and 4.01 m high, tail 12.5 m above the ground.
Game centimetres, X forward, Y right, body centreline at Z 85, ground at Z -265 with the gear down."""
from math import acos, asin, cos, pi, sin, sqrt

NOSE, AXIS, GROUND = 1748., 85., -265.

# Distance behind the nose: top and bottom relative to the centreline, half width.
# The crown steps up at the windscreen: a low radome, a steep pane, then a quick rise to full height.
RINGS = [(0,-68,-69,.5),(4,-52,-85,17),(14,-41,-96,32),(32,-29,-106,48),(60,-13,-119,65),(105,5,-134,85),(150,24,-146,102),(168,33,-151,108),(182,47,-154,113),
    (196,61,-157,117),(222,82,-161,123),(262,104,-166,134),(305,123,-171,144),(355,141,-176,153),(405,156,-180,161),(490,173,-187,171.5),(586,185,-192,180),
    (700,193,-197,185.5),(820,198,-199.5,187.7),(950,200,-200.5,188),(1800,200,-200.5,188),(2560,200,-200.5,188),(2750,200,-196,186.5),(2950,199.5,-176,178),
    (3150,198,-139,162),(3350,196,-88,137),(3550,192,-27,105),(3700,184,30,70),(3770,174,74,40),(3802,167,103,28)]
STEPS = sorted({r[0] for r in RINGS}|{r[0]+(q[0]-r[0])*k/6 for r,q in zip(RINGS,RINGS[1:]) for k in range(1,6)}|
               {950+k*50 for k in range(33)}-{1800})
TAIL = NOSE-RINGS[-1][0]

def monotone(x,points,column):
    """Cubic through the stations without overshoot, so reflections have no kinks."""
    if x<=points[0][0]: return points[0][column]
    if x>=points[-1][0]: return points[-1][column]
    i = next(i for i in range(len(points)-1) if x<=points[i+1][0])
    slope = lambda j:(points[j+1][column]-points[j][column])/(points[j+1][0]-points[j][0])
    def tangent(j):
        if j==0: return slope(0)
        if j==len(points)-1: return slope(j-1)
        a,b = slope(j-1),slope(j)
        return 0 if a*b<=0 else 2*a*b/(a+b)
    a,b = points[i],points[i+1]
    h = b[0]-a[0]; t = (x-a[0])/h
    return ((2*t**3-3*t*t+1)*a[column]+(t**3-2*t*t+t)*h*tangent(i)
            +(-2*t**3+3*t*t)*b[column]+(t**3-t*t)*h*tangent(i+1))

def ring(x):
    """Half width, height of the widest point, and the reach above and below it."""
    d = NOSE-x
    top,bottom,wide = (monotone(d,RINGS,k) for k in (1,2,3))
    if d<20: wide = max(.5,48*sqrt(max(0,d)/32)*(1-.12*(1-d/20)))
    middle = AXIS+(top+bottom)/2
    return wide,middle,(top-bottom)/2

def surface(x,angle,off=0.):
    """Point on the skin; the angle runs up from the widest point on the right."""
    wide,middle,half = ring(x)
    n = (cos(angle)/wide,sin(angle)/half)
    l = sqrt(n[0]**2+n[1]**2)
    return x,wide*cos(angle)+off*n[0]/l,middle+half*sin(angle)+off*n[1]/l

def angle_at(x,z):
    """Where the skin reaches this height."""
    _,middle,half = ring(x)
    return asin(max(-1,min(1,(z-middle)/half)))

def angle_across(x,y): return acos(max(-1,min(1,y/ring(x)[0])))

def top(x): return ring(x)[1]+ring(x)[2]

def belly(x,y):
    wide,middle,half = ring(x)
    return middle-half*sqrt(max(0,1-(y/wide)**2))

class Wing:
    """A lifting surface: stations of span, leading edge x, chord, half thickness and height."""
    def __init__(self,stations): self.stations = stations
    def at(self,y):
        s = self.stations
        i = next((i for i in range(len(s)-2) if y<=s[i+1][0]),len(s)-2)
        f = (y-s[i][0])/(s[i+1][0]-s[i][0])
        return [a+f*(b-a) for a,b in zip(s[i],s[i+1])]
    def half(self,y,f):
        """Half thickness at a share of the chord behind the leading edge."""
        c = 1-2*f
        return self.at(y)[3]*sqrt(max(0,1-c*c))*(1+.45*c)
    def x(self,y,f):
        s = self.at(y)
        return s[1]-s[2]*f

WING = Wing([(0,392,916,42,-78),(95,360,884,50,-76),(608,89,595,34,-30),(1716,-522,160,8.5,86)])
# Spans measured up from the body axis for the fin and outwards for the tailplane.
FIN = Wing([(268,-1498,522,29,0),(992,-2040,160,8,0)])
TAILPLANE = Wing([(20,-1546,432,25,204),(717,-2004,130,6.5,290)])

def under_wing(x,y):
    """Height of the lower surface of the wing."""
    s = WING.at(abs(y))
    return s[4]-WING.half(abs(y),(s[1]-x)/s[2])

def fairing(x,q):
    """Belly fairing around the wing box, from the right (q 0) under the body to the left (q pi)."""
    e = max(0,min(1,(660-x)/300,(x+740)/320)); e = e*e*(3-2*e)
    # On the body it starts below the gold line.
    a = -angle_at(x,10)
    _,y0,z0 = surface(x,-(a+(pi-2*a)*q/pi),.6)
    c,s = cos(q),sin(q)
    y1,z1 = 207*abs(c)**.5*(1 if c>0 else -1),-62-68*s
    return x,y0+(y1-y0)*e,z0+(z1-z0)*e

def lower(x,y):
    """The lowest skin over a point on the ground, between the wheels."""
    return min(belly(x,y),under_wing(x,y),-62-68*sqrt(max(0,1-(y/207)**4)))
