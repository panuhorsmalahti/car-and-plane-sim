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
    'ND_L': (-65.5, 98.2),
    'PFD_L': (-37.5, 98.2),
    'EICAS': (0.0, 98.2),
    'AUX': (0.0, 72.0),
    'PFD_R': (37.5, 98.2),
    'ND_R': (65.5, 98.2),
}

# Mode control panel plane on the glare shield.  Image right is +Y, image up
# climbs forward along the sloped face.
MCP_CENTER = (1500.0, 0.0, 145.5)
MCP_WIDTH, MCP_HEIGHT = 124.0, 23.25
MCP_TILT = radians(35.0)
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
# Raised push buttons: (u, v, width, height, colour).
MCP_BUTTONS = [
    (0.036, 0.84, 1.15, 0.95, 'grey'), (0.063, 0.84, 1.15, 0.95, 'grey'),
    (0.091, 0.84, 1.15, 0.95, 'grey'), (0.120, 0.84, 1.15, 0.95, 'grey'),
    (0.195, 0.84, 1.25, 0.95, 'amber'), (0.244, 0.84, 1.25, 0.95, 'grey'),
    (0.289, 0.84, 1.25, 0.95, 'grey'), (0.333, 0.84, 1.25, 0.95, 'grey'),
    (0.401, 0.84, 1.25, 0.95, 'grey'), (0.440, 0.84, 1.25, 0.95, 'green'),
    (0.480, 0.84, 1.25, 0.95, 'grey'),
    (0.517, 0.84, 1.25, 0.95, 'grey'), (0.558, 0.84, 1.25, 0.95, 'amber'),
    (0.600, 0.84, 1.25, 0.95, 'grey'),
    (0.643, 0.84, 1.25, 0.95, 'grey'), (0.683, 0.84, 1.25, 0.95, 'grey'),
    (0.759, 0.80, 1.9, 1.05, 'grey'), (0.810, 0.80, 1.9, 1.05, 'grey'),
    (0.759, 0.875, 1.9, 0.80, 'grey'), (0.810, 0.875, 1.9, 0.80, 'grey'),
    (0.880, 0.84, 1.15, 0.95, 'grey'), (0.908, 0.84, 1.15, 0.95, 'grey'),
    (0.936, 0.84, 1.15, 0.95, 'grey'), (0.964, 0.84, 1.15, 0.95, 'grey'),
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

# Overhead panel: 12 columns by 4 rows of lights and switches.
OVERHEAD_LEFT = [
    ('FLT CTRL', 'A', 'toggle'), ('FLT CTRL', 'B', 'toggle'),
    ('SPOILER', 'A', 'toggle'), ('SPOILER', 'B', 'toggle'),
    ('YAW DAMPER', 'A', 'toggle'), ('YAW DAMPER', 'B', 'toggle'),
    ('FUEL PUMP', 'L FWD', 'toggle'), ('FUEL PUMP', 'R FWD', 'toggle'),
    ('CENTER', 'L', 'toggle'), ('CENTER', 'R', 'toggle'),
    ('WINDOW HEAT', 'L FWD', 'knob'), ('WINDOW HEAT', 'R FWD', 'knob'),
    ('ELEC HYD', 'PUMP A', 'toggle'), ('ELEC HYD', 'PUMP B', 'toggle'),
    ('ENG HYD', 'PUMP A', 'toggle'), ('ENG HYD', 'PUMP B', 'toggle'),
    ('PITOT', 'HEAT A', 'toggle'), ('PITOT', 'HEAT B', 'toggle'),
    ('LIGHT', 'LOGO', 'toggle'), ('LIGHT', 'WHEEL', 'toggle'),
    ('POSITION', 'STEADY', 'toggle'), ('ANTI COLL', 'ON', 'toggle'),
    ('SEAT BELTS', 'ON', 'toggle'), ('NO SMOKING', 'ON', 'toggle'),
]
OVERHEAD_ROWS = []
for _section in range(2):
    for _row in range(4):
        for _col in range(3):
            _index = _section * 4 * 3 + _row * 3 + _col
            if _index >= len(OVERHEAD_LEFT):
                break
            _a, _b, _kind = OVERHEAD_LEFT[_index]
            _u = (0.060 + _section * 0.50) + _col * 0.145
            _v = 0.145 + _row * 0.235
            OVERHEAD_ROWS.append((_u, _v, _kind, _a + '  ' + _b))
# Mirror the right side to fill the first officer's half.
OVERHEAD_ROWS += [(1.0 - _u, _v, _kind, _label) for _u, _v, _kind, _label in list(OVERHEAD_ROWS)]
OVERHEAD_WIDTH, OVERHEAD_LENGTH = 150.0, 37.5
OVERHEAD_CENTER = (1428.0, 0.0, 178.0)
# Image-up points aft and up toward the roof; the panel face looks down and aft.
OVERHEAD_RIGHT = (0.0, 1.0, 0.0)
OVERHEAD_UP = (-0.80, 0.0, 0.60)
OVERHEAD_NORMAL = (-0.60, 0.0, -0.80)

# Keyed overlay positions on square 768x768 display textures, as (u, v).
PFD_OVERLAYS = {
    'speed': (0.129, 0.458), 'alt': (0.874, 0.458),
    'vs': (0.893, 0.714), 'hdg': (0.500, 0.911),
}
ND_OVERLAYS = {'trk': (0.500, 0.058)}
EICAS_OVERLAYS = {'n1_l': (0.250, 0.305), 'n1_r': (0.750, 0.305)}
AUX_OVERLAYS = {'n2_l': (0.250, 0.305), 'n2_r': (0.750, 0.305)}
