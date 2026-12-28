"""Light copy of the Skyline for cars seen from outside. Run in Blender after skyline.py.

Every surface of Skyline.vmesh is collapsed to a budget. Normals and texture coordinates
are then read back from the full model, so highlights keep running smoothly over the paint."""
import os, struct, zlib
import bpy, bmesh
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Content', 'Vehicles')
# Triangles kept, by layer and finish. Anything else keeps about a tenth.
BUDGET = {('Coachwork', 'r34:paint'): 26000, ('Coachwork', 'r34:seal'): 6000, ('Coachwork', 'r34:mesh'): 4000,
    ('Coachwork', 'r34:chrome'): 3500, ('Coachwork', 'lamp:tailL'): 1500, ('Coachwork', 'lamp:tailR'): 1500, ('Coachwork', 'r34:window'): 2500,
    ('Coachwork', 'r34:rear'): 2200, ('Coachwork', 'r34:lip'): 2000,
    ('Body', 'black'): 6000, ('Body', 'trim:r34vinyl'): 3000, ('Body', 'tex:R34_CLOTH'): 2500,
    ('Wheel', 'pbr:WHEEL_TREAD'): 1600, ('Wheel', 'pbr:WHEEL_SIDE'): 2200, ('Wheel', 'wheel_alloy'): 2600}


def collapse(P, I, budget):
    mesh = bpy.data.meshes.new('part')
    mesh.from_pydata(P.tolist(), [], I.tolist())
    b = bmesh.new()
    b.from_mesh(mesh)
    bmesh.ops.remove_doubles(b, verts=b.verts, dist=.002)
    b.to_mesh(mesh)
    b.free()
    thing = bpy.data.objects.new('part', mesh)
    bpy.context.collection.objects.link(thing)
    shrink = thing.modifiers.new('shrink', 'DECIMATE')
    shrink.ratio = budget/len(I)
    shrink.use_collapse_triangulate = True
    done = thing.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    done.calc_loop_triangles()
    p = np.array([v.co[:] for v in done.vertices], float).reshape(-1, 3)
    t = np.array([f.vertices[:] for f in done.loop_triangles], int).reshape(-1, 3)
    bpy.data.objects.remove(thing)
    return p, t


def restore(V, I, p, t):
    """Corner normals and UVs from the nearest original triangle that faces the same way."""
    P = V[:, :3]
    tree = BVHTree.FromPolygons(P.tolist(), I.tolist())
    c = p[t]
    face = np.cross(c[:, 1]-c[:, 0], c[:, 2]-c[:, 0])
    size = np.linalg.norm(face, axis=1)
    keep = size > 1e-7
    c, face = c[keep], face[keep]/size[keep, None]
    # The engine winds triangles the other way round from their outward normals.
    own = np.cross(P[I[:, 1]]-P[I[:, 0]], P[I[:, 2]]-P[I[:, 0]])
    own /= np.maximum(np.linalg.norm(own, axis=1), 1e-12)[:, None]
    middle = c.mean(1)
    out = np.empty((len(c), 3, 8))
    for k in range(len(c)):
        for j in range(3):
            q = c[k, j]*.85+middle[k]*.15
            _, _, f, _ = tree.find_nearest(Vector(q))
            if own[f]@face[k] < .3:
                near = [h for h in tree.find_nearest_range(Vector(q), .8) if own[h[2]]@face[k] > .3]
                if near: f = min(near, key=lambda h: h[3])[2]
            a, b, d = P[I[f]]
            m = np.stack([b-a, d-a], 1)
            u = np.clip(np.linalg.lstsq(m, c[k, j]-a, rcond=None)[0], -.2, 1.2)
            w = np.array([1-u.sum(), *u])
            n = w@V[I[f], 3:6]
            out[k, j, :3] = c[k, j]
            out[k, j, 3:6] = n/max(np.linalg.norm(n), 1e-9)
            out[k, j, 6:] = w@V[I[f], 6:8]
    flat, index = np.unique(out.reshape(-1, 8).round(4), axis=0, return_inverse=True)
    return flat, index.reshape(-1, 3)


data = zlib.decompress(open(os.path.join(HERE, 'Skyline.vmesh'), 'rb').read()[4:])
version, count = struct.unpack_from('<2i', data)
assert version == 2
at, out, before, after = 8, [struct.pack('<2i', version, count)], 0, 0
for _ in range(count):
    head = data[at:at+76]
    nv, ni = struct.unpack_from('<2i', data, at+76)
    layer, finish = (head[a:a+24].split(b'\0')[0].decode() for a in (0, 24))
    at += 84
    V = np.frombuffer(data, '<f4', nv*8, at).reshape(-1, 8).astype(float)
    at += nv*32
    I = np.frombuffer(data, '<i4', ni, at).reshape(-1, 3)
    at += ni*4
    budget = BUDGET.get((layer, finish), max(300, len(I)//10))
    before += len(I)*(4 if layer == 'Wheel' else 1)
    # Double the budget until the part keeps its outline.
    while len(I) > budget*1.2:
        p, t = collapse(V[:, :3], I, budget)
        if len(t) and max(np.abs(p.min(0)-V[:, :3].min(0)).max(), np.abs(p.max(0)-V[:, :3].max(0)).max()) < 1:
            V, I = restore(V, I, p, t)
            break
        budget *= 2
    after += len(I)*(4 if layer == 'Wheel' else 1)
    out += [head, struct.pack('<2i', len(V), I.size), V.astype('<f4').tobytes(), I.astype('<i4').tobytes()]
raw = b''.join(out)
packed = struct.pack('<i', len(raw))+zlib.compress(raw, 9)
open(os.path.join(HERE, 'SkylineRival.vmesh'), 'wb').write(packed)
print('Rival: %d of %d triangles, %.1f MB' % (after, before, len(packed)/1e6))
