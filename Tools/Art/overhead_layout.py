"""737 NG forward overhead: one description for print, geometry and hit targets.

Positions are centimetres on the panel face, x from the left edge and y from the
aft edge toward the windscreen, as seen by a pilot looking up.
"""
WIDTH, LENGTH = 107., 64.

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


def module(title, x, y, w, h):
    MODULES.append((title, x, y, w, h))


def control(name, x, y, kind='sw', default=0, positions=('OFF', 'ON'), title=None):
    CONTROLS.append((name, x, y, kind, default, tuple(positions), name if title is None else title))


def lamp(name, x, y, legend, colour='amber', w=4.4, h=1.9):
    LAMPS.append((name, x, y, w, h, legend, colour))


def gauge(name, x, y, r, title, low, high, marks):
    GAUGES.append((name, x, y, r, title, low, high, tuple(marks)))


def window(name, x, y, w, h=2.2):
    WINDOWS.append((name, x, y, w, h))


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


def knob_angle(index, count):
    """Pointer angle clockwise from panel-up for a detent."""
    spread = 45. if count == 2 else min(150., 50.*(count-1))
    return -spread*.5 + spread*index/(count-1)


assert len({c[0] for c in CONTROLS}) == len(CONTROLS)
assert len({c[0] for c in LAMPS}) == len(LAMPS)
