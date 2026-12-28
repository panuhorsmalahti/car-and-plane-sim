"""Undergrowth in vertex colours: grasses, flowers, ferns, bilberry, bushes, reeds, stones and dead wood (Nanite meshes)."""
import random
import sys
from math import cos, pi, sin
from pathlib import Path
from mathutils import Vector, noise
sys.path.insert(0, str(Path(__file__).parent))
from trees import Tree, bend

UP = Vector((0, 0, 1))


def around(r, spread):
    a = r.uniform(0, 2 * pi)
    return Vector((cos(a), sin(a), 0)), Vector((-sin(a), cos(a), 0)), Vector((r.uniform(-1, 1), r.uniform(-1, 1), 0)) * spread


def blade(t, root, out, side, height, lean, half, tint, steps=3):
    path = [root + UP * height * f * (1 - .25 * lean / max(height, 1e-3) * f) + out * lean * f * f for f in (k / steps for k in range(steps + 1))]
    n = UP * .9 + out * .35
    for k in range(steps):
        w0, w1 = half * (1 - (k / steps) ** 2), half * (1 - ((k + 1) / steps) ** 2)
        t.tint = tuple(c * (.55 + .65 * (k + .5) / steps) for c in tint)
        p = [path[k] - side * w0, path[k] + side * w0, path[k + 1] + side * w1, path[k + 1] - side * w1]
        if k == steps - 1:
            p = p[:2] + [path[k + 1]]
        t.face('Plant', p, [n] * len(p))
    return path[-1]


def leaf(t, at, way, flat, length, half, tint, normal):
    t.tint = tint
    m = at + way * length * .5
    t.face('Plant', [at, m + flat * half, at + way * length, m - flat * half], [normal] * 4)


def tall_grass(r, t):
    for tuft in range(26):
        _, _, spot = around(r, .75)
        vigour = r.uniform(.6, 1.2)
        for _ in range(r.randint(9, 15)):
            out, side, _ = around(r, 0)
            h = vigour * r.uniform(.22, .52)
            dry = r.random() < .22
            tint = (.30, .25, .10) if dry else (.085, .17, .035) if r.random() < .6 else (.12, .19, .05)
            blade(t, spot + out * r.uniform(0, .04), out, side, h, h * r.uniform(.15, .75), r.uniform(.0022, .0042), tint)
        for _ in range(r.randint(1, 4)):
            out, side, _ = around(r, 0)
            h = vigour * r.uniform(.5, .78)
            top = blade(t, spot, out, side, h, h * r.uniform(.05, .25), .0014, (.22, .22, .08), 2)
            for k in range(9):
                o, s, _ = around(r, 0)
                leaf(t, top - UP * .012 * k, (UP + o * .5).normalized(), s, .022, .0035, (.30, .22, .13), UP + o * .5)


def lupin(r, t):
    hues = ((.115, .055, .42), (.16, .06, .40), (.42, .10, .28), (.10, .07, .46), (.55, .45, .52))
    for plant in range(5):
        _, _, spot = around(r, .38)
        hue = hues[r.randrange(len(hues))]
        for _ in range(r.randint(2, 4)):
            out, side, _ = around(r, 0)
            h = r.uniform(.42, .72)
            path = bend(spot, spot + UP * h + out * h * r.uniform(.05, .3), 0, 3)
            t.tint = (.10, .17, .05)
            t.limb('Plant', path, [.0045, .004, .0035, .003])
            spike = r.uniform(.16, .30)
            way = (path[-1] - path[-2]).normalized()
            rings = int(spike / .013)
            for k in range(rings):
                f = k / rings
                fade = .55 + .6 * f
                for m in range(5):
                    a = 2 * pi * (m + .5 * (k % 2)) / 5
                    o = Vector((cos(a), sin(a), 0))
                    tone = tuple(min(1, c * fade * r.uniform(.8, 1.25)) for c in hue) if f < .88 else (.13, .20, .06)
                    size = .020 * (1 - .55 * f)
                    leaf(t, path[-1] + way * spike * f, (o + UP * .45).normalized(), Vector((-o.y, o.x, 0)), size, size * .42, tone, o + UP * .5)
        for _ in range(9):
            out, side, _ = around(r, 0)
            h = r.uniform(.18, .42)
            hub = spot + out * r.uniform(.08, .26) + UP * h
            t.tint = (.10, .17, .05)
            t.limb('Plant', [spot, hub], [.0025, .0018])
            for m in range(9):
                a = 2 * pi * m / 9
                o = (Vector((cos(a), sin(a), .18))).normalized()
                leaf(t, hub, o, Vector((-sin(a), cos(a), 0)), r.uniform(.055, .08), .009, (.075, .165, .045), UP + o * .3)


