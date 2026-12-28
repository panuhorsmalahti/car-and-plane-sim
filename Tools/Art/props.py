"""Street, airport and trackside furniture (Nanite meshes). Vehicles point along x; signs and fronts look along -y, which is +y in Unreal."""
import random
import sys
from math import cos, pi, sin
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from kit import *

YELLOW, RED, BLUE, GREEN, ORANGE, RUBBER, OAK = (.72, .42, .02), (.52, .02, .015), (.01, .07, .30), (.02, .12, .05), (.75, .16, .015), (.018, .018, .019), (.27, .15, .07)
CREAM, SAFETY = (.70, .69, .64), (.80, .50, .01)


def ring(c, r, axis, n=24):
    """Points round a circle, turned about the axis given."""
    u = axis.orthogonal().normalized()
    v = axis.cross(u)
    return [Vector(c) + (u * cos(2 * pi * i / n) + v * sin(2 * pi * i / n)) * r for i in range(n + 1)]


def wheel(k, x, y, r=38, w=24, hub=GREY):
    k.tube('Paint', [(x, y - w / 2, r), (x, y - w / 2 + 3, r), (x, y + w / 2 - 3, r), (x, y + w / 2, r)], [r * .9, r, r, r * .9], RUBBER, 24)
    for s in (-1, 1):
        k.tube('Metal', [(x, y + s * (w / 2 - 1), r), (x, y + s * (w / 2 + .6), r)], [r * .58, r * .54], hub, 18)
        k.tube('Metal', [(x, y + s * w / 2, r), (x, y + s * (w / 2 + 3), r)], [r * .2, r * .16], DARK, 10)
        for i in range(6):
            a = 2 * pi * i / 6
            k.tube('Metal', [(x + r * .34 * cos(a), y + s * w / 2, r + r * .34 * sin(a)), (x + r * .34 * cos(a), y + s * (w / 2 + 1.6), r + r * .34 * sin(a))], 1.6, DARK, 6)


def lamp(k, at, size=(4, 14, 9), tint=(1, .93, .8)):
    k.box('Lamp', at, size, tint, .8)


def post(k, h, r=3, x=0, y=0):
    k.tube('Metal', [(x, y, 0), (x, y, h)], r, GREY, 10)
    k.tube('Paint', [(x, y, 0), (x, y, 6)], r * 2.3, (.35, .35, .34), 10)


def disc(k, z, r, rim, fill, y=-4):
    for d, radius, tint in ((0, r, rim), (.5, r * .82, fill)):
        k.poly('Paint', [Vector((0, y - d, z)) + p for p in ring((0, 0, 0), radius, Y)[:-1]], None, tint, None, -Y)
    k.tube('Metal', [(0, y, z), (0, y + 1.2, z)], r, GREY, 24)


def sign_speed(k):
    post(k, 275)
    disc(k, 245, 32, RED, (.80, .58, .03))
    k.text('Paint', '40', (0, -4.6, 245), 34, BLACK)


def sign_eighty(k):
    post(k, 275)
    disc(k, 245, 32, RED, (.80, .58, .03))
    k.text('Paint', '80', (0, -4.6, 245), 34, BLACK)


def sign_yield(k):
    post(k, 265)
    for d, r, tint in ((0, 48, RED), (.5, 33, (.80, .58, .03))):
        k.poly('Paint', [(r * sin(a), -4 - d, 240 - r * cos(a)) for a in (0, 2 * pi / 3, 4 * pi / 3)], None, tint, None, -Y)
    k.poly('Metal', [(48 * sin(a), -3.4, 240 - 48 * cos(a)) for a in (0, 2 * pi / 3, 4 * pi / 3)], None, GREY, None, Y)


def sign_cross(k):
    post(k, 290)
    k.box('Paint', (0, -4, 250), (64, 1.6, 64), (.015, .10, .42), .5)
    k.poly('Paint', [(-25, -5, 226), (25, -5, 226), (0, -5, 273)], None, WHITE, None, -Y)
    # A figure on its stripes.
    k.poly('Paint', [Vector((1, -5.4, 258)) + p for p in ring((0, 0, 0), 3.4, Y, 14)[:-1]], None, BLACK, None, -Y)
    for a, b, r in (((1, 253), (-1, 242), 2.4), ((-1, 242), (-8, 231), 1.8), ((-1, 242), (6, 231), 1.8), ((0, 251), (8, 245), 1.4), ((0, 251), (-7, 244), 1.4)):
        k.tube('Paint', [(a[0], -5.6, a[1]), (b[0], -5.6, b[1])], r, BLACK, 5)


def bin_(k):
    k.box('Paint', (0, 0, 58), (46, 42, 78), GREEN, 3)
    k.box('Metal', (0, 0, 101), (50, 46, 7), DARK, 2)
    k.box('Paint', (0, -21.5, 88), (32, 1.6, 12), BLACK, .5)
    post(k, 20, 4)
    k.box('Metal', (0, -21.8, 58), (12, 1, 12), WHITE, .4)


def bench(k):
    for i in range(4):
        k.box('Paint', (0, -19 + i * 13, 45), (180, 10.5, 4), OAK, .8)
    for i in range(3):
        k.box('Paint', (0, 27 + i * 3, 58 + i * 13), (180, 3.4, 10.5), OAK, .8)
    for s in (-1, 1):
        k.box('Metal', (s * 68, 4, 21), (6, 48, 42), DARK, 1)
        k.tube('Metal', [(s * 68, 24, 40), (s * 68, 35, 92)], 2.4, DARK)
        k.tube('Metal', [(s * 84, -20, 45), (s * 84, -20, 64), (s * 84, 24, 66)], 1.8, DARK)


def bicycle(k, x, tint, lean=8):
    keep = k.place.copy()
    k.place = k.place @ Matrix.Translation((x, 0, 0)) @ Matrix.Rotation(lean * pi / 180, 4, 'Y') @ Matrix.Rotation(pi / 2, 4, 'Z')
    for c in (-52, 52):
        k.tube('Paint', ring((c, 0, 34), 33, Y, 28), 1.9, RUBBER, 7, False)
        k.tube('Metal', ring((c, 0, 34), 30.5, Y, 28), .9, STEEL, 5, False)
        for i in range(14):
            a = 2 * pi * i / 14
            k.tube('Metal', [(c, 2 * (-1) ** i, 34), (c + 30 * cos(a), 0, 34 + 30 * sin(a))], .16, STEEL, 3, False)
        k.tube('Metal', [(c, -4, 34), (c, 4, 34)], 2, STEEL, 8)
    a, b, c, d = (-18, 0, 76), (36, 0, 84), (-6, 0, 30), (40, 0, 74)
    for p, q in ((a, b), (c, d), (a, c), (c, (-52, 0, 34)), (a, (-52, 0, 34)), (b, (52, 0, 34))):
        k.tube('Paint', [p, q], 1.6, tint, 8)
    k.tube('Metal', [a, (-22, 0, 92)], 1.2, STEEL)
    k.box('Paint', (-22, 0, 95), (26, 15, 6), BLACK, 2.5)
    k.tube('Metal', [b, (34, 0, 102)], 1.3, STEEL)
    k.tube('Metal', [(26, -28, 104), (34, -12, 103), (34, 12, 103), (26, 28, 104)], 1.3, STEEL)
    k.tube('Metal', ring((-6, 3, 30), 9, Y, 18), .8, DARK, 5, False)
    for s in (-1, 1):
        k.tube('Metal', [(-6, 0, 30), (-6 + s * 11, s * 6, 30 - s * 12), (-6 + s * 11, s * 15, 30 - s * 12)], 1.1, DARK)
    k.box('Metal', (-46, 0, 72), (34, 13, 2), DARK, .6)
    k.place = keep


