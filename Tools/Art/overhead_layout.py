"""737 NG switch panels: one description for print, geometry and hit targets.

Positions are centimetres on each panel face, x from the left edge and y from
the top of the panel as its user reads it.
"""
from math import radians, sin, cos

import cockpit_layout as L

PANELS = []


def panel(key, centre, up, width, length, printed=True, right=(0., 1., 0.), base=(84, 87, 90)):
    # The face normal points toward the reader.
    r, u = right, up
    normal = (r[2]*u[1]-r[1]*u[2], r[0]*u[2]-r[2]*u[0], r[1]*u[0]-r[0]*u[1])
    PANELS.append(dict(key=key, centre=centre, right=r, up=u, normal=normal,
                       width=width, length=length, printed=printed, base=base))


panel('OVERHEAD', L.OVERHEAD_CENTER, L.OVERHEAD_UP, 107., 64.)
# Inertial reference selectors sit on the overhead just aft of the main panel.
# It lies flat against the roof lining, whose face is at 191.5.
panel('IRS', (1380.4, 0., 189.9), (-1., 0., 0.), 34., 17.)
for side, key in ((-1, 'GLAREL'), (1, 'GLARER')):
    centre = tuple(c + n*1.15 for c, n in zip((L.MCP_CENTER[0], side*75., L.MCP_CENTER[2]), L.MCP_NORMAL))
    panel(key, centre, L.MCP_UP, 22., 7.3, base=(51, 53, 55))
# The knobs on the main instrument panel sit on its existing printed face.
panel('MAIN', (1491.9, 0., 87.), (0., 0., 1.), 200., 70., printed=False)
# The dimmer shelf below the displays carries its own legends.
panel('SHELF', (1478.55, 0., 75.), (0., 0., 1.), 200., 20., printed=False)
slope = radians(3.4)
panel('QUAD', (1397., 0., 63.6), (cos(slope), 0., sin(slope)), 24., 13.)
panel('AFT', (1344., 0., 66.), (1., 0., 0.), 48., 68.)
# Circuit breakers on the side walls behind the pilots: P18 left, P6 right.
panel('P18', (1314., -85.7, 137.), (0., 0., 1.), 56., 84., right=(1., 0., 0.))
panel('P6', (1314., 85.7, 137.), (0., 0., 1.), 56., 84., right=(-1., 0., 0.))
# The side consoles beside the seats: map light, windshield air and crew oxygen.
SIDE = (1412., 80.4, 74.2)
for side, key in ((-1, 'SIDEL'), (1, 'SIDER')):
    panel(key, (SIDE[0], side*SIDE[1], SIDE[2]), (1., 0., 0.), 14., 60.)

# (title, x, y, w, h) printed modules.
MODULES = []
# (name, x, y, kind, default, positions, title). kind: sw, sw3, guard, knob, value.
CONTROLS = []
# (name, x, y, w, h, legend, colour)
LAMPS = []
# (name, x, y, radius, title, low, high, marks)
GAUGES = []
# (name, x, y, w, h)
WINDOWS = []


current = 'OVERHEAD'


def on(key):
    global current
    current = key


def module(title, x, y, w, h):
    MODULES.append((title, x, y, w, h, current))


def control(name, x, y, kind='sw', default=0, positions=('OFF', 'ON'), title=None):
    CONTROLS.append((name, x, y, kind, default, tuple(positions), name if title is None else title, current))


def lamp(name, x, y, legend, colour='amber', w=4.4, h=1.9):
    LAMPS.append((name, x, y, w, h, legend, colour, current))


def gauge(name, x, y, r, title, low, high, marks):
    GAUGES.append((name, x, y, r, title, low, high, tuple(marks), current))


def window(name, x, y, w, h=2.2):
    WINDOWS.append((name, x, y, w, h, current))


GUARDED = ('OFF', 'ON')

