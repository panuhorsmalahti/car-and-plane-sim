"""Boeing 737-800 NG flight deck modelled after United N35204 (photo 11631903).

Coordinates match the airliner generator: X forward, Y right, Z up, centimetres.
The flight deck spans roughly X 1280..1560 with the instrument panel face at
X = 1492, the mode control panel on the glare shield and the pedestal below.
"""
from math import radians, sin, cos, tau, sqrt, pi
from model import *
import cockpit_layout as L
import overhead_layout as O

paint.update({
    'trim:cockpit': (.074, .083, .095, 0., .60),
    'trim:glareshield': (.0045, .0052, .0062, 0., .95),
    'trim:sidewall': (.215, .222, .222, 0., .68),
    'trim:carpet': (.026, .029, .033, 0., .95),
    'trim:seat': (.026, .043, .076, 0., .9),
    'trim:sheepskin': (.31, .31, .32, 0., 1.),
    'trim:rubber': (.008, .009, .011, 0., .82),
    'ck_black': (.006, .0075, .0095, .12, .32),
    'ck_darkmetal': (.042, .048, .057, .70, .37),
    'ck_metal': (.115, .13, .145, .82, .34),
    'ck_steel': (.30, .33, .36, .9, .27),
    'ck_ridge': (.42, .39, .32, .12, .43),
    'ck_grip': (.36, .37, .36, 0., .5),
    'ck_btn': (.060, .068, .078, .18, .44),
    'ck_amber': (.72, .28, .022, .15, .33, 1.15),
    'ck_green': (.022, .58, .16, 0., .34, .70),
    'ck_red': (.62, .028, .02, .1, .3, 1.05),
    'ck_guard': (.34, .012, .01, .1, .34, .12),
    'ck_knob': (.42, .43, .42, 0., .38, .10),
    'ck_yellow': (.77, .60, .014, .1, .35, .30),
    'paper': (.77, .77, .70, 0., .76),
    'glass_air': (.034, .068, .098, .0, .055, 0., .065),
    'visor_green': (.004, .030, .012, 0., .16, 0., .50),
    'visor_purple': (.005, .028, .014, 0., .16, 0., .50),
})

for _name in ('trim:cockpit', 'trim:sidewall', 'trim:carpet', 'trim:seat', 'trim:glareshield',
              'ck_black', 'ck_darkmetal', 'ck_metal', 'ck_btn'):
    _r, _g, _b, *_rest = paint[_name]
    paint[_name] = (_r*1.03, _g, _b*.94, *_rest)

# Textured display glass (scr:) and printed/illuminated decals (tex:).
# Values: tint RGB, metal, roughness, emissive gain/glow, glazing density.
for _name, _gain in {'PFD': 2.8, 'ND': 2.8, 'EICAS': 2.8, 'AUX': 2.8, 'CDUL': 2.2, 'CDUR': 2.2, 'STBY_ADI': 2.8, 'STBY_ASI': 2.5, 'STBY_ALT': 2.5, 'CLOCK': 2.5}.items():
    paint['scr:' + _name] = (1., 1., 1., 0., .12, _gain, 0.)
for _side in ('L', 'R'):
    paint['scr:ND_' + _side] = paint['scr:ND']
    paint['scr:PFD_' + _side] = paint['scr:PFD']
for _name, _rough, _glow in [('PANEL', .60, 0.), ('STBY_ADI', .22, .16), ('STBY_ASI', .30, .10),
                             ('STBY_ALT', .30, .10), ('CLOCK', .28, .12), ('MCP', .52, 0.),
                             ('OVERHEAD', .68, .06),
                             ('PEDESTAL', .56, 0.), ('OVERHEAD_LIT', .4, 1.6), ('IRS', .62, .06), ('IRS_LIT', .4, 1.6), ('GLAREL', .62, .06), ('GLAREL_LIT', .4, 1.6), ('GLARER', .62, .06), ('GLARER_LIT', .4, 1.6), ('QUAD', .62, .06), ('QUAD_LIT', .4, 1.6), ('AFT', .62, .06), ('AFT_LIT', .4, 1.6), ('P18', .62, .06), ('P6', .62, .06), ('SIDEL', .62, .06), ('SIDEL_LIT', .4, 1.6), ('SIDER', .62, .06), ('SIDER_LIT', .4, 1.6), ('CDU_KEYS', .48, 0.)]:
    paint['tex:' + _name] = (1., 1., 1., 0., _rough, _glow, 0.)

FWD = X
RGT = Y
UPV = Z
PILOT_FWD = -X          # normal of the main instrument panel toward the crew


def unit(v):
    return V(v).normalized()


def obox(m, center, right, up, size, r=0.0):
    """Oriented rounded box. Local x=right, y=up, z=right x up."""
    R, U = unit(right), unit(up)
    B = R.cross(U)
    pts, faces = bevel(tuple(size), r)
    C = V(center)
    add(m, [C + R * p[0] + U * p[1] + B * p[2] for p in pts], faces, bool(r))


def cap_box(m, center, right, up, width, height, depth, r=0.0, mat='ck_btn'):
    """A panel-facing cap whose face is -right x up."""
    obox(m, center, right, up, (width, height, depth), r)


def wbox(m, center, size, r=0.0):
    """World-axis rounded box; size is (X, Y, Z)."""
    obox(m, center, X, Y, size, r)


def knob(m, base, right, up, radius=1.35, depth=1.5, angle=0, mat='ck_darkmetal',
         pointer='white', cap=True, flange=True):
    """Rotary knob protruding toward -right x up from a panel surface."""
    R, U = unit(right), unit(up)
    N = -R.cross(U)
    C = V(base)
    if flange:
        lathe('ck_metal', C - N * .08, N, [(0., radius * 1.18), (.22, radius * 1.16), (.30, radius * 1.02)], 28)
    profile = [(.02, radius * .93), (depth * .16, radius), (depth * .78, radius),
               (depth * .96, radius * .86), (depth * 1.08, radius * .58)]
    lathe(mat, C, N, profile, 28)
    if mat == 'ck_ridge':
        for i in range(20):
            a = tau*i/20
            q = C + (R*cos(a) + U*sin(a))*radius
            line(mat, [q+N*depth*.22, q+N*depth*.76], .065, 5)
    if cap:
        disc('ck_black' if mat != 'ck_black' else 'ck_darkmetal', C + N * (depth * 1.085), N, radius * .54, .24, 24)
        a = radians(angle)
        direction = U * cos(a) + R * sin(a)
        line(pointer, [C + N * (depth * 1.14) + direction * radius * .10,
                       C + N * (depth * 1.14) + direction * radius * .88], max(.11, radius * .12), 6)
    return N


def toggle(m, base, right, up, on=True, scale=1.0, lit=True):
    R, U = unit(right), unit(up)
    N = -R.cross(U)
    C = V(base)
    # Hex nut and threaded collar.
    lathe('ck_metal', C - N * .05, N, [(0., .78 * scale), (.30 * scale, .76 * scale),
                                      (.46 * scale, .58 * scale), (.56 * scale, .58 * scale)], 12)
    sign = 1 if on else -1
    tip = C + N * (.58 * scale) + U * (sign * 1.45 * scale)
    line('ck_steel', [C + N * (.42 * scale), tip], .27 * scale, 8)
    disc('ivory', tip + (N * .3 + U * (sign * .16)) * scale,
         (N * .9 + U * (sign * .3)).normalized(), .34 * scale, .58 * scale, 14)
    if lit:
        # On-state lamp at the upper end of the switch.
        P = C + U * (1.05 * scale) + N * .02
        cap_box(m, P, R, U, .6 * scale, .28 * scale, .16, .06, 'ck_green')


def raised_button(m, base, right, up, half_w, half_h, depth=.55, mat='ck_btn'):
    R, U = unit(right), unit(up)
    N = -R.cross(U)
    C = V(base) + N * (depth * .5)
    obox(m, C, R, U, (half_w * 2, half_h * 2, depth), min(half_w, half_h) * .28)


def build_display(m, key, center_yz, screen):
    Y0, Z0 = center_yz
    X0 = L.SCREEN_X
    W, H, G = L.BEZEL_W, L.BEZEL_H, L.GLASS
    for y in (-1, 1):
        for z in (-1, 1):
            fastener(V((1489, Y0+y*11.36, Z0+z*11.36)))
    # Active matrix glass behind the bezel.
    texplane(screen, (X0, Y0, Z0), RGT, UPV, G, G, out=PILOT_FWD)
    BX = 1490.6
    T = (W - G) * .5
    D = 3.0
    for dz in (-1, 1):
        obox('ck_black', (BX, Y0, Z0 + dz * (G * .5 + T * .5)), RGT, UPV, (W, T, D), .38)
    for dy in (-1, 1):
        obox('ck_black', (BX, Y0 + dy * (G * .5 + T * .5), Z0), RGT, UPV, (T, G, D), .38)
    # Thin bright edge around the inner bezel opening.
    for dz in (-1, 1):
        obox('ck_darkmetal', (1488.98, Y0, Z0 + dz * (G * .5 + .12)), RGT, UPV, (G + .9, .24, .25), .08)
    for dy in (-1, 1):
        obox('ck_darkmetal', (1488.98, Y0 + dy * (G * .5 + .12), Z0), RGT, UPV, (.24, G + .9, .25), .08)


