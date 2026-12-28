"""Finnish spruce, pine and birch, one metre tall, grown branch by branch down to the needles and leaves (Nanite meshes)."""
import bpy
import random
from math import cos, pi, sin
from pathlib import Path
from mathutils import Vector

OUT = Path(__file__).parent / 'Trees'
OUT.mkdir(exist_ok=True)


class Tree:
    def __init__(self):
        self.verts, self.normals, self.faces, self.slots, self.names, self.tints = [], [], [], [], [], []
        self.tint = None        # colour of the faces that follow, for plants that use one material

    def face(self, slot, points, normals):
        if slot not in self.names:
            self.names.append(slot)
        start = len(self.verts)
        self.verts += points
        self.normals += [n.normalized() for n in normals]
        self.faces.append(list(range(start, len(self.verts))))
        self.slots.append(self.names.index(slot))
        self.tints.append(self.tint)

    def trunk(self, slot, radius, top, sides):
        rings = [(0, radius), (top * .5, radius * .7), (top, radius * .18)]
        for (z0, r0), (z1, r1) in zip(rings, rings[1:]):
            for i in range(sides):
                a, b = 2 * pi * i / sides, 2 * pi * (i + 1) / sides
                p = [Vector((r0 * cos(a), r0 * sin(a), z0)), Vector((r0 * cos(b), r0 * sin(b), z0)),
                     Vector((r1 * cos(b), r1 * sin(b), z1)), Vector((r1 * cos(a), r1 * sin(a), z1))]
                self.face(slot, p, [Vector((v.x, v.y, 0)) for v in p])

    def limb(self, slot, path, radii, sides=3):
        """A tapering tube along a bent path."""
        rings = []
        for i, p in enumerate(path):
            way = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
            u = way.orthogonal().normalized()
            v = way.cross(u)
            rings.append([(p + (u * cos(2 * pi * k / sides) + v * sin(2 * pi * k / sides)) * radii[i],
                           u * cos(2 * pi * k / sides) + v * sin(2 * pi * k / sides)) for k in range(sides)])
        for a, b in zip(rings, rings[1:]):
            for k in range(sides):
                m = (k + 1) % sides
                q = [a[k], a[m], b[m], b[k]]
                self.face(slot, [x[0] for x in q], [x[1] for x in q])

    def export(self, name):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.verts, [], self.faces)
        for slot in self.names:
            mesh.materials.append(bpy.data.materials.new(slot))
        mesh.polygons.foreach_set('material_index', self.slots)
        mesh.polygons.foreach_set('use_smooth', [True] * len(self.faces))
        mesh.normals_split_custom_set_from_vertices(self.normals)
        if any(self.tints):
            paint = mesh.color_attributes.new('Col', 'BYTE_COLOR', 'CORNER')
            colours = []
            for face, tint in zip(self.faces, self.tints):
                colours += [*(tint or (1, 1, 1)), 1.] * len(face)
            paint.data.foreach_set('color', colours)
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        bpy.ops.export_scene.fbx(filepath=str(OUT / f'{name}.fbx'), mesh_smooth_type='FACE',
                                 apply_scale_options='FBX_SCALE_UNITS', colors_type='LINEAR')


def bend(root, tip, sag, steps):
    """Points from root to tip, hanging through by sag in the middle."""
    return [root.lerp(tip, i / steps) + Vector((0, 0, -sag * 4 * (i / steps) * (1 - i / steps))) for i in range(steps + 1)]


