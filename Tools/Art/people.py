"""The people on foot: bodies, clothes, hair and a game skeleton, put together from MakeHuman's CC0 assets.

blender --background --factory-startup --python-exit-code 1 --python Tools/Art/people.py -- <data folder>

The data folder holds the unpacked system assets, suits01, shirts01, pants01 and shoes01 packs
(https://static.makehumancommunity.org/assets/assetpacks.html), MakeHuman's own base.obj and macrodetails targets
under mh/, and rig.game_engine.json with weights.game_engine.json from MPFB under rig/. All of it is only read as data.
Writes Intermediate/People/*.fbx, *.png and people.json for people_assets.py."""
import json
import sys
from pathlib import Path
import bpy
import numpy as np
from mathutils.bvhtree import BVHTree

here = Path(__file__).resolve().parent
data = Path(sys.argv[sys.argv.index('--')+1])
out = here.parents[1]/'Intermediate'/'People'
out.mkdir(parents=True, exist_ok=True)

# gender, age 0 young to 1 old, muscle and weight -1 to 1, height -1 to 1, race, skin, eyes, brows, hair, what is worn
PEOPLE = dict(
    Aino=dict(sex='female', age=.10, bulk=-.1, tall=.1, race='caucasian', skin='young_caucasian_female', eyes='blue', brows='eyebrow006',
              hair='ponytail01', wear=['toigo_female_double-breasted_suit', 'toigo_ankle_boots_female']),
    Eero=dict(sex='male', age=.25, bulk=.15, tall=.15, race='caucasian', skin='young_caucasian_male', eyes='grey', brows='eyebrow001',
              hair='short02', wear=['male_casualsuit05', 'shoes05']),
    Jukka=dict(sex='male', age=.55, bulk=.35, tall=.05, race='caucasian', skin='middleage_caucasian_male', eyes='bluegreen', brows='eyebrow001',
               hair='short04', wear=['toigo_male_suit_3', 'shoes03']),
    Leena=dict(sex='female', age=.55, bulk=.25, tall=.03, race='caucasian', skin='middleage_caucasian_female', eyes='green', brows='eyebrow006',
               hair='bob02', wear=['toigo_fisherman_sweater', 'toigo_wool_pants', 'toigo_ankle_boots_female']),
    Samuel=dict(sex='male', age=.15, bulk=.05, tall=-.05, race='african', skin='young_african_male', eyes='brown', brows='eyebrow001',
                hair='afro01', wear=['male_casualsuit01', 'shoes06']),
    Veikko=dict(sex='male', age=.95, bulk=.1, tall=-.12, race='caucasian', skin='old_caucasian_male', eyes='ice', brows='eyebrow001',
                hair='short01', wear=['male_casualsuit03', 'shoes01', 'fedora01']),
    Mei=dict(sex='female', age=.10, bulk=-.2, tall=.25, race='asian', skin='young_asian_female', eyes='brown', brows='eyebrow006',
             hair='long01', wear=['female_elegantsuit01', 'toigo_ballet_flats']),
)


def read_obj(path):
    points, uvs, groups, faces, corners = [], [], {}, [], []
    group = 'body'
    for line in path.read_text(errors='replace').splitlines():
        part = line.split()
        if not part:
            continue
        if part[0] == 'v':
            points.append([float(x) for x in part[1:4]])
        elif part[0] == 'vt':
            uvs.append([float(x) for x in part[1:3]])
        elif part[0] == 'g':
            group = ' '.join(part[1:])
        elif part[0] == 'f':
            refs = [c.split('/') for c in part[1:]]
            face = [int(r[0])-1 for r in refs]
            groups.setdefault(group, []).append(len(faces))
            faces.append(face)
            corners.append([int(r[1])-1 if len(r) > 1 and r[1] else 0 for r in refs])
    return np.array(points), np.array(uvs or [[0, 0]]), groups, faces, corners


BASE = read_obj(data/'mh/makehuman/data/3dobjs/base.obj')
MACRO = data/'mh/makehuman/data/targets/macrodetails'
rig = json.loads((data.parent/'rig/rig.game_engine.json').read_text())
rig = rig.get('bones', rig)
weights = json.loads((data.parent/'rig/weights.game_engine.json').read_text())['weights']
BONES = list(rig)
W = np.zeros((len(BASE[0]), len(BONES)))
for i, name in enumerate(BONES):
    for vertex, w in weights.get(name, []):
        W[vertex, i] = w


def push(points, name, amount):
    if amount <= 0:
        return
    for line in (MACRO/f'{name}.target').read_text().splitlines():
        if line and line[0] != '#':
            i, *d = line.split()
            points[int(i)] += amount*np.array([float(x) for x in d])