# Column 1: flight controls and fuel.
module('FLT CONTROL', .3, .3, 20.8, 22.4)
control('FLT CTRL A', 5.5, 5.2, 'guard', 1, GUARDED, 'A')
control('FLT CTRL B', 15.9, 5.2, 'guard', 1, GUARDED, 'B')
lamp('LOW PRESS A', 5.5, 9.3, 'LOW|PRESSURE')
lamp('LOW PRESS B', 15.9, 9.3, 'LOW|PRESSURE')
control('SPOILER A', 5.5, 13.4, 'guard', 1, GUARDED, 'SPOILER A')
control('SPOILER B', 15.9, 13.4, 'guard', 1, GUARDED, 'SPOILER B')
control('YAW DAMPER', 5.5, 19.2, title='YAW DAMPER')
control('ALT FLAPS', 15.9, 19.2, 'guard', 0, GUARDED, 'ALT FLAPS')
lamp('YAW DAMPER OFF', 10.7, 19.4, 'YAW|DAMPER', w=4.0)

module('FUEL', .3, 23.0, 20.8, 28.7)
gauge('FUEL TEMP', 5.0, 28.3, 3.0, 'FUEL TEMP', -50, 50, (-40, -20, 0, 20, 40))
control('CROSSFEED', 14.8, 28.2, 'knob', 0, ('CLOSED', 'OPEN'), 'CROSSFEED')
lamp('CROSSFEED VALVE', 10.0, 31.9, 'VALVE|OPEN', 'blue', w=4.0)
for i, (name, title) in enumerate((('CTR PUMP L', 'CTR L'), ('CTR PUMP R', 'CTR R'))):
    control(name, 6.7 + i*8.0, 35.6, title=title)
    lamp(name + ' LOW', 6.7 + i*8.0, 39.3, 'LOW|PRESSURE')
for i, (name, title) in enumerate((('FUEL L AFT', 'AFT 1'), ('FUEL L FWD', 'FWD 1'),
                                   ('FUEL R FWD', 'FWD 2'), ('FUEL R AFT', 'AFT 2'))):
    control(name, 3.5 + i*4.8, 45.0, default=1, title=title)
    lamp(name + ' LOW', 3.5 + i*4.8, 48.9, 'LOW|PRESS')

# Column 2: electrical.
module('ELECTRICAL', 21.5, .3, 20.8, 51.4)
window('DC METER', 27.0, 4.2, 8.4)
window('AC METER', 36.8, 4.2, 8.4)
control('DC SOURCE', 27.0, 9.3, 'knob', 0, ('BAT', 'STBY', 'TR1', 'TR2'), 'DC')
control('AC SOURCE', 36.8, 9.3, 'knob', 2, ('GRD', 'APU', 'GEN1', 'GEN2'), 'AC')
control('BATTERY', 27.0, 17.0, 'guard', 1, ('OFF', 'ON'), 'BAT')
control('STBY PWR', 36.8, 17.0, 'guard', 1, ('OFF', 'AUTO'), 'STANDBY POWER')
lamp('BAT DISCHARGE', 27.0, 21.0, 'BAT|DISCHARGE')
lamp('STBY PWR OFF', 36.8, 21.0, 'STANDBY|PWR OFF')
control('GRD PWR', 27.0, 26.3, title='GRD PWR')
control('BUS TIE', 36.8, 26.3, default=1, positions=('OFF', 'AUTO'), title='BUS TRANS')
lamp('GRD POWER AVAIL', 27.0, 30.2, 'GRD POWER|AVAILABLE', 'blue', w=6.0)
lamp('TRANSFER BUS 1', 33.8, 30.2, 'XFER BUS|OFF')
lamp('TRANSFER BUS 2', 39.2, 30.2, 'XFER BUS|OFF')
for i, (name, title, off) in enumerate((('GEN 1', 'GEN 1', 'GEN OFF|BUS'), ('APU GEN', 'APU GEN', 'APU GEN|OFF BUS'),
                                        ('GEN 2', 'GEN 2', 'GEN OFF|BUS'))):
    x = 25.4 + i*6.5
    control(name, x, 37.4, default=0 if name == 'APU GEN' else 1, title=title)
    lamp(name + ' OFF BUS', x, 41.5, off, 'blue' if name == 'APU GEN' else 'amber', w=5.2)
gauge('APU EGT', 31.9, 46.9, 3.3, 'APU EGT', 0, 800, (0, 200, 400, 600, 800))