def rack(k):
    for s in (-1, 1):
        k.tube('Metal', [(-150, s * 24, 4), (150, s * 24, 4)], 2, GREY)
    for i in range(6):
        k.tube('Metal', [(-125 + i * 50, 24, 4), (-125 + i * 50, 20, 62), (-125 + i * 50, 0, 72), (-125 + i * 50, -20, 62), (-125 + i * 50, -24, 4)], 1.6, GREY)
    for x, tint, lean in ((-118, (.03, .16, .30), 7), (-66, (.45, .05, .03), -5), (32, (.05, .06, .06), 8), (88, (.45, .46, .44), 6)):
        bicycle(k, x, tint, lean)


def shelter(k):
    for x in (-180, 0, 180):
        k.tube('Metal', [(x, 62, 0), (x, 62, 236)], 4, DARK)
        k.box('Metal', (x, 0, 240), (6, 150, 8), DARK, 1)
    k.box('Metal', (0, -4, 249), (420, 176, 7), DARK, 1.5)
    k.box('Lamp', (0, -10, 243), (120, 10, 3), (1, .95, .85), .8)
    for x in (-91, 91):
        k.box('Glazing', (x, 62, 128), (168, 1.4, 186), None, .4)
        k.box('Metal', (x, 62, 33), (172, 4, 4), DARK, .6)
        k.box('Metal', (x, 62, 223), (172, 4, 4), DARK, .6)
    k.box('Glazing', (-184, 0, 128), (1.4, 112, 186), None, .4)
    for i in range(3):
        k.box('Paint', (-60, 28 + i * 13, 46), (190, 10.5, 4), OAK, .8)
    for x in (-140, 20):
        k.box('Metal', (x, 42, 22), (5, 34, 44), DARK, .8)
    # Timetable in a lit case at the end.
    k.box('Metal', (186, 0, 122), (12, 112, 176), DARK, 1.5)
    k.box('Lamp', (179.5, 0, 126), (1.5, 98, 156), (.70, .74, .78), .3)
    k.box('Paint', (178.4, 0, 178), (1, 90, 34), (.012, .09, .36), .2)
    for i in range(9):
        k.box('Paint', (178.4, -4 + 4 * (i % 2), 150 - i * 10), (.8, 74, 4), (.16, .17, .18), .1)
    k.box('Lamp', (192.5, 0, 126), (1.5, 98, 156), (.55, .20, .05), .3)
    k.box('Paint', (193.6, 0, 104), (1, 70, 70), (.80, .52, .10), .2)
    k.box('Paint', (193.6, 0, 176), (1, 80, 26), WHITE, .2)
    k.tube('Metal', [(228, -60, 0), (228, -60, 300)], 3.5, GREY)
    k.box('Paint', (228, -60, 276), (60, 3, 52), (.015, .10, .42), .6)
    for s in (-1, 1):
        k.box('Paint', (228, -60 + s * 1.8, 282), (36, .8, 22), WHITE, .2)
        for w in (-10, 10):
            k.poly('Paint', [Vector((228 + w, -60 + s * 2.3, 270)) + p for p in ring((0, 0, 0), 4.5, Y, 14)[:-1]], None, WHITE, None, Y * s)


def cabinet(k):
    k.box('Paint', (0, 0, 8), (128, 44, 16), (.34, .34, .33), 1)
    k.box('Paint', (0, 0, 78), (120, 38, 126), (.30, .35, .32), 1.5)
    k.box('Paint', (0, 0, 143), (130, 48, 6), (.27, .31, .29), 1.5)
    k.box('Paint', (0, -19.4, 78), (.8, .6, 120), BLACK, .1)
    for s in (-1, 1):
        for i in range(6):
            k.box('Paint', (s * 30, -19.6, 122 + i * 2.4), (38, 1, 1.1), DARK, .2)
        k.box('Metal', (s * 6, -20.5, 80), (3, 3, 14), STEEL, .5)
    k.poly('Paint', [(-44, -19.5, 92), (-28, -19.5, 92), (-36, -19.5, 106)], None, YELLOW, None, -Y)


def kerb(k):
    r = random.Random(5)
    for i in range(5):
        g = r.uniform(.26, .36)
        k.box('Paint', (-200 + i * 100, 0, 2), (99.2, 15, 24), (g, g * .97, g * .94), 1.6)


def barrier(k):
    # Steel guard rail: two waves on posts, one length of ten metres.
    out = [(-4, 52), (-9, 55), (-9, 60), (-3, 64), (-3, 68), (-9, 72), (-9, 77), (-4, 80)]
    for (a, z), (b, w) in zip(out, out[1:]):
        for way in (-Y, Y):
            k.poly('Metal', [(-500, a, z), (500, a, z), (500, b, w), (-500, b, w)], None, STEEL, None, way + Z * (.6 if b < a else -.6) * (1 if way.y < 0 else -1) * -1)
    for i in range(5):
        x = -400 + i * 200
        k.box('Metal', (x, 6, 38), (9, 13, 84), GREY, .8)
        k.tube('Metal', [(x, -10, 66), (x, -3, 66)], 1.6, DARK, 6)
    k.box('Lamp', (0, -7, 85), (5, 3, 8), (.9, .5, .05), .5)


def fence(k):
    # Security fence: mesh between posts under three strands of barbed wire, one five metre panel.
    k.tube('Metal', [(-250, 0, 0), (-250, 0, 232), (-250, -34, 268)], 3, GREY)
    for z in (6, 118, 230):
        k.tube('Metal', [(-250, 0, z), (250, 0, z)], 1.3 if z != 118 else .5, GREY, 5)
    for i in range(3):
        t = (i + .8) / 3
        k.tube('Metal', [(-250, -34 * t, 232 + 36 * t), (250, -34 * t, 232 + 36 * t)], .45, GREY, 4)
        for j in range(24):
            x = -240 + j * 21
            k.tube('Metal', [(x - 1.6, -34 * t - 1.6, 230 + 36 * t), (x + 1.6, -34 * t + 1.6, 234 + 36 * t)], .22, GREY, 3)
    k.sheet('Mesh', (-250, 0, 6), (250, 0, 6), (250, 0, 230), (-250, 0, 230), GREY, [(0, 0), (5, 0), (5, 2.24), (0, 2.24)])
    k.sheet('Mesh', (250, .2, 6), (-250, .2, 6), (-250, .2, 230), (250, .2, 230), GREY, [(5, 0), (0, 0), (0, 2.24), (5, 2.24)])


def cone(k):
    k.box('Paint', (0, 0, 2), (38, 38, 4), BLACK, 1)
    p = [(0, 0, z) for z in (4, 24, 24.1, 38, 38.1, 48, 48.1, 60, 60.1, 73)]
    r = [14 - 11.5 * (q[2] - 4) / 69 for q in p]
    for i in range(0, 10, 2):
        k.tube('Paint', p[i:i + 2], r[i:i + 2], WHITE if i in (2, 6) else (.80, .11, .01), 20, i == 8)