def body(p):
    points = BASE[0].copy()
    ages = (('young', 1-p['age']), ('old', p['age']))
    heavy = max(p['bulk'], 0)
    light = max(-p['bulk'], 0)
    for age, a in ages:
        push(points, f"{p['race']}-{p['sex']}-{age}", a)
        for weight, w in (('averageweight', 1-heavy-light), ('maxweight', heavy), ('minweight', light)):
            push(points, f"universal-{p['sex']}-{age}-averagemuscle-{weight}", a*w)
            side = 'maxheight' if p['tall'] > 0 else 'minheight'
            push(points, f"height/{p['sex']}-{age}-averagemuscle-{weight}-{side}", a*w*abs(p['tall']))
    return points


def fitted(folder, points):
    """A piece of clothing laid on this body: its points, weights, the body it hides, and its picture files."""
    clo = next(folder.glob('*.mhclo'))
    scale, refs, hidden, mode, mesh, look = np.ones(3), [], set(), None, None, None
    for line in clo.read_text(errors='replace').splitlines():
        part = line.split()
        if not part or part[0].startswith('#'):
            continue
        key = part[0]
        if key in ('x_scale', 'y_scale', 'z_scale'):
            axis = 'xyz'.index(key[0])
            scale[axis] = abs(points[int(part[1]), axis]-points[int(part[2]), axis])/float(part[3])
        elif key == 'obj_file':
            mesh = folder/part[1]
        elif key == 'material':
            look = folder/part[1]
        elif key == 'verts':
            mode = 'verts'
        elif key == 'delete_verts':
            mode = 'delete'
        elif mode == 'verts' and (key[0].isdigit()):
            refs.append(part)
        elif mode == 'delete' and key[0].isdigit():
            i = 0
            while i < len(part):
                if i+2 < len(part) and part[i+1] == '-':
                    hidden.update(range(int(part[i]), int(part[i+2])+1))
                    i += 3
                else:
                    hidden.add(int(part[i]))
                    i += 1
        elif key == 'weights':
            mode = None
    place, share = [], []
    for r in refs:
        if len(r) == 1:
            place.append(points[int(r[0])])
            share.append(W[int(r[0])])
        else:
            a, b, c = (int(x) for x in r[:3])
            u, v, w = (float(x) for x in r[3:6])
            shift = np.array([float(x) for x in r[6:9]]) if len(r) >= 9 else np.zeros(3)
            place.append(points[a]*u+points[b]*v+points[c]*w+shift*scale)
            share.append(W[a]*u+W[b]*v+W[c]*w)
    return np.array(place), np.array(share), hidden, read_obj(mesh), look


def pictures(look):
    found = {}
    for line in look.read_text(errors='replace').splitlines():
        part = line.split(None, 1)
        if len(part) == 2 and part[0] in ('diffuseTexture', 'normalmapTexture', 'bumpTexture'):
            path = look.parent/part[1].strip()
            if path.exists():
                if part[0] == 'diffuseTexture':
                    found['D'] = path
                elif 'norm' in path.name.lower():
                    found['N'] = path
    return found