# Column 3: anti-ice, hydraulics, cabin signs.
module('ANTI-ICE', 42.7, .3, 20.8, 25.4)
for i, (name, title) in enumerate((('WINDOW L', 'WINDOW L'), ('WINDOW R', 'WINDOW R'))):
    control(name, 48.0 + i*10.2, 4.6, title=title)
    lamp(name + ' ON', 48.0 + i*10.2, 8.4, 'ON', 'green')
for i, (name, title) in enumerate((('PROBE A', 'PROBE A'), ('PROBE B', 'PROBE B'))):
    control(name, 48.0 + i*10.2, 13.0, title=title)
    lamp(name + ' OFF', 48.0 + i*10.2, 16.8, 'PROBE|HEAT OFF')
for i, (name, title) in enumerate((('ENG ICE 1', 'ENG 1'), ('WING ICE', 'WING'), ('ENG ICE 2', 'ENG 2'))):
    control(name, 46.6 + i*6.5, 21.0, title=title)
    lamp(name + ' VALVE', 46.6 + i*6.5, 24.3, 'VALVE|OPEN', 'blue', h=1.6)

module('HYD PUMPS', 42.7, 26.0, 20.8, 11.4)
for i, (name, title, default) in enumerate((('ENG HYD 1', 'ENG 1', 1), ('ELEC HYD B', 'ELEC 2', 0),
                                            ('ELEC HYD A', 'ELEC 1', 0), ('ENG HYD 2', 'ENG 2', 1))):
    control(name, 45.6 + i*5.0, 30.8, default=default, title=title)
    lamp(name + ' LOW', 45.6 + i*5.0, 34.9, 'LOW|PRESS')

module('CABIN', 42.7, 37.7, 20.8, 14.0)
control('EMER LT', 45.8, 42.2, 'guard', 1, ('OFF', 'ARMED', 'ON'), 'EMER EXIT')
lamp('EMER NOT ARMED', 45.8, 46.3, 'NOT|ARMED', w=3.8, h=1.6)
control('SEAT BELTS', 50.8, 42.2, title='BELTS')
control('NO SMOKING', 55.8, 42.2, title='NO SMOKE')
control('DOME LT', 60.6, 42.2, title='DOME')
control('PANEL LT', 45.8, 49.0, default=1, title='PANEL')
control('CABIN LT', 49.6, 49.0, title='CABIN')
control('WIPER L', 54.0, 48.4, 'knob', 0, ('P', 'INT', 'LO', 'HI'), 'L WIPER')
control('WIPER R', 60.2, 48.4, 'knob', 0, ('P', 'INT', 'LO', 'HI'), 'R WIPER')

# Column 4: air conditioning and bleed.
module('AIR CONDITIONING', 63.9, .3, 20.8, 51.4)
gauge('CABIN TEMP', 69.4, 6.0, 3.0, 'CAB TEMP', 0, 50, (0, 10, 20, 30, 40, 50))
control('TEMP', 79.0, 6.0, 'knob', 2, ('C', '', 'AUTO', '', 'W'), 'CONT CAB')
control('RECIRC L', 69.4, 13.6, default=1, positions=('OFF', 'AUTO'), title='L RECIRC')
control('RECIRC R', 79.0, 13.6, default=1, positions=('OFF', 'AUTO'), title='R RECIRC')
gauge('DUCT PRESS', 74.3, 20.6, 3.3, 'DUCT PRESS', 0, 80, (0, 20, 40, 60, 80))
control('PACK L', 67.6, 27.4, 'sw3', 1, ('OFF', 'AUTO', 'HIGH'), 'L PACK')
control('ISOLATION', 74.3, 27.4, 'sw3', 1, ('CLOSE', 'AUTO', 'OPEN'), 'ISOL VALVE')
control('PACK R', 81.0, 27.4, 'sw3', 1, ('OFF', 'AUTO', 'HIGH'), 'R PACK')
lamp('PACK L OFF', 67.6, 33.4, 'PACK')
lamp('PACK R OFF', 81.0, 33.4, 'PACK')
lamp('DUAL BLEED', 74.3, 33.4, 'DUAL|BLEED')
control('BLEED 1', 67.6, 40.0, default=1, title='BLEED 1')
control('APU BLEED', 74.3, 40.0, title='APU BLEED')
control('BLEED 2', 81.0, 40.0, default=1, title='BLEED 2')
lamp('BLEED 1 OFF', 67.6, 46.6, 'BLEED|OFF')
lamp('BLEED 2 OFF', 81.0, 46.6, 'BLEED|OFF')

