"""Wear on asphalt, 10.24 m to the tile: open cracks, sealed cracks and stains. Read by road_materials.py."""
from pathlib import Path
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
from scipy.spatial import cKDTree

OUT = Path(__file__).parent / 'Textures'
N, SIZE = 2048, 1024.          # pixels, centimetres
rng = np.random.default_rng(1967)


def noise(cells, octaves=1):
    total, weight = np.zeros((N, N)), 0
    for o in range(octaves):
        n = cells * 2 ** o
        grid = rng.random((n, n))
        t = np.arange(N) * n / N
        i = t.astype(int); f = t - i; f = f * f * (3 - 2 * f); j = (i + 1) % n
        a = grid[i][:, i] * (1 - f) + grid[i][:, j] * f
        b = grid[j][:, i] * (1 - f) + grid[j][:, j] * f
        total += (a * (1 - f[:, None]) + b * f[:, None]) * .5 ** o
        weight += .5 ** o
    return total / weight


yy, xx = np.mgrid[0:N, 0:N] * SIZE / N


def cells(count, bend, keep):
    """Distance in cm to the edges between random cells, only those edges that the pair's own chance keeps."""
    seeds = rng.random((count, 2)) * SIZE
    tiled = np.concatenate([seeds + (i * SIZE, j * SIZE) for i in (-1, 0, 1) for j in (-1, 0, 1)])
    wx = xx + (noise(6, 4) - .5) * bend + (noise(90, 2) - .5) * bend * .045
    wy = yy + (noise(6, 4) - .5) * bend + (noise(90, 2) - .5) * bend * .045
    far, who = cKDTree(tiled).query(np.stack((wx, wy), -1).reshape(-1, 2), k=2, workers=4)
    a, b = tiled[who[:, 0]], tiled[who[:, 1]]
    gap = (far[:, 1] ** 2 - far[:, 0] ** 2) / (2 * np.linalg.norm(a - b, axis=1) + 1e-6)
    lo, hi = np.minimum(who[:, 0] % count, who[:, 1] % count), np.maximum(who[:, 0] % count, who[:, 1] % count)
    chance = np.modf(np.sin(lo * 12.9898 + hi * 78.233) * 43758.5453)[0] % 1
    return np.where(chance < keep, gap, 1e3).reshape(N, N)


def line(gap, width):
    return np.clip(1.4 - gap / width, 0, 1)


thick = .55 + 1.1 * noise(24, 2)
long = line(cells(9, 260, .42), .75 * thick) * (noise(9, 2) > .36)
crazed = line(cells(420, 26, .9), .55 * thick) * np.clip((noise(4, 3) - .60) * 14, 0, 1)
open_ = np.clip(np.maximum(long, crazed * .9), 0, 1)
sealed = line(cells(6, 330, .5), 4.2 * (.8 + .4 * noise(40, 2)))
stain = np.zeros((N, N))
for _ in range(90):
    x, y, r = *rng.random(2) * SIZE, rng.uniform(2, 13) if rng.random() < .85 else rng.uniform(16, 40)
    dx, dy = (xx - x + SIZE / 2) % SIZE - SIZE / 2, (yy - y + SIZE / 2) % SIZE - SIZE / 2
    stain = np.maximum(stain, np.clip(1.2 - np.hypot(dx, dy) / r, 0, 1) * rng.uniform(.25, 1))
stain = np.clip(stain * (.55 + .9 * noise(60, 3)), 0, 1)
picture = np.dstack((gaussian_filter(open_, .5, mode='wrap'), sealed, gaussian_filter(stain, 1.5, mode='wrap')))
Image.fromarray((np.clip(picture, 0, 1) * 255).astype(np.uint8)).save(OUT / 'T_RoadWear.png')