def build_main_panel():
    Y0, Z0 = 0.0, 0.5 * (L.PANEL_BOTTOM + L.PANEL_TOP)
    # Panel core box and printed faceplate decal.
    obox('trim:cockpit', (1505.0, Y0, Z0), RGT, UPV, (2 * L.PANEL_HALF + 2, L.PANEL_TOP - L.PANEL_BOTTOM + .6, 24.0), 1.8)
    texplane('tex:PANEL', (L.PANEL_X - .16, Y0, Z0), RGT, UPV, 2 * L.PANEL_HALF, L.PANEL_TOP - L.PANEL_BOTTOM, out=PILOT_FWD)
    # Top lip and head roll under the glare shield.
    wbox('ck_darkmetal', (1500.0, 0, L.PANEL_TOP + .2), (3.0, 204.0, 1.4), .35)
    for key, center in L.DISPLAYS.items():
        screen = {'ND_L': 'scr:ND_L', 'PFD_L': 'scr:PFD_L', 'EICAS': 'scr:EICAS',
                  'AUX': 'scr:AUX', 'PFD_R': 'scr:PFD_R', 'ND_R': 'scr:ND_R'}[key]
        build_display('FlightDeck', key, center, screen)

    # Integrated standby instrument column, left of the EICAS.
    sy = -18.75
    for (sz, face, radius) in ((105.5, 'scr:STBY_ADI', 4.5), (93.0, 'scr:STBY_ASI', 4.35), (80.5, 'scr:STBY_ALT', 4.35)):
        disc('ck_black', (1490.8, sy, sz), X, 5.15, 2.2, 40)
        disc_uv(face, (1489.55 - .06, sy, sz), RGT, UPV, radius, out=PILOT_FWD, n=56)
        ring('ck_black', (1489.45, sy, sz), X, 4.78, .50, 56)
        ring('ck_metal', (1489.10, sy, sz), X, 4.30, .10, 56)
    # Glareshield chronometer on the right side of the upper strip.
    cy, cz = 18.75, 116.5
    disc('ck_black', (1490.9, cy, cz), X, 2.85, 2.0, 36)
    disc_uv('scr:CLOCK', (1489.65, cy, cz), RGT, UPV, 2.35, out=PILOT_FWD, n=48)
    ring('ck_black', (1489.55, cy, cz), X, 2.55, .30, 48)

    # Landing gear lever and its three green down-lock lamps.
    part('GearHandle')
    line('ck_steel', [(1, 0, 0), (-9, 0, 0)], .54, 10)
    disc('ck_black', (-8, 0, 0), Y, 2.2, 2.1, 24)
    for side in (-1, 1):
        disc('ck_ridge', (-8, side*1.1, 0), Y, 1.72, .35, 24)
        disc('ck_metal', (-8, side*1.3, 0), Y, .58, .2, 12)
    part('FlightDeck')
    for dy in (-2.4, 0, 2.4):
        wbox('ck_black', (1491.4, 19+dy, 106), (.98, 2.37, 2.2), .21)
    part('DownLocks')
    for dy in (-2.4, 0, 2.4):
        wbox('ck_green', (-.25, dy, 0), (.42, 1.92, 1.22), .18)
    part('FlightDeck')


# ----------------------------------------------------------------------- MCP
MCP_C = V(L.MCP_CENTER)
MCP_R = RGT
MCP_U = V(L.MCP_UP)
MCP_N = V(L.MCP_NORMAL)


def mcp_point(u, v, lift=0.0):
    return (MCP_C + MCP_R * ((u - .5) * L.MCP_WIDTH) + MCP_U * ((.5 - v) * L.MCP_HEIGHT)
            + MCP_N * lift)


def build_mcp():
    # Recessed mounting slab under the MCP faceplate.
    obox('ck_black', MCP_C - MCP_N * .9, MCP_R, MCP_U, (L.MCP_WIDTH + 3.0, L.MCP_HEIGHT + 2.6, 1.8), .55)
    texplane('tex:MCP', MCP_C + MCP_N * .05, MCP_R, MCP_U, L.MCP_WIDTH, L.MCP_HEIGHT, out=MCP_N)
    controls=[]
    for i, (u, v, radius, angle) in enumerate(L.MCP_KNOBS[:7]):
        base = mcp_point(u, v, .05)
        knob('FlightDeck',base,MCP_R,MCP_U,radius=radius*.79,depth=radius*1.22,angle=0,mat='ck_ridge',pointer='ck_black')
        part('McpPointer')
        line('white',[MCP_N*.04+MCP_U*.14,MCP_N*.04+MCP_U*radius*.68],.12,8)
        part('FlightDeck')
        controls.append((L.MCP_SELECTORS[i],base+MCP_N*radius*1.44,True))
    for i, mode in enumerate(L.MCP_MODES):
        point=mcp_point(.065+i*.054,.851,.09)
        keycap(point,mode,3.76)
        controls.append((mode,point+MCP_N*.82,False))
    part('McpLamp')
    obox('ck_green',V((0,0,0)),Y,MCP_U,(1.75,.22,.11),.045)
    part('FlightDeck')
    lines=['// Generated from the physical MCP by Tools/Art/cockpit.py.', '#pragma once',
           '#include "CoreMinimal.h"', '', 'struct FMcpControl { const TCHAR* Name; FVector Position; bool Rotary; };',
           'inline const FMcpControl McpControls[] =', '{']
    for name,p,rotary in controls:
        lines.append(f'    {{TEXT("{name}"),{{{p.x:.4f},{p.y:.4f},{p.z:.4f}}},{str(rotary).lower()}}},')
    lines.extend(['};',''])
    header=root/'Source/SimulationGame/McpLayout.h'
    content='\n'.join(lines)
    if not header.exists() or header.read_text()!=content:
        header.write_text(content,newline='\n')
    # Side bolts / brackets tying the mode control panel into the glare shield.
    for u in (.012, .988):
        for v in (.12, .88):
            P = mcp_point(u, v, .35)
            disc('ck_metal', P, MCP_N, .52, .45, 12)


# ----------------------------------------------------------------- glare shield
def build_glareshield():
    # Separate the hood, eyebrow and lower bumper to leave a recessed control strip.
    wbox('trim:glareshield', (1519, 0, 133), (65, 179, 15), 3)
    wbox('trim:glareshield', (1513, 0, 141.7), (68, 178, 3.6), 1.65)
    wbox('trim:rubber', (1488, 0, 142.65), (24, 126, 2.4), 1.1)
    wbox('ck_black', (1489, 0, 122.6), (8, 175, 1.6), .6)
    # The hollow under the hood is closed at the back.
    wbox('trim:glareshield', (1511, 0, 125), (24, 178, 9), .5)
    for side in (-1, 1):
        wing = V((MCP_C.x, side * 75, MCP_C.z))
        obox('trim:glareshield', wing + X * 4, Y, MCP_U, (28, 15, 8), 2)
        obox('ck_black', wing, Y, MCP_U, (23, 8, 2), .5)
        # EFIS controls for each pilot, with nested range and mode selectors.
        c = V((MCP_C.x, side * 50.8, MCP_C.z))
        obox('trim:cockpit', c + X, Y, MCP_U, (22, 13, 2), .48)
        for y in (-10, 10):
            for z in (-5.6, 5.6):
                fastener(c + Y*y + MCP_U*z + MCP_N*.13, MCP_N)
        for y, z, title in ((-7, 3, 'MINS'), (7, 3, 'BARO'), (-3.5, -.8, 'MODE'), (3.5, -.8, 'RANGE')):
            q = c + Y*y + MCP_U*z + MCP_N*.12
            label('white', q + MCP_U*2.08, title, 1.04, Y, MCP_U)
            knob('FlightDeck', q, Y, MCP_U, 1.48, 1.45, y*8, 'ck_ridge')
            disc('ck_black', q + MCP_N*1.65, MCP_N, .91, .55, 20)
            label('white', q + MCP_N*1.96, {7:'STD', -7:'RST', -3.5:'CTR', 3.5:'TFC'}[y], .68, Y, MCP_U)
        for y in (-8.4, 8.4):
            toggle('FlightDeck', c + Y*y - MCP_U*.75, Y, MCP_U, scale=.77, lit=False)
        for i, title in enumerate(('WXR','STA','WPT','ARPT','DATA','POS','TERR')):
            keycap(c + Y*((i-3)*2.8) - MCP_U*4.5, title, 2.43)
        for y, title in ((-2,'FPV'), (2,'MTRS')):
            keycap(c + Y*y + MCP_U*3.4, title, 2.6)


def print_on(m, p, text, h, right=Y, up=Z):
    """Dark print on a bright surface. Hairlines would drown in the light around them, so the strokes are heavier."""
    pts, faces = heavy_letters(text, .022, 1.08)
    add(m, [V(p) + h*(v.x*right + v.y*up) for v in pts], faces, out=up.cross(right))


def fastener(p, normal=-X):
    disc('ck_darkmetal', p, normal, .37, .22, 10)
    d = (Y + normal.cross(Y)*sin(p.y + p.z)) * .24
    line('ck_black', [p + normal*.112 - d, p + normal*.112 + d], .065, 5)


def keycap(p, title, width, active=False):
    obox('ck_black', p + MCP_N*.29, Y, MCP_U, (width, 1.95, .63), .2)
    obox('ck_btn', p + MCP_N*.63, Y, MCP_U, (width-.28, 1.68, .18), .075)
    label('white', p + MCP_N*.75 - MCP_U*.12, title, .8, Y, MCP_U)
    if active:
        obox('ck_green', p + MCP_N*.75 + MCP_U*.55, Y, MCP_U, (1.3, .18, .07))


# -------------------------------------------------------------------- overhead
def overhead_point(u, v, lift=0.0):
    C = V(L.OVERHEAD_CENTER)
    return (C + RGT * ((u - .5) * L.OVERHEAD_WIDTH) + V(L.OVERHEAD_UP) * ((.5 - v) * L.OVERHEAD_LENGTH)
            + V(L.OVERHEAD_NORMAL) * lift)


def panel_point(panel, x, y, lift=0.0):
    return (V(panel['centre']) + V(panel['right'])*(x-panel['width']/2) + V(panel['up'])*(panel['length']/2-y)
            + V(panel['normal'])*lift)


