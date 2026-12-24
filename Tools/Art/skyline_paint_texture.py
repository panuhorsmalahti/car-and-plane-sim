"""Generate a small periodic roughness map for metallic paint."""
from pathlib import Path
import numpy as np
from PIL import Image

rng = np.random.default_rng(34)
grain = rng.normal(0, 1, (512, 512))
peel = sum(np.roll(grain, (i, j), axis=(0, 1)) for i in range(-2, 3) for j in range(-2, 3)) / 5
roughness = np.clip(27 + 2.4 * grain + 1.5 * peel, 17, 38).astype(np.uint8)
Image.fromarray(roughness).convert('RGB').save(Path(__file__).parent / 'Textures/T_R34_Flake.png')
