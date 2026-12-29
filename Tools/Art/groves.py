"""Groves of sixteen trees: where each tree stands, for the game to plant near the eye (GrovePatterns.h), and the same grove in one light mesh for the distance."""
import random
import sys
from math import cos, pi, sin
from pathlib import Path
from mathutils import Matrix, Vector
sys.path.insert(0, str(Path(__file__).parent))
import trees

HEADER = Path(__file__).parents[2] / 'Source' / 'SimulationGame' / 'GrovePatterns.h'
KINDS = ('Pine', 'Spruce', 'Birch')         # as in Woods.h
COUNT, VARIANTS, RADIUS, APART, FACES, SPARSE = 16, 2, 34., 4.2, 420, 5
# Linear colours of the crowns (photo_materials.py) and trunks, four times as bright so that eight bits hold them.
CROWN = ((.050, .105, .040), (.050, .105, .040), (.095, .175, .038))
TRUNK = ((.16, .085, .045), (.075, .06, .05), (.38, .37, .34))


def thin(tree, r):
    """A few of the needles, each as much larger as there are fewer: the same cover in the same places."""
    crown = [f for f, s in zip(tree.faces, tree.slots) if tree.names[s] in ('Needles', 'Leaves')]
    kept = r.sample(crown, FACES)
    grow = (len(crown) / FACES) ** .5
    out = []
    for face in kept:
        points = [tree.verts[i] for i in face]
        middle = sum(points, Vector()) / len(points)
        # Larger pieces would reach out of the crown.
        pull = Vector((middle.x * .93, middle.y * .93, middle.z))
        out.append(([pull + (p - middle) * grow for p in points], [tree.normals[i] for i in face]))
    return out


def main():
    light = []
    for make in (trees.pine, trees.spruce, trees.birch):
        light.append(thin(make(), random.Random(5)))
    rows = []
    for main_ in range(3):
        for variant in range(VARIANTS):
            r = random.Random(100 + main_ * 10 + variant)
            places = []
            while len(places) < COUNT:
                a, far = r.uniform(0, 2 * pi), RADIUS * r.random() ** .5
                p = (far * cos(a), far * sin(a))
                if all((p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2 > APART ** 2 for q in places):
                    places.append(p)
            # Simplifying a mesh would let the dark spruces swallow the birches, so those come in a mesh of their own.
            parts, row = [trees.Tree(), trees.Tree(), trees.Tree()], []
            for n, (x, y) in enumerate(places):
                kind = main_ if r.random() < .6 else 1
                grove = parts[main_ == 2 and kind == 1]
                high, turn, tone = r.uniform(9, 19), r.uniform(0, 360), r.random()
                # Unreal's y runs the other way.
                row.append(f'{{{kind},{x * 100:.0f}.f,{-y * 100:.0f}.f,{high * 100:.0f}.f,{-turn:.0f}.f}}')
                move = Matrix.Translation((x, y, 0)) @ Matrix.Rotation(turn * pi / 180, 4, 'Z') @ Matrix.Scale(high, 4)
                spin = Matrix.Rotation(turn * pi / 180, 3, 'Z')
                shade = [(1 - tone) * a + tone * b for a, b in zip((.80, .86, .9), (1.30, 1.12, .85))]
                # The first few stand alone too, in gardens and parks.
                both = [grove] + ([parts[2]] if n < SPARSE else [])
                for part in both:
                    part.tint = tuple(min(1, 4 * .97 * c * s) for c, s in zip(CROWN[kind], shade))
                    for points, normals in light[kind]:
                        part.face('Grove', [move @ p for p in points], [spin @ n for n in normals])
                    part.tint = tuple(min(1, 2.6 * c) for c in TRUNK[kind])
                wide = .017
                for k in range(4):
                    a, b = pi / 2 * k, pi / 2 * (k + 1)
                    ends = [Vector((cos(a) * wide, sin(a) * wide, 0)), Vector((cos(b) * wide, sin(b) * wide, 0)), Vector((0, 0, .9))]
                    for part in both:
                        part.face('Grove', [move @ p for p in ends], [spin @ Vector((p.x, p.y, 0)) if p.z < .5 else spin @ (ends[0] + ends[1]) for p in ends])
            parts[0].export(f'SM_Grove{KINDS[main_]}{variant}')
            parts[2].export(f'SM_Sparse{KINDS[main_]}{variant}')
            if main_ == 2:
                parts[1].export(f'SM_GroveUnder{variant}')
            rows.append('    {' + ','.join(row) + '},')
            print('GROVE', KINDS[main_], variant, [len(p.faces) for p in parts])
    HEADER.write_text('#pragma once\n'
                      '// Written by Tools/Art/groves.py together with the grove meshes: kind (pine, spruce, birch), place in cm, height in cm, turn.\n'
                      'struct FGroveTree { int Kind; float X, Y, High, Turn; };\n'
                      f'constexpr int GroveTrees = {COUNT}, GroveVariants = {VARIANTS}, SparseTrees = {SPARSE};\n'
                      f'inline constexpr FGroveTree GrovePatterns[{3 * VARIANTS}][GroveTrees] = {{\n' + '\n'.join(rows) + '\n};\n', newline='\n')


main()
