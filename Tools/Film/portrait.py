"""Join the parts that -Film=portrait saves into one large picture.

SimulationGame.uproject /Engine/Maps/Entry?Drive?Film -game -RenderOffscreen -ResX=1600 -ResY=900 -ForceRes
    -Film=portrait -FilmStills -FilmLight=1
python portrait.py <Saved/Film/portrait> <out.jpg> [width]
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

SIDE = 5
root, out = Path(sys.argv[1]), sys.argv[2]
load = lambda name: Image.open(sorted((root/name).glob('*.jpg'))[-1]).convert('RGB')
whole = load('whole')
w, h = whole.size
W, H = w*4, h*4
ramp = lambda n: np.minimum(1, np.minimum(np.arange(n)+.5, n-np.arange(n)-.5)/(n*.24))
weight = np.outer(ramp(h), ramp(w))[..., None].astype(np.float32)
total, sums = np.zeros((H, W, 3), np.float32), np.zeros((H, W, 1), np.float32)
for i in range(SIDE*SIDE):
    x, y = round((W-w)/(SIDE-1)*(i % SIDE)), round((H-h)/(SIDE-1)*(i//SIDE))
    total[y:y+h, x:x+w] += np.asarray(load(f'part_{i:02d}'), np.float32)*weight
    sums[y:y+h, x:x+w] += weight
total /= sums
# Bloom, vignette and local exposure depend on the whole picture: take the broad tones from it.
def broad(image): return np.asarray(image.resize((w, h), Image.BOX).filter(ImageFilter.GaussianBlur(w/45)), np.float32)
small = Image.fromarray(np.clip(total+.5, 0, 255).astype(np.uint8))
change = broad(whole)-broad(small)
print('largest tone change', np.abs(change).max().round(1), 'mean', np.abs(change).mean().round(2))
for c in range(3): total[..., c] += np.asarray(Image.fromarray(change[..., c]).resize((W, H), Image.BICUBIC))
picture = Image.fromarray(np.clip(total+.5, 0, 255).astype(np.uint8))
width = int(sys.argv[3]) if len(sys.argv) > 3 else W
picture.resize((width, width*H//W), Image.LANCZOS).save(out, quality=95, subsampling=0)
