"""Outline of the 737 fuselage and wing, shared by the airframe, the flight deck and the landing gear."""
from math import sin, sqrt

# Fuselage stations from tail to radome. Reserve separate panes for the flight deck.
stations=[(-2200,1,181),(-2170,21,181),(-2040,52,162),(-1870,95,142),
    (-1680,142,111),(-1520,172,94),(-1380,185,87),(-1270,188,85),(1250,188,85)]
# Nose rings, joined by a smooth curve so the skin has no visible facets.
RINGS=[(1160,188,85),(1250,188,85),(1340,187.4,85),(1410,182.6,82),(1460,173.5,76),
    (1525,153,59.5),(1590,129,39),(1635,109,25),(1675,87,16),(1708,62,11.5),(1732,36,9.5),(1744,16,9),(1748,1,9)]
for i in range(1,len(RINGS)-1):
    a,b,c=RINGS[i-1:i+2]; d=RINGS[min(i+2,len(RINGS)-1)]
    for k in range(1,7):
        t=k/6
        stations.append(tuple(.5*(2*b[n]+(c[n]-a[n])*t+(2*a[n]-5*b[n]+4*c[n]-d[n])*t*t+(3*b[n]-a[n]-3*c[n]+d[n])*t**3) for n in range(3)))

def hull(x):
    """Radius and height of the centre at a station."""
    for a,b in zip(stations,stations[1:]):
        if a[0]<=x<=b[0]:
            f=(x-a[0])/(b[0]-a[0])
            return a[1]+f*(b[1]-a[1]),a[2]+f*(b[2]-a[2])
    raise ValueError(x)

def belly(x,y):
    """Height of the underside of the fuselage."""
    r,z=hull(x)
    return z-1.045*sqrt(r*r-y*y)

def under_wing(x,y):
    """Height of the lower surface of the inner wing."""
    f=(abs(y)-95)/(608-95)
    lead,chord,thick,z=(a+f*(b-a) for a,b in ((360,89),(884,595),(54,34),(-26,-15)))
    c=1-2*(lead-x)/chord
    return z-thick*sqrt(1-c*c)*(1+.45*c)
