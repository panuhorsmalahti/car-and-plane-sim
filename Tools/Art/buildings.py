"""Parts of an apartment block: wall bays one storey high, balconies, entrance, and two kinds of roof. Helsinki.cpp puts them together."""
import sys
from math import cos, pi, sin, tan, radians
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from kit import *

BAY, END, HIGH = 1300 / 3, 1832 / 3, 320


def bay(k):
    k.wall('Skin', BAY, HIGH, [(-75, 85, 75, 235)])
    k.window(-75, 85, 75, 235, 2)


def bay_wide(k):
    k.wall('Skin', BAY, HIGH, [(-105, 85, 105, 235)])
    k.window(-105, 85, 105, 235, 3)
    # Fresh air inlet beside the window.
    k.box('Metal', (140, -2, 222), (16, 4, 16), GREY, 1)


def bay_end(k):
    k.wall('Skin', END, HIGH, [(-65, 85, 65, 235)])
    k.window(-65, 85, 65, 235, 2)


def balcony(k):
    holes = [(-110, 20, -20, 245), (0, 95, 120, 245)]
    k.wall('Skin', BAY, HIGH, holes)
    k.window(*holes[0], 1, sill=False, bar=9)
    k.window(*holes[1], 2)
    k.box('Metal', (-29, 9, 130), (3, 4, 14), STEEL, .8)
    out, wide = 150, 350
    k.box('Paint', (0, -out / 2, 8), (wide, out + 2, 18), (.55, .55, .52), 1.5)
    # Side screens carry the slab above; the front is sheet between posts under a handrail.
    for s in (-1, 1):
        k.box('Paint', (s * (wide / 2 - 5), -out / 2, HIGH / 2 + 8), (9, out - 2, HIGH - 20), (.62, .62, .59), 1.2)
    for i in range(6):
        k.box('Metal', (-162 + i * 64.8, -out + 5, 66), (4, 4, 98), STEEL, .6)
    for i in range(5):
        k.box('Paint', (-129.6 + i * 64.8, -out + 1.5, 62), (61, 1.6, 82), (.50, .54, .56), .3)
    k.tube('Metal', [(-168, -out + 5, 118), (168, -out + 5, 118)], 2.6, STEEL)
    # Somebody lives here.
    k.box('Paint', (105, -60, 38), (46, 46, 42), (.16, .10, .055), 1.5)
    for a in range(9):
        t = 2 * pi * a / 9
        k.poly('Paint', [(105, -60, 60), (105 + 26 * cos(t), -60 + 26 * sin(t), 84), (105 + 30 * cos(t + .3), -60 + 30 * sin(t + .3), 78)], None, (.05, .13, .03), None, Z)
    k.box('Paint', (-120, -110, 40), (44, 44, 5), (.72, .70, .64), 1)
    for x, y in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
        k.tube('Metal', [(-120 + x * 19, -110 + y * 19, 17), (-120 + x * 17, -110 + y * 17, 38)], 1.3)


def entrance(k):
    hole = (-105, 0, 105, 265)
    k.wall('Skin', BAY, HIGH, [hole])
    k.window(-105, 0, 105, 265, 1, 12, (.20, .10, .045), False, 9, 218)
    k.box('Paint', (-18, 12, 110), (10, 9, 214), (.20, .10, .045), .8)
    for x in (-36, 36):
        k.tube('Metal', [(x, 1, 70), (x, -4, 74), (x, -4, 146), (x, 1, 150)], 1.5)
    k.box('Paint', (43, 13, 22), (114, 7, 34), (.20, .10, .045), .8)
    # Canopy on two rods, with a lamp under it.
    k.box('Paint', (0, -78, 292), (330, 156, 14), (.10, .115, .12), 1.5)
    k.box('Metal', (0, -157, 292), (334, 3, 20), GREY, .6)
    for s in (-1, 1):
        k.tube('Metal', [(s * 140, 0, HIGH + 45), (s * 140, -140, 299)], 1.6)
    k.box('Lamp', (0, -70, 283), (42, 16, 5), (1, .80, .55), 1)
    # Step, mat, bell panel, letter plate and the number.
    k.box('Paint', (0, -70, -14), (300, 150, 28), (.34, .34, .33), 2)
    k.box('Paint', (0, -48, .8), (130, 70, 1.6), (.03, .03, .032), .3)
    k.box('Metal', (138, -1.5, 145), (15, 4, 34), STEEL, 1)
    for i in range(5):
        k.box('Paint', (138, -4, 133 + i * 6), (10, 1, 3.4), BLACK, .3)
    k.box('Lamp', (150, -5, 225), (38, 10, 26), (1, .92, .78), 1.5)
    k.text('Paint', '4 A', (150, -10.2, 225), 17, BLACK)


def downpipe(k):
    k.tube('Metal', [(0, -13, 0), (0, -13, HIGH)], 5.5, GREY, 10, False)
    k.tube('Metal', [(0, -13, 296), (0, -13, 304)], 6.6, GREY, 10)
    for z in (60, 230):
        k.box('Metal', (0, -7, z), (15, 13, 3), GREY, .5)


