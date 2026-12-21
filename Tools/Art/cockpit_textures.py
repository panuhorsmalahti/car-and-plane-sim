"""Generate flight-deck PBR decals and avionics screen sources as PNG files.

Usage: python Tools/Art/cockpit_textures.py
The PNG sources live in Tools/Art/Textures and are imported into
/Game/Vehicles/Textures by Tools/Art/cockpit_assets.py.
"""
from pathlib import Path
from functools import lru_cache
from math import sin, cos, radians, pi, hypot, atan2, degrees
import os
import random
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import cockpit_layout as L

OUT = Path(__file__).resolve().parent / 'Textures'
OUT.mkdir(exist_ok=True)
FONT_DIR = Path(os.environ.get('WINDIR', 'C:/Windows')) / 'Fonts'


@lru_cache(None)
def font(name, size):
    return ImageFont.truetype(str(FONT_DIR / name), int(size))


def label(d, xy, text, size, fill=(220, 224, 224), name='arialbd.ttf', anchor='mm', spacing=2):
    d.text(xy, text, font=font(name, size), fill=fill, anchor=anchor, spacing=spacing)


def new_layer(w, h, color=(0, 0, 0, 0)):
    return Image.new('RGBA', (w, h), color)


def noisy_background(w, h, base, amp=5.0, coarse=5.0, seed=1, streaks=0.0):
    rng = np.random.default_rng(seed)
    fine = rng.normal(0, 1, (h, w)).astype(np.float32)
    small = rng.normal(0, 1, (h // 16 + 2, w // 16 + 2)).astype(np.float32)
    bloom = np.array(Image.fromarray(small).resize((w, h), Image.Resampling.BICUBIC), dtype=np.float32)
    grain = fine * amp + bloom * coarse
    if streaks:
        smear = np.repeat(rng.normal(0, 1, (h, 1)).astype(np.float32), w, axis=1)
        grain += smear * streaks
    arr = np.zeros((h, w, 3), dtype=np.float32)
    for c, value in enumerate(base):
        arr[..., c] = value + grain
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')


def paste(base, layer):
    base.alpha_composite(layer)


def finish(img, name, size=None):
    if size is not None:
        img = img.resize(size, Image.Resampling.LANCZOS)
    img.convert('RGB').save(OUT / name, optimize=True)
    print('wrote', name, img.size)


def arc_points(cx, cy, radius, a0, a1, steps=80):
    return [(cx + radius * cos(radians(a0 + (a1 - a0) * i / steps)),
             cy + radius * sin(radians(a0 + (a1 - a0) * i / steps))) for i in range(steps + 1)]


def ang_point(cx, cy, radius, deg):
    return cx + radius * cos(radians(deg)), cy + radius * sin(radians(deg))


def gauge_face(d, cx, cy, radius, title, values, sweep=(135, 405), color=(235, 240, 240),
               start=0.0, end=100.0, green=None, tick_step=0.1, label_every=0.2, needle=None):
    color = tuple(color) if len(color) == 4 else tuple(color) + (255,)
    d.ellipse((cx - radius, cy - radius, cx + radius, cy + radius), fill=(7, 9, 12, 255),
              outline=(112, 118, 124, 255), width=max(3, int(radius * 0.035)))
    d.ellipse((cx - radius * 0.94, cy - radius * 0.94, cx + radius * 0.94, cy + radius * 0.94),
              outline=(42, 46, 52, 255), width=max(1, int(radius * 0.012)))
    if green:
        d.arc((cx - radius * 0.86, cy - radius * 0.86, cx + radius * 0.86, cy + radius * 0.86),
              sweep[0] + (sweep[1] - sweep[0]) * green[0],
              sweep[0] + (sweep[1] - sweep[0]) * green[1],
              fill=(48, 224, 115, 255), width=max(4, int(radius * 0.055)))
    steps = int(round(1.0 / tick_step))
    for i in range(steps + 1):
        t = i * tick_step
        a = sweep[0] + (sweep[1] - sweep[0]) * t
        major = abs((t / label_every) - round(t / label_every)) < 1e-6
        r0 = radius * (0.74 if major else 0.81)
        r1 = radius * 0.89
        d.line([ang_point(cx, cy, r0, a), ang_point(cx, cy, r1, a)], fill=color,
               width=max(2, int(radius * (0.03 if major else 0.018))))
        if major:
            v = start + (end - start) * t
            tx, ty = ang_point(cx, cy, radius * 0.62, a)
            label(d, (tx, ty), str(int(round(v))), max(8, int(radius * 0.15)), color, 'arialbd.ttf')
    label(d, (cx, cy - radius * 0.27), title, max(9, int(radius * 0.16)), color, 'arialbd.ttf')
    if needle is not None:
        t = max(0.0, min(1.0, (needle - start) / (end - start)))
        a = sweep[0] + (sweep[1] - sweep[0]) * t
        d.line([ang_point(cx, cy, -radius * 0.15, a), ang_point(cx, cy, radius * 0.76, a)],
               fill=(245, 248, 248, 255), width=max(4, int(radius * 0.04)))
        d.ellipse((cx - radius * 0.075, cy - radius * 0.075, cx + radius * 0.075, cy + radius * 0.075),
                  fill=(110, 116, 122, 255), outline=(15, 16, 18, 255), width=2)


# --------------------------------------------------------------------------- PFD
def make_pfd():
    S = 2
    W = 768 * S
    img = Image.new('RGBA', (W, W), (1, 3, 7, 255))
    d = ImageDraw.Draw(img)
    white = (238, 243, 245, 255)
    green = (62, 238, 126, 255)
    cyan = (70, 218, 255, 255)
    magenta = (246, 62, 220, 255)
    amber = (255, 184, 54, 255)
    grey = (112, 120, 128, 255)

    def P(x, y):
        return x * S, y * S

    def line(pts, fill, width=2):
        d.line([P(*p) for p in pts], fill=fill, width=int(width * S))

    def rect(box, **kw):
        d.rectangle(tuple(int(v * S) for v in box), **kw)

    def ln(xy, fill, width=2):
        d.line([P(xy[0], xy[1]), P(xy[2], xy[3])], fill=fill, width=int(width * S))

    def txt(x, y, s, size, fill=white, anchor='mm', name='arialbd.ttf'):
        label(d, P(x, y), s, size * S, fill, name, anchor)

    # Flight mode annunciator across the top.
    rect((6, 6, 762, 74), fill=(3, 5, 9, 255), outline=(70, 76, 84, 255), width=2 * S)
    for x in (158, 310, 450, 594):
        ln((x, 8, x, 72), grey, 1)
    txt(82, 24, 'A/T', 16, white)
    txt(82, 52, 'ARM', 16, white)
    txt(234, 24, 'N1', 22, green)
    txt(234, 52, 'SPEED', 18, green)
    txt(380, 24, 'VNAV PTH', 20, green)
    txt(380, 52, 'LNAV', 20, green)
    txt(522, 24, 'CMD', 22, green)
    txt(522, 52, 'A', 18, white)
    txt(678, 24, 'CPT', 16, cyan)
    txt(678, 52, 'FD 1', 16, white)

    # Attitude director indicator.
    ax0, ay0, ax1, ay1 = 178, 96, 590, 594
    horizon_y = 338
    # Sky gradient (drawn in native supersampled pixels).
    for y in range(ay0, horizon_y):
        t = (y - ay0) / max(1, horizon_y - ay0)
        col = (int(14 + 22 * t), int(88 + 82 * t), int(172 + 66 * t), 255)
        d.rectangle((ax0 * S, y * S, ax1 * S, (y + 1) * S), fill=col)
    for y in range(horizon_y, ay1):
        t = (y - horizon_y) / max(1, ay1 - horizon_y)
        col = (int(128 - 38 * t), int(77 - 25 * t), int(37 - 14 * t), 255)
        d.rectangle((ax0 * S, y * S, ax1 * S, (y + 1) * S), fill=col)
    rect((ax0, ay0, ax1, ay1), outline=(95, 104, 114, 255), width=2 * S)
    # Pitch ladder, 11.5 pixels per degree.
    px_per_deg = 11.5
    for deg in (-20, -15, -10, -5, -2.5, 2.5, 5, 10, 15, 20):
        y = horizon_y - deg * px_per_deg
        if not (ay0 + 22 < y < ay1 - 28):
            continue
        half = 116 if deg > 0 else 92
        if abs(deg) == 2.5:
            half = 48
        if deg < 0:
            for xx in range(-half, half, 18):
                ln((384 + xx, y, 384 + xx + 9, y), white, 2)
        else:
            ln((384 - half, y, 384 - 26, y), white, 2)
            ln((384 + 26, y, 384 + half, y), white, 2)
        if abs(deg) in (5, 10, 15, 20):
            ln((384 - half, y, 384 - half, y + (7 if deg > 0 else -7)), white, 2)
            ln((384 + half, y, 384 + half, y + (7 if deg > 0 else -7)), white, 2)
            txt(384 - half - 20, y, str(abs(int(deg))), 14, white)
            txt(384 + half + 20, y, str(abs(int(deg))), 14, white)
    ln((ax0, horizon_y, ax1, horizon_y), white, 2.5)
    # Fixed aircraft reference.
    line([(384 - 92, 338), (384 - 46, 338), (384 - 30, 354), (384, 354), (384 + 30, 354),
          (384 + 46, 338), (384 + 92, 338)], amber, 4)
    line([(384 - 46, 363), (384 - 46, 344)], amber, 4)
    line([(384 + 46, 363), (384 + 46, 344)], amber, 4)
    rect((381, 351, 387, 357), fill=amber)
    # Bank scale at the top of the ADI.
    for deg in range(-45, 46, 15):
        px, py = ang_point(384, 700, 360, 270 + deg)
        if deg % 30 == 0:
            ln((px, py, px, py + 14), white, 2.5)
            txt(px, py + 28, str(abs(deg)), 13, white)
        else:
            ln((px, py, px, py + 9), white, 2)
    d.polygon([P(384, 318), P(375, 331), P(393, 331)], fill=white)
    # Localizer and glideslope deviation scales.
    ln((384 + 128, 434, 384 + 128, 526), grey, 2)
    for yy in (452, 480, 508):
        d.ellipse((P(384 + 128 - 3, yy - 3) + P(384 + 128 + 3, yy + 3)), fill=grey)
    ln((448, 480, 476, 480), grey, 2)
    ln((448, 480, 470, 480), magenta, 4)
    ln((478, 470, 478, 490), magenta, 3)
    # Speed tape.
    rect((22, 82, 164, 616), fill=(13, 17, 21, 235), outline=(82, 90, 98, 255), width=2 * S)
    for kt in range(-20, 321, 10):
        yy = 352 - (kt - 60) * 3.25
        if 92 < yy < 606:
            major = kt % 20 == 0
            ln((132 if major else 146, yy, 162, yy), white, 3 if major else 1.5)
            if major:
                txt(122, yy, str(kt), 17, white, 'rm')
                ln((118, yy, 128, yy), white, 1.5)
            else:
                ln((138, yy, 146, yy), white, 1.2)
    # Mach / speed trend marks.
    ln((70, 300, 108, 300), amber, 3)
    ln((24, 420, 52, 420), magenta, 4)
    # Altitude tape.
    rect((604, 82, 746, 616), fill=(13, 17, 21, 235), outline=(82, 90, 98, 255), width=2 * S)
    for alt in range(-200, 4200, 100):
        yy = 352 - (alt - 1000) * 0.17
        if 92 < yy < 606:
            major = alt % 500 == 0
            ln((606, yy, 632 if major else 620, yy), white, 3 if major else 1.5)
            if major:
                txt(646, yy, str(alt), 16, white, 'lm')
                ln((650, yy, 660, yy), white, 1.5)
    ln((720, 418, 752, 418), cyan, 5)
    # Vertical speed scale.
    ln((752, 110, 752, 520), grey, 2)
    for i, yy in enumerate(range(140, 510, 46)):
        xx = 738 if i % 2 else 730
        ln((xx, yy, 756, yy), white, 2)
    txt(696, 474, 'V/S', 13, grey)
    # Heading arc above the bottom readout box.
    arc_cx, arc_cy, arc_r = 384, 905, 255
    line(arc_points(arc_cx, arc_cy, arc_r, 232, 308, 90), white, 2.5)
    for deg in range(-50, 51, 5):
        a = 270 + deg
        major = deg % 10 == 0
        p0 = ang_point(arc_cx, arc_cy, arc_r, a)
        p1 = ang_point(arc_cx, arc_cy, arc_r - (24 if major else 13), a)
        ln((p0[0], p0[1], p1[0], p1[1]), white, 2.5 if major else 1.3)
        if major and abs(deg) in (10, 20, 30):
            tx, ty = ang_point(arc_cx, arc_cy, arc_r - 48, a)
            txt(tx, ty, str(abs(deg) // 10), 14, white)
    ln((384, 640, 384, 674), white, 3)
    # Recessed frames for live readouts; values are drawn by Unreal.
    rect((46, 330, 152, 374), fill=(1, 3, 6, 255), outline=white, width=3 * S)
    rect((614, 330, 728, 374), fill=(1, 3, 6, 255), outline=white, width=3 * S)
    rect((640, 530, 732, 566), fill=(1, 3, 6, 255), outline=grey, width=2 * S)
    rect((340, 683, 428, 719), fill=(1, 3, 6, 255), outline=white, width=3 * S)
    # Masking corners around ADI and outer bezel lines.
    rect((4, 4, 764, 764), outline=(58, 66, 74, 255), width=2 * S)
    # Cover any heading arc points that leaked above the ADI edge.
    rect((0, 74, 178, 764), fill=(1, 3, 7, 255)) if False else None
    finish(img, 'T_PFD.png', (768, 768))


# --------------------------------------------------------------------------- ND
def make_nd():
    S = 2
    W = 768 * S
    img = Image.new('RGBA', (W, W), (1, 4, 8, 255))
    d = ImageDraw.Draw(img)
    white = (236, 242, 244, 255)
    green = (58, 232, 122, 255)
    cyan = (66, 214, 250, 255)
    magenta = (246, 62, 220, 255)
    amber = (255, 172, 54, 255)
    grey = (120, 128, 136, 255)

    def P(x, y):
        return x * S, y * S

    def line(pts, fill, width=2):
        d.line([P(*p) for p in pts], fill=fill, width=int(width * S))

    def ln(xy, fill, width=2):
        d.line([P(xy[0], xy[1]), P(xy[2], xy[3])], fill=fill, width=int(width * S))

    def txt(x, y, s, size, fill=white, anchor='mm', name='arialbd.ttf'):
        label(d, P(x, y), s, size * S, fill, name, anchor)

    # Top data band.
    txt(16, 22, 'GS 452', 18, white, 'lm')
    txt(16, 50, 'TAS 442', 18, white, 'lm')
    txt(752, 22, 'WIND', 16, cyan, 'rm')
    txt(752, 50, '270/28', 18, cyan, 'rm')
    txt(286, 42, 'TRK', 20, white, 'rm')
    txt(482, 42, 'MAG', 20, white, 'lm')
    d.rounded_rectangle(tuple(int(v * S) for v in (316, 24, 452, 62)), radius=4 * S,
                        fill=(1, 3, 6, 255), outline=white, width=2 * S)

    # Dark chart background with subtle graticule.
    for x in range(0, 769, 96):
        ln((x, 76, x, 764), (13, 20, 28, 255), 1)
    for y in range(84, 769, 96):
        ln((0, y, 768, y), (13, 20, 28, 255), 1)

    # Stippled terrain: three elevation contours concentrated to the north-west.
    def terrain_polygon(points, seed, spacing, palette):
        rng = random.Random(seed)
        mask = Image.new('L', (W, W), 0)
        md = ImageDraw.Draw(mask)
        md.polygon([P(x, y) for x, y in points], fill=255)
        m = np.array(mask)
        for y in range(84, 764, spacing):
            for x in range(4, 764, spacing):
                px = min(767, max(0, x + rng.randint(-4, 4)))
                py = min(767, max(0, y + rng.randint(-4, 4)))
                if m[int(py * S), int(px * S)]:
                    col = rng.choice(palette)
                    r = rng.choice((1.0, 1.2, 1.5, 1.8)) * S
                    d.ellipse((px * S - r, py * S - r, px * S + r, py * S + r), fill=col)

    outer = [(8, 280), (70, 230), (150, 200), (210, 150), (300, 142), (360, 174), (440, 210),
             (520, 190), (600, 220), (650, 270), (580, 320), (640, 380), (600, 450), (500, 470),
             (470, 540), (380, 560), (300, 510), (240, 540), (160, 480), (90, 500), (20, 460)]
    mid = [(40, 315), (110, 250), (190, 210), (265, 172), (335, 192), (405, 232), (485, 230),
           (555, 270), (548, 330), (570, 388), (500, 430), (430, 445), (370, 496), (300, 468),
           (220, 490), (150, 438), (76, 455)]
    inner = [(88, 322), (152, 268), (225, 226), (286, 210), (352, 244), (430, 266), (478, 306),
             (456, 356), (456, 394), (392, 418), (336, 448), (280, 416), (220, 424), (160, 388)]
    terrain_polygon(outer, 11, 8, [(107, 58, 24, 255), (142, 76, 28, 255), (171, 94, 32, 255)])
    terrain_polygon(mid, 17, 7, [(186, 103, 34, 255), (207, 120, 40, 255), (225, 138, 46, 255)])
    terrain_polygon(inner, 23, 7, [(226, 145, 48, 255), (243, 166, 56, 255), (252, 188, 66, 255)])

    # Compass arc across the upper map.
    cx, cy, radius = 384, 648, 510
    pts = arc_points(cx, cy, radius, 214, 326, 120)
    line(pts, white, 2.5)
    for deg in range(215, 326, 5):
        major = deg % 10 == 0
        p0 = ang_point(cx, cy, radius, deg)
        p1 = ang_point(cx, cy, radius - (30 if major else 16), deg)
        ln((p0[0], p0[1], p1[0], p1[1]), white, 2.4 if major else 1.2)
        if deg % 30 == 0:
            tx, ty = ang_point(cx, cy, radius - 60, deg)
            heading = (deg - 270) % 360
            label_val = str(36 if heading == 0 else heading // 10)
            txt(tx, ty, label_val, 19, white)
    # Heading bug and track line.
    bug_angle = 231
    p0 = ang_point(cx, cy, radius - 6, bug_angle)
    p1 = ang_point(cx, cy, radius - 52, bug_angle)
    ln((p0[0], p0[1], p1[0], p1[1]), magenta, 4)
    d.polygon([P(*(ang_point(cx, cy, radius - 58, bug_angle))),
               P(p0[0] + 9, p0[1] + 3), P(p0[0] - 9, p0[1] + 3)], fill=magenta)
    # Track line from own-ship symbol toward the active waypoint.
    ln((384, 600, 430, 390), white, 2.5)
    ln((430, 390, 510, 268), green, 2.5)
    d.polygon([P(384, 590), P(408, 640), P(384, 748), P(360, 640)], outline=white, fill=(10, 14, 20, 255))
    line([(384, 596), (404, 642), (384, 738), (364, 642), (384, 596)], white, 2.5)
    ln((359, 642, 409, 642), white, 2.5)
    # Range ring and waypoint symbols.
    ring = arc_points(384, 606, 196, 188, 352, 90)
    for i in range(0, len(ring) - 3, 6):
        line(ring[i:i + 4], green, 3)
    for wx, wy, name, kind in [(510, 268, 'DIXOT', 'wpt'), (430, 390, 'VANTAA', 'wpt'),
                               (226, 448, 'EFHK', 'apt'), (560, 510, 'ROMEO', 'wpt')]:
        if kind == 'apt':
            d.ellipse(tuple(int(v * S) for v in (wx - 9, wy - 9, wx + 9, wy + 9)), outline=cyan, width=3 * S)
            ln((wx - 13, wy, wx + 13, wy), cyan, 2)
            ln((wx, wy - 13, wx, wy + 13), cyan, 2)
            txt(wx - 16, wy + 22, name, 15, cyan, 'rm')
        else:
            d.polygon([P(wx, wy - 9), P(wx + 9, wy), P(wx, wy + 9), P(wx - 9, wy)], outline=white)
            txt(wx + 14, wy, name, 15, white, 'lm')
    ln((430, 390, 510, 268), magenta, 2.2)
    # Data block and warnings in the corners.
    txt(22, 632, 'EFHK', 18, cyan, 'lm')
    txt(22, 660, 'TERR', 18, cyan, 'lm')
    txt(22, 688, 'TFC', 18, cyan, 'lm')
    txt(22, 716, 'ARP', 16, green, 'lm')
    txt(746, 672, '10 NM', 17, white, 'rm')
    txt(746, 700, 'VOR', 16, green, 'rm')
    txt(746, 728, 'RNAV', 16, green, 'rm')
    d.rectangle(tuple(int(v * S) for v in (4, 4, 764, 764)), outline=(58, 66, 74, 255), width=2 * S)
    finish(img, 'T_ND.png', (768, 768))


# ------------------------------------------------------------------------ EICAS
def make_eicas():
    S = 2
    W = 768 * S
    img = Image.new('RGBA', (W, W), (1, 3, 7, 255))
    d = ImageDraw.Draw(img)
    white = (236, 242, 244, 255)
    green = (62, 232, 124, 255)
    cyan = (66, 214, 250, 255)
    amber = (255, 184, 54, 255)
    red = (255, 70, 58, 255)
    grey = (120, 128, 136, 255)

    def P(x, y):
        return x * S, y * S

    def txt(x, y, s, size, fill=white, anchor='mm', name='arialbd.ttf'):
        label(d, P(x, y), s, size * S, fill, name, anchor)

    txt(384, 26, 'TAT +15\u00b0C', 20, white)
    txt(668, 26, 'SAT +5\u00b0C', 18, white)
    txt(110, 26, 'N1', 19, green)
    d.line([(20 * S, 48 * S), (748 * S, 48 * S)], fill=(56, 64, 72, 255), width=2 * S)
    # Primary N1 gauges.
    for cx, eng in ((192, 'ENG 1'), (576, 'ENG 2')):
        gauge_face(d, cx * S, 234 * S, 146 * S, 'N1', None, sweep=(135, 405), color=white,
                   start=0, end=100, green=(0.15, 0.98), tick_step=0.05, label_every=0.2)
        txt(cx, 412, eng, 20, white)
        txt(cx, 438, '% RPM', 15, grey)
    # Center readouts between the N1 gauges.
    txt(384, 90, 'N1', 18, green)
    txt(384, 150, 'THRUST', 15, grey)
    txt(384, 178, 'MODE', 15, grey)
    txt(384, 214, 'CRZ', 24, green)
    txt(384, 264, 'FUEL FLOW', 15, grey)
    txt(384, 296, '2450', 19, white)
    # Secondary EGT gauges.
    for cx in (192, 576):
        gauge_face(d, cx * S, 556 * S, 102 * S, 'EGT', None, sweep=(135, 405), color=white,
                   start=0, end=1000, green=(0.25, 0.72), tick_step=0.1, label_every=0.25, needle=520)
        txt(cx, 688, 'DEG C', 14, grey)
    txt(384, 480, 'OIL PRESS', 14, grey)
    txt(384, 510, '55 PSI', 20, white)
    txt(384, 562, 'OIL TEMP', 14, grey)
    txt(384, 592, '78\u00b0C', 20, white)
    txt(384, 644, 'VIB', 14, grey)
    txt(384, 674, '0.4', 20, white)
    # Memo messages along the bottom.
    txt(150, 730, 'GEAR DOWN', 18, green)
    txt(384, 730, 'FLAPS 25', 18, green)
    txt(610, 730, 'NORMAL', 18, green)
    d.rectangle(tuple(int(v * S) for v in (4, 4, 764, 764)), outline=(58, 66, 74, 255), width=2 * S)
    finish(img, 'T_EICAS.png', (768, 768))


# --------------------------------------------------------------------------- AUX
def make_aux():
    S = 2
    W = 768 * S
    img = Image.new('RGBA', (W, W), (1, 3, 7, 255))
    d = ImageDraw.Draw(img)
    white = (236, 242, 244, 255)
    green = (62, 232, 124, 255)
    cyan = (66, 214, 250, 255)
    amber = (255, 184, 54, 255)
    grey = (120, 128, 136, 255)

    def P(x, y):
        return x * S, y * S

    def txt(x, y, s, size, fill=white, anchor='mm', name='arialbd.ttf'):
        label(d, P(x, y), s, size * S, fill, name, anchor)

    txt(384, 26, 'ENGINE  /  SYSTEM  DISPLAY', 19, cyan)
    d.line([(20 * S, 48 * S), (748 * S, 48 * S)], fill=(56, 64, 72, 255), width=2 * S)
    for cx, eng in ((192, 'ENG 1'), (576, 'ENG 2')):
        gauge_face(d, cx * S, 234 * S, 146 * S, 'N2', None, sweep=(135, 405), color=white,
                   start=0, end=110, green=(0.55, 1.0), tick_step=0.05, label_every=0.2)
        txt(cx, 412, eng, 20, white)
        txt(cx, 438, '% RPM', 15, grey)
    # Engine secondary parameters.
    left_rows = [('OIL PRESS', '55 PSI'), ('OIL TEMP', '78\u00b0C'), ('OIL QTY', '18 QT'),
                 ('FUEL FLOW', '2450 KG/H'), ('VIB N2', '0.4')]
    right_rows = [('OIL PRESS', '54 PSI'), ('OIL TEMP', '79\u00b0C'), ('OIL QTY', '18 QT'),
                  ('FUEL FLOW', '2460 KG/H'), ('VIB N2', '0.3')]
    for idx, (a, b) in enumerate(left_rows):
        y = 492 + idx * 45
        txt(204, y, a, 15, grey, 'rm')
        txt(224, y, b, 18, white, 'lm')
    for idx, (a, b) in enumerate(right_rows):
        y = 492 + idx * 45
        txt(564, y, a, 15, grey, 'rm')
        txt(584, y, b, 18, white, 'lm')
    # Centre synoptic status column.
    txt(384, 86, 'FUEL', 17, cyan)
    for i, (qty, frac) in enumerate((('L 3.6', 0.74), ('C 6.2', 0.88), ('R 4.1', 0.78))):
        yy = 122 + i * 38
        txt(384, yy, qty, 16, white)
        d.rectangle(tuple(int(v * S) for v in (340, yy + 16, 428, yy + 25)), outline=cyan, width=2 * S)
        d.rectangle(tuple(int(v * S) for v in (343, yy + 19, 343 + 82 * frac, yy + 22)), fill=green)
    txt(384, 286, 'DOORS', 17, cyan)
    txt(384, 320, 'ALL CLOSED', 15, green)
    txt(384, 720, 'FUEL 10.8 KG x1000', 17, white)
    d.rectangle(tuple(int(v * S) for v in (4, 4, 764, 764)), outline=(58, 66, 74, 255), width=2 * S)
    finish(img, 'T_AUX.png', (768, 768))


# ----------------------------------------------------------- standby instruments
def make_standby():
    S = 2
    W = 256 * S
    white = (236, 241, 242, 255)
    grey = (132, 138, 144, 255)

    def base():
        img = Image.new('RGBA', (W, W), (4, 6, 9, 255))
        return img, ImageDraw.Draw(img)

    def T(x, y, s, size, fill=white, anchor='mm', d=None):
        label(d, (x * S, y * S), s, size * S, fill, 'arialbd.ttf', anchor)

    def radial_ticks(d, start, end, count, major_every, r_out=112, r_major=88, r_minor=98, color=white):
        for i in range(count + 1):
            t = i / count
            a = start + (end - start) * t
            major = i % major_every == 0
            p0 = ang_point(128 * S, 128 * S, r_out * S, a)
            p1 = ang_point(128 * S, 128 * S, (r_major if major else r_minor) * S, a)
            d.line([p0, p1], fill=color, width=int((3.2 if major else 1.7) * S))
            if major and r_major < 80:
                pass

    # Airspeed indicator.
    img, d = base()
    d.ellipse((12 * S, 12 * S, 244 * S, 244 * S), fill=(7, 9, 12, 255), outline=(132, 138, 142, 255), width=4 * S)
    radial_ticks(d, 135, 405, 30, 5)
    for i, kt in enumerate(range(40, 361, 40)):
        a = 135 + 270 * i / 8
        tx, ty = ang_point(128 * S, 128 * S, 68 * S, a)
        label(d, (tx, ty), str(kt), 12 * S, white, 'arialbd.ttf')
    T(128, 92, 'AIRSPEED', 12, white, d=d)
    T(128, 164, 'KNOTS', 10, grey, d=d)
    # Static needle resting near 0 kt.
    a = 135 + 270 * 0.02
    d.line([ang_point(128 * S, 128 * S, -15 * S, a), ang_point(128 * S, 128 * S, 82 * S, a)],
           fill=(244, 247, 247, 255), width=4 * S)
    d.ellipse((120 * S, 120 * S, 136 * S, 136 * S), fill=(112, 118, 124, 255), outline=(20, 22, 24, 255), width=2 * S)
    finish(img, 'T_STBY_ASI.png', (256, 256))

    # Standby attitude indicator.
    img, d = base()
    d.ellipse((12 * S, 12 * S, 244 * S, 244 * S), fill=(15, 86, 168, 255), outline=(132, 138, 142, 255), width=4 * S)
    d.pieslice((18 * S, 18 * S, 238 * S, 238 * S), 0, 180, fill=(132, 82, 42, 255))
    d.rectangle((18 * S, 124 * S, 238 * S, 131 * S), fill=(240, 244, 245, 255))
    for deg in (-10, -5, 5, 10):
        y = (128 - deg * 3.6) * S
        half = (28 if abs(deg) == 10 else 18) * S
        d.line([(128 * S - half, y), (128 * S - 9 * S, y)], fill=white, width=2 * S)
        d.line([(128 * S + 9 * S, y), (128 * S + half, y)], fill=white, width=2 * S)
    for i in range(-4, 5):
        a = 270 + i * 12
        p0 = ang_point(128 * S, 128 * S, 113 * S, a)
        p1 = ang_point(128 * S, 128 * S, 104 * S, a)
        d.line([p0, p1], fill=white, width=2 * S)
    d.line([(128 * S - 58 * S, 128 * S), (128 * S - 18 * S, 128 * S), (128 * S, 140 * S),
            (128 * S + 18 * S, 128 * S), (128 * S + 58 * S, 128 * S)], fill=(255, 196, 54, 255), width=4 * S)
    d.rectangle((125 * S, 125 * S, 131 * S, 131 * S), fill=(255, 196, 54, 255))
    finish(img, 'T_STBY_ADI.png', (256, 256))

    # Standby altimeter with three pointers and a barometric window.
    img, d = base()
    d.ellipse((12 * S, 12 * S, 244 * S, 244 * S), fill=(7, 9, 12, 255), outline=(132, 138, 142, 255), width=4 * S)
    radial_ticks(d, 0, 360, 50, 5, r_out=112, r_major=88, r_minor=97)
    for i in range(10):
        a = 270 + i * 36
        tx, ty = ang_point(128 * S, 128 * S, 68 * S, a)
        label(d, (tx, ty), str(i), 15 * S, white, 'arialbd.ttf')
    T(128, 190, 'ALT', 11, grey, d=d)
    d.rectangle((104 * S, 150 * S, 152 * S, 170 * S), fill=(20, 23, 27, 255), outline=grey, width=2 * S)
    label(d, (128 * S, 160 * S), '1013', 12 * S, white, 'consolab.ttf')
    for angle, length, width in ((270 + 36 * 0.3, 70, 5), (270 + 36 * 2.4, 52, 4)):
        d.line([ang_point(128 * S, 128 * S, -12 * S, angle), ang_point(128 * S, 128 * S, length * S, angle)],
               fill=white, width=width * S)
    d.ellipse((119 * S, 119 * S, 137 * S, 137 * S), fill=(112, 118, 124, 255), outline=(20, 22, 24, 255), width=2 * S)
    finish(img, 'T_STBY_ALT.png', (256, 256))

    # Glareshield chronometer.
    img, d = base()
    d.ellipse((10 * S, 10 * S, 246 * S, 246 * S), fill=(7, 9, 12, 255), outline=(116, 122, 128, 255), width=4 * S)
    radial_ticks(d, 0, 360, 60, 5, r_out=116, r_major=94, r_minor=106)
    for i in range(1, 13):
        a = 270 + i * 30
        tx, ty = ang_point(128 * S, 128 * S, 72 * S, a)
        label(d, (tx, ty), str(i), 17 * S, white, 'arialbd.ttf')
    d.line([ang_point(128 * S, 128 * S, -14 * S, 300), ang_point(128 * S, 128 * S, 62 * S, 300)], fill=white, width=6 * S)
    d.line([ang_point(128 * S, 128 * S, -14 * S, 80), ang_point(128 * S, 128 * S, 92 * S, 80)], fill=white, width=4 * S)
    d.ellipse((120 * S, 120 * S, 136 * S, 136 * S), fill=(112, 118, 124, 255), outline=(20, 22, 24, 255), width=2 * S)
    finish(img, 'T_CLOCK.png', (256, 256))


# --------------------------------------------------------------------------- MCP
def make_mcp():
    W, H = 2048, 384
    img = noisy_background(W, H, (82, 89, 98), amp=2.0, coarse=2.5, seed=21, streaks=1.2)
    d = ImageDraw.Draw(img)
    white = (236, 240, 240, 255)
    grey = (194, 200, 204, 255)
    amber = (255, 186, 70, 255)
    green = (70, 226, 132, 255)
    dark = (22, 26, 31, 255)

    def U(u):
        return int(round(u * W))

    def V(v):
        return int(round(v * H))

    def txt(x, y, s, size, fill=white, anchor='mm', name='arialbd.ttf'):
        label(d, (x, y), s, size, fill, name, anchor)

    d.rounded_rectangle((4, 4, W - 4, H - 4), radius=10, outline=(24, 28, 33, 255), width=5)
    d.rounded_rectangle((10, 10, W - 10, H - 10), radius=8, outline=(92, 99, 107, 255), width=2)
    for u in (0.161, 0.371, 0.493, 0.620, 0.732, 0.839):
        x = U(u)
        d.line([(x, 14), (x, H - 14)], fill=(31, 36, 42, 255), width=4)
        d.line([(x + 3, 14), (x + 3, H - 14)], fill=(86, 93, 100, 255), width=1)
    # Main legends.
    txt(U(0.080), 27, 'COURSE', 21, white)
    txt(U(0.920), 27, 'COURSE', 21, white)
    txt(U(0.186), 27, 'N1', 21, white)
    txt(U(0.322), 27, 'SPEED', 21, white)
    txt(U(0.432), 27, 'HEADING', 21, white)
    txt(U(0.557), 27, 'ALTITUDE', 21, white)
    txt(U(0.676), 27, 'VERT SPEED', 21, white)
    txt(U(0.781), 27, 'A/P ENGAGE', 21, white)
    # LED windows.
    led_specs = {
        'CRS_L': (3, 112, 60), 'CRS_R': (3, 112, 60), 'SPEED': (3, 118, 60),
        'HDG': (3, 112, 60), 'ALT': (5, 176, 60), 'VS': (4, 128, 60),
    }
    for key, (u, v) in L.MCP_LEDS.items():
        cx, cy = U(u), V(v)
        nd, ww, hh = led_specs[key]
        d.rounded_rectangle((cx - ww // 2 - 5, cy - hh // 2 - 5, cx + ww // 2 + 5, cy + hh // 2 + 5),
                            radius=6, fill=(17, 20, 24, 255), outline=(98, 104, 110, 255), width=2)
        d.rounded_rectangle((cx - ww // 2, cy - hh // 2, cx + ww // 2, cy + hh // 2),
                            radius=3, fill=(25, 15, 8, 255), outline=(6, 7, 9, 255), width=2)
        step = ww / (nd + 0.35)
        for i in range(nd):
            gx = cx - ww / 2 + step * (i + 0.68)
            d.rounded_rectangle((gx - step * 0.23, cy - hh * 0.29, gx + step * 0.23, cy + hh * 0.29),
                                radius=3, outline=(55, 33, 13, 255), width=2)
    # Side captions beside LED groups.
    txt(U(0.178), V(0.235), 'N1', 12, grey, 'rm')
    txt(U(0.178), V(0.315), 'SPD', 12, grey, 'rm')
    txt(U(0.326), V(0.235), 'IAS', 12, grey, 'lm')
    txt(U(0.326), V(0.315), 'MACH', 12, grey, 'lm')
    txt(U(0.469), V(0.275), 'HDG', 12, grey, 'lm')
    txt(U(0.610), V(0.275), 'ALT', 12, grey, 'lm')
    txt(U(0.713), V(0.275), 'V/S', 12, grey, 'lm')
    # Rotary knob scales, bezels and captions.
    knob_captions = {0: 'CAPT', 1: 'F/O', 2: 'N1', 3: 'SPEED', 4: 'HDG', 5: 'ALT', 6: 'V/S', 7: 'F/D', 8: 'A/T'}
    for idx, (u, v, radius, deg) in enumerate(L.MCP_KNOBS):
        cx, cy = U(u), V(v)
        rp = radius * W / L.MCP_WIDTH
        d.ellipse((cx - rp - 5, cy - rp - 5, cx + rp + 5, cy + rp + 5), fill=(26, 30, 35, 255),
                  outline=(112, 119, 126, 255), width=3)
        for t in range(24):
            a = radians(t * 15)
            r0, r1 = rp + 7, rp + 12
            d.line([(cx + r0 * cos(a), cy + r0 * sin(a)), (cx + r1 * cos(a), cy + r1 * sin(a))],
                   fill=grey, width=2)
        txt(cx, cy + rp + 22, knob_captions[idx], 13, white)
    # Push-button pads with legends below.
    btn_legends = [
        'CWS A', 'CWS B', 'CMD A', 'CMD B',
        'N1', 'SPEED', 'LVL CHG', 'VNAV',
        'HDG SEL', 'HDG HLD', '',
        'ALT HLD', 'V/S', 'ALT INTV',
        'V/S', 'LVL CHG',
        'CMD A', 'CMD B', 'CWS A', 'CWS B',
        'CWS A', 'CWS B', 'CMD A', 'CMD B',
    ]
    for idx, (u, v, bw, bh, col) in enumerate(L.MCP_BUTTONS):
        cx, cy = U(u), V(v)
        pw = int(bw * W / L.MCP_WIDTH)
        ph = int(bh * W / L.MCP_WIDTH)
        fill = (80, 57, 24, 255) if col == 'amber' else (28, 64, 45, 255) if col == 'green' else (32, 36, 41, 255)
        outline = (164, 120, 44, 255) if col == 'amber' else (66, 144, 98, 255) if col == 'green' else (86, 94, 102, 255)
        d.rounded_rectangle((cx - pw - 3, cy - ph - 3, cx + pw + 3, cy + ph + 3), radius=4,
                            fill=(16, 19, 23, 255), outline=(72, 78, 84, 255), width=1)
        d.rounded_rectangle((cx - pw + 2, cy - ph + 2, cx + pw - 2, cy + ph - 2), radius=3,
                            fill=fill, outline=outline, width=1)
        leg = btn_legends[idx] if idx < len(btn_legends) else ''
        if leg:
            txt(cx, cy + ph + 15, leg, 12, white)
    # Small annunciator lamps.
    for u, v, col in ((0.180, 0.455, green), (0.186, 0.455, amber), (0.192, 0.455, green),
                      (0.318, 0.455, amber), (0.326, 0.455, green),
                      (0.748, 0.36, amber), (0.822, 0.36, amber)):
        cx, cy = U(u), V(v)
        d.rounded_rectangle((cx - 8, cy - 4, cx + 8, cy + 4), radius=2, fill=(20, 23, 27, 255), outline=(100, 106, 112, 255), width=1)
        d.rounded_rectangle((cx - 5, cy - 2, cx + 5, cy + 2), radius=1, fill=col)
    # Panel screws.
    for u in (0.015, 0.156, 0.228, 0.366, 0.488, 0.615, 0.727, 0.834, 0.985):
        for v in (0.085, 0.915):
            cx, cy = U(u), V(v)
            d.ellipse((cx - 5, cy - 5, cx + 5, cy + 5), fill=(92, 99, 106, 255), outline=(26, 30, 34, 255), width=2)
            d.line([(cx - 3, cy - 2), (cx + 3, cy + 2)], fill=(35, 39, 44, 255), width=2)
    finish(img, 'T_MCP.png', (W, H))


# --------------------------------------------------------------------------- CDUs
def make_cdu():
    green = (88, 255, 142, 255)
    white = (234, 244, 246, 255)
    cyan = (92, 218, 255, 255)
    amber = (255, 190, 72, 255)
    rows_left = [
        ('ACT RTE 1 LEGS', '1/3'),
        ('EFHK', 'VANTAA'),
        ('DIXOT', ''),
        ('ROMEO', ''),
        ('*----------', ''),
        ('', ''),
        ('', ''),
        ('<INDEX', ''),
        ('<RTE 1', ''),
    ]
    rows_right = [
        ('ACARS TAKEOFF DATA', ''),
        ('FLAPS 25', 'V1 148'),
        ('VR 151', 'V2 156'),
        ('TRIM 5.0', ''),
        ('D-TO 2', 'ALT 2000'),
        ('RUNWAY 04L', ''),
        ('WIND 000/05', ''),
        ('', ''),
        ('<RETURN', ''),
    ]
    for name, title, rows in (('T_CDUL.png', rows_left[0][0], rows_left), ('T_CDUR.png', rows_right[0][0], rows_right)):
        W, H = 768, 576
        img = Image.new('RGBA', (W, H), (2, 8, 12, 255))
        d = ImageDraw.Draw(img)
        # faint scanline texture
        for y in range(0, H, 4):
            d.line([(0, y), (W, y)], fill=(4, 13, 18, 255), width=1)
        d.rectangle((6, 6, W - 7, H - 7), outline=(45, 76, 88, 255), width=2)
        for i, (a, b) in enumerate(rows):
            y = 54 + i * 52
            if i == 0:
                label(d, (W // 2, y), a, 26, green, 'consolab.ttf')
                continue
            color_a = green if a.startswith(('-----', '<', '*', 'D-TO')) else white
            label(d, (58, y), a, 23, color_a, 'consolab.ttf', 'lm')
            if b:
                label(d, (W - 58, y), b, 23, white, 'consolab.ttf', 'rm')
        # Line select arrows down both sides.
        for rr in range(6):
            yy = 68 + rr * 66
            label(d, (28, yy), '<', 19, (74, 146, 160, 255), 'consolab.ttf', 'lm')
            label(d, (W - 28, yy), '>', 19, (74, 146, 160, 255), 'consolab.ttf', 'rm')
        finish(img, name, (512, 384))

    # CDU keypad face.
    W = H = 768
    img = noisy_background(W, H, (86, 92, 100), amp=1.8, coarse=2.0, seed=31)
    d = ImageDraw.Draw(img)
    left_rows = [
        ['INIT REF', 'RTE', 'CLB', 'CRZ', 'DES'],
        ['LEGS', 'DEP ARR', 'HOLD', 'FIX', 'PROG'],
        ['PREV PAGE', 'NEXT PAGE', 'UP', 'DOWN', 'MENU'],
        ['1', '2', '3', '4', '5'],
        ['6', '7', '8', '9', '0'],
        ['-', '.', '/', 'CLR', 'DEL'],
    ]
    right_rows = [
        ['A', 'B', 'C', 'D', 'E', 'F'],
        ['G', 'H', 'I', 'J', 'K', 'L'],
        ['M', 'N', 'O', 'P', 'Q', 'R'],
        ['S', 'T', 'U', 'V', 'W', 'X'],
        ['Y', 'Z', '/', '.', '+', '-'],
        ['1', '2', '3', '4', '5', '6'],
    ]
    key_white = (232, 234, 230, 255)

    def key(x, y, w, h, text, size=15):
        d.rounded_rectangle((x + 2, y + 4, x + w + 2, y + h + 4), radius=5, fill=(15, 17, 20, 255))
        d.rounded_rectangle((x, y, x + w, y + h), radius=5, fill=(48, 53, 60, 255),
                            outline=(146, 152, 158, 255), width=2)
        d.rounded_rectangle((x + 4, y + 3, x + w - 4, y + h - 8), radius=4, outline=(84, 90, 97, 255), width=1)
        lines = text.split(' ')
        if len(lines) > 1 and len(text) > 5:
            label(d, (x + w // 2, y + h // 2 - 7), lines[0], size - 2, key_white, 'arialbd.ttf')
            label(d, (x + w // 2, y + h // 2 + 8), ' '.join(lines[1:]), size - 2, key_white, 'arialbd.ttf')
        else:
            label(d, (x + w // 2, y + h // 2), text, size + (3 if len(text) == 1 else 0), key_white, 'arialbd.ttf')
        # tiny key status LED at top-right of each cap
        d.ellipse((x + w - 8, y + 5, x + w - 4, y + 9), fill=(128, 108, 62, 255))

    # Side line-select keys flank the two keypad blocks.
    for side in (0, 1):
        x0 = 18 if side == 0 else W - 18 - 38
        for r in range(6):
            key(x0, 112 + r * 104, 38, 86, '', 12)
    x_left, x_right = 68, 446
    cw_l, gap_l = 61, 6
    for r, row in enumerate(left_rows):
        for c, text in enumerate(row):
            key(x_left + c * (cw_l + gap_l), 112 + r * 104, cw_l, 86, text, 13)
    cw_r, gap_r = 38, 4
    for r, row in enumerate(right_rows):
        for c, text in enumerate(row):
            key(x_right + c * (cw_r + gap_r), 112 + r * 104, cw_r, 86, text, 16)
    # brightness rocker above the keypad.
    d.rounded_rectangle((334, 30, 434, 68), radius=5, fill=(35, 38, 42, 255), outline=(125, 130, 136, 255), width=2)
    label(d, (384, 49), 'BRT', 17, key_white, 'arialbd.ttf')
    finish(img, 'T_CDU_KEYS.png', (768, 768))


# ------------------------------------------------------------------- panel face
def make_panel():
    W, H = 2560, 896
    base = noisy_background(W, H, (86, 93, 102), amp=2.2, coarse=3.2, seed=5, streaks=1.4)
    d = ImageDraw.Draw(base)
    white = (220, 224, 224, 255)
    grey = (172, 179, 184, 255)
    dim = (142, 149, 155, 255)
    dark = (34, 39, 45, 255)
    highlight = (116, 123, 131, 255)

    def P(y, z):
        return ((y + L.PANEL_HALF) / (2 * L.PANEL_HALF) * W,
                (L.PANEL_TOP - z) / (L.PANEL_TOP - L.PANEL_BOTTOM) * H)

    def seam_h(z, y0=-100, y1=100):
        x0, yy = P(y0, z)
        x1, _ = P(y1, z)
        d.line([(x0, yy), (x1, yy)], fill=dark, width=4)
        d.line([(x0, yy + 4), (x1, yy + 4)], fill=highlight, width=2)

    def seam_v(y, z0=52, z1=122):
        xx, y0 = P(y, z1)
        _, y1 = P(y, z0)
        d.line([(xx, y0), (xx, y1)], fill=dark, width=4)
        d.line([(xx + 3, y0), (xx + 3, y1)], fill=highlight, width=1)

    def screw(y, z, r=5):
        x, yy = P(y, z)
        d.ellipse((x - r - 1, yy - r - 1, x + r + 1, yy + r + 1), fill=(32, 36, 41, 255))
        d.ellipse((x - r, yy - r, x + r, yy + r), fill=(138, 145, 151, 255), outline=(48, 53, 59, 255), width=1)
        d.ellipse((x - r * 0.45, yy - r * 0.45, x + r * 0.45, yy + r * 0.45), fill=(86, 92, 98, 255))
        d.line([(x - r * 0.7, yy - r * 0.2), (x + r * 0.7, yy + r * 0.2)], fill=(42, 46, 51, 255), width=2)

    def T(y, z, text, size=15, fill=white, anchor='mm', name='arialbd.ttf'):
        x, yy = P(y, z)
        label(d, (x, yy), text, size, fill, name, anchor)

    def frame(y0, z0, y1, z1, outline=(40, 45, 51, 255)):
        x0, yy0 = P(y0, z1)
        x1, yy1 = P(y1, z0)
        d.rounded_rectangle((x0, yy0, x1, yy1), radius=12, outline=outline, width=3)

    # Plate seams.
    seam_h(112.1)
    seam_h(60.2)
    for y in (-82.0, -50.4, -25.0, 25.0, 50.4, 82.0):
        seam_v(y)
    # Mounting screws across the faceplates.
    for z in (119.8, 112.8, 108.5, 58.5, 54.0):
        for y in (-96.5, -82.5, -50.8, -25.4, 25.4, 50.8, 82.5, 96.5):
            screw(y, z)
    for z in (98.0, 85.0, 72.0, 62.8):
        for y in (-97.0, -79.5, -50.9, -25.4, 25.4, 50.9, 79.5, 97.0):
            screw(y, z)

    # Aircraft placards either side of the mode control panel.
    for y in (-75.0, 75.0):
        x0, yy0 = P(y - 8.6, 119.2)
        x1, yy1 = P(y + 8.6, 114.4)
        d.rounded_rectangle((x0, yy0, x1, yy1), radius=7, fill=(214, 216, 206, 255),
                            outline=(57, 61, 65, 255), width=3)
        d.rectangle((x0 + 4, yy0 + 4, x1 - 4, yy1 - 4), outline=(154, 157, 150, 255), width=1)
        label(d, ((x0 + x1) / 2, (yy0 + yy1) / 2), 'A/C 0204', 31, (27, 30, 34, 255), 'arialbd.ttf')
        T(y, 113.2, 'N35204  /  737-824', 11, dim)

    # Display selector panels and their knob captions.
    for side in (-1, 1):
        s = side
        T(s * 42.0, 119.0, 'MAIN PANEL DUs', 15, white)
        for yy, cap in ((s * 49.2, 'OUTBD'), (s * 41.8, 'INBD'), (s * 34.4, 'CTR')):
            T(yy, 116.4, cap, 12, grey)
        T(s * 26.9, 119.0, 'LOWER DU', 14, white)
        T(s * 26.9, 116.4, 'LOWER', 12, grey)
        # Tiny annunciators next to the display selector panel.
        for i, (yy, col) in enumerate(((s * 56.0, (206, 52, 40, 255)), (s * 58.8, (246, 160, 34, 255)))):
            x, ypx = P(yy, 115.6)
            d.rounded_rectangle((x - 15, ypx - 9, x + 15, ypx + 9), radius=3, fill=(37, 41, 46, 255), outline=(104, 110, 116, 255), width=1)
            d.rounded_rectangle((x - 11, ypx - 6, x + 11, ypx + 6), radius=2, fill=col)
        T(s * 57.4, 113.0, 'FIRE WARN' if s < 0 else 'MASTER CAUT', 11, dim)

    # Top-centre references for flap, N1 and autobrake selectors.
    for yy, cap in ((-10.5, 'N1 SET'), (-3.5, 'SPD REF'), (3.5, 'FUEL FLOW'), (10.5, 'AUTO BRAKE')):
        T(yy, 118.2, cap, 13, white)
        T(yy, 114.0, ['L  R', 'V1  V2', 'ENG', 'OFF  1  2  3  MAX'][[ -10.5, -3.5, 3.5, 10.5].index(yy)], 9, dim)
    T(0.0, 68.0, 'AUTO BRAKE', 10, dim)
    T(0.0, 64.8, 'RTO', 13, (66, 226, 128, 255))
    T(0.0, 56.5, 'FUEL  KG x1000', 11, dim)

    # Standby instrument column plate.
    frame(-24.4, 63.2, -13.1, 111.9, (50, 56, 62, 255))
    T(-18.75, 111.3, 'STANDBY', 10, grey)
    for z, cap in ((105.5, 'ATTITUDE'), (93.0, 'AIRSPEED'), (80.5, 'ALTIMETER')):
        T(-18.75, z - 6.3, cap, 8, dim)
    T(-18.75, 68.2, 'STANDBY INSTRUMENTS', 9, dim)

    # Landing gear lever plate.
    frame(13.4, 63.0, 24.6, 112.1, (50, 56, 62, 255))
    T(19.0, 109.4, 'LANDING GEAR', 12, white)
    for i, (yy, label_txt) in enumerate(((16.6, 'NOSE'), (19.0, 'LEFT'), (21.4, 'RIGHT'))):
        x, ypx = P(yy, 106.0)
        d.polygon([(x, ypx - 9), (x + 9, ypx + 7), (x - 9, ypx + 7)], fill=(54, 220, 120, 255),
                  outline=(18, 30, 22, 255))
        T(yy, 103.3, label_txt, 8, dim)
    # Gear lever slot.
    x0, y0 = P(19.0, 101.5)
    x1, y1 = P(19.0, 74.5)
    d.rounded_rectangle((x0 - 15, y0, x0 + 15, y1), radius=12, fill=(18, 21, 25, 255), outline=(112, 118, 124, 255), width=2)
    T(22.6, 100.5, 'UP', 10, grey)
    T(22.6, 75.8, 'DN', 10, grey)
    for z, cap in ((94.0, 'TURN'), (90.2, 'OFF'), (86.4, 'ON')):
        T(15.6, z, cap, 8, dim)
    T(19.0, 68.0, 'LDG GEAR', 9, dim)

    # Small instrument notes around the displays.
    T(-88.0, 116.9, 'TERR', 12, grey)
    T(-88.0, 114.3, 'GPWS', 12, grey)
    T(88.0, 116.9, 'TCAS', 12, grey)
    T(88.0, 114.3, 'XPDR', 12, grey)
    T(-90.5, 68.0, 'BRT', 10, dim)
    T(90.5, 68.0, 'BRT', 10, dim)
    for y in (-82.0, -68.0, 68.0, 82.0):
        T(y, 58.9, 'DISPLAY', 8, dim)
        T(y, 56.7, 'BRT', 8, dim)
    T(-44.0, 56.8, 'SYS TEST', 9, dim)
    T(44.0, 56.8, 'SYS TEST', 9, dim)
    # Centre pedestal forward lip label under the lower display.
    T(0.0, 57.8, 'ENGINE  /  ALERT', 10, dim)
    T(-18.75, 57.8, 'STANDBY', 9, dim)
    T(19.0, 57.8, 'GEAR', 9, dim)
    # Subtle darkened edge and sheen.
    d.rectangle((0, 0, W - 1, H - 1), outline=(30, 35, 40, 255), width=5)
    finish(base, 'T_PANEL.png', (W, H))


# ---------------------------------------------------------------------- overhead
def make_overhead():
    W, H = 2048, 512
    img = noisy_background(W, H, (67, 74, 83), amp=2.0, coarse=2.6, seed=41, streaks=1.0)
    d = ImageDraw.Draw(img)
    white = (214, 220, 222, 255)
    grey = (166, 173, 179, 255)
    dim = (134, 141, 147, 255)
    amber = (250, 172, 52, 255)
    green = (72, 222, 132, 255)
    # Panel seams form a grid of overhead faceplates.
    for u in (0.012, 0.25, 0.50, 0.75, 0.988):
        x = int(u * W)
        d.line([(x, 10), (x, H - 10)], fill=(31, 36, 42, 255), width=4)
        d.line([(x + 3, 10), (x + 3, H - 10)], fill=(98, 105, 113, 255), width=1)
    for v in (0.30, 0.54, 0.78):
        y = int(v * H)
        d.line([(10, y), (W - 10, y)], fill=(31, 36, 42, 255), width=3)
        d.line([(10, y + 3), (W - 10, y + 3)], fill=(98, 105, 113, 255), width=1)
    d.rounded_rectangle((4, 4, W - 4, H - 4), radius=8, outline=(26, 31, 37, 255), width=5)
    for idx, (u, v, kind, text) in enumerate(L.OVERHEAD_ROWS):
        x, y = u * W, v * H
        label(d, (x, y - 37), text.split('  ')[0], 14, white, 'arialbd.ttf')
        label(d, (x, y - 21), text.split('  ')[1], 12, grey, 'arialbd.ttf')
        # Annunciator bar and control pad.
        d.rounded_rectangle((x - 34, y - 7, x - 7, y + 7), radius=3, fill=(18, 21, 25, 255), outline=(92, 99, 106, 255), width=1)
        col = green if idx % 4 else amber
        if idx % 5 == 3:
            col = (222, 226, 226, 255)
        d.rounded_rectangle((x - 30, y - 4, x - 11, y + 4), radius=2, fill=col)
        if kind == 'toggle':
            d.ellipse((x - 11, y - 12, x + 23, y + 22), fill=(28, 32, 37, 255), outline=(110, 117, 124, 255), width=2)
            d.line([(x + 6, y - 20), (x + 6, y + 2)], fill=dim, width=2)
            label(d, (x + 6, y + 38), 'ON', 10, dim, 'arialbd.ttf')
            label(d, (x - 18, y + 38), 'OFF', 10, dim, 'arialbd.ttf')
        else:
            rp = 22
            d.ellipse((x + 6 - rp - 4, y + 5 - rp - 4, x + 6 + rp + 4, y + 5 + rp + 4), fill=(28, 32, 37, 255),
                      outline=(108, 116, 124, 255), width=2)
            for t in range(16):
                a = radians(t * 22.5)
                d.line([(x + 6 + (rp + 5) * cos(a), y + 5 + (rp + 5) * sin(a)),
                        (x + 6 + (rp + 10) * cos(a), y + 5 + (rp + 10) * sin(a))], fill=grey, width=2)
        if idx % 3 == 0:
            d.ellipse((x + 28, y - 6, x + 34, y), fill=(46, 52, 58, 255), outline=(128, 134, 140, 255))
    # Row headings for the anti-ice and lighting subpanels.
    label(d, (W * 0.125, 22), 'FLIGHT CONTROLS  /  FUEL', 18, white, 'arialbd.ttf')
    label(d, (W * 0.375, 22), 'HYDRAULICS  /  ANTI-ICE', 18, white, 'arialbd.ttf')
    label(d, (W * 0.625, 22), 'ELECTRICAL  /  LIGHTING', 18, white, 'arialbd.ttf')
    label(d, (W * 0.875, 22), 'AIR CONDITIONING  /  SIGNS', 18, white, 'arialbd.ttf')
    finish(img, 'T_OVERHEAD.png', (W, H))


# ------------------------------------------------------------------ warning panels
def make_warnings():
    for side, name in ((-1, 'T_WARN_L.png'), (1, 'T_WARN_R.png')):
        W, H = 768, 280
        img = noisy_background(W, H, (47, 52, 59), amp=2.2, coarse=2.6, seed=52 + side)
        d = ImageDraw.Draw(img)
        white = (238, 238, 232, 255)
        # Large fire warning and master caution switches on the outer end.
        for i, (txt, bg, fg, lit) in enumerate((('FIRE', 'WARN', (255, 238, 224, 255), True),
                                                ('MASTER', 'CAUTION', (32, 24, 14, 255), True))):
            bx = (10 + i * 132) if side < 0 else (W - 142 - i * 132)
            fill = (126, 36, 28, 255) if i == 0 else (138, 90, 20, 255)
            if i == 0:
                fill = (168, 42, 30, 255)
            d.rounded_rectangle((bx, 14, bx + 124, H - 14), radius=10, fill=(22, 25, 29, 255), outline=(122, 128, 134, 255), width=3)
            d.rounded_rectangle((bx + 9, 23, bx + 115, H - 23), radius=7,
                                fill=fill, outline=(238, 174, 86, 255) if i else (240, 112, 76, 255), width=3)
            # Illuminated lens look.
            glow = Image.new('RGBA', (W, H), (0, 0, 0, 0))
            gd = ImageDraw.Draw(glow)
            gx = bx + 62
            gd.ellipse((gx - 58, H // 2 - 70, gx + 58, H // 2 + 70), fill=(255, 180, 60, 90) if i else (255, 80, 50, 90))
            img.alpha_composite(glow.filter(ImageFilter.GaussianBlur(16)))
            d = ImageDraw.Draw(img)
            label(d, (gx, H // 2 - 17), txt, 28 if i else 31, fg, 'arialbd.ttf')
            label(d, (gx, H // 2 + 20), bg, 23 if i else 31, fg, 'arialbd.ttf')
        # Small back-lit system annunciators.
        labels = [('FLT', 'CONT'), ('ELEC', ''), ('APU', ''), ('FUEL', ''), ('OVERHEAD', ''),
                  ('DOORS', ''), ('AIR', 'COND'), ('ANTI', 'ICE'), ('HYD', ''), ('GEAR', '')]
        for i, (a, b) in enumerate(labels):
            col = i % 5
            row = i // 5
            tx = 282 + col * 94 if side < 0 else 14 + col * 94
            ty = 14 + row * 128
            lit = (col, row) in ((1, 0), (2, 1))
            d.rounded_rectangle((tx, ty, tx + 84, ty + 116), radius=5, fill=(22, 25, 29, 255),
                                outline=(112, 118, 124, 255), width=2)
            d.rounded_rectangle((tx + 6, ty + 6, tx + 78, ty + 110), radius=3,
                                fill=(86, 57, 24, 255) if lit else (31, 35, 40, 255),
                                outline=(182, 130, 58, 255) if lit else (74, 80, 86, 255), width=2)
            fg = (255, 210, 130, 255) if lit else (188, 193, 196, 255)
            fs = 13 if len(a) > 6 else 16
            label(d, (tx + 42, ty + 46 if b else ty + 58), a, fs, fg, 'arialbd.ttf')
            if b:
                label(d, (tx + 42, ty + 72), b, fs, fg, 'arialbd.ttf')
        finish(img, name, (W, H))


# --------------------------------------------------------------------- pedestal
def make_pedestal():
    W, H = 768, 1024
    img = noisy_background(W, H, (62, 68, 76), amp=2.2, coarse=2.8, seed=63, streaks=1.2)
    d = ImageDraw.Draw(img)
    white = (212, 217, 220, 255)
    grey = (158, 165, 171, 255)
    dim = (128, 135, 142, 255)
    # Panel seams top to bottom.
    for y in (120, 420, 720, 900):
        d.line([(12, y), (W - 12, y)], fill=(30, 35, 41, 255), width=4)
        d.line([(12, y + 4), (W - 12, y + 4)], fill=(92, 99, 107, 255), width=1)
    d.line([(W // 2, 130), (W // 2, H - 20)], fill=(30, 35, 41, 255), width=4)
    # Slot recesses under the speedbrake and flap handles.
    d.rounded_rectangle((105, 300, 165, 760), radius=26, fill=(16, 19, 23, 255), outline=(115, 121, 127, 255), width=3)
    d.rounded_rectangle((603, 300, 663, 760), radius=26, fill=(16, 19, 23, 255), outline=(115, 121, 127, 255), width=3)
    for y in range(320, 760, 44):
        d.line([(122, y), (148, y)], fill=(92, 99, 106, 255), width=2)
        d.line([(620, y), (646, y)], fill=(92, 99, 106, 255), width=2)
    # Labels.
    label(d, (135, 270), 'SPEED', 24, white, 'arialbd.ttf')
    label(d, (135, 296), 'BRAKE', 24, white, 'arialbd.ttf')
    label(d, (250, 270), 'FLIGHT', 24, white, 'arialbd.ttf')
    label(d, (250, 296), 'SPOILER', 24, white, 'arialbd.ttf')
    label(d, (633, 270), 'FLAP', 24, white, 'arialbd.ttf')
    label(d, (530, 270), 'FLAP', 22, grey, 'arialbd.ttf')
    for y, txt in ((318, 'UP'), (472, '1'), (534, '2'), (598, '5'), (664, '10'), (728, '15'), (792, '25'), (856, '30'), (920, '40')):
        label(d, (572, y), txt, 22, white, 'arialbd.ttf')
        label(d, (696, y), txt, 22, white, 'arialbd.ttf')
    # Throttle quadrant centre plate.
    d.rounded_rectangle((282, 420, 486, 780), radius=16, fill=(48, 53, 60, 255), outline=(116, 122, 128, 255), width=3)
    label(d, (384, 455), 'THRUST', 22, white, 'arialbd.ttf')
    label(d, (384, 482), 'LEVERS', 20, grey, 'arialbd.ttf')
    label(d, (384, 742), 'A/T', 22, white, 'arialbd.ttf')
    label(d, (384, 768), 'DISENGAGE', 18, white, 'arialbd.ttf')
    # Forward radio/trim lip.
    d.rounded_rectangle((40, 915, 728, 1004), radius=12, fill=(44, 49, 56, 255), outline=(110, 116, 122, 255), width=2)
    label(d, (384, 946), 'STAB TRIM', 22, white, 'arialbd.ttf')
    label(d, (384, 976), '0.0  UNITS', 20, (90, 224, 140, 255), 'arialbd.ttf')
    for x in (80, 688):
        for y in (142, 444, 742, 958):
            d.ellipse((x - 7, y - 7, x + 7, y + 7), fill=(94, 100, 107, 255), outline=(26, 30, 34, 255), width=2)
    finish(img, 'T_PEDESTAL.png', (W, H))


if __name__ == '__main__':
    make_pfd()
    make_nd()
    make_eicas()
    make_aux()
    make_standby()
    make_mcp()
    make_cdu()
    make_panel()
    make_overhead()
    make_warnings()
    make_pedestal()