def spruce(seed=1):
    r, t = random.Random(seed), Tree()
    t.limb('Bark', [Vector((0, 0, z)) for z in (-.004, .02, .3, .65, .985)], [.024, .018, .0135, .0075, .0008], 9)
    z = .045
    while z < .975:
        u = z
        reach = (.215 * (1 - u) ** .82 + .012) * (.55 + .45 * min(1, u / .16))
        count = max(4, round(8 - 3 * u))
        turn = r.uniform(0, 6.3)
        for i in range(count):
            a = turn + 2 * pi * (i + r.uniform(-.3, .3)) / count
            out, side = Vector((cos(a), sin(a), 0)), Vector((-sin(a), cos(a), 0))
            length = reach * r.uniform(.7, 1.12)
            # Old boughs hang and turn up at the end, young ones reach for the sky.
            fall = length * (.62 - 1.05 * u) * r.uniform(.8, 1.2)
            root = Vector((0, 0, z + r.uniform(-.006, .006)))
            steps = 5
            path = [root + out * length * f + Vector((0, 0, -fall * (f - .35 * f ** 3))) for f in (k / steps for k in range(steps + 1))]
            t.limb('Bark', path, [.0032 * (1 - .8 * k / steps) * (.5 + length * 3) for k in range(steps + 1)])
            sprays = max(3, round(length / .0125))
            for k in range(sprays):
                f = (k + .8) / sprays
                q = min(int(f * steps), steps - 1)
                at = path[q].lerp(path[q + 1], f * steps - q)
                for s in (-1, 1):
                    span = (.020 + .052 * (1 - f) * min(1, length / .12) + .008) * r.uniform(.75, 1.2)
                    way = (side * s * r.uniform(.8, 1.) + out * r.uniform(.45, .95) + Vector((0, 0, -r.uniform(.15, .62) * (1 - u * .7)))).normalized()
                    spray(t, r, at, way, span, out * .8 + Vector((0, 0, .75)) + side * s * .3)
            spray(t, r, path[-1], (path[-1] - path[-2]).normalized(), .030, out + Vector((0, 0, .5)))
        z += (.030 * (1 - u) + .0145) * r.uniform(.85, 1.15)
    for i in range(5):
        a = 2 * pi * i / 5
        spray(t, r, Vector((0, 0, .965)), Vector((cos(a) * .35, sin(a) * .35, 1)).normalized(), .03, Vector((cos(a), sin(a), .5)))
    return t


def spray(t, r, root, way, span, normal):
    """A twig in needles: a flat brush with a ragged edge."""
    flat = way.cross(Vector((r.uniform(-.35, .35), r.uniform(-.35, .35), 1))).normalized()
    half = .0050 + span * .085
    pairs = 7
    for k in range(pairs):
        a, b = root + way * span * (k / pairs), root + way * span * ((k + 1.7) / pairs)
        wide = half * (1.12 - .13 * k) * r.uniform(.8, 1.2)
        for s in (-1, 1):
            t.face('Needles', [a, a.lerp(b, .72) + flat * s * wide + Vector((0, 0, -.12 * wide)), b], [normal + flat * s * .25] * 3)


def tuft(t, r, at, way, size, count, normal):
    """The needles at the end of a pine twig, all around it."""
    u = way.orthogonal().normalized()
    v = way.cross(u)
    for k in range(count):
        a = 2.4 * k + r.random()
        lean = .35 + 1.0 * ((k + .5) / count) ** .7
        out = (way * cos(lean) + (u * cos(a) + v * sin(a)) * sin(lean)).normalized()
        edge = out.cross(way + Vector((.1, .2, .3))).normalized() * size * .115
        start = at - way * size * .5 * (k / count)
        t.face('Needles', [start - edge, start + out * size * r.uniform(.8, 1.15), start + edge], [normal + out * .55] * 3)


