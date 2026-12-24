"""Generate the Skyline, its suspension-local wheel mesh and cabin instruments."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from model import *

from skyline_body import build_body
build_body()

# Detailed cabin and independent steering, instrument and control pivots.
from skyline_cabin import build_cabin, build_steering
build_cabin()
from skyline_mirrors import build_mirrors
build_mirrors()
build_steering()
from skyline_wheels import build_wheels
build_wheels()
from skyline_suspension import build_suspension, finish_uvs
build_suspension()
finish_uvs()
# A continuous local chart keeps the metallic grain fixed to the panels.
for (_,material),(vertices,_,_,uvs) in meshes.items():
    if material=='r34:paint':
        uvs[:]=[((p.x+.37*p.y)/32,(p.z+.64*p.y)/32) for p in vertices]
export('Skyline')