def chock(k):
    for s in (-1, 1):
        k.prism('Paint', [(-9 + s * 24, 0), (9 + s * 24, 0), (3 + s * 24, 16), (-3 + s * 24, 16)], 62, SAFETY)
    k.tube('Paint', [(-24, -26, 9), (0, -29, 3), (24, -26, 9)], 1.3, RED, 5)


def cab(k, x, y, w, z, tint, h=128, long=140):
    """A driver's cab, looking forward along x."""
    k.box('Paint', (x, y, z + 30), (long, w, 60), tint, 4)
    k.box('Paint', (x - 4, y, z + h + 5), (long - 6, w, 9), tint, 3)
    for dx in (-long / 2 + 6, long / 2 - 8):
        for s in (-1, 1):
            k.box('Paint', (x + dx, y + s * (w / 2 - 4), z + h / 2 + 32), (7, 6, h - 60), tint, 1.5)
    k.box('Glazing', (x + long / 2 - 5, y, z + h / 2 + 32), (2, w - 12, h - 62), None, .4)
    k.box('Glazing', (x - long / 2 + 5, y, z + h / 2 + 32), (2, w - 12, h - 62), None, .4)
    for s in (-1, 1):
        k.box('Glazing', (x - 1, y + s * (w / 2 - 3), z + h / 2 + 32), (long - 18, 2, h - 62), None, .4)
        k.box('Paint', (x, y + s * (w / 2 + .6), z + 40), (3, 1.4, 3), BLACK, .3)
        k.box('Paint', (x + long / 2 - 6, y + s * (w / 2 + 14), z + h / 2 + 34), (5, 16, 26), BLACK, 1.5)
        k.tube('Metal', [(x + long / 2 - 6, y + s * w / 2, z + h / 2 + 34), (x + long / 2 - 6, y + s * (w / 2 + 8), z + h / 2 + 34)], 1.2, DARK)
    # Seat and wheel inside, beacon on the roof.
    k.box('Paint', (x - 20, y + w * .2, z + 66), (44, 44, 14), BLACK, 3)
    k.box('Paint', (x - 42, y + w * .2, z + 94), (12, 44, 52), BLACK, 3)
    k.tube('Paint', ring((x + 24, y + w * .2, z + 84), 17, Vector((-.8, 0, .6)), 18), 1.4, BLACK, 6, False)
    k.tube('Lamp', [(x - 30, y, z + h + 9), (x - 30, y, z + h + 24)], [8, 6], (1, .38, .02), 14)


def tractor(k):
    k.box('Paint', (10, 0, 58), (290, 138, 44), YELLOW, 5)
    k.box('Paint', (92, 0, 92), (112, 122, 40), YELLOW, 6)
    for i in range(6):
        k.box('Paint', (148.6, 0, 78 + i * 5), (1.6, 80, 2.4), BLACK, .4)
    k.box('Metal', (160, 0, 44), (12, 150, 24), DARK, 2)
    k.box('Metal', (-140, 0, 44), (10, 138, 22), DARK, 2)
    cab(k, -40, 0, 128, 78, YELLOW, 122, 128)
    for x in (-88, 104):
        for s in (-1, 1):
            wheel(k, x, s * 66, 34, 22, WHITE)
    for s in (-1, 1):
        lamp(k, (152, s * 46, 92))
        lamp(k, (-136, s * 56, 66), (3, 12, 8), (1, .03, .01))
    k.tube('Metal', [(-144, 0, 40), (-170, 0, 38)], 4, DARK)