def build_switch_panel(panel):
    key, W, H = panel['key'], panel['width'], panel['length']
    R, U, N = V(panel['right']), V(panel['up']), V(panel['normal'])

    def at(x, y, lift):
        return panel_point(panel, x, y, lift)

    def face(mat, x, y, w, h, lift):
        texplane(mat, at(x, y, lift), R, U, w, h, out=N,
                 uv=((x-w/2)/W, (y-h/2)/H, (x+w/2)/W, (y+h/2)/H))

    if panel['printed']:
        depth = 3.4 if key == 'OVERHEAD' else 1.4
        grow = 3. if key == 'OVERHEAD' else .5
        obox('ck_black', V(panel['centre'])-N*(depth/2-.1), R, U, (W+grow, H+grow/2, depth), .4)
        face('tex:' + key, W/2, H/2, W, H, .62)
    for title, x, y, w, h, on in O.MODULES:
        if on != key or min(w, h) < 9:
            continue
        for dx in (.9, w-.9):
            for dy in (.9, h-.9):
                fastener(at(x+dx, y+dy, .72), N)
    for name, x, y, kind, default, positions, title, on in O.CONTROLS:
        if on != key:
            continue
        p = at(x, y, .66)
        if kind in ('sw', 'sw3', 'guard'):
            lathe('ck_metal', p, N, [(0, .84), (.18, .84), (.42, .66), (.66, .54)], 12)
        elif kind == 'cb':
            lathe('ck_metal', p, N, [(0, .98), (.12, .98), (.2, .82), (.5, .8), (.5, .5)], 16)
        elif kind == 'knob' and panel['printed']:
            lathe('ck_darkmetal', p, N, [(0, 1.62), (.16, 1.55)], 28)
        elif kind == 'push' and title:
            # Buttons without a legend are the lit annunciator itself.
            ring('ck_metal', at(x, y, .75), N, .72, .14, 24)
            disc('ck_btn', at(x, y, .9), N, .6, .55, 24)
    for name, x, y, w, h, legend, colour, on in O.LAMPS:
        if on != key:
            continue
        for sign in (-1, 1):
            obox('ck_black', at(x, y+sign*h/2, .78), R, U, (w+.3, .16, .3), .05)
            obox('ck_black', at(x+sign*w/2, y, .78), R, U, (.16, h+.3, .3), .05)
    for name, x, y, r, title, low, high, marks, on in O.GAUGES:
        if on != key:
            continue
        ring('ck_black', at(x, y, .8), N, r+.12, .22, 44)
        ring('ck_metal', at(x, y, 1.0), N, r+.02, .08, 44)
    for name, x, y, w, h, on in O.WINDOWS:
        if on != key:
            continue
        obox('ck_black', at(x, y, .72), R, U, (w, h, .12), .05)
        for sign in (-1, 1):
            obox('ck_darkmetal', at(x, y+sign*(h/2+.2), .9), R, U, (w+.8, .4, .55), .12)
            obox('ck_darkmetal', at(x+sign*(w/2+.2), y, .9), R, U, (.4, h, .55), .12)
    for i, (name, x, y, w, h, legend, colour, on) in enumerate(O.LAMPS):
        if on == key:
            part('Lamp%d' % i)
            face('tex:%s_LIT' % key, x, y, w-.1, h-.1, .74)
            part('FlightDeck')


def build_oxygen_mask():
    """A quick-donning mask in its box beside the seat, and one of the two doors, both about their mounts."""
    w, h = O.MASK[2]/2, O.MASK[3]/2
    part('OxyDoor')     # hinged along X at the origin, closing toward +Y
    obox('trim:cockpit', (0, w*.40, .1), X, Y, (O.MASK[3]-.5, w*.74, .5), .15)
    line('ck_metal', [(-h+.6, 0, .1), (h-.6, 0, .1)], .28, 10)
    for x in (-h*.62, h*.62):
        disc('ck_metal', (x, w*.62, .38), Z, .32, .16, 12)
    part('OxyMask')     # stowed face down: harness, regulator and the two red grips
    obox('ck_black', (0, 0, 1.0), X, Y, (O.MASK[3]-2.5, w*2-1.8, 2.0), .9)
    lathe('ck_darkmetal', (-1.5, 0, 1.9), Z, [(0, 2.1), (1.1, 2.0), (1.5, 1.5), (1.6, .2)], 24)
    for s in (-1, 1):
        obox('ck_guard', (3.2, s*.85, 3.1), X, Z, (5.6, 3.4, .9), .4)
        line('ck_black', [(-6, s*1.8, 1.9), (-2.8, s*2.6, 2.2), (1.2, s*2.7, 2.2), (5.6, s*1.5, 1.9)], .5, 10)
    obox('white', (3.2, 0, 4.85), X, Y, (2.4, .5, .08))


def build_overhead():
    N = V(L.OVERHEAD_NORMAL)
    U = V(L.OVERHEAD_UP)
    C = V(L.OVERHEAD_CENTER)
    for panel in O.PANELS:
        build_switch_panel(panel)
    # Aft electronic panel pedestal, down to the floor.
    wbox('trim:cockpit', (1344.0, 0.0, 52.0), (72.0, 51.0, 24.0), 2.5)

    # Moving parts are modelled at the origin in the panel frame.
    part('DeckSwitch')
    line('ck_steel', [(0, 0, 0), (0, 0, -2.3)], .3, 12)
    lathe('ck_knob', V((0, 0, -2.05)), Z, [(-1.2, .15), (-1.03, .52), (-.64, .6), (.27, .58), (.46, .42)], 18)
    part('DeckKnob')
    lathe('ck_knob', V((0, 0, 0)), N, [(.05, 1.3), (.45, 1.28), (.7, 1.05), (.78, .9)], 28)
    obox('ck_knob', N*1.15, Y, U, (.82, 2.85, .85), .3)
    obox('ck_black', N*1.6+U*.85, Y, U, (.16, 1.05, .08))
    part('DeckValueKnob')
    lathe('ck_knob', V((0, 0, 0)), N, [(.05, 1.25), (1.35, 1.18), (1.55, .9), (1.6, .3)], 28)
    for i in range(18):
        a = tau*i/18
        q = (Y*cos(a)+U*sin(a))*1.24
        line('ck_knob', [q+N*.15, q+N*1.3], .085, 5)
    part('DeckGuard')
    # Hinged along its aft edge; closed it lies over the lever toward the windscreen.
    for sign in (-1, 1):
        obox('ck_guard', Y*sign*.93-U*1.7+N*1.55, Y, U, (.2, 3.5, 2.5), .06)
    obox('ck_guard', -U*1.7+N*2.85, Y, U, (2.06, 3.5, .26), .08)
    line('ck_steel', [Y*-1.1+N*.35, Y*1.1+N*.35], .2, 8)
    # Pushed in, only the black cap shows. Pulled, it stands out on a white collar.
    part('DeckBreaker')
    disc('ck_knob', N*-.35, N, .52, 1.7, 16)
    disc('ck_black', N*.85, N, .6, .8, 20)
    build_oxygen_mask()
    part('DeckNeedle')
    line('ck_knob', [N*.12-U*.22, N*.12+U*.82], .045, 6)
    disc('ck_black', N*.14, N, .2, .2, 14)
    part('FlightDeck')
    # Retaining rim and overhead handholds.
    for sign in (-1, 1):
        rail = C + Y*sign*55.4
        line('ck_metal', [rail-U*31, rail+U*31], .54, 10)
        line('ck_black', [rail+U*8, rail+U*8+N*4, rail-U*7+N*4, rail-U*7], .78, 14)
    for z in (-33., 33.):
        line('ck_metal', [C+U*z-Y*55.4, C+U*z+Y*55.4], .62, 14)

    def vec(p):
        return f'{{{p.x:.4f},{p.y:.4f},{p.z:.4f}}}'

    kinds = {'sw': 'Toggle', 'sw3': 'Toggle3', 'guard': 'Guarded', 'knob': 'Knob', 'value': 'Value', 'push': 'Push', 'cb': 'Breaker'}
    order = [panel['key'] for panel in O.PANELS]
    by_key = {panel['key']: panel for panel in O.PANELS}
    lines = ['// Generated by Tools/Art/cockpit.py from overhead_layout.py.', '#pragma once',
             '#include "CoreMinimal.h"', '',
             'enum class EOverheadKind : uint8 { Toggle, Toggle3, Guarded, Knob, Value, Push, Breaker };',
             'struct FDeckPanel { FVector Right, Up, Normal; };',
             'struct FOverheadControl { const TCHAR* Name; FVector Position; int32 Panel; EOverheadKind Kind;',
             '    int32 Default; int32 Positions; const TCHAR* Labels[6]; };',
             'struct FOverheadLamp { const TCHAR* Name; };',
             'struct FOverheadGauge { const TCHAR* Name; FVector Position; int32 Panel; float Radius; float Low; float High; };',
             'struct FOverheadWindow { const TCHAR* Name; FVector Position; int32 Panel; };',
             'inline const FDeckPanel DeckPanels[] =', '{']
    lines += [f"    {{{vec(V(p['right']))},{vec(V(p['up']))},{vec(V(p['normal']))}}}," for p in O.PANELS]
    lines += ['};', 'inline const FOverheadControl OverheadControls[] =', '{']
    for name, x, y, kind, default, positions, title, on in O.CONTROLS:
        labels = ','.join(f'TEXT("{n}")' for n in positions)
        lines.append(f'    {{TEXT("{name}"),{vec(panel_point(by_key[on], x, y, .66))},{order.index(on)},'
                     f'EOverheadKind::{kinds[kind]},{default},{len(positions)},{{{labels}}}}},')
    lines += ['};', 'struct FDeckBreaker { const TCHAR* Name; int32 Amps; uint32 Buses; const TCHAR* Feeds[4]; };', 'inline const FDeckBreaker DeckBreakers[] =', '{']
    for name, (amps, feeds) in O.BREAKERS.items():
        lines.append('    {TEXT("%s"),%d,%d,{%s}},' % (name, amps, O.SUPPLY.get(name, 0), ','.join('TEXT("%s")' % f for f in feeds)))
    mask = [panel_point(by_key[key], O.MASK[0], O.MASK[1], .7) for key in ('SIDEL', 'SIDER')]
    lines += ['};', 'inline const FVector OxygenMasks[] = {%s};' % ','.join(vec(m) for m in mask),
              'inline const FOverheadLamp OverheadLampNames[] =', '{']
    lines += [f'    {{TEXT("{lamp[0]}")}},' for lamp in O.LAMPS]
    lines += ['};', 'inline const FOverheadGauge OverheadGauges[] =', '{']
    for name, x, y, r, title, low, high, marks, on in O.GAUGES:
        lines.append(f'    {{TEXT("{name}"),{vec(panel_point(by_key[on], x, y, .75))},{order.index(on)},{r:.2f}f,{low}.f,{high}.f}},')
    lines += ['};', 'inline const FOverheadWindow OverheadWindows[] =', '{']
    for name, x, y, w, h, on in O.WINDOWS:
        lines.append(f'    {{TEXT("{name}"),{vec(panel_point(by_key[on], x, y, .82))},{order.index(on)}}},')
    lines += ['};', '']
    target = root/'Source/SimulationGame/OverheadLayout.h'
    content = '\n'.join(lines)
    if not target.exists() or target.read_text() != content:
        target.write_text(content, newline='\n')