def flowers(r, t):
    kinds = [((.80, .80, .76), (.75, .45, .02), .021, 13), ((.80, .55, .015), (.55, .33, .01), .013, 6),
             ((.16, .15, .55), (.45, .45, .6), .014, 5), ((.50, .12, .26), (.35, .07, .2), .012, 8)]
    for plant in range(30):
        _, _, spot = around(r, .75)
        petal, eye, size, count = kinds[r.choices(range(4), (5, 4, 2, 3))[0]]
        for _ in range(r.randint(1, 3)):
            out, side, _ = around(r, 0)
            h = r.uniform(.18, .48)
            top = blade(t, spot, out, side, h, h * .22, .0014, (.09, .16, .04), 2)
            face = (UP + out * r.uniform(.1, .8)).normalized()
            u = face.orthogonal().normalized()
            v = face.cross(u)
            for m in range(count):
                a = 2 * pi * m / count
                o = u * cos(a) + v * sin(a)
                leaf(t, top + o * size * .25, (o + face * .1).normalized(), face.cross(o), size, size * 2.4 / count + .001, tuple(c * r.uniform(.85, 1.1) for c in petal), face)
            t.tint = eye
            t.face('Plant', [top + face * .003 + (u * cos(2 * pi * m / 6) + v * sin(2 * pi * m / 6)) * size * .34 for m in range(6)], [face] * 6)
        for _ in range(7):
            out, side, _ = around(r, 0)
            blade(t, spot, out, side, r.uniform(.08, .26), .08, .005, (.075, .15, .035), 2)


def fern(r, t):
    for crown in range(3):
        _, _, spot = around(r, .42)
        for i in range(9):
            a = 2 * pi * (i + r.random() * .5) / 9
            out, side = Vector((cos(a), sin(a), 0)), Vector((-sin(a), cos(a), 0))
            long = r.uniform(.38, .62)
            path = [spot + out * long * f * .85 + UP * long * (1.25 * f - .95 * f * f) for f in (k / 14 for k in range(15))]
            t.tint = (.10, .14, .04)
            t.limb('Plant', path[::7] if len(path[::7]) > 2 else path, [.003, .002, .0008])
            for k in range(1, 14):
                f = k / 14
                wide = .13 * sin(pi * min(1, .18 + f * .82)) * (long / .5)
                for s in (-1, 1):
                    way = (side * s + (path[k + 1] - path[k - 1]).normalized() * .45 - UP * .15).normalized()
                    n = UP + side * s * .2
                    green = (.075 + .03 * f, .185 + .03 * f, .035)
                    for q in range(5):
                        g = q / 5
                        across = way.cross(n).normalized()
                        for z in (-1, 1):
                            leaf(t, path[k] + way * wide * g, (way * .35 + across * z).normalized(), way, .020 * (1.15 - g), .006, green, n)
                    leaf(t, path[k], way, way.cross(n).normalized(), wide, .005, green, n)


def bilberry(r, t):
    for stem in range(70):
        out, side, spot = around(r, .45)
        h = r.uniform(.10, .26)
        path = bend(spot, spot + UP * h + out * h * r.uniform(.1, .5), 0, 2)
        t.tint = (.09, .13, .04)
        t.limb('Plant', path, [.0018, .0014, .0008])
        for k in range(16):
            f = r.uniform(.25, 1.05) * 2
            q = min(int(f), 1)
            at = path[q].lerp(path[q + 1], f - q)
            o, s, _ = around(r, 0)
            way = (o + UP * r.uniform(-.1, .7)).normalized()
            red = r.random() < .07
            leaf(t, at + o * .012, way, s, r.uniform(.018, .030), .0085, (.26, .09, .03) if red else (.065 + .05 * r.random(), .15 + .05 * r.random(), .03), UP + o * .4)
            if r.random() < .05:
                leaf(t, at - UP * .005, o, s, .009, .0045, (.03, .035, .12), UP)