def fan(k, at, r, tint=GREY):
    x, y, z = at
    k.tube('Metal', [(x, y, z), (x, y, z + 14)], r, tint, 20, False)
    k.tube('Metal', [(x, y, z + 3), (x, y, z + 4)], r * .98, BLACK, 20)
    for i in range(1, 5):
        k.tube('Metal', [(x + r * i / 5 * cos(a), y + r * i / 5 * sin(a), z + 13) for a in (2 * pi * j / 16 for j in range(17))], .7, STEEL, 4, False)
    for a in (0, pi / 2):
        k.tube('Metal', [(x - r * cos(a), y - r * sin(a), z + 13), (x + r * cos(a), y + r * sin(a), z + 13)], 1, STEEL, 4)


def vent(k, x, y, z, h, r=9):
    k.tube('Metal', [(x, y, z), (x, y, z + h)], r, GREY, 12)
    k.tube('Metal', [(x, y, z), (x, y, z + 12)], [r * 2, r * 1.1], DARK, 12, False)
    k.tube('Metal', [(x, y, z + h + 5), (x, y, z + h + 9), (x, y, z + h + 17)], [r * 1.7, r * 1.7, r * .3], GREY, 12)
    for a in (0, 2.1, 4.2):
        k.tube('Metal', [(x + r * .9 * cos(a), y + r * .9 * sin(a), z + h - 2), (x + r * .9 * cos(a), y + r * .9 * sin(a), z + h + 7)], .8, GREY, 4)


def cooler(k, x, y, z):
    """Heat recovery and cooling unit on rails."""
    for s in (-1, 1):
        k.box('Metal', (x + s * 55, y, z + 8), (10, 190, 16), GREY)
    k.box('Paint', (x, y, z + 75), (150, 240, 118), (.60, .61, .60), 2)
    for i in range(9):
        k.poly('Metal', [(x - 76, y - 90, z + 30 + i * 10), (x - 76, y + 20, z + 30 + i * 10), (x - 82, y + 20, z + 24 + i * 10), (x - 82, y - 90, z + 24 + i * 10)], None, GREY, None, -X + Z * .4)
    for s in (-1, 1):
        fan(k, (x, y + s * 58, z + 134), 46)
    k.tube('Metal', [(x + 40, y + 120, z + 40), (x + 40, y + 170, z + 40), (x + 40, y + 190, z + 20), (x + 40, y + 190, z - 4)], 9, STEEL, 10)


def aerial(k, x, y, z):
    k.tube('Metal', [(x, y, z), (x, y, z + 330)], [2.6, 1.8], STEEL)
    for h, n, wide in ((300, 9, 34), (255, 6, 60)):
        k.tube('Metal', [(x - 10, y, z + h), (x + 11 * n, y, z + h)], 1.1, STEEL, 5)
        for i in range(n):
            half = wide * (1 - .05 * i)
            k.tube('Metal', [(x + 11 * i, y - half, z + h), (x + 11 * i, y + half, z + h)], .55, STEEL, 4)


def roof_flat(k):
    # Parapet with a folded cap round a roof of felt and gravel.
    for s in (-1, 1):
        k.box('Skin', (0, s * 928, 40), (2600, 24, 80), None, .5)
        k.box('Skin', (s * 1288, 0, 40), (24, 1834, 80), None, .5)
        k.box('Metal', (0, s * 929, 82), (2616, 40, 5), DARK, 1)
        k.box('Metal', (s * 1289, 0, 82), (40, 1820, 5), DARK, 1)
    k.sheet('Paint', (-1276, -916, 24), (1276, -916, 24), (1276, 916, 24), (-1276, 916, 24), (.13, .13, .128))
    for i in range(1, 6):
        k.box('Paint', (-1276 + i * 425, 0, 24.6), (9, 1830, 1.6), (.075, .075, .078), .4)
    # Lift house.
    k.box('Skin', (-500, 0, 150), (480, 420, 260), None, 1.5)
    k.box('Metal', (-500, 0, 286), (512, 452, 14), DARK, 1.5)
    k.box('Metal', (-255, -90, 125), (6, 96, 204), (.20, .23, .25), 1)
    k.tube('Metal', [(-251, -58, 120), (-246, -58, 120), (-246, -58, 134)], 1.2)
    k.box('Lamp', (-253, -90, 246), (8, 26, 9), (1, .85, .62), 1)
    for i in range(10):
        k.poly('Metal', [(-250, 40, 210 + i * 6), (-250, 150, 210 + i * 6), (-259, 150, 216 + i * 6), (-259, 40, 216 + i * 6)], None, GREY, None, X + Z * .3)
    cooler(k, 180, 180, 24)
    cooler(k, 440, 180, 24)
    k.tube('Metal', [(-250, 260, 60), (180, 420, 60), (440, 420, 60)], 16, STEEL, 12)
    for i, (x, y) in enumerate(((760, -420), (760, -340), (760, -260), (-980, 480), (-980, -500), (180, -560))):
        vent(k, x, y, 24, 90 + 15 * (i % 3))
    k.box('Paint', (920, 500, 45), (130, 130, 42), (.62, .62, .60), 2)
    k.box('Pane', (920, 500, 70), (112, 112, 10), None, 2)
    aerial(k, -660, 120, 293)
    k.tube('Metal', [(-560, -140, 293), (-560, -140, 360)], 3, STEEL)
    k.tube('Paint', [(-560, -146, 352), (-560, -154, 353), (-560, -166, 356)], [12, 34, 46], (.72, .72, .70), 20, False)


