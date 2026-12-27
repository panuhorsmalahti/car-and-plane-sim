"""A metre square of lawn, about 600 blades in tufts, for the grass that follows the camera (Nanite mesh)."""
import random
import sys
from math import cos, pi, sin
from pathlib import Path
from mathutils import Vector
sys.path.insert(0, str(Path(__file__).parent))
from trees import Tree

r, t = random.Random(11), Tree()
for tuft in range(150):
    centre = Vector((r.uniform(-.5, .5), r.uniform(-.5, .5), 0))
    vigour = r.uniform(.55, 1.25)
    for blade in range(r.randint(3, 6)):
        a = r.uniform(0, 2 * pi)
        out, side = Vector((cos(a), sin(a), 0)), Vector((-sin(a), cos(a), 0))
        root = centre + out * r.uniform(.004, .05)
        height = vigour * r.uniform(.045, .095)
        lean, half = height * r.uniform(.15, .75), r.uniform(.003, .005)
        mid = root + Vector((0, 0, height * .62)) + out * lean * .35
        tip = root + Vector((0, 0, height)) + out * lean
        # Lit mostly as the lawn it belongs to.
        n = Vector((0, 0, 1)) + out * .25
        t.face('Grass', [root - side * half, root + side * half, mid + side * half * .8, tip, mid - side * half * .8], [n] * 5)
t.export('SM_Grass')
print('Grass', len(t.faces))
