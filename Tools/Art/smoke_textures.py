"""Four puffs of smoke, each lit from six sides, two by two in a picture. Read by effect_materials.py.

T_SmokeA: light arriving from the right, from the top and from the viewer; alpha is how much the puff hides.
T_SmokeB: light arriving from the left, from below and from behind; alpha is how deep the puff is, for flames and wear at the edges."""
from pathlib import Path
import numpy as np
from scipy import fft
from PIL import Image

OUT = Path(__file__).parent / 'Textures'
N, D = 512, 144
rng = np.random.default_rng(1934)


fz, fy, fx = (fft.fftfreq(D, 2 / D)[:, None, None] * 2, fft.fftfreq(N, 1 / N)[None, :, None], fft.rfftfreq(N, 1 / N)[None, None, :])
radius = np.sqrt(fz ** 2 + fy ** 2 + fx ** 2).astype(np.float32)


def noise(cells):
    """Lumps of one size with no grid in them, about -1 to 1."""
    white = fft.rfftn(rng.standard_normal((D, N, N), np.float32), workers=6)
    white *= np.exp(-((radius / (cells * .55) - 1) / .45) ** 2)
    made = fft.irfftn(white, (D, N, N), workers=6)
    return made / (made.std() * 2)


def puff():
    z = (np.arange(D, dtype=np.float32) + .5)[:, None, None] / D * 2 - 1
    y = (np.arange(N, dtype=np.float32) + .5)[None, :, None] / N * 2 - 1
    x = (np.arange(N, dtype=np.float32) + .5)[None, None, :] / N * 2 - 1
    # Round lobes piled on each other, as rolling smoke is, and finer curls on them.
    lumps = np.full((D, N, N), 9, np.float32)
    for k in range(15):
        way = rng.normal(size=3)
        way /= np.linalg.norm(way)
        far = 0 if k == 0 else rng.uniform(.30, .52)
        size = .50 if k == 0 else rng.uniform(.20, .36)
        d = np.sqrt((x - way[0] * far) ** 2 + (y - way[1] * far) ** 2 + (z - way[2] * far) ** 2) - size
        h = np.clip(.5 + .5 * (lumps - d) / .10, 0, 1)
        lumps = lumps * (1 - h) + d * h - .10 * h * (1 - h)
    curls = sum(np.minimum(np.abs(noise(c)) * 1.1, 1) * w for c, w in ((6, .40), (13, .30), (27, .18), (55, .09), (110, .05)))
    density = np.clip((.12 - lumps - (.55 - curls) * .42) * 5.5, 0, 1) * np.clip(.8 + .4 * noise(9), .2, 1.4) * np.clip(1 + .4 * noise(40), .3, 1.8)
    density *= np.clip((.97 - np.sqrt(x * x + y * y)) * 8, 0, 1)
    thick = 7.5
    deep_z, deep_x = density * (thick * 2 / D), density * (thick * 2 / N)

    def through(d, axis, back):
        # Light scattered many times gets further than the straight ray.
        sum_ = np.cumsum(np.flip(d, axis) if back else d, axis)
        sum_ = np.flip(sum_, axis) if back else sum_
        return .72 * np.exp(-sum_) + .28 * np.exp(-.22 * sum_)
    view = np.exp(-np.cumsum(deep_z, 0) + deep_z)              # index 0 is nearest to the eye
    seen = view * (1 - np.exp(-deep_z))
    alpha = seen.sum(0)
    lit = [(seen * t).sum(0) / np.maximum(alpha, 1e-3) for t in (
        through(deep_x, 2, True), through(deep_x, 1, False), through(deep_z, 0, False),
        through(deep_x, 2, False), through(deep_x, 1, True), through(deep_z, 0, True))]
    return lit, alpha, np.clip(density.sum(0) / D * 2.6, 0, 1)


A, B = np.zeros((2 * N, 2 * N, 4)), np.zeros((2 * N, 2 * N, 4))
for k in range(4):
    lit, alpha, deep = puff()
    at = np.s_[k // 2 * N:(k // 2 + 1) * N, k % 2 * N:(k % 2 + 1) * N]
    A[at], B[at] = np.dstack((*lit[:3], alpha)), np.dstack((*lit[3:], deep))
for name, picture in (('T_SmokeA', A), ('T_SmokeB', B)):
    Image.fromarray((np.clip(picture, 0, 1) * 255).astype(np.uint8)).save(OUT / f'{name}.png')
    print(name, picture.reshape(-1, 4).mean(0), picture.reshape(-1, 4).max(0))