# Column 5: pressurisation.
module('CABIN PRESSURE', 85.1, .3, 21.6, 51.4)
gauge('CAB ALT', 90.8, 6.6, 3.8, 'CAB ALT', 0, 40, (0, 10, 20, 30, 40))
gauge('DIFF PRESS', 100.8, 6.6, 3.8, 'DIFF PSI', 0, 10, (0, 2, 4, 6, 8, 10))
lamp('CABIN ALTITUDE', 95.8, 13.0, 'CABIN|ALTITUDE', 'red', w=7.0)
lamp('AUTO FAIL', 89.0, 16.4, 'AUTO|FAIL', w=4.8)
lamp('OFF SCHED', 94.0, 16.4, 'OFF SCHED|DESCENT', w=4.8)
lamp('ALTN', 99.0, 16.4, 'ALTN', 'green', w=4.0)
lamp('MANUAL', 103.6, 16.4, 'MANUAL', 'green', w=4.0)
window('FLT ALT', 93.0, 21.8, 9.6, 2.8)
control('FLT ALT', 93.0, 26.8, 'value', 0, (), 'FLT ALT')
window('LAND ALT', 93.0, 32.8, 9.6, 2.8)
control('LAND ALT', 93.0, 37.8, 'value', 0, (), 'LAND ALT')
gauge('OUTFLOW VALVE', 102.6, 24.6, 2.6, 'VALVE', 0, 1, (0, 1))
control('OUTFLOW', 102.6, 32.0, 'sw3', 1, ('CLOSE', '', 'OPEN'), 'MANUAL')
control('PRESS MODE', 96.0, 45.6, 'knob', 0, ('AUTO', 'ALTN', 'MAN'), 'MODE')

# Forward strip: exterior lights, APU and engine start.
module('', .3, 52.0, 106.4, 11.7)
for x, name, title in ((4.6, 'LAND L', 'L LAND'), (10.2, 'LAND R', 'R LAND'),
                       (16.4, 'TURN OFF', 'TURNOFF'), (22.0, 'TAXI', 'TAXI')):
    control(name, x, 58.0, title=title)
control('APU START', 29.6, 58.0, 'sw3', 0, ('OFF', 'ON', 'START'), 'APU')
control('START 1', 39.6, 58.2, 'knob', 1, ('GRD', 'OFF', 'CONT', 'FLT'), 'ENG 1 START')
control('IGNITION', 49.0, 58.0, 'sw3', 1, ('IGN L', 'BOTH', 'IGN R'), 'IGNITION')
control('START 2', 58.4, 58.2, 'knob', 1, ('GRD', 'OFF', 'CONT', 'FLT'), 'ENG 2 START')
lamp('START VALVE 1', 33.6, 54.4, 'START|VALVE', w=4.2, h=1.7)
lamp('START VALVE 2', 64.4, 54.4, 'START|VALVE', w=4.2, h=1.7)
for x, name, title, default in ((71.0, 'LOGO', 'LOGO', 0), (77.0, 'POSITION', 'POSITION', 1),
                                (83.2, 'STROBE', 'STROBE', 0), (89.4, 'BEACON', 'ANTI COLL', 1),
                                (95.6, 'WING LT', 'WING', 0), (101.8, 'WHEEL LT', 'WHEEL WELL', 0)):
    control(name, x, 58.0, default=default, title=title)