# --------------------------------------------------------------------- pedestal
def build_pedestal():
    # Core column between the seats.
    wbox('trim:cockpit', (1424.0, 0.0, 48.0), (136.0, 51.0, 23.0), 3.0)
    # Sloped top plate carrying the pedestal legends.
    slope = radians(3.4)
    fwd = unit((cos(slope), 0.0, sin(slope)))
    N = unit((-sin(slope), 0.0, cos(slope)))
    C = V((1426.0, 0.0, 64.3))
    obox('trim:cockpit', C - N * 1.0, RGT, fwd, (52.0, 80.0, 2.0), .7)
    texplane('tex:PEDESTAL', C + N * .06, RGT, fwd, 52.0, 78.0, out=N)
    # Front lip under the instrument panel.
    wbox('trim:glareshield', (1484.0, 0.0, 56.0), (8.0, 64.0, 10.0), 1.6)

    wbox('trim:cockpit', (1475, 0, 56), (31, 57, 9), 1.2)
    for side in (-1, 1):
        wbox('trim:cockpit', (1483, side*20.7, 69), (16, 16.8, 15), 1.4)
    # Control display units (captain and first officer).
    cdu_angle = radians(57.0)
    for s, screentex in ((-1, 'scr:CDUL'), (1, 'scr:CDUR')):
        cy = s * 20.7
        up_c = unit((sin(cdu_angle), 0.0, cos(cdu_angle)))
        n_c = unit((-cos(cdu_angle), 0.0, sin(cdu_angle)))
        Cc = V((1467.0, cy, 72.8))
        # Rear housing and side grab rails.
        obox('trim:cockpit', Cc - n_c * 1.0, RGT, up_c, (14.8, 27.0, 2.2), 1.1)
        for side in (-1, 1):
            obox('ck_metal', Cc + RGT * (side * 7.8) - n_c * .1 + up_c * 1.0, RGT, up_c, (1.1, 24.0, 2.8), .45)
        # Active CDU screen, recessed inside a dark bezel.
        scr_c = Cc + up_c * 8.75 + n_c * .22
        texplane(screentex, scr_c, RGT, up_c, 11.2, 8.4, out=n_c)
        for dz in (-1, 1):
            obox('ck_black', scr_c - n_c * .25 + RGT * 0 + up_c * (dz * 4.45), RGT, up_c, (12.6, 1.0, 1.2), .25)
        for dy in (-1, 1):
            obox('ck_black', scr_c - n_c * .25 + RGT * (dy * 5.95), RGT, up_c, (1.0, 8.4, 1.2), .25)
        # Individually raised and engraved keys with recessed borders.
        for key, y, z, width, height in L.CDU_KEYS:
            kp = Cc + RGT*y + up_c*z + n_c*.2
            obox('ck_black',kp,RGT,up_c,(width+.09,height+.09,.29),.1)
            obox('ck_btn',kp+n_c*.24,RGT,up_c,(width,height,.38),.13)
            if len(key)==2 and key[0] in 'LR' and key[1].isdigit():
                line('white',[kp+n_c*.45-RGT*.28,kp+n_c*.45+RGT*.28],.036,5)
            else:
                words=key.split()
                for i,word in enumerate(words):
                    size=min(.66,(width-.12)/(len(word)*.73))
                    label('white',kp+n_c*.46+up_c*(.21*(len(words)-1-2*i)),word,size,RGT,up_c)
        obox('ck_black',Cc+up_c*1.0+n_c*.2,RGT,up_c,(12.8,.12,.17))
        # Bracket feet joining the CDU to the pedestal top.
        obox('trim:cockpit', Cc - up_c * 11.8 - n_c * 3.2, RGT, up_c, (12.0, 5.0, 5.0), 1.2)

    # Keep the interaction positions synchronized with the engraved keycaps.
    lines=['// Generated from Tools/Art/cockpit_layout.py.', '#pragma once', '#include "CoreMinimal.h"', '',
           'struct FCduKey { const TCHAR* Name; double Y, Z; };', 'inline constexpr FCduKey CduKeys[] =', '{']
    for key,y,z,w,h in L.CDU_KEYS:
        lines.append(f'    {{TEXT("{key}"),{y:.3f},{z:.3f}}},')
    lines.extend(['};',''])
    header=root/'Source/SimulationGame/CduLayout.h'
    content='\n'.join(lines)
    if not header.exists() or header.read_text()!=content:
        header.write_text(content,newline='\n')

    # Throttle quadrant on the forward centre pedestal.
    qx, qz = 1421.0, 66.0
    for s in (-1, 1):
        # Lever gates and quadrant housing.
        wbox('ck_black', (qx, s * 3.1, qz + .18), (45.0, 1.6, .7), .25)
        # Engine start levers on their own plate, aft of the thrust levers.
        disc('ck_metal', (1408.0, s*2.8, 66.4), Z, 1.35, .7, 16)
        part('FuelHandleL' if s<0 else 'FuelHandleR')
        line('ck_steel', [(0, 0, 0), (.7, 0, 3.6)], .42, 8)
        line('ck_black', [(.7, 0, 3.6), (1.2, 0, 5.6)], .7, 10)
        wbox('ivory', (1.45, s*.5, 6.8), (1.5, 4.1, 2.1), .6)
        print_on('ck_black', (.6, s*.5, 6.8), '1' if s<0 else '2', 1.4)
        part('FlightDeck')
        # Tall thrust levers with the wide grey A/T disengage grips and reverser levers.
        part('ThrustLevers')
        y = s*3.1
        line('ck_metal', [(0, y, 0), (-3.5, y, 12), (-6, y, 20)], 1.25, 12)
        # Flat arms that carry a cross handle reaching outboard, and the go-around button beneath it.
        obox('ivory', (-4.9, y, 18.5), Y, (-.22, 0, 1), (2.5, 11, 2.9), .5)
        roll = [(0, .3), (.25, 1.5), (.8, 1.95), (3.2, 2.05), (6.6, 1.9), (7.4, 1.5), (7.75, .4)]
        lathe('ivory', (-6.2, s*.45, 24.6), s*Y, roll, 32)
        obox('ivory', (-7.4, s*4.3, 24.5), Y, Z, (6.2, 3.3, 1.9), .8)
        disc('ck_black', (-6.4, s*4.75, 20.6), Y, .8, .7, 20)
        for text, z, size in (('1' if s<0 else '2', 25.3, 1.35), ('A/T', 24.2, .72), ('DISENGAGE', 23.35, .62)):
            print_on('ck_black', (-8.46, s*4.3, z), text, size)
        # Reverse levers hinge on the front of the arms and stand a little higher.
        obox('ivory', (-1.6, y, 21.5), Y, (.05, 0, 1), (1.6, 11, 1.3), .4)
        lathe('ivory', (-1.3, s*.9, 27.2), s*Y, [(0, .2), (.2, .9), (.6, 1.1), (4.2, 1.1), (4.7, .8), (4.9, .2)], 24)
        part('FlightDeck')
    wbox('ck_black', (1408.6, 0, 65.4), (10.5, 11.5, 1.6), .4)
    for s in (-1, 1):
        wbox('trim:rubber', (1408.6, s*2.8, 66.15), (8.6, .9, .18), .05)
    label('white', (1412.6, 0, 66.3), 'IDLE', 1.15, Y, X)
    label('white', (1404.6, 0, 66.3), 'CUTOFF', 1.15, Y, X)
    # Grey quadrant housing with a dark gate for each lever.
    for y, width, radius, finish in ((0, 3.2, 14.7, 'trim:cockpit'), (-3.1, 3, 14.45, 'ck_black'),
                                     (3.1, 3, 14.45, 'ck_black'), (-7, 4.8, 15, 'trim:cockpit'), (7, 4.8, 15, 'trim:cockpit')):
        disc(finish, (qx, y, 56.5), Y, radius, width, 64)
    for side in (-1, 1):
        ring('ck_metal', (qx, side*4.72, 56.5), Y, 15, .16, 64)
        # Lever position index along the outer cheeks.
        for i in range(-5, 6):
            a = i*.125
            pos = V((qx+15.03*sin(a), side*7, 56.5+15.03*cos(a)))
            line('white', [pos-Y*.55, pos+Y*.55], .06, 5)
        # The take-off range of the stabiliser, in green beside the index.
        for i in range(-3, 4):
            a = -.1 + i*.055
            obox('ck_green', (qx+15.0*sin(a), side*8.6, 56.5+15.0*cos(a)), Y, (cos(a), 0, -sin(a)), (.75, .86, .16))
        for y in (14, 23):
            for x in (1402, 1418, 1431, 1452):
                fastener(C + fwd*(x-C.x) + Y*side*y + N*.15, N)
        # Recessed document bins beside the forward pedestal.
        wbox('trim:cockpit', (1448, side*20.8, 65.7), (15, 9, 2), .75)
        wbox('trim:rubber', (1448, side*20.8, 66.7), (13, 7.5, .45), .2)
        for k in range(3):
            wbox('paper', (1447+k*.36, side*20.8, 67+k*.16), (10, 6, .16), .07)
        label('ck_black', (1448, side*20.8, 67.45), 'EFHK', 1.65, Y, X)
        for k in range(4):
            wbox('ck_btn', (1446-k*.55, side*20.8, 67.44), (.13, 4.3-k*.32, .04))

    # Locations follow the slot centre lines in T_PEDESTAL.
    for side, title in ((-1, 'SPD BRK'), (1, 'FLAP')):
        part('FlapHandle' if side>0 else 'SpoilerHandle')
        base = V((0,0,0))
        top = Z*12 - X*2
        wbox('ck_black', base, (4, 2.9, 1.4), .54)
        line('ck_metal', [base, top], .77, 12)
        line('ck_ridge', [base+Z*2, top], .61, 10)
        wbox('ivory', top, (3.8, 6, 2.4), .66)
        print_on('ck_black', top+Z*1.3, title, 1.0, Y, X)
        disc('ck_metal', top+Y*side*3, Y, .61, .38, 12)
    part('FlightDeck')
    # Stabiliser trim wheels: large black wheels with a white index stripe.
    for s in (-1, 1):
        part('TrimWheelL' if s<0 else 'TrimWheelR')
        pos = V((0,0,0))
        disc('ck_black', pos, Y, 13.6, 3.0, 64)
        disc('ck_black', pos + V((0, s * 1.56, 0)), Y, 11.4, .3, 48)
        ring('ck_black', pos + V((0, s * 1.6, 0)), Y, 11.6, .5, 48)
        disc('ck_metal', pos + V((0, s * 1.8, 0)), Y, 2.2, .6, 24)
        for e in (-1.2, 1.2):
            ring('ck_black', pos + Y*e, Y, 13.45, .42, 64)
        for i in range(12):
            a = pi/2 - .33 + i * .06
            box('white', pos + V((13.68 * cos(a), 0, 13.68 * sin(a))), (.12, 2.1, .84), 0, (0, -a, 0))
            for face in (-1, 1):
                box('white', pos + V((12.7 * cos(a), face * 1.54, 12.7 * sin(a))), (1.3, .1, .80), 0, (0, -a, 0))
        # Fold-out crank, stowed in the outer face.
        obox('ck_darkmetal', (6.4, s*1.75, 0), X, Z, (7.5, 1.7, .5), .2)
    part('FlightDeck')
    # Fire switches and radio tuning panel behind the thrust levers.
    wbox('trim:cockpit', (1384, 0, 64.6), (10, 38, 3.4), .6)
    for y in (-17.6, -5, 5, 17.6):
        for x in (1380.4, 1387.6):
            fastener(V((x, y, 66.35)), Z)
    for k, (y, name) in enumerate(((-10,'1'), (0,'APU'), (10,'2'))):
        part('FlightDeck')
        wbox('ck_black', (1384, y, 66.5), (7.4, 3.9, .7), .3)
        part('FireHandle%d' % k)    # stands on its shaft at the origin; pulled up, then turned to fire a bottle
        wbox('ck_metal', (0, 0, -1.6), (1.5, 1.5, 3.4), .3)
        wbox('red', (0, 0, 1.3), (6.6, 2.5, 3.0), .7)
        for i, letter in enumerate(name):
            label('white', ((len(name)-1)-i*2, 0, 2.91), letter, 2.3 if len(name)==1 else 1.7, Y, X)
    part('FlightDeck')