def bush(r, t):
    for stem in range(13):
        a = 2.4 * stem
        out = Vector((cos(a), sin(a), 0))
        h = r.uniform(1.0, 1.9)
        path = bend(out * r.uniform(.02, .12), out * h * r.uniform(.2, .55) + UP * h, -.05, 4)
        t.tint = (.13, .10, .07)
        t.limb('Plant', path, [.018, .014, .010, .006, .002])
        for k in range(26):
            f = r.uniform(.18, 1) * 4
            q = min(int(f), 3)
            at = path[q].lerp(path[q + 1], f - q)
            o, s, _ = around(r, 0)
            end = at + (o + UP * r.uniform(.1, 1)).normalized() * r.uniform(.15, .42)
            t.tint = (.15, .12, .07)
            t.limb('Plant', [at, end], [.003, .001])
            for m in range(15):
                spot = at.lerp(end, r.uniform(.2, 1.03))
                w, x, _ = around(r, 0)
                way = (w + UP * r.uniform(-.5, .8)).normalized()
                lit = Vector((spot.x, spot.y, (spot.z - .7) * .8)) + UP * .4
                g = r.uniform(.75, 1.3)
                leaf(t, spot, way, x, r.uniform(.045, .075), .014, (.095 * g, .165 * g, .055 * g), lit)


def reed(r, t):
    for stem in range(34):
        out, side, spot = around(r, .62)
        h = r.uniform(1.1, 1.95)
        path = bend(spot, spot + UP * h + out * h * r.uniform(.02, .12), 0, 3)
        t.tint = (.17, .19, .07)
        t.limb('Plant', path, [.0045, .004, .003, .0015])
        for k in range(5):
            f = .18 + .15 * k
            o, s, _ = around(r, 0)
            at = path[0].lerp(path[-1], f)
            blade(t, at, o, s, .32, .34, .010, (.12, .20, .055))
        if r.random() < .7:
            for k in range(20):
                o, s, _ = around(r, 0)
                leaf(t, path[-1] + UP * r.uniform(-.16, .03), (o * .35 + UP).normalized(), s, .07, .006, (.17, .10, .075), UP + o)


def deadwood(r, t):
    # A mossy stump and a log beside it.
    def rough(path, radii, sides, moss):
        for i in range(len(path) - 1):
            for k in range(sides):
                q = []
                for ring, corner in ((i, k), (i, k + 1), (i + 1, k + 1), (i + 1, k)):
                    way = (path[-1] - path[0]).normalized()
                    u = way.orthogonal().normalized()
                    v = way.cross(u)
                    a = 2 * pi * (corner % sides) / sides
                    o = u * cos(a) + v * sin(a)
                    q.append((path[ring] + o * radii[ring] * (1 + .10 * sin(5 * a + ring) + .05 * sin(9 * a)), o))
                top = sum(x[1].z for x in q) / 4
                g = r.uniform(.8, 1.2)
                t.tint = tuple(c * g for c in ((.075, .115, .025) if top > moss + r.uniform(-.2, .2) else (.115, .085, .060)))
                t.face('Plant', [x[0] for x in q], [x[1] for x in q])
    rough([Vector((0, 0, -.05)), Vector((0, 0, .06)), Vector((0, 0, .20)), Vector((0, 0, .36))], [.30, .21, .165, .155], 18, 2)
    t.tint = (.30, .22, .13)
    t.face('Plant', [Vector((cos(2 * pi * k / 18) * .155, sin(2 * pi * k / 18) * .155, .355)) for k in range(18)], [UP] * 18)
    rough([Vector((.5 + .5 * k, -.6 + .22 * k, .085 - .01 * k)) for k in range(6)], [.125, .12, .11, .10, .09, .075], 14, .45)


def stone(r, t):
    import bmesh
    b = bmesh.new()
    bmesh.ops.create_icosphere(b, subdivisions=5, radius=.5)
    cuts = [(Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-.3, 1))).normalized(), r.uniform(.30, .44)) for _ in range(9)]
    for v in b.verts:
        p = v.co.copy()
        for n, d in cuts:
            over = p.dot(n) - d
            if over > 0:
                p -= n * over * .85
        p += p.normalized() * (.05 * noise.noise(p * 3.1) + .018 * noise.noise(p * 11) + .007 * noise.noise(p * 31))
        v.co = Vector((p.x * 1.15, p.y * .9, p.z * .72 + .16))
    b.normal_update()
    t.tint = None
    for f in b.faces:
        t.face('Stone', [v.co.copy() for v in f.verts], [v.normal.copy() for v in f.verts])


for seed, (name, grow) in enumerate(dict(TallGrass=tall_grass, Lupin=lupin, Flowers=flowers, Fern=fern, Bilberry=bilberry, Bush=bush,
                                         Reed=reed, Deadwood=deadwood, Stone=stone).items()):
    r, t = random.Random(seed + 40), Tree()
    grow(r, t)
    t.export(f'SM_{name}')
    print('Plant', name, len(t.faces))