def pine(seed=2):
    r, t = random.Random(seed), Tree()
    lean = [Vector((.012 * sin(z * 5), .010 * sin(z * 7 + 1), z)) for z in (-.004, .02, .25, .5, .72, .9, .975)]
    t.limb('Bark', lean, [.022, .0165, .014, .011, .0075, .0035, .001], 9)

    def trunk(z):
        return Vector((.012 * sin(z * 5), .010 * sin(z * 7 + 1), z))
    # A few dead stubs under the crown.
    for _ in range(7):
        z, a = r.uniform(.28, .5), r.uniform(0, 6.3)
        t.limb('Bark', bend(trunk(z), trunk(z) + Vector((cos(a), sin(a), r.uniform(-.2, .2))) * r.uniform(.02, .06), .003, 2), [.0022, .0015, .0004])
    for i in range(46):
        u = (i + r.random()) / 46
        z = .50 + .46 * u
        a = i * 2.4 + r.uniform(-.4, .4)
        out = Vector((cos(a), sin(a), 0))
        length = (.17 * sin(pi * min(1, .28 + .80 * u)) + .025) * r.uniform(.65, 1.2)
        root = trunk(z)
        tip = root + out * length + Vector((0, 0, length * (.05 + .75 * u) * r.uniform(.5, 1.3)))
        path = bend(root, tip, length * .10, 4)
        t.limb('Bark', path, [.0050 * (1 - .75 * k / 4) * (.4 + length * 4) for k in range(5)])
        centre = root + out * length * .55 - Vector((0, 0, .06))
        twigs = max(5, round(length / .0085))
        for k in range(twigs):
            f = .30 + .70 * (k + .5) / twigs
            q = min(int(f * 4), 3)
            at = path[q].lerp(path[q + 1], f * 4 - q)
            way = (out * r.uniform(.2, .9) + Vector((-out.y, out.x, 0)) * r.uniform(-1.1, 1.1) + Vector((0, 0, r.uniform(.15, .9)))).normalized()
            end = at + way * r.uniform(.018, .048)
            t.limb('Bark', [at, end], [.0011, .0005])
            for g in (1, .62, .3):
                spot = at.lerp(end, g)
                lit = (spot - centre).normalized() + Vector((0, 0, .5))
                tuft(t, r, spot, (way + Vector((0, 0, .35)) + Vector((r.uniform(-.4, .4), r.uniform(-.4, .4), 0))).normalized(), .0165 * r.uniform(.85, 1.2), 11, lit)
    return t


def birch(seed=3):
    r, t = random.Random(seed), Tree()

    def trunk(z):
        return Vector((.018 * sin(z * 3.1), .014 * sin(z * 4.3 + .6) - .008, z))
    t.limb('BirchBark', [trunk(z) for z in (0, .02, .2, .4, .6, .8, .95)], [.020, .0155, .0135, .011, .0075, .0042, .001], 9)
    for i in range(38):
        u = (i + r.random()) / 38
        z = .24 + .68 * u
        a = i * 2.4 + r.uniform(-.5, .5)
        out = Vector((cos(a), sin(a), 0))
        length = (.175 * sin(pi * (.22 + .70 * u)) + .02) * r.uniform(.7, 1.2)
        root = trunk(z)
        tip = root + out * length * .82 + Vector((0, 0, length * r.uniform(.45, .85)))
        path = bend(root, tip, length * .08, 4)
        t.limb('BirchBark', path, [.0046 * (1 - .8 * k / 4) * (.4 + length * 3.5) for k in range(5)])
        twigs = max(4, round(length / .0095))
        for k in range(twigs):
            f = .22 + .78 * (k + .6) / twigs
            q = min(int(f * 4), 3)
            at = path[q].lerp(path[q + 1], f * 4 - q)
            swing = Vector((r.uniform(-1, 1), r.uniform(-1, 1), 0)) * .5 + out * .5
            # Twigs of a silver birch rise a little, then hang.
            span = r.uniform(.035, .085) * (.6 + .8 * f)
            end = at + swing * span + Vector((0, 0, -span * r.uniform(.15, .95)))
            hang = bend(at, end, -span * .16, 3)
            t.limb('BirchBark', hang, [.0010, .0008, .0006, .0003])
            for m in range(round(span / .0036)):
                g = r.uniform(.12, 1) * 3
                n = min(int(g), 2)
                spot = hang[n].lerp(hang[n + 1], g - n) + Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, .6))) * .008
                b = Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1.3, .1))).normalized()
                c = b.orthogonal().normalized()
                size = .0062 * r.uniform(.75, 1.25)
                lit = Vector((spot.x, spot.y, (spot.z - .55) * .7)).normalized() + Vector((0, 0, .35))
                p = [spot - b * size, spot + c * size * .72 - b * size * .2, spot + b * size, spot - c * size * .72 - b * size * .2]
                t.face('Leaves', p, [lit + b * .15] * 4)
    return t


if __name__ == '__main__':
    for name, tree in (('Spruce', spruce()), ('Pine', pine()), ('Birch', birch())):
        tree.export(f'SM_{name}')
        print(name, len(tree.faces))