def roof_gable(k):
    # Standing seams on two slopes with a ridge, gutters, a ladder, snow rails and brick chimneys.
    pitch = tan(radians(22.8))
    eave, ridge = 1012, 442
    def at(x, s, d, up=0):
        """A point on the slope, d from the ridge towards the eave."""
        return (x, s * d, ridge - d * pitch + up)
    for s in (-1, 1):
        for up, way in ((0, Z), (-9, -Z)):
            k.poly('Metal', [at(-1360, s, 0, up), at(1360, s, 0, up), at(1360, s, eave, up), at(-1360, s, eave, up)], None, (.050, .062, .072), None, way)
        for i in range(46):
            x = -1350 + i * 60
            for side in (-1, 1):
                k.poly('Metal', [at(x + side * 1.2, s, 6), at(x + side * 1.2, s, eave), at(x + side * .7, s, eave, 5), at(x + side * .7, s, 6, 5)], None, (.050, .062, .072), None, X * side)
            k.poly('Metal', [at(x - .7, s, 6, 5), at(x + .7, s, 6, 5), at(x + .7, s, eave, 5), at(x - .7, s, eave, 5)], None, (.055, .068, .078), None, Z)
        for x in (-1360, 1360):
            k.poly('Paint', [at(x, s, 0, 3), at(x, s, eave, 3), at(x, s, eave, -20), at(x, s, 0, -20)], None, WHITE, None, X * x)
        k.poly('Paint', [at(-1360, s, eave, 0), at(1360, s, eave, 0), at(1360, s, eave, -16), at(-1360, s, eave, -16)], None, WHITE, None, Y * s)
        k.poly('Paint', [at(-1360, s, eave, -14), at(1360, s, eave, -14), (1360, s * 930, 16), (-1360, s * 930, 16)], None, WHITE, None, -Z)
        z = ridge - eave * pitch - 6
        for j in range(5):
            a, b = pi * j / 5, pi * (j + 1) / 5
            p = [(x, s * (eave + 9 - 8 * cos(t)), z - 8 * sin(t)) for x, t in ((-1365, a), (1365, a), (1365, b), (-1365, b))]
            k.poly('Metal', p, None, GREY, None, Vector((0, -s * cos((a + b) / 2), -sin((a + b) / 2))))
            k.poly('Metal', p, None, GREY, None, -Vector((0, -s * cos((a + b) / 2), -sin((a + b) / 2))))
        for up in (14, 26):
            k.tube('Metal', [at(-1330, s, 880, up), at(1330, s, 880, up)], 1.7, DARK, 6)
        for i in range(12):
            k.box('Metal', at(-1320 + i * 240, s, 880, 14), (4, 5, 30), DARK, .6)
    k.tube('Metal', [(-1364, 0, ridge + 1), (1364, 0, ridge + 1)], 8, (.050, .062, .072), 10)
    # Gable walls.
    for s in (-1, 1):
        k.poly('Skin', [(s * 1300, -940, 0), (s * 1300, 940, 0), (s * 1300, 940, 38), (s * 1300, 0, ridge - 8), (s * 1300, -940, 38)], None, None, None, X * s)
        k.box('Metal', (s * 1301, 0, 215), (6, 90, 110), WHITE, 1)
        for i in range(8):
            k.box('Metal', (s * 1305, 0, 172 + i * 12), (4, 78, 7), GREY, .8)
    for x, y in ((620, 60), (-420, -60)):
        k.box('Chimney', (x, y, 440), (130, 78, 250), None, 1)
        k.box('Paint', (x, y, 568), (146, 94, 9), (.40, .40, .39), 1.5)
        for i in (-1, 0, 1):
            k.tube('Metal', [(x + i * 38, y, 570), (x + i * 38, y, 592)], 11, DARK, 12)
    for x, y in ((180, 260), (240, 260), (-900, -300), (1020, -320)):
        vent(k, x, y, ridge - abs(y) * pitch - 6, 62, 8)
    for side in (-22, 22):
        k.tube('Metal', [at(690 + side, -1, 30, 9), at(690 + side, -1, eave, 9)], 1.8, DARK, 6)
    for i in range(33):
        k.tube('Metal', [at(668, -1, 40 + i * 30, 9), at(712, -1, 40 + i * 30, 9)], 1.3, DARK, 5)
    aerial(k, -300, 20, ridge)


if __name__ == '__main__':
    for name, make in dict(Bay=bay, BayWide=bay_wide, BayEnd=bay_end, BayBalcony=balcony, BayEntrance=entrance, Downpipe=downpipe,
                           RoofFlat=roof_flat, RoofGable=roof_gable).items():
        k = Kit()
        make(k)
        k.export(f'SM_{name}')