# Glareshield: fire warning, master caution and system annunciators.
for key, side, groups in (('GLAREL', 'L', ('FLT CONT', 'ELEC', 'APU', 'FUEL', 'OVHT DET', 'IRS')),
                          ('GLARER', 'R', ('DOORS', 'AIR COND', 'ANTI ICE', 'HYD', 'ENG', 'OVERHEAD'))):
    on(key)
    module('', .1, .1, 21.8, 7.1)
    outer = 3.0 if side == 'L' else 19.0
    step = 4.7 if side == 'L' else -4.7
    control('FIRE WARN ' + side, outer, 3.65, 'push', title='')
    lamp('FIRE ' + side, outer, 3.65, 'FIRE|WARN', 'red', w=4.0, h=5.6)
    control('MASTER CAUT ' + side, outer + step, 3.65, 'push', title='')
    lamp('CAUTION ' + side, outer + step, 3.65, 'MASTER|CAUTION', 'amber', w=4.0, h=5.6)
    start = 12.9 if side == 'L' else 2.8
    for i, name in enumerate(groups):
        x, y = start + (i % 3)*3.2, 2.1 + (i//3)*3.1
        control('RECALL ' + name, x, y, 'push', title='')
        lamp('SA ' + name, x, y, name.replace(' ', '|'), 'amber', w=3.0, h=2.8)

# Main instrument panel knobs; y is measured down from 122 cm.
on('MAIN')
for side, sign in (('CAPT', -1), ('FO', 1)):
    control(side + ' OUTBD DU', 100 + sign*49.2, 8.4, 'knob', 0, ('NORM', 'ND', 'OFF'), '')
    control(side + ' INBD DU', 100 + sign*41.8, 8.4, 'knob', 0, ('NORM', 'PFD', 'ENG'), '')
    control(side + ' UPPER BRT', 100 + sign*34.4, 8.4, 'knob', 2, ('DIM', 'LOW', 'NORM', 'MAX'), '')
    control(side + ' LOWER DU', 100 + sign*26.9, 8.4, 'knob', 1 if side == 'CAPT' else 0, ('NORM', 'ENG', 'ND'), '')
control('N1 SET', 89.5, 8.5, 'value', 0, (), '')
control('SPD REF', 96.5, 8.5, 'value', 0, (), '')
control('FUEL FLOW', 103.5, 8.5, 'knob', 1, ('RESET', 'RATE', 'USED'), '')
control('AUTOBRAKE', 110.5, 8.5, 'knob', 1, ('RTO', 'OFF', '1', '2', '3', 'MAX'), '')
on('SHELF')
for name, x in (('MAIN PANEL BRT', 29.), ('BACKGROUND BRT', 38.), ('INBD DU BRT', 162.), ('OUTBD DU BRT', 171.)):
    control(name, x, 10., 'knob', 2, ('DIM', 'LOW', 'NORM', 'MAX'), '')

# Behind the thrust levers.
on('QUAD')
module('', .2, .2, 23.6, 12.6)
control('PARK BRAKE', 5.0, 6.0, title='PARKING BRAKE')
lamp('PARK BRAKE', 5.0, 10.8, 'PARK BRAKE', 'red', w=5.6)
control('TRIM ELEC', 13.6, 6.0, 'guard', 1, ('CUTOUT', 'NORMAL'), 'MAIN ELECT')
control('TRIM AUTO', 19.4, 6.0, 'guard', 1, ('CUTOUT', 'NORMAL'), 'AUTOPILOT')
control('HORN CUTOUT', 9.4, 6.0, 'push', title='HORN')
lamp('GEAR HORN', 9.4, 10.8, 'GEAR', 'red', w=2.8)

# Aft electronic panel.
on('AFT')
for name, x, y in (('COM1', 0, 0), ('COM2', 32, 0), ('NAV1', 0, 17), ('NAV2', 32, 17)):
    module(name.replace('1', ' 1').replace('2', ' 2'), x + .2, y + .2, 15.6, 16.6)
    window(name + ' ACT', x + 4.2, y + 5.0, 6.6)
    window(name + ' STBY', x + 11.8, y + 5.0, 6.6)
    control(name + ' SWAP', x + 8.0, y + 9.0, 'push', title='TFR')
    control(name + ' TUNE', x + 11.8, y + 12.2, 'value', title='TUNE')
    control(name + ' TEST', x + 4.2, y + 12.2, 'push', title='TEST')

module('FIRE PROTECTION', 16.2, .2, 15.6, 16.6)
control('FIRE TEST', 20.6, 7.6, 'sw3', 1, ('FAULT', 'OFF', 'FIRE'), 'TEST')
control('BELL CUTOUT', 27.2, 7.6, 'push', title='BELL CUTOUT')
lamp('ENG1 FIRE', 19.8, 13.6, 'ENG 1|FIRE', 'red', w=3.8, h=2.4)
lamp('APU FIRE', 24.0, 13.6, 'APU|FIRE', 'red', w=3.8, h=2.4)
lamp('ENG2 FIRE', 28.2, 13.6, 'ENG 2|FIRE', 'red', w=3.8, h=2.4)

module('ATC / TCAS', 16.2, 17.2, 15.6, 16.6)
window('XPDR', 24.0, 21.8, 8.0)
control('XPDR HI', 20.0, 26.6, 'value', title='1 - 2')
control('XPDR LO', 28.0, 26.6, 'value', title='3 - 4')
control('XPDR MODE', 24.0, 29.0, 'knob', 1, ('STBY', 'XPDR', 'TA/RA'), '')
control('IDENT', 18.4, 31.4, 'push', title='IDENT')
lamp('IDENT', 29.2, 31.4, 'IDENT', 'green', w=3.4, h=1.5)

for name, x in (('CAPT MIC', 0), ('FO MIC', 32)):
    module('AUDIO  ' + name.split()[0], x + .2, 34.2, 15.6, 16.6)
    for i, radio in enumerate(('VHF1', 'VHF2', 'NAV1', 'NAV2', 'FLT', 'CAB', 'PA', 'SVC')):
        bx, by = x + 2.7 + (i % 4)*3.55, 39.6 + (i//4)*5.6
        control(name + ' ' + radio, bx, by, 'push', title=radio)
        lamp(name + ' ' + radio + ' ON', bx, by + 2.2, 'ON', 'green', w=2.4, h=1.1)

module('LIGHTING', 16.2, 34.2, 15.6, 16.6)
control('FLOOD', 20.6, 42.0, 'knob', 1, ('OFF', 'DIM', 'BRT'), 'PED FLOOD')
control('LAMP TEST', 27.4, 42.0, 'sw3', 1, ('TEST', 'BRT', 'DIM'), 'LIGHTS')

module('AILERON TRIM', .2, 51.2, 15.6, 16.6)
control('AILERON TRIM', 8.0, 57.6, 'sw3', 1, ('LWD', '', 'RWD'), 'L WING DOWN  /  R')
window('AIL UNITS', 8.0, 63.8, 6.0)
module('RUDDER TRIM', 16.2, 51.2, 31.6, 16.6)
window('RUD UNITS', 24.0, 56.4, 6.6)
control('RUDDER TRIM', 24.0, 63.0, 'value', title='NOSE L  /  R')
control('TRIM RESET', 37.0, 60.0, 'push', title='ZERO TRIM')


on('IRS')
module('IRS MODE SELECT', .2, .2, 33.6, 16.6)
for side, x in (('L', 8.0), ('R', 26.0)):
    control('IRS ' + side, x, 7.4, 'knob', 2, ('OFF', 'ALIGN', 'NAV', 'ATT'), 'IRS ' + side)
    lamp('IRS ALIGN ' + side, x - 3.2, 13.8, 'ALIGN', 'green', w=4.6)
    lamp('IRS FAULT ' + side, x + 3.2, 13.8, 'FAULT', 'amber', w=4.6)
lamp('IRS ON DC', 17.0, 13.8, 'ON|DC', 'amber', w=4.0)


# (name, amperes, what it feeds). A pulled breaker takes the power from every key it feeds: switches, lamps,
# gauges, windows and screens by their own names, and circuits that AAirliner::Fed is asked about.
BREAKERS = {}


def breakers(title, y, h, row):
    module(title, .4, y, 55.2, h-.4)
    for i, (label, amps, *feeds) in enumerate(row):
        name = 'CB ' + label
        assert name not in BREAKERS and len(feeds) <= 4, name
        BREAKERS[name] = (amps, feeds)
        control(name, 3.95 + i*6.87, y + h*.62, 'cb', 1, ('PULLED', 'IN'), label)


on('P18')
for i, (title, row) in enumerate((
    ('FLIGHT INSTRUMENTS', (('CAPT PFD', 5, 'scr:PFD_L'), ('CAPT ND', 5, 'scr:ND_L'), ('UPPER DU', 5, 'scr:EICAS'), ('LOWER DU', 5, 'scr:AUX'),
        ('CDU 1', 3, 'scr:CDUL'), ('STBY ATT', 2, 'scr:STBY_ADI'), ('STBY ASI', 1, 'scr:STBY_ASI'), ('STBY ALT', 1, 'scr:STBY_ALT'))),
    ('RADIO', (('COM 1', 10, 'COM1', 'COM1 ACT', 'COM1 STBY'), ('COM 2', 10, 'COM2', 'COM2 ACT', 'COM2 STBY'),
        ('NAV 1', 3, 'NAV1', 'NAV1 ACT', 'NAV1 STBY'), ('NAV 2', 3, 'NAV2', 'NAV2 ACT', 'NAV2 STBY'), ('ATC XPDR', 5, 'XPDR', 'XPDR MODE', 'IDENT'),
        ('AUDIO CAPT', 3, 'CAPT MIC'), ('AUDIO F/O', 3, 'FO MIC'), ('INTERPHONE', 5, 'INTERPHONE'))),
    ('AUTOFLIGHT', (('A/P A', 5, 'CMD A'), ('A/P B', 5, 'CMD B'), ('A/T', 5, 'A/T'), ('FLT DIR', 3, 'FD'), ('MCP DISPLAY', 2, 'MCP'),
        ('A/P STAB TRIM', 5, 'TRIM AUTO'), ('YAW DAMPER', 5, 'YAW DAMPER'), ('IRS LEFT', 7, 'IRS L'))),
    ('ENGINE START AND GENERATION', (('START VLV 1', 5, 'START 1'), ('START VLV 2', 5, 'START 2'), ('IGNITION', 5, 'IGNITION'), ('APU CONTROL', 7, 'APU START'),
        ('APU GEN', 5, 'APU GEN'), ('GEN 1', 5, 'GEN 1'), ('GEN 2', 5, 'GEN 2'), ('BUS TIE', 5, 'BUS TIE'))),
    ('CAUTION AND WARNING', (('MASTER CAUT', 3, 'CAUTION L', 'CAUTION R'), ('FIRE DETECT', 5, 'FIRE TEST'), ('FIRE BELL', 3, 'FIRE BELL'), ('GEAR HORN', 3, 'GEAR HORN'),
        ('GEAR LIGHTS', 2, 'GEAR LIGHTS'), ('CHIME', 1, 'CHIME'), ('LIGHTS TEST', 5, 'LAMP TEST'), ('CLOCK', 1, 'scr:CLOCK'))),
    ('FLIGHT DECK LIGHTS', (('DOME', 5, 'DOME LT'), ('PED FLOOD', 3, 'FLOOD'), ('PANEL', 5, 'PANEL LT'), ('BACKGROUND', 5, 'BACKGROUND BRT'),
        ('MAP CAPT', 1, 'MAP LT L'), ('MAP F/O', 1, 'MAP LT R'), ('COMPASS', 1, 'COMPASS'), ('EMER EXIT', 3, 'EMER LT'))))):
    breakers(title, i*14., 14., row)
on('P6')
for i, (title, row) in enumerate((
    ('F/O INSTRUMENTS AND METERING', (('F/O PFD', 5, 'scr:PFD_R'), ('F/O ND', 5, 'scr:ND_R'), ('CDU 2', 3, 'scr:CDUR'), ('IRS RIGHT', 7, 'IRS R'),
        ('DC METER', 1, 'DC METER'), ('AC METER', 1, 'AC METER'), ('STBY POWER', 10, 'STBY PWR'), ('EXT POWER', 5, 'GRD PWR'))),
    ('FUEL', (('TANK 1 AFT', 10, 'FUEL L AFT'), ('TANK 1 FWD', 10, 'FUEL L FWD'), ('TANK 2 FWD', 10, 'FUEL R FWD'), ('TANK 2 AFT', 10, 'FUEL R AFT'),
        ('CTR LEFT', 10, 'CTR PUMP L'), ('CTR RIGHT', 10, 'CTR PUMP R'), ('CROSSFEED', 5, 'CROSSFEED'), ('FUEL TEMP', 1, 'FUEL TEMP'))),
    ('HYDRAULICS AND FLIGHT CONTROL', (('ELEC HYD A', 15, 'ELEC HYD A'), ('ELEC HYD B', 15, 'ELEC HYD B'), ('ALT FLAPS', 10, 'ALT FLAPS'), ('SPOILER A', 3, 'SPOILER A'),
        ('SPOILER B', 3, 'SPOILER B'), ('MAIN TRIM', 10, 'TRIM ELEC'), ('RUD TRIM', 2, 'RUDDER TRIM', 'RUD UNITS'), ('AIL TRIM', 2, 'AILERON TRIM', 'AIL UNITS'))),
    ('AIR CONDITIONING AND PRESSURE', (('PACK LEFT', 5, 'PACK L'), ('PACK RIGHT', 5, 'PACK R'), ('BLEED 1', 5, 'BLEED 1'), ('BLEED 2', 5, 'BLEED 2'),
        ('APU BLEED', 5, 'APU BLEED'), ('ISOL VALVE', 5, 'ISOLATION'), ('PRESS AUTO', 3, 'PRESS AUTO'), ('PRESS MAN', 3, 'OUTFLOW'))),
    ('ICE AND RAIN', (('WINDOW L', 10, 'WINDOW L'), ('WINDOW R', 10, 'WINDOW R'), ('PROBE A', 5, 'PROBE A'), ('PROBE B', 5, 'PROBE B'),
        ('ENG ICE 1', 5, 'ENG ICE 1'), ('ENG ICE 2', 5, 'ENG ICE 2'), ('WING ICE', 5, 'WING ICE'), ('WIPERS', 15, 'WIPERS'))),
    ('EXTERIOR LIGHTS', (('LANDING L', 10, 'LAND L'), ('LANDING R', 10, 'LAND R'), ('TAXI', 5, 'TAXI'), ('TURN OFF', 10, 'TURN OFF'),
        ('STROBE', 5, 'STROBE'), ('ANTI COLL', 5, 'BEACON'), ('POSITION', 5, 'POSITION'), ('LOGO', 5, 'LOGO'))),
    ('LANDING GEAR AND CABIN', (('GEAR LEVER', 5, 'GEAR'), ('AUTOBRAKE', 5, 'AUTOBRAKE'), ('DUCT PRESS', 1, 'DUCT PRESS'), ('WHEEL WELL', 5, 'WHEEL LT'),
        ('WING LIGHT', 5, 'WING LT'), ('CABIN LIGHT', 10, 'CABIN LT'), ('SEAT BELTS', 1, 'SEAT BELTS'), ('NO SMOKING', 1, 'NO SMOKING'))))):
    breakers(title, i*12., 12., row)

# Mask box: centre and size of its opening on the side console.
MASK = (7., 32.5, 10.6, 17.)
for side, key in (('L', 'SIDEL'), ('R', 'SIDER')):
    on(key)
    module('', .2, .2, 13.6, 12.4)
    control('MAP LT ' + side, 4.0, 6.0, 'knob', 0, ('OFF', 'DIM', 'BRT'), 'MAP LIGHT')
    control('WSHLD AIR ' + side, 10.6, 6.2, title='W/S AIR')
    module('CREW OXYGEN', .2, 13., 13.6, 31.)
    gauge('OXY PRESS ' + side, 3.6, 18.2, 2.5, 'PSI X 100', 0, 20, (0, 5, 10, 15, 20))
    control('OXY FLOW ' + side, 10.4, 18.8, 'sw', 0, ('N', '100%'), 'REGULATOR')
    control('OXY MASK ' + side, MASK[0], MASK[1], 'push', title='')
    control('OXY TEST ' + side, 10.2, 42.6, 'push', title='TEST/RESET')
    lamp('OXY FLOWS ' + side, 4.2, 42.2, 'FLOW', 'amber', w=3.4, h=1.5)


def knob_angle(index, count):
    """Pointer angle clockwise from panel-up for a detent."""
    spread = 45. if count == 2 else min(150., 50.*(count-1))
    return -spread*.5 + spread*index/(count-1)


assert len({c[0] for c in CONTROLS}) == len(CONTROLS)
assert len({c[0] for c in LAMPS}) == len(LAMPS)