# ------------------------------------------------------------------------ yokes
def build_yoke_columns():
    for s in (-1, 1):
        cy = 53*s
        # Recessed footwell and ribbed brake pedals.
        wbox('trim:rubber', (1490, cy, 49), (5, 47, 39), 2)
        wbox('trim:rubber', (1463, cy, 33), (59, 45, 1.4), .5)
        for side in (-1, 1):
            y = cy + side*11
            wbox('ck_darkmetal', (1468, y, 34), (36, 16, 1.2), .58)
            wbox('trim:cockpit', (1485, cy+side*23, 50), (23, 3.2, 36), 1.4)
            for x in (1452, 1483):
                for dy in (-6, 6):
                    fastener(V((x, y+dy, 34.6)), Z)
            line('ck_metal', [(1485, y, 64), (1474, y, 49)], 1.7)
            wbox('ck_metal', (1474, y, 50), (4, 15, 15), 1.3)
            for z in range(44, 57, 2):
                wbox('trim:rubber', (1472, y, z), (.9, 14, 1.25), .32)
        # Column rises from a concertina boot, leaving both displays unobstructed.
        disc('trim:cockpit', (1465, cy, 61), Z, 4.5, 56)
        for z in range(35, 44, 2):
            ring('trim:rubber', (1465, cy, z), Z, 6.8-(z-35)*.24, 1.1, 28)
        for z in (44, 68, 80):
            ring('ck_metal', (1465, cy, z), Z, 4.5, .28, 28)
        disc('ck_black', (1465, cy, 89), X, 5, 11)
        disc('ck_metal', (1464.8, cy, 89), X, 2.8, 11.4)
        # Main instrument light dimmers and map light.
        wbox('trim:cockpit', (1485, cy, 75), (14, 50, 14), 1.1)
        for dy, title in zip((-18,-9,0,9,18), ('MAIN PANEL','BACKGROUND','AFDS','INBD DU','OUTBD DU')):
            base = V((1478, cy+dy, 75))
            label('white', base-X*.1+Z*3.35, title, 1.04)
            # Four of these turn; build_switch_panel puts them here.
            if title not in (('MAIN PANEL', 'BACKGROUND') if s < 0 else ('INBD DU', 'OUTBD DU')):
                knob('FlightDeck', base, Y, Z, 1.56, 2, dy*3, 'ck_ridge')
            for i in range(-4, 5):
                d = Y*sin(i*.54)+Z*cos(i*.54)
                line('white', [base-X*.08+d*2, base-X*.08+d*2.37], .065, 5)
        for dy in (-24, 24):
            for z in (69,81):
                fastener(V((1478,cy+dy,z)))
        # Chronometer on the outboard side of the PFD.
        c = V((1488, s*83, 101))
        obox('ck_btn', c + X*2, Y, Z, (9.5, 12, 4), .7)
        ring('ck_black', c, X, 3.92, .57, 36)
        disc_uv('scr:CLOCK', c-X*.1, Y, Z, 3.7, out=-X)
        for dy in (-3,3):
            disc('ck_ridge', c+Y*dy-Z*4.8, X, .45, .8, 12)


def build_yoke():
    # Local pivot at the control column end. Wheel plane is near x=0, hub
    # attaches to the column at +X and the face looks toward the pilot (-X).
    part('Yoke')
    path = [(-22.0, 9.2), (-23.8, 6.2), (-24.0, 2.6), (-22.8, -1.6), (-19.8, -5.8),
            (-15.2, -8.8), (-9.2, -10.6), (0.0, -10.0), (9.2, -10.6), (15.2, -8.8),
            (19.8, -5.8), (22.8, -1.6), (24.0, 2.6), (23.8, 6.2), (22.0, 9.2)]
    line('ck_black', [(0.0, y, z) for y, z in path], 2.08, 14)
    # Soft inner grip wraps on the lower curves.
    for s in (-1, 1):
        grip = [(0.0, s * 22.9, 1.0), (0.0, s * 22.2, -1.8), (0.0, s * 19.4, -5.4), (0.0, s * 15.2, -8.0)]
        line('ck_black', grip, 2.5, 12)
        # Horn pods with front button clusters.
        pod = V((-0.4, s * 22.6, 7.2))
        obox('ck_black', pod, RGT, UPV, (5.6, 10.0, 5.2), 2.0)
        obox('ck_darkmetal', pod + V((-2.72, 0, -.4)), RGT, UPV, (3.7, 6.2, .48), .55)
        for i, (zz, col) in enumerate(((1.0, 'ck_red'), (-.1, 'ck_btn'), (-1.2, 'ck_btn'))):
            btn = pod + V((-3.05, s * .25, zz - .4))
            obox(col, btn, RGT, UPV, (1.35, .92, .36), .2)
        # White index marks on the pod.
        for yy in (-.85, 0.0, .85):
            line('white', [pod + V((-3.02, yy, 2.6)), pod + V((-3.02, yy, 1.75))], .11, 6)
        # Autopilot disconnect trigger on the inner face of each horn.
        obox('ck_metal', V((0.0, s * 18.6, 7.8)), RGT, UPV, (1.6, 2.8, 2.2), .55)
    # Central hub plate and Boeing badge.
    obox('ck_darkmetal', (0.6, 0.0, -1.4), RGT, UPV, (9.6, 15.2, 4.6), 1.6)
    obox('ck_black', (-1.55, 0.0, -1.2), RGT, UPV, (6.8, 12.2, 1.2), .6)
    label('silver', (-2.22, 0.0, 0.3), 'BOEING', 1.55)
    label('white', (-2.22, 0.0, -2.1), '737', 1.9)
    disc('ck_metal', (-2.36, 0.0, -4.6), X, .72, .30, 16)
    # Rear hub cover joining the wheel to the column.
    obox('ck_black', (2.6, 0.0, -1.0), RGT, UPV, (6.2, 8.6, 5.2), 1.5)
    ring('ck_metal', (4.6, 0.0, -1.0), X, 2.9, .42, 20)

    # Captain's clipped checklist sheet and yellow clip (separate movable layer).
    part('YokeClip')
    obox('paper', (-3.55, 0, -2.1), Y, Z, (10, 17, .55), .26)
    for i, title in enumerate(('BEFORE TAKEOFF', 'FLAPS    SET', 'TRIM    SET', 'AFTER TAKEOFF',
                               'GEAR     UP', 'FLAPS    UP', 'LANDING', 'GEAR    DOWN', 'FLAPS    SET')):
        print_on('ck_black', (-3.93, 0, 2.7-i*1.2), title, 1.0)
    # Spring clip across the top edge and clamping knob at the bottom.
    obox('ck_steel', (-3.82, 0.0, 5.15), RGT, UPV, (5.8, 1.55, .5), .22)
    obox('ck_darkmetal', (-3.92, 0.0, 4.6), RGT, UPV, (3.4, 1.5, .42), .18)
    disc('ck_yellow', (-3.98, 0.0, -9.35), X, .92, .68, 18)
    part('FlightDeck')