def shrink(path, name, size):
    target = out/f'{name}.png'
    if not target.exists():
        image = bpy.data.images.load(str(path))
        if max(image.size) > size:
            image.scale(max(1, image.size[0]*size//max(image.size)), max(1, image.size[1]*size//max(image.size)))
        image.filepath_raw, image.file_format = str(target), 'PNG'
        image.save()
        bpy.data.images.remove(image)
    return target.stem


book = {}
for name, p in PEOPLE.items():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    unit = bpy.context.scene.unit_settings
    unit.system, unit.scale_length = 'METRIC', .01
    points = body(p)
    floor = points[[v for f in BASE[2]['body'] for v in BASE[3][f]], 1].min()
    pieces = [(points, W, BASE[1], [BASE[3][f] for f in BASE[2]['body']], [BASE[4][f] for f in BASE[2]['body']], 'Skin',
               {'D': next((data/'skins'/p['skin']).glob('*_diffuse*.png'))})]
    hidden = set()
    worn = [('eyes/low-poly', 'Eyes'), ('eyebrows/'+p['brows'], 'Brows'), ('eyelashes/eyelashes01', 'Lashes'), ('hair/'+p['hair'], 'Hair')] + \
        [('clothes/'+w, f'Wear{i}') for i, w in enumerate(p['wear'])]
    for folder, slot in worn:
        place, share, gone, (_, uvs, _, faces, corners), look = fitted(data/folder, points)
        if slot.startswith('Wear'):
            hidden |= gone
        kinds = {'D': data/'eyes/materials'/f"{p['eyes']}_eye.png"} if slot == 'Eyes' else pictures(look)
        pieces.append((place, share, uvs, faces, corners, slot, kinds))
    # No hair under a hat.
    hat = next((q for q in pieces if 'fedora' in str(q[6].get('D'))), None)
    if hat:
        brim = hat[0][:, 1].min()+.28
        i = next(k for k, q in enumerate(pieces) if q[5] == 'Hair')
        q = pieces[i]
        stay = [k for k, f in enumerate(q[3]) if min(q[0][v][1] for v in f) < brim]
        pieces[i] = q[:3]+([q[3][k] for k in stay], [q[4][k] for k in stay])+q[5:]
    # Whatever else lies close under a piece of clothing is hidden too, and a sweater hangs clear of the trousers.
    for i, piece in enumerate(pieces):
        if not piece[5].startswith('Wear') or 'sweater' not in str(piece[6]['D']) and 'knit' not in str(piece[6]['D']):
            continue
        cloth = bpy.data.meshes.new('cloth')
        cloth.from_pydata(piece[0].tolist(), [], piece[3])
        cloth.update()
        out_ = np.array([v.normal[:] for v in cloth.vertices])
        pieces[i] = (piece[0]+out_*.13,)+piece[1:]
        tree = BVHTree.FromPolygons((piece[0]+out_*.13).tolist(), piece[3])
        skin = bpy.data.meshes.new('skin')
        skin.from_pydata(points.tolist(), [], pieces[0][3])
        skin.update()
        for v in {v for f in pieces[0][3] for v in f}:
            at, n = skin.vertices[v].co, skin.vertices[v].normal
            if tree.ray_cast(at-n*.12, n, .75)[0] is not None:
                hidden.add(v)
    # Whole faces of skin that the clothes cover.
    first = pieces[0]
    keep = [i for i, f in enumerate(first[3]) if not all(v in hidden for v in f)]
    pieces[0] = first[:3]+([first[3][i] for i in keep], [first[4][i] for i in keep])+first[5:]

    to = lambda q: np.stack([q[:, 2], q[:, 0], q[:, 1]-floor], 1)*10     # forwards, left, up, in centimetres
    bones = {}
    cube = lambda n: to(points[sorted({v for f in BASE[2][n] for v in BASE[3][f]})]).mean(0)
    for b, info in rig.items():
        ends = []
        for end in ('head', 'tail'):
            e = info[end]
            ends.append(cube(e['cube_name']) if e['strategy'] == 'CUBE' else to(points[e['vertex_indices']]).mean(0))
        bones[b] = ends
    bones['Root'] = [np.zeros(3), np.array([0, 0, 10.])]
    armature = bpy.data.armatures.new('Armature')
    skeleton = bpy.data.objects.new('Armature', armature)
    bpy.context.collection.objects.link(skeleton)
    bpy.context.view_layer.objects.active = skeleton
    bpy.ops.object.mode_set(mode='EDIT')
    for b, (head, tail) in bones.items():
        e = armature.edit_bones.new(b)
        # All bones rest along the same axis; the pose is worked out from where the joints are.
        e.head, e.tail = head, head+np.array([0, 0, max(1., float(np.linalg.norm(tail-head)))])
        e.roll = 0
    for b, info in rig.items():
        if info.get('parent'):
            armature.edit_bones[b].parent = armature.edit_bones[info['parent']]
    bpy.ops.object.mode_set(mode='OBJECT')

    spots, faces, corners, slots, shares = [], [], [], [], []
    count = 0
    looks = []
    for place, share, uvs, fs, cs, slot, kinds in pieces:
        used = sorted({v for f in fs for v in f})
        where = {v: count+i for i, v in enumerate(used)}
        spots.append(to(place[used]))
        shares.append(share[used])
        for f, c in zip(fs, cs):
            faces.append([where[v] for v in f])
            corners.append([uvs[i] for i in c])
            slots.append(len(looks))
        count += len(used)
        size = 512 if 'fedora' in str(kinds.get('D')) else 2048 if slot in ('Skin',) or slot.startswith('Wear') and 'shoe' not in str(kinds.get('D')) else 1024
        looks.append((slot, {k: shrink(v, f'T_{v.stem}'.replace('-', '_').replace(' ', '_'), size if k == 'D' else 1024) for k, v in kinds.items()}))
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(np.concatenate(spots).tolist(), [], faces)
    layer = mesh.uv_layers.new(name='UV')
    flat = np.array([uv for c in corners for uv in c], dtype=np.float32)
    layer.data.foreach_set('uv', flat.ravel())
    for slot, _ in looks:
        mesh.materials.append(bpy.data.materials.new(f'{name}_{slot}'))
    mesh.polygons.foreach_set('material_index', slots)
    mesh.polygons.foreach_set('use_smooth', [True]*len(faces))
    mesh.update()
    person = bpy.data.objects.new(f'SK_{name}', mesh)
    bpy.context.collection.objects.link(person)
    share = np.concatenate(shares)
    for i, b in enumerate(BONES):
        group = person.vertex_groups.new(name=b)
        for v in np.nonzero(share[:, i] > .004)[0]:
            group.add([int(v)], float(share[v, i]), 'REPLACE')
    person.parent = skeleton
    person.modifiers.new('Armature', 'ARMATURE').object = skeleton
    bpy.ops.export_scene.fbx(filepath=str(out/f'SK_{name}.fbx'), object_types={'ARMATURE', 'MESH'}, add_leaf_bones=False, bake_anim=False,
                             mesh_smooth_type='FACE', use_tspace=False, armature_nodetype='NULL')
    triangles = sum(len(f)-2 for f in faces)
    book[name] = dict(looks=looks, tall=round(float(np.concatenate(spots)[:, 2].max()), 1), triangles=triangles)
    print('PERSON', name, book[name]['tall'], 'cm', triangles, 'triangles')
    if '--look' in sys.argv:
        bpy.ops.wm.save_as_mainfile(filepath=str(out/f'{name}.blend'))

def umbrella():
    """Eight panels sagging between their ribs, a shaft and a crook. The grip is at the origin."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    unit = bpy.context.scene.unit_settings
    unit.system, unit.scale_length = 'METRIC', .01
    spots, faces, kinds = [], [], []
    top, radius, rings, sides = 74., 53., 7, 48
    for r in range(rings+1):
        for s in range(sides):
            turn = 2*np.pi*s/sides
            sag = abs(np.sin(turn*4))
            t = r/rings
            reach = radius*np.sin(t*1.18)/np.sin(1.18)*(1-.055*sag*t*t)
            spots.append((reach*np.cos(turn), reach*np.sin(turn), top-26*(1-np.cos(t*1.18))/(1-np.cos(1.18))-1.6*sag*t))
    for r in range(rings):
        for s in range(sides):
            a, b = r*sides+s, r*sides+(s+1) % sides
            faces.append((a, a+sides, b+sides, b))
            kinds.append(0)
    def rod(line, thick):
        for (p, q) in zip(line, line[1:]):
            p, q = np.array(p, float), np.array(q, float)
            d = (q-p)/np.linalg.norm(q-p)
            x = np.cross(d, (0, 1, .1) if abs(d[1]) < .9 else (1, 0, 0))
            x /= np.linalg.norm(x)
            y = np.cross(d, x)
            first = len(spots)
            for end in (p, q):
                for k in range(8):
                    spots.append(tuple(end+thick*(x*np.cos(k*np.pi/4)+y*np.sin(k*np.pi/4))))
            for k in range(8):
                faces.append((first+k, first+(k+1) % 8, first+8+(k+1) % 8, first+8+k))
                kinds.append(1)
    rod([(0, 0, -8), (0, 0, top+4)], .55)
    rod([(0, 0, -8)]+[(3-3*np.cos(a), 0, -8-3*np.sin(a)) for a in np.linspace(.3, 3.0, 8)], 1.05)
    rod([(0, 0, 6), (0, 0, -8)], 1.2)
    for s in range(8):
        turn = 2*np.pi*s/8
        rib = [(radius*np.sin(t*1.18)/np.sin(1.18)*.985*np.cos(turn), radius*np.sin(t*1.18)/np.sin(1.18)*.985*np.sin(turn),
                top-.6-26*(1-np.cos(t*1.18))/(1-np.cos(1.18))) for t in np.linspace(.03, 1, 7)]
        rod(rib, .17)
        rod([(0, 0, top-24), rib[3]], .15)
    mesh = bpy.data.meshes.new('Umbrella')
    mesh.from_pydata([tuple(map(float, p)) for p in spots], [], faces)
    mesh.uv_layers.new(name='UV')
    for slot in ('Canopy', 'Shaft'):
        mesh.materials.append(bpy.data.materials.new('Umbrella_'+slot))
    mesh.polygons.foreach_set('material_index', kinds)
    mesh.polygons.foreach_set('use_smooth', [True]*len(faces))
    mesh.update()
    bpy.context.collection.objects.link(bpy.data.objects.new('SM_Umbrella', mesh))
    bpy.ops.export_scene.fbx(filepath=str(out/'SM_Umbrella.fbx'), object_types={'MESH'}, bake_anim=False, mesh_smooth_type='FACE')


umbrella()
(out/'people.json').write_text(json.dumps(book, indent=1))