def dolly(k):
    # Two container trailers in a train, one of them loaded.
    for n, x0 in enumerate((0, -400)):
        k.box('Metal', (x0, 0, 44), (330, 164, 10), GREY, 1.5)
        for i in range(9):
            k.tube('Metal', [(x0 - 145 + i * 36, -72, 51), (x0 - 145 + i * 36, 72, 51)], 3, STEEL)
        for s in (-1, 1):
            k.box('Metal', (x0, s * 82, 53), (330, 4, 12), YELLOW, .8)
            for x in (-110, 110):
                wheel(k, x0 + x, s * 60, 19, 14, GREY)
        k.tube('Metal', [(x0 + 165, 0, 38), (x0 + 235, 0, 36)], 3.4, DARK)
        if n == 0:
            r = 4
            front = [(-100, 0), (100, 0), (100, 162), (-100, 162), (-158, 104), (-158, 60)]
            keep = k.place.copy()
            k.place = Matrix.Translation((x0, 0, 58))
            k.prism('Metal', front, 153, (.55, .56, .57))
            for s in (-1, 1):
                for a, b in zip(front, front[1:] + front[:1]):
                    k.tube('Metal', [(a[0], s * 77, a[1]), (b[0], s * 77, b[1])], r, STEEL, 6)
            k.sheet('Paint', (-90, -78, 14), (90, -78, 14), (90, -78, 150), (-90, -78, 150), (.40, .42, .44))
            for i in range(8):
                k.box('Paint', (-80 + i * 23, -78.6, 82), (1.6, 1.4, 134), (.24, .25, .27), .3)
            k.text('Paint', 'AKE 4071', (30, -79.6, 128), 17, BLUE)
            k.place = keep
        else:
            r = random.Random(3)
            for i in range(11):
                w, d, h = r.uniform(48, 70), r.uniform(38, 48), r.uniform(24, 34)
                tint = r.choice([(.02, .025, .03), (.05, .07, .12), (.20, .04, .04), (.10, .11, .11), (.09, .13, .10)])
                k.box('Paint', (x0 - 110 + (i % 4) * 72, -40 + (i // 2 % 2) * 78, 72 + (i // 4) * 32), (w, d, h), tint, 4)


def loader(k):
    k.box('Paint', (0, 40, 62), (430, 110, 54), CREAM, 5)
    k.box('Paint', (150, 40, 82), (100, 106, 30), CREAM, 5)
    k.box('Paint', (-34, 66, 100), (52, 48, 12), BLACK, 3)
    k.box('Paint', (-58, 66, 124), (10, 48, 46), BLACK, 3)
    k.tube('Paint', ring((6, 66, 122), 17, Vector((-.8, 0, .6)), 18), 1.4, BLACK, 6, False)
    for x in (-60, 70):
        for s in (-1, 1):
            k.tube('Metal', [(x, 40 + s * 48, 90), (x, 40 + s * 48, 214)], 2.4, DARK)
    k.box('Paint', (5, 40, 217), (150, 112, 6), CREAM, 2)
    k.tube('Lamp', [(5, 40, 220), (5, 40, 235)], [8, 6], (1, .38, .02), 14)
    for x in (-140, 145):
        for s in (-1, 1):
            wheel(k, x, 40 + s * 52, 36, 22, WHITE)
    # The belt climbs over the driver's left.
    a, b = Vector((-390, -56, 66)), Vector((390, -56, 262))
    way = (b - a).normalized()
    up = way.cross(Y) * -1
    for s in (-1, 1):
        o = Y * s * 38
        for p, q, t in ((a, b, 0),):
            k.poly('Metal', [p + o + up * 8, q + o + up * 8, q + o - up * 16, p + o - up * 16], None, YELLOW, None, Y * s)
            k.poly('Metal', [p + o - Y * s * 3 + up * 8, q + o - Y * s * 3 + up * 8, q + o - Y * s * 3 - up * 16, p + o - Y * s * 3 - up * 16], None, YELLOW, None, -Y * s)
            k.poly('Metal', [p + o + up * 8, q + o + up * 8, q + o - Y * s * 3 + up * 8, p + o - Y * s * 3 + up * 8], None, YELLOW, None, up)
    k.poly('Paint', [a - Y * 34 + up * 4, b - Y * 34 + up * 4, b + Y * 34 + up * 4, a + Y * 34 + up * 4], None, RUBBER, None, up)
    k.poly('Paint', [a - Y * 34 - up * 14, b - Y * 34 - up * 14, b + Y * 34 - up * 14, a + Y * 34 - up * 14], None, DARK, None, -up)
    for i in range(1, 14):
        c = a.lerp(b, i / 14) + up * 4.6
        k.tube('Paint', [c - Y * 30, c + Y * 30], .9, (.05, .05, .05), 4)
    for c in (a, b):
        k.tube('Paint', [c - Y * 37, c + Y * 37], 10, RUBBER, 14)
    k.tube('Metal', [(110, -56, 60), (190, -56, 200)], 6, STEEL)
    k.tube('Metal', [(-220, -56, 40), (-220, -56, 96)], 8, DARK)
    for s in (-1, 1):
        lamp(k, (216, 40 + s * 40, 70))


def tug(k):
    # Pushback tractor: low, long and heavy.
    k.box('Paint', (0, 0, 72), (700, 250, 74), WHITE, 7)
    k.box('Paint', (0, 0, 40), (640, 236, 24), DARK, 4)
    for s in (-1, 1):
        k.box('Paint', (0, s * 125.4, 88), (690, 1.4, 14), RED, .4)
    cab(k, 215, 0, 180, 106, WHITE, 116, 150)
    k.box('Paint', (-130, 0, 118), (380, 210, 24), CREAM, 5)
    for i in range(14):
        k.box('Paint', (-270 + i * 20, 0, 131), (8, 160, 2), BLACK, .5)
    for x in (-215, 215):
        for s in (-1, 1):
            k.box('Paint', (x, s * 122, 70), (150, 12, 84), BLACK, 3)
            wheel(k, x, s * 112, 58, 42, WHITE)
    for e in (-1, 1):
        k.box('Metal', (e * 356, 0, 52), (14, 200, 26), DARK, 2)
        k.tube('Metal', [(e * 360, 0, 52), (e * 380, 0, 52)], 7, DARK)
        for s in (-1, 1):
            lamp(k, (e * 351, s * 98, 86), (4, 24, 13), (1, .93, .8) if e > 0 else (1, .03, .01))


def power(k):
    # Ground power unit on its trailer, cable on a drum.
    k.box('Paint', (0, 0, 108), (330, 168, 140), (.62, .63, .61), 5)
    k.box('Paint', (0, 0, 34), (350, 150, 10), DARK, 2)
    for s in (-1, 1):
        for i in range(9):
            k.box('Paint', (-80, s * 84.6, 70 + i * 9), (120, 2, 4), DARK, .6)
        k.box('Paint', (70, s * 84.4, 108), (100, 1.4, 110), (.54, .55, .53), .5)
        k.box('Metal', (30, s * 86, 108), (4, 3, 16), DARK, .8)
        for x in (-105, 105):
            wheel(k, x, s * 74, 30, 18, GREY)
    k.box('Paint', (166, 0, 128), (2, 90, 60), BLACK, .6)
    for i in range(3):
        k.tube('Lamp', [(167, -28 + i * 28, 140), (169, -28 + i * 28, 140)], 6, (.2, .9, .3) if i < 2 else (1, .5, .05), 12)
    k.tube('Metal', [(-120, 40, 178), (-120, 40, 206), (-132, 40, 214)], 6, DARK, 10)
    k.tube('Metal', [(170, 0, 36), (250, 0, 30)], 4, DARK)
    k.tube('Paint', [(-168, 30, 60), (-200, 30, 24), (-240, 40, 3.5), (-300, 90, 3.5), (-380, 80, 3.5), (-420, 20, 3.5)], 3.4, BLACK, 8)
    k.text('Paint', '115 V  400 Hz', (-10, -85.4, 164), 17, RED)


def truck(k, long, body):
    """Chassis with a cab over the engine; returns where the body starts."""
    k.box('Metal', (-20, 0, 74), (long - 60, 90, 22), DARK, 2)
    x = long / 2 - 90
    k.box('Paint', (x, 0, 128), (180, 236, 108), body, 7)
    k.box('Paint', (x - 6, 0, 270), (166, 232, 12), body, 5)
    for s in (-1, 1):
        for dx in (-82, 78):
            k.box('Paint', (x + dx, s * 113, 226), (12, 8, 92), body, 2)
        k.box('Glazing', (x, s * 113.4, 224), (148, 2, 84), None, .5)
        k.box('Paint', (x + 84, s * 136, 220), (8, 22, 52), BLACK, 3)
        lamp(k, (x + 91, s * 90, 104), (4, 34, 18))
        k.box('Paint', (x + 10, s * 118.6, 170), (16, 1.6, 4), BLACK, .5)
    k.box('Glazing', (x + 88, 0, 226), (2, 214, 88), None, .5)
    k.box('Paint', (x + 90.6, 0, 130), (2, 150, 34), BLACK, 1)
    k.box('Paint', (x + 88, 0, 82), (12, 238, 30), DARK, 3)
    k.tube('Lamp', [(x - 20, 0, 276), (x - 20, 0, 292)], [8, 6], (1, .38, .02), 14)
    for wx in (x + 10, -long / 2 + 130, -long / 2 + 250):
        for s in (-1, 1):
            wheel(k, wx, s * (108 if wx > 0 else 102), 50, 30 if wx > 0 else 54, WHITE)
    for s in (-1, 1):
        lamp(k, (-long / 2 + 12, s * 96, 82), (3, 30, 12), (1, .03, .01))
        k.box('Metal', (20, s * 112, 66), (150, 6, 40), GREY, 1)
    return x - 100


def tanker(k):
    front = truck(k, 980, WHITE)
    back = -470
    n = 28
    path = [(back, 0, 212), (back + 14, 0, 212), (front - 14, 0, 212), (front, 0, 212)]
    rings = [(.72, .72), (1, 1), (1, 1), (.72, .72)]
    pts = []
    for (x, _, z), (a, b) in zip(path, rings):
        pts.append([(Vector((x, 120 * a * cos(2 * pi * i / n), z + 98 * b * sin(2 * pi * i / n))), Vector((0, cos(2 * pi * i / n), sin(2 * pi * i / n)))) for i in range(n)])
    for p, q in zip(pts, pts[1:]):
        for i in range(n):
            j = (i + 1) % n
            c = [p[i], p[j], q[j], q[i]]
            m = sum((v[0] for v in c), Vector()) / 4 - Vector((0, 0, 212))
            o = Vector((0, m.y, m.z))
            f = [v[0] for v in c]
            ns = [v[1] for v in c]
            if (f[1] - f[0]).cross(f[2] - f[0]).dot(o) < 0:
                f, ns = f[::-1], ns[::-1]
            k.poly('Paint', f, ns, (.78, .78, .76))
    for p, way in ((pts[0], -X), (pts[-1], X)):
        k.poly('Paint', [v[0] for v in p], None, (.7, .7, .68), None, way)
    k.text('Paint', 'JET A-1', ((back + front) / 2, -121.5, 232), 52, RED)
    keep = k.place.copy()
    k.place = Matrix.Rotation(pi, 4, 'Z')
    k.text('Paint', 'JET A-1', (-(back + front) / 2, -121.5, 232), 52, RED)
    k.place = keep
    for i in range(4):
        k.tube('Metal', [(back + 90 + i * 130, 0, 308), (back + 90 + i * 130, 0, 318)], 26, GREY, 18)
    for s in (-1, 1):
        k.tube('Metal', [(back + 30, s * 48, 304), (back + 30, s * 48, 346), (front - 30, s * 48, 346), (front - 30, s * 48, 304)], 2, SAFETY, 6)
        k.tube('Metal', [(back - 8, s * 20, 70), (back - 8, s * 20, 320)], 2, GREY, 6)
    for i in range(8):
        k.tube('Metal', [(back - 8, -20, 90 + i * 30), (back - 8, 20, 90 + i * 30)], 1.6, GREY, 6)
    k.box('Metal', (-60, -100, 96), (190, 40, 70), (.32, .34, .35), 2)
    k.tube('Paint', ring((-60, -122, 100), 24, Y, 24), 5, BLACK, 8, False)
    k.box('Paint', (70, -122, 110), (30, 2, 30), YELLOW, .5)


def catering(k):
    front = truck(k, 800, WHITE)
    keep = k.place.copy()
    k.box('Paint', (-90, 0, 300), (520, 244, 230), (.74, .75, .75), 4)
    for s in (-1, 1):
        k.box('Paint', (-90, s * 122.6, 222), (516, 1.6, 30), BLUE, .4)
        for i in range(7):
            k.box('Metal', (-330 + i * 80, s * 122.8, 320), (3, 1.6, 176), GREY, .4)
        # Scissor lift under the body.
        for a, b in (((-280, 92), (60, 182)), ((60, 92), (-280, 182))):
            k.tube('Metal', [(a[0], s * 84, a[1]), (b[0], s * 84, b[1])], 6, DARK)
    k.box('Metal', (222, 0, 192), (110, 236, 8), GREY, 1)
    for s in (-1, 1):
        k.tube('Metal', [(172, s * 114, 196), (172, s * 114, 292), (270, s * 114, 292), (270, s * 114, 196)], 2, SAFETY, 6)
    k.box('Paint', (170.5, 0, 290), (2, 130, 190), DARK, .5)
    k.place = keep


def stairs(k):
    # Passenger steps on a small truck, set for a 737 door.
    k.box('Metal', (-10, 0, 62), (640, 130, 24), DARK, 3)
    k.box('Paint', (250, 0, 100), (150, 190, 72), WHITE, 6)
    cab(k, 232, 0, 184, 96, WHITE, 110, 130)
    for x in (-210, 230):
        for s in (-1, 1):
            wheel(k, x, s * 82, 38, 24, WHITE)
    steps = 15
    for i in range(steps):
        t = i / steps
        x, z = 170 - t * 420 - 200, 60 + t * 205
        k.box('Metal', (x + 200 - 0, 0, z), (30, 138, 4), GREY, .8)
        k.box('Metal', (x + 200 + 14, 0, z - 7), (2, 138, 12), SAFETY if i % 5 == 0 else DARK, .4)
    for s in (-1, 1):
        k.poly('Paint', [(190, s * 72, 40), (-260, s * 72, 252), (-260, s * 72, 278), (190, s * 72, 68)], None, WHITE, None, Y * s)
        k.poly('Paint', [(190, s * 69, 40), (-260, s * 69, 252), (-260, s * 69, 278), (190, s * 69, 68)], None, WHITE, None, -Y * s)
        k.tube('Metal', [(190, s * 70, 150), (-250, s * 70, 362), (-390, s * 70, 362), (-390, s * 70, 270)], 2.6, STEEL)
        for i in range(8):
            k.tube('Metal', [(170 - i * 60, s * 70, 66 + i * 28.2), (170 - i * 60, s * 70, 160 + i * 28.2)], 1.6, STEEL, 6)
        k.poly('Glazing', [(180, s * 70, 76), (-250, s * 70, 280), (-250, s * 70, 352), (180, s * 70, 146)], None, None, None, Y * s)
        k.box('Metal', (-330, s * 66, 160), (12, 12, 210), GREY, 1)
    k.box('Metal', (-325, 0, 266), (150, 144, 8), GREY, 1)
    k.box('Paint', (-404, 0, 262), (12, 150, 16), BLACK, 3)


def extinguisher(k):
    k.tube('Paint', [(0, 0, 32), (0, 0, 40), (0, 0, 118), (0, 0, 130)], [15, 22, 22, 8], RED, 18)
    k.tube('Metal', [(0, 0, 130), (0, 0, 142)], 4, STEEL)
    for s in (-1, 1):
        wheel(k, 6, s * 30, 20, 8, GREY)
        k.tube('Metal', [(-10, s * 16, 30), (-34, s * 16, 112), (-52, s * 16, 128)], 1.8, RED)
    k.tube('Metal', [(-52, -16, 128), (-52, 16, 128)], 1.8, RED)
    k.tube('Paint', ring((26, 0, 84), 17, X, 20), 2.2, BLACK, 7, False)


def mast(k):
    # Apron floodlights, sixteen metres up.
    k.box('Paint', (0, 0, 30), (120, 120, 60), (.38, .38, .37), 4)
    k.tube('Metal', [(0, 0, 60), (0, 0, 800), (0, 0, 1600)], [22, 16, 11], GREY, 14)
    k.box('Metal', (0, 0, 1590), (330, 90, 8), GREY, 1)
    for s in (-1, 1):
        k.tube('Metal', [(-165, s * 45, 1594), (-165, s * 45, 1690), (165, s * 45, 1690), (165, s * 45, 1594)], 2, GREY, 6)
        for i in range(4):
            keep = k.place.copy()
            k.place = Matrix.Translation((-126 + i * 84, -56, 1560 + (s > 0) * 70)) @ Matrix.Rotation(-.62, 4, 'X')
            k.box('Metal', (0, 0, 0), (62, 26, 46), DARK, 3)
            k.box('Lamp', (0, -13.6, 0), (54, 2, 38), (1, .84, .60), .8)
            k.place = keep
    for i in range(48):
        k.tube('Metal', [(-14, 22, 90 + i * 31), (14, 22, 90 + i * 31)], 1.2, GREY, 5)
    for s in (-1, 1):
        k.tube('Metal', [(s * 14, 22, 70), (s * 14, 22, 1590)], 1.6, GREY, 5)


def windsock(k):
    for i in range(6):
        k.tube('Paint', [(0, 0, i * 100), (0, 0, i * 100 + 100)], 7 - i * .6, ORANGE if i % 2 else WHITE, 12)
    k.tube('Metal', ring((0, 0, 590), 36, Y, 24), 1.6, STEEL, 6, False)
    n = 20
    for i in range(5):
        a, b = i / 5, (i + 1) / 5
        r0, r1, z0, z1 = 36 - 20 * a, 36 - 20 * b, 590 - 60 * a * a, 590 - 60 * b * b
        for j in range(n):
            t, u = 2 * pi * j / n, 2 * pi * (j + 1) / n
            q = [(r0 * cos(t), -290 * a, z0 + r0 * sin(t)), (r0 * cos(u), -290 * a, z0 + r0 * sin(u)), (r1 * cos(u), -290 * b, z1 + r1 * sin(u)), (r1 * cos(t), -290 * b, z1 + r1 * sin(t))]
            o = Vector((cos((t + u) / 2), 0, sin((t + u) / 2)))
            for way in (o, -o):
                k.poly('Paint', q, None, WHITE if i % 2 else ORANGE, None, way)
    lamp(k, (0, 0, 604), (12, 12, 8), (1, .05, .02))


def taxi_sign(k, words, tint, ink):
    w = 46 * len(words) + 60
    for s in (-1, 1):
        k.box('Metal', (s * w * .32, 0, 14), (8, 10, 28), GREY, 1)
    k.box('Metal', (0, 0, 62), (w, 26, 72), DARK, 2)
    for s, yaw in ((-1, 0), (1, pi)):
        k.box('Lamp', (0, s * 13.2, 62), (w - 8, 1.2, 64), tint, .2)
        k.text('Paint', words, (0, s * 14, 62), 62, ink, yaw)


def jet_bridge(k):
    # From the building at +y to the cab at -y: rotunda, two telescoping tunnels, lift column on wheels, cab with bellows.
    skin, trim = (.60, .62, .63), (.20, .22, .24)
    k.tube('Metal', [(0, 1500, 0), (0, 1500, 330)], 60, GREY, 20)
    k.tube('Paint', [(0, 1500, 320), (0, 1500, 660)], 230, skin, 28)
    k.tube('Metal', [(0, 1500, 660), (0, 1500, 676)], 240, trim, 28)
    def tunnel(y0, y1, w, z0, z1, h):
        for s in (-1, 1):
            k.poly('Paint', [(s * w, y0, z0), (s * w, y1, z1), (s * w, y1, z1 + h), (s * w, y0, z0 + h)], None, skin, None, X * s)
            n = int(abs(y1 - y0) / 46)
            for i in range(n):
                y = y0 + (y1 - y0) * (i + .5) / n
                z = z0 + (z1 - z0) * (i + .5) / n
                k.box('Paint', (s * (w + 1.5), y, z + h / 2), (3, 7, h - 24), (.52, .54, .55), .8)
            for a, d in ((10, trim), (h - 8, trim)):
                k.poly('Metal', [(s * (w + 4), y0, z0 + a - 10), (s * (w + 4), y1, z1 + a - 10), (s * (w + 4), y1, z1 + a + 8), (s * (w + 4), y0, z0 + a + 8)], None, d, None, X * s)
            k.poly('Pane', [(s * (w + 3.4), y0 - 60, z0 + 118), (s * (w + 3.4), y1 + 60, z1 + 118), (s * (w + 3.4), y1 + 60, z1 + 188), (s * (w + 3.4), y0 - 60, z0 + 188)], None, None,
                   [(-1.6, 1.1), (1.6, 1.1), (1.6, 1.9), (-1.6, 1.9)], X * s)
        k.poly('Paint', [(-w - 6, y0, z0 + h), (w + 6, y0, z0 + h), (w + 6, y1, z1 + h), (-w - 6, y1, z1 + h)], None, trim, None, Z)
        k.poly('Paint', [(-w, y0, z0), (w, y0, z0), (w, y1, z1), (-w, y1, z1)], None, trim, None, -Z)
    tunnel(1300, -200, 170, 345, 320, 290)
    tunnel(60, -1250, 148, 338, 292, 262)
    k.box('Paint', (0, -200, 465), (352, 16, 306), trim, 2)
    for s in (-1, 1):
        k.box('Metal', (s * 190, -820, 220), (34, 44, 400), GREY, 3)
        wheel(k, s * 120, -820, 56, 40, DARK)
        k.tube('Metal', [(s * 190, -820, 60), (s * 120, -820, 60)], 12, DARK)
    k.box('Metal', (0, -820, 150), (400, 60, 40), DARK, 3)
    k.box('Metal', (0, -820, 298), (420, 40, 26), DARK, 3)
    k.box('Paint', (0, -1350, 430), (380, 250, 300), skin, 5)
    k.box('Paint', (0, -1350, 586), (396, 270, 14), trim, 3)
    k.box('Pane', (0, -1476, 470), (0.1, .1, .1), None, 0)
    k.box('Glazing', (-192, -1390, 470), (3, 130, 110), None, .5)
    for i in range(6):
        k.box('Paint', (0, -1484 - i * 13, 436), (330 - i * 3, 9, 300 - i * 4), (.055, .057, .062) if i % 2 else (.09, .093, .10), 3)
    k.box('Paint', (0, -1486, 420), (240, 170, 230), (.03, .03, .032), 1)
    k.box('Paint', (0, -1562, 288), (280, 12, 14), YELLOW, 3)
    # Outside steps for the ramp crew.
    for i in range(12):
        k.box('Metal', (214 + i * 24, -1330, 298 - i * 25), (24, 84, 4), GREY, .8)
    for s in (-1, 1):
        k.tube('Metal', [(204, -1330 + s * 42, 400), (490, -1330 + s * 42, 104), (490, -1330 + s * 42, 4)], 2.2, SAFETY, 6)
        k.poly('Metal', [(204, -1330 + s * 43, 306), (490, -1330 + s * 43, 10), (490, -1330 + s * 43, -4), (204, -1330 + s * 43, 290)], None, GREY, None, Y * s)
    k.tube('Lamp', [(0, -1350, 593), (0, -1350, 610)], [9, 7], (1, .38, .02), 14)
    lamp(k, (150, -1478, 560), (30, 6, 16))


def truss(k):
    # Hangar roof truss, sixty metres would be too long: this one spans the 50 m bay in y.
    for s in (-1, 1):
        k.box('Metal', (s * 11, 0, 176), (8, 4960, 14), GREY, 1)
        k.box('Metal', (s * 11, 0, 8), (8, 4960, 14), GREY, 1)
    n = 20
    for i in range(n):
        y0, y1 = -2470 + i * 247, -2470 + (i + 1) * 247
        up = i % 2 == 0
        k.tube('Metal', [(0, y0, 10 if up else 174), (0, y1, 174 if up else 10)], 6, GREY, 8)
        k.tube('Metal', [(0, y1, 10), (0, y1, 174)], 4, GREY, 6)
    for y in (-1650, 0, 1650):
        k.box('Metal', (0, y, -22), (44, 120, 18), DARK, 3)
        k.box('Lamp', (0, y, -32), (36, 110, 3), (1, .95, .86), .6)
        for s in (-1, 1):
            k.tube('Metal', [(0, y + s * 40, -14), (0, y + s * 40, 6)], .8, DARK, 4)


def column(k):
    for s in (-1, 1):
        k.box('Metal', (0, s * 17, 950), (30, 4, 1900), (.42, .10, .03), .8)
    k.box('Metal', (0, 0, 950), (4, 32, 1900), (.42, .10, .03), .5)
    k.box('Metal', (0, 0, 3), (56, 60, 6), GREY, 1)
    k.box('Paint', (0, 0, 60), (44, 48, 120), YELLOW, 2)
    for i in range(3):
        k.box('Paint', (0, 0, 24 + i * 36), (44.6, 48.6, 15), BLACK, .5)


def workshop(k):
    # Bench with tools, drawers, shelves with boxes.
    k.box('Paint', (0, 0, 88), (300, 74, 6), OAK, 1.2)
    for x in (-120, 120):
        k.box('Paint', (x, 0, 43), (56, 66, 84), RED, 2)
        for i in range(5):
            k.box('Paint', (x, -33.6, 14 + i * 16), (50, 1.4, 13), (.44, .018, .013), .5)
            k.box('Metal', (x, -35.4, 18 + i * 16), (32, 2, 2), STEEL, .5)
    k.box('Paint', (0, 36, 150), (300, 3, 110), (.30, .31, .32), .6)
    r = random.Random(8)
    for i in range(16):
        x, z, h = -132 + i * 17.6, 184 - (i % 3) * 26, r.uniform(16, 30)
        k.tube('Metal', [(x, 33, z), (x, 33, z - h)], r.uniform(.8, 1.6), STEEL if i % 3 else RED, 6)
        k.box('Metal', (x, 33, z + 1), (r.uniform(4, 7), 2.4, 4), STEEL, .6)
    k.box('Metal', (96, -14, 100), (26, 16, 18), (.02, .09, .20), 2)
    k.tube('Metal', [(96, -30, 104), (96, 6, 104)], 2, STEEL)
    k.box('Paint', (-90, 0, 99), (44, 26, 16), RED, 2)
    k.tube('Metal', [(-106, 0, 107), (-106, 0, 116), (-74, 0, 116), (-74, 0, 107)], 1, STEEL, 6)
    for i, tint in enumerate((BLUE, YELLOW, (.3, .3, .3))):
        k.tube('Paint', [(-20 + i * 16, 14, 91), (-20 + i * 16, 14, 111)], 6, tint, 14)


def shelf(k):
    for x in (-130, 130):
        for y in (-34, 34):
            k.box('Metal', (x, y, 150), (7, 7, 300), BLUE, .8)
    r = random.Random(12)
    for z in (20, 115, 210):
        k.box('Metal', (0, -34, z), (260, 5, 11), ORANGE, .8)
        k.box('Metal', (0, 34, z), (260, 5, 11), ORANGE, .8)
        k.box('Paint', (0, 0, z + 6), (256, 66, 3), OAK, .5)
        x = -118
        while x < 90:
            w, h = r.uniform(30, 62), r.uniform(26, 66)
            tint = r.choice([(.33, .22, .12), (.36, .25, .14), (.30, .20, .10), (.05, .12, .22), (.42, .43, .42)])
            k.box('Paint', (x + w / 2, r.uniform(-6, 6), z + 8 + h / 2), (w - 3, r.uniform(42, 60), h), tint, 1)
            x += w


def tyre(k, c, r, w, axis):
    a = Vector(axis)
    c = Vector(c)
    k.tube('Paint', [c - a * w / 2, c - a * (w / 2 - 3), c + a * (w / 2 - 3), c + a * w / 2], [r * .92, r, r, r * .92], RUBBER, 26, False)
    k.tube('Paint', [c + a * (w / 2 - 6), c + a * w / 2], [r * .6, r * .62], BLACK, 26, False)
    n = 26
    u = a.orthogonal().normalized()
    v = a.cross(u)
    for s in (-1, 1):
        for i in range(n):
            t, q = 2 * pi * i / n, 2 * pi * (i + 1) / n
            k.poly('Paint', [c + a * s * w / 2 + (u * cos(b) + v * sin(b)) * f for f, b in ((r * .6, t), (r * .92, t), (r * .92, q), (r * .6, q))], None, RUBBER, None, a * s)
        k.poly('Metal', [c + a * s * (w / 2 - 5) + (u * cos(2 * pi * i / n) + v * sin(2 * pi * i / n)) * r * .6 for i in range(n)], None, (.33, .34, .35), None, a * s)


def tyre_rack(k):
    for x in (-110, 110):
        for y in (-26, 26):
            k.box('Metal', (x, y, 85), (5, 5, 170), RED, .8)
    for z in (30, 112):
        for y in (-18, 18):
            k.tube('Metal', [(-112, y, z), (112, y, z)], 2.4, STEEL)
        for i in range(7):
            tyre(k, (-92 + i * 30, 0, z + 29), 33, 25, X)


def tyre_stack(k):
    r = random.Random(4)
    for i in range(3):
        for j in range(4):
            tyre(k, (-68 + i * 68 + r.uniform(-2, 2), r.uniform(-3, 3), 11 + j * 22), 32, 21.5, Z)
    k.box('Paint', (0, -36, 44), (206, 2.4, 60), WHITE, .6)
    k.box('Paint', (0, -37.4, 44), (206, .8, 20), RED, .2)


def marshal(k):
    # Marshal post: hut on a platform, flags, extinguishers and a light panel.
    k.box('Paint', (0, 0, 30), (320, 230, 60), (.36, .36, .35), 3)
    for s in (-1, 1):
        k.box('Paint', (s * 146, 60, 180), (7, 100, 240), ORANGE, 1.5)
        k.box('Paint', (s * 146, -52, 280), (7, 124, 40), ORANGE, 1.5)
        k.box('Metal', (s * 146, -110, 160), (7, 7, 200), GREY, 1)
    k.box('Paint', (0, 110, 180), (300, 7, 240), ORANGE, 1.5)
    k.box('Paint', (0, -8, 306), (340, 270, 10), WHITE, 2.5)
    k.tube('Metal', [(-146, -112, 160), (146, -112, 160)], 2.4, GREY)
    for i, tint in enumerate((YELLOW, BLUE, GREEN, RED, WHITE)):
        x = -110 + i * 26
        k.tube('Paint', [(x, 96, 62), (x + 4, 100, 236)], 1.3, OAK, 6)
        k.poly('Paint', [(x + 2, 97, 224), (x + 20, 92, 212), (x + 16, 95, 160), (x + 2, 97, 168)], None, tint, None, -Y)
    k.box('Metal', (205, -90, 190), (90, 12, 90), BLACK, 2)
    k.tube('Metal', [(205, -84, 0), (205, -84, 148)], 5, GREY)
    for i in range(6):
        for j in range(6):
            k.box('Lamp', (172 + i * 13, -97, 157 + j * 13), (7, 2, 7), (.10, .95, .16), .8)
    for x in (100, 122):
        k.tube('Paint', [(x, -70, 60), (x, -70, 106), (x, -70, 114)], [8, 8, 3], RED, 12)
    k.text('Paint', 'MARSHAL', (0, -140 - 3.5, 306), 9, BLACK)


def stand(k):
    # Grandstand: ten rows of seats on a steel frame under a roof, twelve metres long.
    r = random.Random(2)
    for row in range(10):
        y, z = -20 + row * 82, 110 + row * 42
        k.box('Paint', (0, y, z - 4), (1200, 84, 8), (.40, .40, .39), 1.2)
        k.box('Paint', (0, y - 41, z - 22), (1200, 3, 40), (.30, .31, .32), .5)
        for i in range(22):
            if i in (7, 14):
                k.box('Paint', (-567 + i * 54, y - 36, z + 10), (50, 34, 20), YELLOW if row % 2 else (.40, .40, .39), 1)
                continue
            tint = BLUE if (i // 2 + row) % 5 else WHITE
            k.box('Paint', (-567 + i * 54, y - 2, z + 36), (43, 40, 5), tint, 2)
            k.box('Paint', (-567 + i * 54, y + 18, z + 56), (43, 4, 36), tint, 1.8)
            k.box('Metal', (-567 + i * 54, y + 6, z + 16), (4, 6, 34), GREY, .8)
    top, back = 110 + 9 * 42, 780
    for i in range(5):
        x = -580 + i * 290
        for y, z in ((-40, 96), (230, 226), (500, 366), (back, top + 380)):
            k.box('Metal', (x, y, z / 2), (14, 14, z), GREY, 1.5)
        k.tube('Metal', [(x, -40, 90), (x, back, top - 10)], 7, GREY)
        k.tube('Metal', [(x, back, 40), (x, 230, 220)], 4, GREY)
        k.tube('Metal', [(x, back, top + 372), (x, -120, top + 452)], 8, GREY)
        k.tube('Metal', [(x, back, top + 260), (x, 380, top + 402)], 5, GREY)
    k.poly('Metal', [(-620, 820, top + 378), (620, 820, top + 378), (620, -160, top + 464), (-620, -160, top + 464)], None, (.55, .57, .58), None, Z)
    k.poly('Metal', [(-620, 820, top + 374), (620, 820, top + 374), (620, -160, top + 460), (-620, -160, top + 460)], None, (.55, .57, .58), None, -Z)
    k.box('Paint', (0, -161, top + 450), (1240, 5, 60), BLUE, 1)
    k.text('Paint', 'AHVENISTO', (0, -164, top + 450), 44, WHITE)
    k.box('Paint', (0, back + 10, top + 90), (1200, 4, 200), (.50, .52, .53), 1)
    for s in (-1, 1):
        for z in (0, 45, 90):
            k.tube('Metal', [(s * 600, -62, 130 + z), (s * 600, back, top + 30 + z)], 2.2, GREY, 6)
    for z in (150, 195):
        k.tube('Metal', [(-600, -64, z), (600, -64, z)], 2.4, GREY, 6)


def billboard(k, words, back, ink):
    for i in range(4):
        x = -270 + i * 180
        k.box('Metal', (x, 14, 60), (7, 7, 120), GREY, 1)
        k.tube('Metal', [(x, 14, 100), (x, 74, 0)], 2, GREY, 6)
    k.box('Paint', (0, 6, 74), (600, 6, 96), back, 1)
    k.box('Paint', (0, 2.4, 30), (594, 1, 5), ink, .2)
    k.text('Paint', words, (0, 2.5, 78), 58, ink)


def toilet(k):
    k.box('Paint', (0, 0, 112), (112, 112, 208), (.02, .16, .28), 3)
    k.box('Paint', (0, 0, 222), (120, 120, 14), WHITE, 5)
    k.box('Paint', (0, -57, 110), (78, 3, 186), (.60, .62, .62), 1.5)
    k.box('Paint', (28, -60, 108), (8, 4, 14), BLACK, 1)
    k.box('Paint', (0, 0, 6), (118, 118, 12), BLACK, 2)
    for i in range(5):
        k.box('Paint', (0, -58.8, 176 + i * 4), (50, 1, 2), DARK, .2)


def cart(k):
    k.box('Paint', (0, 0, 58), (72, 46, 78), RED, 3)
    for i in range(6):
        k.box('Paint', (0, -23.6, 26 + i * 12.5), (66, 1.4, 10.5), (.44, .018, .013), .5)
        k.box('Metal', (0, -25.4, 29 + i * 12.5), (44, 2, 2), STEEL, .5)
    k.box('Paint', (0, 0, 98.5), (74, 48, 3), BLACK, 1)
    for x in (-28, 28):
        for y in (-16, 16):
            wheel(k, x, y, 8, 5, DARK)
    k.tube('Metal', [(38, -18, 88), (46, -18, 90), (46, 18, 90), (38, 18, 88)], 1.5, STEEL)
    k.tube('Metal', [(-20, -6, 102), (14, 8, 102)], 1.4, STEEL)
    k.box('Metal', (18, 9, 102), (12, 6, 5), STEEL, 1)
    k.tube('Paint', [(-22, 12, 100), (-22, 12, 118)], 4, BLUE, 12)


def flagpole(k):
    k.tube('Metal', [(0, 0, 0), (0, 0, 900)], [7, 4], WHITE, 12)
    k.tube('Metal', [(0, 0, 900), (0, 0, 912)], [8, 5], YELLOW, 12)
    n = 16
    def at(i, z):
        x = 270 * i / n
        return Vector((x + 4, 16 * sin(i * .75) * (i / n) ** .7, 890 - z - 14 * (i / n) ** 2))
    for i in range(n):
        x = 270 * (i + .5) / n
        for z0, z1 in ((0, 60), (60, 105), (105, 165)):
            tint = (.004, .05, .28) if 75 < x < 120 or z0 == 60 else WHITE
            for way in (-Y, Y):
                k.poly('Paint', [at(i, z1), at(i + 1, z1), at(i + 1, z0), at(i, z0)], None, tint, None, way)


ALL = dict(SignSpeed=sign_speed, SignEighty=sign_eighty, SignYield=sign_yield, SignCross=sign_cross, Bin=bin_, Bench=bench, Rack=rack, Shelter=shelter, Cabinet=cabinet,
           Kerb=kerb, GuardRail=barrier, Fence=fence, Cone=cone, Chock=chock, Tractor=tractor, Dolly=dolly, Loader=loader, Tug=tug, Power=power,
           Tanker=tanker, Catering=catering, Stairs=stairs, Extinguisher=extinguisher, Mast=mast, Windsock=windsock,
           TaxiSignA=lambda k: taxi_sign(k, 'A', (.95, .62, .02), BLACK), TaxiSignRunway=lambda k: taxi_sign(k, '18-36', (.62, .012, .01), WHITE),
           TaxiSignApron=lambda k: taxi_sign(k, 'APRON', (.95, .62, .02), BLACK), JetBridge=jet_bridge, Truss=truss, Column=column, Workshop=workshop, Shelf=shelf,
           TyreRack=tyre_rack, TyreStack=tyre_stack, Marshal=marshal, Stand=stand,
           BoardA=lambda k: billboard(k, 'HEL MOTORSPORT', (.55, .02, .015), WHITE), BoardB=lambda k: billboard(k, 'LAKE LOOP RACING', (.01, .07, .30), WHITE),
           BoardC=lambda k: billboard(k, 'NORTH TYRES', (.72, .44, .02), BLACK), Toilet=toilet, Cart=cart, Flagpole=flagpole)

if __name__ == '__main__':
    only = next((a[6:].split(',') for a in sys.argv if a.startswith('-only=')), None)
    for name, make in ALL.items():
        if only and name not in only:
            continue
        k = Kit()
        make(k)
        k.export(f'SM_{name}')