# ----------------------------------------------------------- interior shell
def fleece(centre, across, side, up, half, steps_u=104, steps_v=72):
    """Rounded sheepskin pad with a tufted pile."""
    centre, across, side, up = V(centre), V(across).normalized(), V(side).normalized(), V(up).normalized()
    def shape(c): return (abs(c)**.42) * (1 if c >= 0 else -1)
    rows = []
    for j in range(steps_v+1):
        lat = -pi/2 + pi*j/steps_v
        ring_ = []
        for i in range(steps_u):
            lon = tau*i/steps_u
            local = V((shape(cos(lat))*shape(cos(lon))*half[0], shape(cos(lat))*shape(sin(lon))*half[1], shape(sin(lat))*half[2]))
            p = centre + across*local.x + side*local.y + up*local.z
            tuft = (sin(p.x*1.9 + 2.1*sin(p.y*1.3)) * sin(p.y*2.3 + 1.7*sin(p.z*1.1)) * sin(p.z*2.1 + p.x*.7)
                    + .6*sin(p.x*4.1 + p.z*2.9) * sin(p.y*3.7 - p.x*1.7))
            out = (p - centre).normalized()
            ring_.append(p + out*(.42*tuft))
        rows.append(ring_)
    grid('trim:sheepskin', rows, True)


def build_linings():
    """Roof and sidewall furnishings seen in the wide flight deck photographs."""
    def outline(cx, cy, w, h, z, mat='ck_darkmetal', r=.22):
        pts = [(cx-h/2, cy-w/2+2), (cx-h/2+2, cy-w/2), (cx+h/2-2, cy-w/2), (cx+h/2, cy-w/2+2),
               (cx+h/2, cy+w/2-2), (cx+h/2-2, cy+w/2), (cx-h/2+2, cy+w/2), (cx-h/2, cy+w/2-2)]
        line(mat, [(x, y, z) for x, y in pts + pts[:1]], r, 6)
    ceiling = 191.3
    for s in (-1, 1):
        # Loudspeaker grille in a raised trim ring.
        centre = V((1415.0, s*60.0, ceiling))
        disc('ck_black', centre, Z, 8.0, .5, 40)
        ring('trim:sidewall', centre - Z*.4, Z, 8.6, 1.0, 40)
        for i in range(-6, 7):
            for j in range(-6, 7):
                if i*i + j*j <= 36:
                    disc('ck_metal', centre + V((i*1.15, j*1.15, -.32)), Z, .26, .12, 6)
        # Roof access panel seams and their quarter-turn fasteners.
        outline(1345.0, s*45.0, 56.0, 54.0, ceiling-.1)
        for x in (1322.0, 1368.0):
            for y in (22.0, 68.0):
                disc('ck_metal', (x, s*y, ceiling-.2), Z, .9, .4, 12)
        # Grab handle below the windshield header.
        line('trim:rubber', [(1492, s*44, 184), (1490, s*44, 178), (1490, s*58, 178), (1492, s*58, 184)], .95, 10)
    # Escape rope stowage on the first officer's side.
    wbox('trim:sidewall', (1392.0, 62.0, ceiling-.4), (24, 20, 1.4), .6)
    outline(1392.0, 62.0, 20.0, 24.0, ceiling-1.2)
    for k, words in enumerate(('EMERGENCY', 'ESCAPE', 'ROPE')):
        label('ck_red', (1387.0 + k*4.2, 62.0, ceiling-1.25), words, 2.8, Y, -X)
    wbox('ck_black', (1401.0, 62.0, ceiling-1.3), (3, 9, .8), .3)
    # Flood lamp in the middle of the lining.
    disc('ck_darkmetal', (1352.0, 0.0, ceiling-.3), Z, 4.6, 1.2, 32)
    disc('ivory', (1352.0, 0.0, ceiling-1.1), Z, 3.3, .6, 32)
    # Halon extinguisher in its bracket behind the first officer.
    disc('ck_red', (1302.0, 80.0, 62.0), Z, 6.2, 30, 32)
    disc('ck_red', (1302.0, 80.0, 78.0), Z, 3.2, 4, 24)
    disc('ck_black', (1302.0, 80.0, 82.0), Z, 1.8, 5, 16)
    line('ck_black', [(1302, 80, 84), (1309, 80, 85.5)], 1.1, 8)
    line('ck_black', [(1302, 80, 82), (1297, 78, 76), (1296, 77, 60)], .7, 8)
    for z in (54.0, 70.0):
        ring('ck_metal', (1302.0, 80.0, z), Z, 6.5, .6, 32)
    label('white', (1302.0, 73.7, 63.0), 'HALON', 2.4, -X, Z)


def lip(x, s, t):
    """Across the gap between the window sill and the skin of the nose; t runs from 0 to 1."""
    # The shell of the flight deck is roomier than the nose around it, which is hidden from in here.
    from airframe import monotone
    radius, z = (monotone(x, ((1323, 187.5, 85), (1410, 182.6, 82), (1460, 173.5, 76), (1525, 153, 59.5), (1590, 129, 39)), k) for k in (1, 2))
    outer = V((x, s * (radius * .975 - 1.5), z + 1.045 * radius * .2))
    return V((x, s * 88.0, 137.0)).lerp(outer, t) + Z * (2.5 * sin(pi * t))


