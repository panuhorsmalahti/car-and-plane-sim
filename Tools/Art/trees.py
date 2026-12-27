"""Finnish spruce, pine and birch, one metre tall, dense enough to hold up beside the road (Nanite meshes)."""
import bpy
import random
from math import cos, pi, sin
from pathlib import Path
from mathutils import Vector

OUT = Path(__file__).parent / 'Trees'
OUT.mkdir(exist_ok=True)


class Tree:
    def __init__(self):
        self.verts, self.normals, self.faces, self.slots, self.names = [], [], [], [], []

    def face(self, slot, points, normals):
        if slot not in self.names:
            self.names.append(slot)
        start = len(self.verts)
        self.verts += points
        self.normals += [n.normalized() for n in normals]
        self.faces.append(list(range(start, len(self.verts))))
        self.slots.append(self.names.index(slot))

    def trunk(self, slot, radius, top, sides):
        rings = [(0, radius), (top * .5, radius * .7), (top, radius * .18)]
        for (z0, r0), (z1, r1) in zip(rings, rings[1:]):
            for i in range(sides):
                a, b = 2 * pi * i / sides, 2 * pi * (i + 1) / sides
                p = [Vector((r0 * cos(a), r0 * sin(a), z0)), Vector((r0 * cos(b), r0 * sin(b), z0)),
                     Vector((r1 * cos(b), r1 * sin(b), z1)), Vector((r1 * cos(a), r1 * sin(a), z1))]
                self.face(slot, p, [Vector((v.x, v.y, 0)) for v in p])

    def leaf(self, slot, centre, size, crown, r):
        """A pointed card lit as part of the crown around `crown`, not as a flat sheet."""
        a = Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, 1))).normalized()
        b = a.orthogonal().normalized()
        p = [centre + a * size, centre + b * size * .55, centre - a * size, centre - b * size * .55]
        self.face(slot, p, [(v - crown) + Vector((0, 0, .06)) for v in p])

    def export(self, name):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.verts, [], self.faces)
        for slot in self.names:
            mesh.materials.append(bpy.data.materials.new(slot))
        mesh.polygons.foreach_set('material_index', self.slots)
        mesh.polygons.foreach_set('use_smooth', [True] * len(self.faces))
        mesh.normals_split_custom_set_from_vertices(self.normals)
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        bpy.ops.export_scene.fbx(filepath=str(OUT / f'{name}.fbx'), mesh_smooth_type='FACE',
                                 apply_scale_options='FBX_SCALE_UNITS')


def spruce(tiers, blades, seed=1):
    r, t = random.Random(seed), Tree()
    t.trunk('Bark', .024, .93, 10)
    for k in range(tiers):
        u = k / (tiers - 1)
        z = .15 + .76 * u
        reach = .225 * (1 - u) ** .8 + .035
        for i in range(blades):
            a = 2 * pi * (i + r.random() * .6) / blades + k * 2.4
            out = Vector((cos(a), sin(a), 0))
            side = Vector((-sin(a), cos(a), 0))
            length = reach * r.uniform(.72, 1.18)
            half = length * pi / blades * 1.25
            root = Vector((0, 0, z + length * .46))
            tip = out * length + Vector((0, 0, z - length * .2 + r.uniform(-.015, .015)))
            mid = out * length * .55 + Vector((0, 0, z + length * .09))
            normal = [out * .5 + Vector((0, 0, .8)), out - side * .4 + Vector((0, 0, .45)),
                      out + Vector((0, 0, .25)), out + side * .4 + Vector((0, 0, .45))]
            t.face('Needles', [root, mid - side * half, tip, mid + side * half], normal)
    for i in range(5):
        a = 2 * pi * i / 5
        out = Vector((cos(a), sin(a), 0))
        t.face('Needles', [Vector((0, 0, 1.0)), out * .035 + Vector((0, 0, .875)), Vector((0, 0, .89))],
               [out + Vector((0, 0, .5))] * 3)
    return t


def pine(cards, size, seed=2):
    r, t = random.Random(seed), Tree()
    t.trunk('Bark', .022, .86, 10)
    clumps = [((0, 0, .90), .11), ((.09, .02, .80), .10), ((-.08, -.05, .76), .11), ((.01, .10, .71), .09),
              ((-.04, .08, .84), .09), ((.06, -.09, .68), .085), ((-.10, .04, .62), .065)]
    for where, radius in clumps:
        centre = Vector(where)
        for _ in range(cards):
            while True:
                p = Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, 1)))
                if p.length <= 1:
                    break
            t.leaf('Needles', centre + Vector((p.x, p.y, p.z * .55)) * radius, size * r.uniform(.7, 1.3),
                   centre - Vector((0, 0, .02)), r)
    return t


def birch(cards, size, seed=3):
    r, t = random.Random(seed), Tree()
    t.trunk('BirchBark', .022, .9, 10)
    crown = Vector((0, 0, .64))
    lobes = [Vector((r.uniform(-.13, .13), r.uniform(-.13, .13), r.uniform(.38, .9))) for _ in range(15)]
    lobes.append(Vector((0, 0, .91)))
    for i in range(cards):
        lobe = lobes[i % len(lobes)]
        while True:
            p = Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, 1)))
            if p.length <= 1:
                break
        t.leaf('Leaves', lobe + p * .09, size * r.uniform(.7, 1.3), crown, r)
    return t


for name, tree in () if __name__ != '__main__' else (('Spruce', spruce(30, 22)), ('Pine', pine(420, .017)), ('Birch', birch(4200, .0115))):
    tree.export(f'SM_{name}')
    print(name, len(tree.faces))
