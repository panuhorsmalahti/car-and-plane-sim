"""Shared flight-deck dimensions and control locations (centimetres)."""
from math import radians, sin, cos

PANEL_X = 1492.0
PANEL_BOTTOM, PANEL_TOP = 52.0, 122.0
PANEL_HALF = 100.0
GLASS = 20.3          # 8 x 8 in active display area
BEZEL_W = 25.2
BEZEL_H = 25.2
SCREEN_X = 1490.1     # display glass, 1.9 cm behind the printed panel face

# Display centre (Y, Z).  Six 737 NG display units plus the standby column.
DISPLAYS = {
    'PFD_L': (-65.5, 98.2),
    'ND_L': (-37.5, 98.2),
    'EICAS': (0.0, 98.2),
    'AUX': (0.0, 72.0),
    'PFD_R': (65.5, 98.2),
    'ND_R': (37.5, 98.2),
}

# Mode control panel plane on the glare shield.  Image right is +Y, image up
# climbs forward along the sloped face.
MCP_CENTER = (1482.0, 0.0, 133.7)
MCP_WIDTH, MCP_HEIGHT = 78.0, 13.0
MCP_TILT = radians(10.0)
MCP_UP = (sin(MCP_TILT), 0.0, cos(MCP_TILT))
MCP_NORMAL = (-cos(MCP_TILT), 0.0, sin(MCP_TILT))

# Mode control panel rotary knobs: (u, v, radius, pointer_deg).
MCP_KNOBS = [
    (0.080, 0.58, 1.65, -40),   # captain course
    (0.920, 0.58, 1.65, -40),   # first officer course
    (0.210, 0.58, 1.45, -25),   # N1
    (0.293, 0.58, 1.55, 15),    # speed
    (0.432, 0.58, 1.50, -10),   # heading
    (0.557, 0.58, 1.55, 20),    # altitude
    (0.676, 0.58, 1.50, 0),     # vertical speed
    (0.766, 0.44, 1.05, 30),    # F/D A
    (0.812, 0.44, 1.05, 30),    # A/T arm
]
# LED windows in the MCP texture: (key, u, v) centred on the unlit window.
MCP_LEDS = {
    'CRS_L': (0.080, 0.275),
    'CRS_R': (0.920, 0.275),
    'SPEED': (0.293, 0.275),
    'HDG': (0.432, 0.275),
    'ALT': (0.557, 0.275),
    'VS': (0.676, 0.275),
}

# Forward overhead, viewed from the seats. Rows are grouped by system.
OVERHEAD_CENTER = (1421., 0., 177.)
OVERHEAD_WIDTH, OVERHEAD_LENGTH = 107., 64.
OVERHEAD_RIGHT = (0., 1., 0.)
OVERHEAD_UP = (-.916515, 0., .4)
OVERHEAD_NORMAL = (-.4, 0., -.916515)
# Keyed overlay positions on square 768x768 display textures, as (u, v).
PFD_OVERLAYS = {
    'speed': (0.129, 0.458), 'alt': (0.874, 0.458),
    'vs': (0.893, 0.714), 'hdg': (0.500, 0.911),
}
ND_OVERLAYS = {'trk': (0.500, 0.058)}
EICAS_OVERLAYS = {'n1_l': (0.250, 0.305), 'n1_r': (0.750, 0.305)}
AUX_OVERLAYS = {'n2_l': (0.250, 0.305), 'n2_r': (0.750, 0.305)}

# CDU keypad centres are shared with the runtime mouse hit targets.
CDU_KEYS = []
for r in range(6):
    for side, prefix in ((-1, 'L'), (1, 'R')):
        CDU_KEYS.append((prefix+str(r+1), side*6.45, 12.1-r*1.36, .92, .86))
for r, names in enumerate((('INIT REF','RTE','CLB','CRZ','DES'),
                            ('LEGS','DEP ARR','HOLD','FIX','PROG'),
                            ('PREV PAGE','NEXT PAGE','MENU','EXEC','CLR'))):
    for c, name in enumerate(names):
        CDU_KEYS.append((name,-5.22+c*1.28,-.85-r*1.55,1.14,1.31))
for r, names in enumerate(('123','456','789','.0/')):
    for c, name in enumerate(names):
        CDU_KEYS.append((name,-5.15+c*1.79,-5.6-r*1.64,1.48,1.38))
for r, names in enumerate(('ABCDE','FGHIJ','KLMNO','PQRST','UVWXY',('Z','SP','DEL','/','+/-'))):
    for c, name in enumerate(names):
        CDU_KEYS.append((name,1.15+c*1.15,-3.95-r*1.36,1.02,1.17))
CDU_KEYS.extend([('BRT-',-.78,.65,1.2,.88),('BRT+',.78,.65,1.2,.88)])

# Speed brake and flap levers, between the thrust levers and the trim wheels.
HANDLE_Y, HANDLE_FORWARD, HANDLE_TRAVEL = 11.4, 1437., 28.

MCP_MODES = ('FD L','A/T','N1','SPEED','LVL CHG','VNAV','HDG SEL','LNAV',
             'VOR LOC','APP','ALT HLD','V/S','CMD A','CMD B','CWS A','CWS B','FD R')
MCP_SELECTORS = ('CRS L','CRS R','N1 SET','IAS','HDG','ALT','VS')