def build_shell():
    # Window frames, pillars, roof and side walls.
    for s in (-1, 1):
        # Side wall below the sliding window; build_side dresses it.
        obox('trim:sidewall', (1401.5, s * 91.0, 86.5), X, Z, (243.0, 111.0, 4.0), 2.4)
        # Smooth window sill and lower side console.
        obox('trim:cockpit', (1470.0, s * 86.5, 135.6), X, Z, (122.0, 7.0, 4.2), 1.4)
        line('trim:cockpit', [(1306.0, s * 88.9, 132.0), (1452.0, s * 88.9, 132.0)], .6, 6)
        build_side(s)
        # Side wall above the window up to the roof cove.
        obox('trim:sidewall', (1401.0, s * 84.0, 185.0), X, Z, (242.0, 4.0, 18.0), 2.4)
        # Behind the crew the wall runs up to the roof; the aft side window sits ahead of it.
        obox('trim:sidewall', (1313.0, s * 88.6, 160.0), X, Z, (66.0, 58.0, 4.0), 1.2)
        line('ck_darkmetal', [(1346.0, s * 88.0, 134.0), (1346.0, s * 86.6, 181.0)], 2.25, 16)
        line('ck_darkmetal', [(1346.0, s * 87.4, 138.4), (1428.0, s * 87.4, 138.0)], 1.3, 12)
        line('trim:sidewall', [(1344.0, s * 86.2, 177.0), (1428.0, s * 86.2, 177.0)], 2.1, 10)
        # Slanted sliding-window framing.
        #   rear post
        line('ck_darkmetal', [(1428.0, s * 88.5, 134.0), (1428.0, s * 87.0, 181.0)], 2.25, 16)
        #   slim track the window slides in, let into the sill
        line('ck_darkmetal', [(1429.0, s * 87.4, 137.7), (1508.0, s * 83.4, 138.6), (1540.0, s * 77.8, 140.0)], .8, 12)
        #   upper window rail
        line('trim:sidewall', [(1428.0, s * 86.2, 177.0), (1498.0, s * 69.5, 181.8)], 2.1, 10)
        #   A-pillar / windshield post, padded and thick, with a rounded joint at the header
        lathe('trim:glareshield', (1498.0, s * 68.8, 181.4), Z, [(4.7 * sin((k / 12 - .5) * pi), max(.01, 4.7 * cos((k / 12 - .5) * pi))) for k in range(13)], 24)
        line('trim:glareshield', [(1498.0, s * 68.5, 181.5), (1522.0, s * 74.0, 157.0), (1538.0, s * 78.0, 140.5)], 4.1, 14)
        line('trim:sidewall', [(1500.0, s * 65.8, 180.4), (1524.5, s * 71.0, 156.0), (1540.5, s * 75.0, 140.0)], 2.0, 10)
        # Lower A-pillar trim ending at the side console.
        line('trim:glareshield', [(1538.0, s * 78.0, 140.0), (1545.0, s * 79.0, 129.0), (1546.0, s * 79.5, 113.0)], 3.5, 12)
        # Window gasket outline and a small sliding-window latch.
        # The front edge runs inside the windshield post.
        line('ck_black', [(1428.5, s * 87.8, 139.0), (1511.0, s * 83.4, 139.4), (1537.0, s * 78.0, 140.8),
                          (1522.0, s * 74.2, 157.0), (1499.0, s * 69.0, 180.4), (1428.5, s * 86.6, 176.2), (1428.5, s * 87.8, 139.0)], 1.0, 8)
        wbox('ck_metal', (1458.0, s * 86.0, 140.2), (8.0, 2.2, 1.6), .45)
        # Outside the sill, the shoulder of the fuselage falls away from the window.
        shoulder = []
        for k in range(24):
            x = 1323.0 + k * 9.6
            shoulder.append([lip(x, s, j / 5) for j in range(6)])
        grid('trim:glareshield', shoulder, out=Z)
        # Sun visor arm and translucent visor parked across the upper corner.
        build_visor('FlightDeck', s)
    # Windshield header beam across the top.
    line('trim:glareshield', [(1498.0, -70.0, 181.8), (1496.0, 0.0, 183.5), (1498.0, 70.0, 181.8)], 4.2, 16)
    line('trim:sidewall', [(1501.5, -68.0, 180.0), (1499.5, 0.0, 181.7), (1501.5, 68.0, 180.0)], 1.7, 10)
    # Roof lining and coves.
    obox('trim:sidewall', (1368.0, 0.0, 194.0), X, Y, (182.0, 172.0, 5.0), 3.0)
    for s in (-1, 1):
        obox('trim:sidewall', (1381.0, s * 80.0, 190.0), X, UPV, (204.0, 13.0, 10.0), 2.5)
    # Parked wipers, rubber seals and upper roof return at the windshield.
    for side in (-1, 1):
        rail = [(1537, side*y, 143.5+.018*y) for y in range(0, 80, 5)]
        line('trim:rubber', rail, 1.24, 12)
        disc('ck_metal', (1539, side*69, 145), Z, 2.2, 1.6, 16)
        part('WiperL' if side < 0 else 'WiperR')
        line('ck_black', [(1539, side*69, 145), (1541, side*63, 147),
                          (1542, side*36, 147)], .57)
        line('ck_darkmetal', [(1542, side*59, 145), (1542, side*38, 147),
                              (1542, side*14, 145)], .49)
        line('trim:rubber', [(1542, side*63, 145), (1542, side*9, 145)], .54)
        for y in (22, 38, 53):
            wbox('ck_black', (1542, side*y, 145.8), (1.3, 1.7, 1.75), .31)
        part('FlightDeck')
        line('trim:cockpit', [(1428, side*88, 176), (1452, side*82, 178),
                              (1498, side*69, 181)], 3.8, 12)
    wbox('trim:sidewall', (1476, 0, 189), (48, 151, 9), 3.2)
    # The panes, for the rain: the windshield and the sliding windows.
    part('DeckGlass')
    for s in (-1, 1):
        for corners, face in ((((1533, 1, 140), (1539, 78, 140.5), (1506.5, 1, 183.2), (1498.5, 68.5, 181.5)), X),
                              (((1428.5, 87.8, 138), (1538, 78, 140.5), (1428.5, 86.6, 178), (1498.5, 68.6, 181.5)), s * Y)):
            a, b, c, d = (V((x, s * y, z)) for x, y, z in corners)
            grid('deck:glass', [[a.lerp(b, i / 16).lerp(c.lerp(d, i / 16), j / 12) for i in range(17)] for j in range(13)], out=face)
    part('FlightDeck')
    # Center windshield post and standby compass.
    post_bottom = V((1532.0, 0.0, 140.0))
    post_top = V((1506.0, 0.0, 183.2))
    line('trim:sidewall', [post_bottom, post_top], 3.15, 14)
    line('trim:cockpit', [post_bottom + V((-2.3, 0, 0)), post_top + V((-2.3, 0, 0))], 1.6, 10)
    cb = V((1506.8, 0.0, 169.5))
    obox('ck_black', cb, RGT, UPV, (6.6, 5.4, 4.2), .8)
    obox('ck_darkmetal', cb + V((-2.28, 0, 0)), RGT, UPV, (4.8, 3.5, .35), .4)
    obox('screen', cb + V((-2.5, 0, 0)), RGT, UPV, (3.8, 2.3, .12), .2)
    label('white', cb + V((-2.05, 0, -2.1)), 'STBY COMPASS', .62)
    # Floor covering under the pedestal and seats.
    obox('trim:carpet', (1404.0, 0.0, 31.0), X, Y, (252.0, 184.0, 3.0), .8)
    build_linings()
    # Crew seats: low cushions, backs and headrests kept clear of the eye point.
    for s in (-1, 1):
        sy = s * 55.0
        obox('trim:seat', (1331.0, sy, 55.0), X, Y, (64.0, 51.0, 13.0), 5.0)
        back_up = unit((-0.20, 0.0, 1.0))
        obox('trim:seat', (1293.0, sy, 95.0), RGT, back_up, (50.0, 73.0, 15.0), 5.0)
        obox('trim:seat', (1287.0, sy, 139.0), RGT, back_up, (31.0, 25.0, 13.5), 5.0)
        # Fleece covers over the cushion, backrest, bolsters and headrest.
        fleece((1334.0, sy, 62.0), X, Y, Z, (29.0, 24.0, 3.6))
        face = V((1293.0, sy, 95.0)) + unit((1.0, 0.0, .2))*8.2
        normal = RGT.cross(back_up)
        if normal.x < 0: normal = -normal
        fleece(face, normal, RGT, back_up, (3.4, 23.0, 34.0))
        for bolster in (-1, 1):
            fleece(face + Y*bolster*21 + normal*2.2, normal, RGT, back_up, (4.2, 5.4, 31.0))
        fleece((1294.5, sy, 139.0), normal, RGT, back_up, (3.6, 13.0, 13.0))
        # Shoulder and lap straps with their buckle.
        for side in (-1, 1):
            down = [face + back_up*up + Y*side*wide + normal*5.5 for up, wide in ((32, 9), (20, 8.4), (6, 7.2), (-8, 6), (-20, 5))]
            strap = down + [V((1313.0, sy + side*4, 70.0)), V((1330.0, sy + side*2.2, 68.4))]
            for a, b in zip(strap, strap[1:]):
                along = (b-a).normalized()
                obox('trim:glareshield', (a+b)*.5, Y, along, (3.6, (b-a).length+.5, .5), .2)
        disc('ck_metal', (1331.0, sy, 68.9), Z, 3.1, 1.6, 24)
        disc('red', (1331.0, sy, 69.9), Z, 1.2, .5, 20)
        # Placard on the aisle side of the backrest.
        card = face + Y*(-s)*27.6 + back_up*8
        obox('paper', card, normal, back_up, (7.0, 22.0, .5), .2)
        for row_, words in enumerate(('BACK REST MUST BE IN', 'NORMAL FLIGHT POSITION', 'WHEN SEAT IS', 'MOVING OUTBOARD')):
            label('red', card + Y*(-s)*.35 + back_up*(6-row_*4), words, .46, normal if s < 0 else -normal, back_up)
        for side in (-1, 1):
            ay = sy + side * 27.0
            obox('trim:cockpit', (1340.0, ay, 73.0), X, UPV, (45.0, 6.0, 5.0), 2.0)
            obox('trim:glareshield', (1352.0, ay, 77.0), X, UPV, (30.0, 4.0, 7.0), 1.8)
        # Rear equipment wall behind the seats.
    obox('trim:sidewall', (1280.0, 0.0, 113.0), RGT, UPV, (184.0, 166.0, 5.0), 3.0)
    build_aft()


def build_side(s):
    """The wall and the console beside a pilot."""
    face = -s*Y
    right = -s*X
    # Lining in three moulded panels, leaning in toward the floor, with a shadow gap between them.
    for x0, x1 in ((1347.5, 1398.5), (1400, 1457), (1458.5, 1488)):
        rows = []
        for z, inward in ((36, 5.2), (46, 3.6), (60, 2.2), (78, 1.2), (98, .7), (118, .55), (120.5, .35), (121.3, -.4)):
            row_ = [V((x0-.2, s*89.4, z))]
            for x, lift in ((x0, .0), (x0+.7, .85), (x0+1.8, 1.0), ((x0+x1)/2, 1.0), (x1-1.8, 1.0), (x1-.7, .85), (x1, .0)):
                row_.append(V((x, s*(89.2 - (inward+.6)*(lift if inward > 0 else 0)), z)))
            rows.append(row_ + [V((x1+.2, s*89.4, z))])
        grid('trim:sidewall', rows, out=face)
        for z in (52, 112):
            for x in (x0+4.5, x1-4.5):
                fastener(V((x, s*(87.5 if z > 60 else 85.6), z)), face)
    line('ck_black', [(1348, s*88.6, 122.3), (1489, s*88.6, 122.3)], .55, 6)
    # The painted ledge under the window leans over the lining, with its brackets, vent and latch.
    ledge = [[V((x, s*y, z)) for x in (1347, 1390, 1434, 1478, 1512)] for y, z in ((88.9, 122.8), (86.4, 123.4), (84.2, 125.5), (83.1, 129), (82.9, 132.6), (83.6, 134.6), (86, 135.8))]
    grid('trim:cockpit', ledge, out=face + Z*.4)
    for x in range(1356, 1512, 13):
        fastener(V((x, s*82.85, 130.8)), face)
    for x in (1394, 1452):
        line('ck_black', [(x, s*84.0, 125.4), (x, s*82.85, 129), (x, s*82.75, 132.6)], .14, 5)
    # Eyeball air outlet, and the clip that holds a chart on the ledge.
    n = unit((0, -s, -.25))
    c = V((1470, s*83.2, 128.8))
    ring('ck_darkmetal', c, n, 2.3, .4, 32)
    lathe('ck_black', c, n, [(-.4, 2.2), (.5, 2.0), (1.2, 1.4), (1.5, .95), (1.1, .7), (.4, .6)], 28)
    obox('ck_steel', (1420, s*82.4, 132.4), X, Z, (9, 2.2, .5), .2)
    line('ck_steel', [(1416, s*82.1, 133.6), (1424, s*82.1, 133.6)], .35, 8)
    # Chart pocket with its elastic lip, and what is kept in it.
    obox('trim:cockpit', (1373, s*85.8, 90), X, Z, (32, 25, 3.0), .8)
    line('trim:rubber', [(1358, s*83.9, 102.3), (1373, s*83.4, 101.8), (1388, s*83.9, 102.3)], .6, 8)
    for k, (dx, top, mat) in enumerate(((0, 107.5, 'paper'), (3.5, 105.6, 'ck_btn'), (-4.5, 109, 'paper'))):
        obox(mat, (1373+dx, s*(85.0+k*.75), top-7), X, Z, (20, 14, .5), .1)
    print_on('ck_black', (1368.5, s*84.65, 105.6), 'EFHK', 1.5, right, Z)
    # Placard, boom headset on its hook, and ash tray beside it.
    obox('paper', (1404.5, s*87.35, 106), right, Z, (6.4, 6.4, .2), .1)
    ring('ck_red', (1404.5, s*87.15, 106), Y, 2.3, .26, 32)
    line('ck_red', [(1402.9, s*87.1, 107.6), (1406.1, s*87.1, 104.4)], .24, 6)
    obox('ck_black', (1404.5, s*87.15, 106), X, Z, (3.0, .5, .12))
    obox('ck_metal', (1420, s*86.6, 114.8), X, Z, (1.6, 3, 2), .3)
    band = [(1420+7.4*sin(a), s*84.6, 105.6+9.2*cos(a)) for a in (radians(v) for v in range(-104, 105, 13))]
    line('ck_darkmetal', band, .42, 10)
    line('trim:rubber', band[5:12], .95, 10)
    for e in (-1, 1):
        lathe('trim:rubber', (1420+e*7.2, s*84.6, 102), e*X, [(-2.4, .3), (-2.3, 2.9), (-1.2, 3.4), (-.2, 3.0), (.6, 2.8), (1.4, 2.2), (1.6, .3)], 28)
    line('ck_black', [(1412.6, s*84.2, 101), (1411.5, s*82.6, 96), (1415, s*82, 92.4), (1419, s*82, 91.4)], .22, 8)
    disc('trim:rubber', (1420, s*82, 91.3), X, .8, 1.6, 16)
    # The console: a shelf from the seat to the tiller, its nose cut back.
    top = 73.4
    profile = [(1372, 33), (1372, top-1.2), (1373.2, top), (1449, top), (1450.6, top-.6), (1462, 55), (1462, 33)]
    for a, b in zip(profile, profile[1:]):
        grid('trim:sidewall', [[V((a[0], s*89, a[1])), V((b[0], s*89, b[1]))], [V((a[0], s*71.6, a[1])), V((b[0], s*71.6, b[1]))]],
             out=V((a[1]-b[1], 0, b[0]-a[0]))*(1 if b[0] >= a[0] else -1) if a[0] != b[0] else V((-1 if a[0] < 1400 else 1, 0, 0)), smooth=False)
    side_ = [V((x, s*71.6, z)) for x, z in profile]
    add('trim:sidewall', side_, [tuple(range(len(side_)))], out=face)
    line('trim:sidewall', [(1373, s*71.9, top-.35), (1449.6, s*71.9, top-.35), (1461.7, s*71.9, 55.2)], .6, 12)
    line('ck_darkmetal', [(1373, s*71.55, 66), (1453, s*71.55, 66)], .12, 5)
    for x in (1380, 1402, 1424, 1445):
        for z in (69.5, 40):
            fastener(V((x, s*71.5, z)), face)
    # The raised rim round the mask box, whose doors open outward.
    key = 'SIDEL' if s < 0 else 'SIDER'
    panel = next(p for p in O.PANELS if p['key'] == key)
    m = panel_point(panel, O.MASK[0], O.MASK[1], .62)
    w, h = O.MASK[2]/2, O.MASK[3]/2
    for e in (-1, 1):
        obox('trim:cockpit', m + Y*e*(w+.35) + Z*1.2, X, Y, (O.MASK[3]+1.4, .7, 2.5), .25)
        obox('trim:cockpit', m + X*e*(h+.35) + Z*1.2, X, Y, (.7, O.MASK[2]+1.4, 2.5), .25)
    # Cup holder and jack sockets at the aft end.
    cup = panel_point(panel, 5.0, 52.5, .7)
    lathe('ck_black', cup, Z, [(-.1, .1), (-.1, 3.5), (1.4, 3.7), (1.7, 4.1), (1.2, 4.4), (0, 4.5)], 40)
    for k in range(2):
        j = panel_point(panel, 11.4, 50+k*4, .7)
        ring('ck_metal', j, Z, .75, .25, 20)
        disc('ck_black', j, Z, .5, .3, 16)


