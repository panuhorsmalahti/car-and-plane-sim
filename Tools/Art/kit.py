"""Simple solid modelling for buildings and street furniture: rounded boxes, tubes, walls with openings.

Units are centimetres, x to the right and z up, seen from outside: the outer face of a wall looks along -y here, which is +y in Unreal.
"""
import sys
from math import cos, pi, sin
from pathlib import Path
from mathutils import Matrix, Vector
sys.path.insert(0, str(Path(__file__).parent))
from trees import Tree

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
WHITE, GREY, DARK, STEEL, BLACK = (.78, .78, .74), (.42, .44, .45), (.045, .055, .062), (.50, .52, .53), (.016, .016, .018)


class Kit(Tree):
    def __init__(self):
        super().__init__()
        self.uv, self.place = [], Matrix()

    def poly(self, slot, points, normals=None, tint=None, uv=None, face=None):
        """Points anticlockwise as seen from the front; with face given they are turned round to look that way."""
        points = [Vector(p) for p in points]
        if face is not None and (points[1] - points[0]).cross(points[2] - points[0]).dot(Vector(face)) < 0:
            points = points[::-1]
        if normals is None:
            n = (points[1] - points[0]).cross(points[-1] - points[0]).normalized()
            normals = [n] * len(points)
        turn = self.place.to_3x3().normalized()
        self.tint = tint
        self.face(slot, [self.place @ p / 100 for p in points], [(turn @ Vector(n)).normalized() for n in normals])
        self.uv.append(uv or [(0, 0)] * len(points))

    def box(self, slot, centre, size, tint=WHITE, r=1.2):
        c, h = Vector(centre), Vector(size) / 2
        r = min(r, *(v * .45 for v in h))
        def corner(sx, sy, sz, axis):
            p = Vector((sx * h.x, sy * h.y, sz * h.z))
            for i, s in enumerate((sx, sy, sz)):
                if i != axis:
                    p[i] -= s * r
            return c + p
        def unit(axis, s):
            return Vector([s if i == axis else 0 for i in range(3)])
        def out(points, normals):
            # Wind it to face away from the middle.
            n = (points[1] - points[0]).cross(points[2] - points[0])
            if n.dot(sum(points, Vector()) / len(points) - c) < 0:
                points, normals = points[::-1], normals[::-1]
            self.poly(slot, points, normals, tint)
        for a in range(3):
            u, v = (a + 1) % 3, (a + 2) % 3
            for s in (-1, 1):
                ring = []
                for su, sv in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    k = [0, 0, 0]
                    k[a], k[u], k[v] = s, su, sv
                    ring.append(corner(*k, a))
                out(ring, [unit(a, s)] * 4)
            if r > .05:
                for su in (-1, 1):
                    for sv in (-1, 1):
                        def at(sa, axis):
                            k = [0, 0, 0]
                            k[a], k[u], k[v] = sa, su, sv
                            return corner(*k, axis)
                        out([at(-1, u), at(1, u), at(1, v), at(-1, v)], [unit(u, su)] * 2 + [unit(v, sv)] * 2)
        if r > .05:
            for sx in (-1, 1):
                for sy in (-1, 1):
                    for sz in (-1, 1):
                        out([corner(sx, sy, sz, a) for a in range(3)], [unit(0, sx), unit(1, sy), unit(2, sz)])

    def tube(self, slot, path, radius, tint=STEEL, sides=8, caps=True):
        path = [Vector(p) for p in path]
        radii = radius if isinstance(radius, (list, tuple)) else [radius] * len(path)
        rings = []
        u = None
        for i, p in enumerate(path):
            way = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
            u = (u - way * u.dot(way)).normalized() if u else way.orthogonal().normalized()
            v = way.cross(u)
            dirs = [u * cos(2 * pi * k / sides) + v * sin(2 * pi * k / sides) for k in range(sides)]
            rings.append(([p + d * radii[i] for d in dirs], dirs))
        for (p, n), (q, m) in zip(rings, rings[1:]):
            for k in range(sides):
                j = (k + 1) % sides
                self.poly(slot, [p[k], p[j], q[j], q[k]], [n[k], n[j], m[j], m[k]], tint)
        if caps:
            self.poly(slot, rings[0][0][::-1], None, tint)
            self.poly(slot, rings[-1][0], None, tint)

    def sheet(self, slot, a, b, c, d, tint=WHITE, uv=None):
        self.poly(slot, [a, b, c, d], None, tint, uv)

    def prism(self, slot, outline, depth, tint=WHITE):
        """An outline in x and z pushed through from y=-depth/2 to depth/2, anticlockwise as seen from outside."""
        n = len(outline)
        front, back = [Vector((x, -depth / 2, z)) for x, z in outline], [Vector((x, depth / 2, z)) for x, z in outline]
        self.poly(slot, front, None, tint, None, -Y)
        self.poly(slot, back, None, tint, None, Y)
        for i in range(n):
            j = (i + 1) % n
            e = Vector(outline[j]) - Vector(outline[i])
            self.poly(slot, [front[j], front[i], back[i], back[j]], None, tint, None, (e.y, 0, -e.x))

    def wall(self, slot, width, height, holes, deep=24, tint=None, joint=1.4):
        """A wall element with openings (x0, z0, x1, z1), edges chamfered, sides returned to its depth."""
        w = width / 2
        xs = sorted({-w + joint, w - joint, *(v for h in holes for v in (h[0], h[2]))})
        zs = sorted({joint, height - joint, *(v for h in holes for v in (h[1], h[3]) if v > 0)})
        for x0, x1 in zip(xs, xs[1:]):
            for z0, z1 in zip(zs, zs[1:]):
                mx, mz = (x0 + x1) / 2, (z0 + z1) / 2
                if not any(h[0] < mx < h[2] and h[1] < mz < h[3] for h in holes):
                    self.sheet(slot, (x0, 0, z0), (x1, 0, z0), (x1, 0, z1), (x0, 0, z1), tint)
        g = joint
        for (ax, az), (bx, bz), way in (((-w, 0), (w, 0), -Z), ((w, 0), (w, height), X), ((w, height), (-w, height), Z), ((-w, height), (-w, 0), -X)):
            def inner(x, z):
                return x - g * (1 if x > 0 else -1), z + g * (1 if z <= 0 else -1)
            (cx, cz), (dx, dz) = inner(ax, az), inner(bx, bz)
            self.poly(slot, [(cx, 0, cz), (dx, 0, dz), (bx, g, bz), (ax, g, az)], None, tint, None, way - Y)
            self.poly(slot, [(ax, g, az), (bx, g, bz), (bx, deep, bz), (ax, deep, az)], None, tint, None, way)
        for x0, z0, x1, z1 in holes:
            for (ax, az), (bx, bz), way in (((x0, z0), (x1, z0), Z), ((x1, z0), (x1, z1), -X), ((x1, z1), (x0, z1), -Z), ((x0, z1), (x0, z0), X)):
                self.poly(slot, [(ax, 0, az), (bx, 0, bz), (bx, deep, bz), (ax, deep, az)], None, tint, None, way)

    def window(self, x0, z0, x1, z1, lights=2, back=15, tint=WHITE, sill=True, bar=6.5, transom=0):
        """Frame, casements and glass in an opening. The glass carries its place in the room behind as texture coordinates (metres)."""
        w, h, cx, cz = x1 - x0, z1 - z0, (x0 + x1) / 2, (z0 + z1) / 2
        for x in (x0 + bar / 2, x1 - bar / 2):
            self.box('Paint', (x, back + 1, cz), (bar, 9, h), tint, .8)
        for z in (z0 + bar / 2, z1 - bar / 2):
            self.box('Paint', (cx, back + 1, z), (w - 2 * bar, 9, bar), tint, .8)
        for i in range(1, lights):
            self.box('Paint', (x0 + w * i / lights, back + .5, cz), (bar * 1.25, 9, h - 2 * bar), tint, .8)
        if transom:
            self.box('Paint', (cx, back + .6, z0 + transom), (w - 2 * bar, 8.6, bar), tint, .8)
        y = back + 3.5
        self.sheet('Pane', (x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1), None,
                   [(x / 100, 1 - z / 100) for x, z in ((x0, z0), (x1, z0), (x1, z1), (x0, z1))])
        if sill:
            # Folded sheet that throws the rain clear of the wall.
            a, b = x0 - 3, x1 + 3
            self.poly('Metal', [(a, -5, z0 + .5), (b, -5, z0 + .5), (b, back - 2, z0 + 3.5), (a, back - 2, z0 + 3.5)], None, GREY)
            self.poly('Metal', [(a, -5, z0 - 3), (b, -5, z0 - 3), (b, -5, z0 + .5), (a, -5, z0 + .5)], None, GREY)
            self.poly('Metal', [(a, -4.8, z0 - 3), (a, 0, z0 - 3), (b, 0, z0 - 3), (b, -4.8, z0 - 3)], None, DARK)

    def text(self, slot, words, at, height, tint=WHITE, yaw=0, proud=.4):
        """Lettering standing proud of a face that looks along -y, centred."""
        import bpy
        curve = bpy.data.curves.new('Words', 'FONT')
        curve.body, curve.size, curve.align_x, curve.align_y, curve.extrude = words, height, 'CENTER', 'CENTER', 0
        curve.resolution_u = 3
        obj = bpy.data.objects.new('Words', curve)
        bpy.context.collection.objects.link(obj)
        mesh = obj.to_mesh()
        turn = Matrix.Rotation(yaw, 3, 'Z')
        for f in mesh.polygons:
            points = [Vector(at) + turn @ Vector((mesh.vertices[i].co.x, -proud, mesh.vertices[i].co.y)) for i in f.vertices]
            self.poly(slot, points, [turn @ Vector((0, -1, 0))] * len(points), tint)
        obj.to_mesh_clear()
        bpy.data.objects.remove(obj)

    def export(self, name):
        import bpy
        from trees import OUT
        bpy.ops.wm.read_factory_settings(use_empty=True)
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.verts, [], self.faces)
        for slot in self.names:
            mesh.materials.append(bpy.data.materials.new(slot))
        mesh.polygons.foreach_set('material_index', self.slots)
        mesh.polygons.foreach_set('use_smooth', [True] * len(self.faces))
        paint, layer = mesh.color_attributes.new('Col', 'BYTE_COLOR', 'CORNER'), mesh.uv_layers.new(name='UV')
        colours, places = [], []
        for face, tint, uv in zip(self.faces, self.tints, self.uv):
            colours += [*(tint or (1, 1, 1)), 1.] * len(face)
            for p in uv:
                places += p
        paint.data.foreach_set('color', colours)
        layer.data.foreach_set('uv', places)
        mesh.normals_split_custom_set_from_vertices(self.normals)
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        folder = OUT.parent / 'Props'
        folder.mkdir(exist_ok=True)
        bpy.ops.export_scene.fbx(filepath=str(folder / f'{name}.fbx'), mesh_smooth_type='FACE', apply_scale_options='FBX_SCALE_UNITS', colors_type='LINEAR')
        print('Kit', name, len(self.faces))
