"""Tileable ground detail: grass tufts and asphalt aggregate, with matching normal maps."""
from pathlib import Path
import numpy as np
from PIL import Image

OUT = Path(__file__).parent / 'Textures'
N = 1024
rng = np.random.default_rng(737)


def noise(cells):
    """Periodic value noise, so the texture repeats without seams."""
    grid = rng.random((cells, cells))
    t = np.arange(N) * cells / N
    i = t.astype(int)
    f = t - i
    f = f * f * (3 - 2 * f)
    j = (i + 1) % cells
    a = grid[i][:, i] * (1 - f) + grid[i][:, j] * f
    b = grid[j][:, i] * (1 - f) + grid[j][:, j] * f
    return a * (1 - f[:, None]) + b * f[:, None]


def save(name, tone, height, strength):
    Image.fromarray((np.clip(tone, 0, 1) * 255).astype(np.uint8)).save(OUT / f'{name}.png')
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
    n = np.dstack((-dx, -dy, np.ones_like(height)))
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    Image.fromarray(((n * .5 + .5) * 255).astype(np.uint8)).save(OUT / f'{name}_N.png')


# Grass: short blade strokes over clumped soil and growth. Grey 0.5 means "no change".
blades = np.zeros((N, N))
for angle in range(6):
    layer = np.zeros((N, N))
    for x, y, v in zip(rng.integers(0, N, 4200), rng.integers(0, N, 4200), rng.random(4200)):
        a = angle * np.pi / 6 + rng.uniform(-.25, .25)
        for k in range(int(rng.integers(6, 15))):
            layer[int(y + k * np.sin(a)) % N, int(x + k * np.cos(a)) % N] = v - .45
    blades += layer
blades = np.clip(blades, -.6, .8)
clumps = noise(16) * .55 + noise(48) * .3 + noise(160) * .15
grass = .5 + (clumps - .5) * .55 + blades * .34
grass += .5 - grass.mean()
save('T_Grass', grass, clumps * 2 + blades, 1.6)

# Asphalt: stone chips in binder.
chips = noise(340)
fine = noise(1024)
asphalt = .5 + (noise(12) - .5) * .12 + (chips - .5) * .42 + (fine - .5) * .28
asphalt += np.where(fine > .93, .22, 0)
asphalt += .5 - asphalt.mean()
save('T_Asphalt', asphalt, chips + fine * .5, 1.1)

# Water: two octaves of swell, used only for its normal map.
waves = noise(10) * .5 + noise(23) * .3 + noise(57) * .2
save('T_Water', waves, waves, 4.)

# Brickwork: eight courses of four bricks, running bond with pale mortar.
y, x = np.mgrid[0:N, 0:N]
course = y // (N // 8)
shifted = (x + (course % 2) * (N // 8)) % N
mortar = ((y % (N // 8)) < 10) | ((shifted % (N // 4)) < 10)
each = rng.random((8, 4))[course, shifted // (N // 4)]
brick = .5 + (each - .5) * .45 + (noise(200) - .5) * .25
brick[mortar] = .86
save('T_Brick', brick, np.where(mortar, 0, 1) + noise(300) * .25, 1.5)

# Soft patches without blades, for variation over tens and hundreds of metres.
patches = noise(5) * .4 + noise(11) * .3 + noise(27) * .2 + noise(70) * .1
patches = .5 + (patches - patches.mean()) * 1.4
Image.fromarray((np.clip(patches, 0, 1) * 255).astype(np.uint8)).save(OUT / 'T_Patches.png')
# The game reads the same hollows (LowSpots.cpp).
(OUT.parents[2] / 'Content' / 'Environment' / 'Patches.bin').write_bytes(Image.open(OUT / 'T_Patches.png').resize((256, 256), Image.BOX).tobytes())