def build_aft():
    """The wall behind the seats: the door to the cabin between the two circuit breaker panels."""
    front = 1282.6
    line('ck_darkmetal', [(front, -31, 33), (front, -31, 178), (front, -27, 182), (front, 27, 182), (front, 31, 178), (front, 31, 33)], .7, 8)
    obox('trim:sidewall', (front, 0, 106), Y, Z, (56, 142, 1.6), 3)
    disc('ck_black', (front+1, 0, 152), X, 1.5, .8, 24)
    ring('ck_metal', (front+1.2, 0, 152), X, 1.6, .3, 24)
    obox('ck_darkmetal', (front+1.2, 21, 98), Y, Z, (6, 15, 1.4), 1)
    line('ck_steel', [(front+1.5, 21, 101), (front+5, 21, 101), (front+5, 13, 100)], .8, 12)
    obox('paper', (front+.9, 0, 134), Y, Z, (17, 9, .3), .1)
    for k, words in enumerate(('KEEP DOOR LOCKED', 'DURING FLIGHT')):
        print_on('ck_red', (front+1.15, 0, 135.6-k*3.2), words, 1.35, -Y, Z)
    for z in (52, 160):
        for y in (-29.5, 29.5):
            wbox('ck_metal', (front+.6, y, z), (1.4, 3, 9), .4)
    for s in (-1, 1):
        # Coat and crew baggage lockers either side of the door.
        for low, high in ((40, 104), (107, 178)):
            obox('trim:sidewall', (front+.3, s*61, (low+high)/2), Y, Z, (47, high-low, 1.8), 1.2)
            z = high-16 if low < 100 else low+16
            obox('ck_darkmetal', (front+1.4, s*42.5, z), Y, Z, (4.6, 8.4, .8), .5)
            obox('ck_steel', (front+2.0, s*42.5, z), Y, Z, (2.2, 5.6, .7), .3)
            for y in (-21, 21):
                for zz in (low+3, high-3):
                    fastener(V((front+1.25, s*61+y, zz)), X)


def build_tiller():
    """Nose wheel steering on the captain's sidewall, about its hub."""
    part('Tiller')
    disc('ck_black', (0, 0, 0), Y, 3.1, 2.6, 32)
    disc('ck_darkmetal', (0, 1.5, 0), Y, 1.7, .6, 24)
    rim = [(9.4*cos(radians(a)), 1.0, 9.4*sin(radians(a))) for a in range(-60, 241, 10)]
    line('ck_black', rim, 1.35, 14)
    for a in (90, 215, -35):
        line('ck_black', [(2*cos(radians(a)), .4, 2*sin(radians(a))), (9.2*cos(radians(a)), 1.0, 9.2*sin(radians(a)))], 1.1, 12)
    box('white', (0, 2.4, 9.5), (.7, .12, 1.7))
    part('FlightDeck')
    disc('trim:cockpit', (1470, -87.6, 91), Y, 6.2, 3, 40)
    disc('ck_darkmetal', (1470, -85.6, 91), Y, 2.2, 2.4, 24)
    # The same place on the right is blanked off.
    disc('trim:sidewall', (1470, 88.6, 91), Y, 11, 1.2, 48)
    ring('ck_darkmetal', (1470, 88.0, 91), Y, 11, .22, 48)
    for s in (-1, 1):
        # Hand microphone on its clip, and a cup holder at the end of the console.
        obox('ck_metal', (1446, s*87.6, 92), X, Z, (3.2, 4.6, 1.2), .3)
        obox('ck_black', (1446, s*85.6, 93), X, Z, (4.8, 8.6, 3), 1.2)
        disc('ck_darkmetal', (1446, s*83.9, 94.6), Y, 1.5, .4, 20)
        obox('ck_darkmetal', (1448.6, s*85.4, 93.6), X, Z, (.8, 3.4, 1.4), .25)
        # Its cord hangs in coils to a socket in the console.
        path = [V(p) for p in ((1446, s*85.8, 88.8), (1445, s*85.4, 83), (1440, s*85, 79.6), (1434, s*85.4, 80.4), (1430.5, s*86, 85.5), (1429.6, s*87.4, 90))]
        spine = []
        for a, b in zip(path, path[1:]):
            spine += [a.lerp(b, k/22) for k in range(22)]
        coil = []
        for k, p in enumerate(spine):
            along = (spine[min(k+1, len(spine)-1)]-spine[max(k-1, 0)]).normalized()
            u = along.cross(s*Y if abs(along.y) < .9 else X).normalized()
            v = along.cross(u)
            for q in range(4):
                a = tau*(k+q/4)*.5
                coil.append(p + along*(q/4*(path[1]-path[0]).length/22) + (u*cos(a)+v*sin(a))*.55)
        line('ck_black', coil, .2, 6)
        disc('ck_metal', (1429.6, s*87.8, 90), Y, 1.1, .8, 20)


def build_visor(m, s):
    """Tinted sun visor on the rail over the side window, folded up clear of the windshield post."""
    a, b = V((1436.0, s * 80.6, 174.0)), V((1486.0, s * 69.0, 177.0))
    along = (b - a).normalized()
    down = unit((0, s * .16, -1))
    down = (down - along * down.dot(along)).normalized()
    inward = along.cross(down)
    if inward.y * s > 0: inward = -inward
    width, height = (b - a).length, 13.5
    outline = [(0, 0), (width, 0), (width, height - 3), (width - 3, height), (3, height), (0, height - 3)]
    points = [a + along * u + down * v for u, v in outline]
    glass = 'visor_green' if s < 0 else 'visor_purple'
    add(glass, points, [tuple(range(6))], out=inward)
    line('ck_black', points + [points[0]], .42, 8)
    # Hinge rod under the window rail, and the two clips that slide on it.
    line('ck_darkmetal', [a - along * 2 - down * 1.2, b + along * 2 - down * 1.2], .5, 12)
    for u in (.16, .84):
        clip = a + along * (width * u)
        obox('ck_darkmetal', clip - down * .6, along, down, (3.0, 3.6, 1.5), .4)
        line('ck_darkmetal', [clip - down * 1.2, clip - down * 5.0 + V((0, s * 1.8, 0))], .7, 10)


def build_cockpit():
    part('FlightDeck')
    build_main_panel()
    build_mcp()
    build_glareshield()
    build_overhead()
    build_pedestal()
    build_yoke_columns()
    build_shell()
    build_tiller()
    build_yoke()
