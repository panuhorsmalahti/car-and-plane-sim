"""Fetch the photographed sky and surfaces (Poly Haven, CC0) and prepare them for import.

Run with ordinary Python; the results go to Intermediate/Photo for photo_import.py.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import io
import json
import struct
import urllib.request
import numpy as np
from PIL import Image

OUT = Path(__file__).resolve().parents[2] / 'Intermediate' / 'Photo'
RAW = OUT / 'Raw'
SKIES = {'Clear': ('kloofendal_48d_partly_cloudy_puresky', '8k'), 'Overcast': ('kloofendal_overcast_puresky', '4k')}
# Name in the game: photographed surface.
SURFACES = {'Tarmac': 'asphalt_pit_lane', 'Lawn': 'leafy_grass', 'Render': 'grey_plaster', 'Concrete': 'concrete_floor_worn_001',
            'Bricks': 'factory_brick', 'Bark': 'pine_bark'}


def fetch(url, name):
    path = RAW / name
    if not path.exists():
        request = urllib.request.Request(url, headers={'User-Agent': 'asset-fetch/1.0'})
        path.write_bytes(urllib.request.urlopen(request, timeout=120).read())
    return path


def files(asset):
    return json.loads(fetch('https://api.polyhaven.com/files/' + asset, asset + '.json').read_text(encoding='utf8'))


def read_hdr(path):
    """Radiance RGBE with run-length coded lines."""
    data = path.read_bytes()
    end = data.index(b'\n\n') + 2
    line = data.index(b'\n', end)
    _, h, _, w = data[end:line].split()
    h, w = int(h), int(w)
    pos = line + 1
    out = np.empty((h, w, 4), np.uint8)
    for y in range(h):
        assert data[pos] == 2 and data[pos + 1] == 2 and data[pos + 2] * 256 + data[pos + 3] == w
        pos += 4
        for c in range(4):
            parts, x = [], 0
            while x < w:
                n = data[pos]
                if n > 128:
                    n -= 128
                    parts.append(data[pos + 1:pos + 2] * n)
                    pos += 2
                else:
                    parts.append(data[pos + 1:pos + 1 + n])
                    pos += 1 + n
                x += n
            out[y, :, c] = np.frombuffer(b''.join(parts), np.uint8)
    scale = np.ldexp(1., out[..., 3].astype(int) - 136).astype(np.float32)
    return out[..., :3] * scale[..., None]


def write_hdr(path, image):
    """Flat RGBE, which every reader takes."""
    h, w = image.shape[:2]
    top = np.maximum(image.max(axis=2), 1e-9)
    mantissa, power = np.frexp(top)
    rgbe = np.empty((h, w, 4), np.uint8)
    rgbe[..., :3] = np.clip(image * (mantissa * 256 / top)[..., None], 0, 255)
    rgbe[..., 3] = power + 128
    path.write_bytes(b'#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y %d +X %d\n' % (h, w) + rgbe.tobytes())


def write_exr(path, image):
    """Uncompressed half floats. Three bits of every mantissa are dropped: block compression loses more, and files pack better."""
    h, w = image.shape[:2]
    bits = np.clip(image, 0, 60000).astype(np.float16).view(np.uint16)
    bits = ((bits.astype(np.uint32) + 4) & 0xFFF8).astype(np.uint16)

    def attribute(label, kind, value):
        return label.encode() + b'\0' + kind.encode() + b'\0' + struct.pack('<i', len(value)) + value
    window = struct.pack('<4i', 0, 0, w - 1, h - 1)
    channels = b''.join(c + b'\0' + struct.pack('<iBBBBii', 1, 0, 0, 0, 0, 1, 1) for c in (b'B', b'G', b'R')) + b'\0'
    head = struct.pack('<ii', 20000630, 2) + attribute('channels', 'chlist', channels) + attribute('compression', 'compression', b'\0') \
        + attribute('dataWindow', 'box2i', window) + attribute('displayWindow', 'box2i', window) + attribute('lineOrder', 'lineOrder', b'\0') \
        + attribute('pixelAspectRatio', 'float', struct.pack('<f', 1)) + attribute('screenWindowCenter', 'v2f', struct.pack('<ff', 0, 0)) \
        + attribute('screenWindowWidth', 'float', struct.pack('<f', 1)) + b'\0'
    line = 8 + w * 6
    first = len(head) + h * 8
    with path.open('wb') as out:
        out.write(head + struct.pack(f'<{h}Q', *(first + y * line for y in range(h))))
        for y in range(h):
            out.write(struct.pack('<ii', y, w * 6) + bits[y, :, ::-1].T.tobytes())


def sky(name, asset, size):
    image = read_hdr(fetch(files(asset)['hdri'][size]['hdr']['url'], f'{asset}_{size}.hdr'))
    h, w = image.shape[:2]
    light = image @ np.array([.2126, .7152, .0722], np.float32)
    info = {}
    if name == 'Clear':
        y, x = np.unravel_index(np.argmax(light), light.shape)
        disc = light > light.max() * .3
        ys, xs = np.nonzero(disc)
        info = dict(elevation=float(90 - 180 * (ys.mean() + .5) / h), azimuth=float(360 * (xs.mean() + .5) / w))
        # The game's own sun lights the world. What is left here is the glare around it.
        limit = 14 * np.median(light[:h // 2])
        image = image * np.minimum(1, limit / np.maximum(light, 1e-6))[..., None]
        # Turn the picture until its sun stands where the game's does, at a yaw of 205 degrees.
        # Unreal reads a panorama at u = yaw / 360 + 3/4.
        image = np.roll(image, round(((205 / 360 + .75) % 1 - info['azimuth'] / 360) * w), axis=1)
    # The picture mirrors the sky below the horizon; the ground belongs there.
    row = image[int(h * .485):int(h * .497)].mean(axis=0)
    wide = w // 24
    kernel = np.ones(wide) / wide
    blur = np.stack([np.convolve(np.concatenate([row[-wide:, c], row[:, c], row[:wide, c]]), kernel, 'same')[wide:-wide] for c in range(3)], 1)
    level = image[:h // 2].mean(axis=(0, 1))
    scale = 1 / float(level @ [.2126, .7152, .0722])
    image *= scale
    blur *= scale
    # Backdrop: from just under the horizon to the zenith.
    cut = int(h * .5) + h // 64
    dome = image[:cut].copy()
    for y in range(h // 2, cut):
        dome[y] = blur
    write_exr(OUT / f'Sky{name}.exr', dome)
    # Light source: the whole sphere, small, with sunlit fields below.
    step = w // 2048
    small = image.reshape(h // step, step, 2048, step, 3).mean(axis=(1, 3))
    ground = np.array([.30, .34, .20]) * (1.25 if name == 'Clear' else .55)
    t = np.clip((np.arange(1024) - 512) / 40, 0, 1)[:, None, None]
    haze = blur.reshape(2048, step, 3).mean(axis=1)[None]
    below = haze * (1 - t) * .9 + ground * t
    small[512:] = below[512:]
    write_hdr(OUT / f'Light{name}.hdr', small.astype(np.float32))
    info['cover'] = cut / h
    return name, info


def surface(name, asset):
    links = files(asset)

    def load(kind, mode):
        url = links[kind]['2k']['jpg']['url']
        return np.asarray(Image.open(fetch(url, f'{asset}_{kind}.jpg')).convert(mode), np.float32) / 255
    colour = load('Diffuse', 'RGB')
    linear = np.where(colour < .04045, colour / 12.92, ((colour + .055) / 1.055) ** 2.4)
    # A multiplier around one half, so that each surface keeps the colour it is given in the game.
    # Broad stains would show the tiling from afar: fade everything wider than a quarter of the picture.
    grey = linear.mean(axis=2)
    small = Image.fromarray(grey).resize((8, 8), Image.BOX)
    pad = np.pad(np.asarray(small), 2, 'wrap')
    broad = np.asarray(Image.fromarray(pad).resize((3072, 3072), Image.BICUBIC))[512:2560, 512:2560]
    flat = linear / broad[..., None]
    tint = flat.mean(axis=(0, 1))
    flat = flat / tint * .5
    Image.fromarray((np.clip(flat, 0, 1) * 255).astype(np.uint8)).save(OUT / f'{name}_D.png')
    Image.fromarray((load('nor_dx', 'RGB') * 255).astype(np.uint8)).save(OUT / f'{name}_N.png')
    packed = np.dstack([load('AO', 'L'), load('Rough', 'L'), load('Displacement', 'L')])
    h = packed[..., 2]
    packed[..., 2] = np.clip((h - h.mean()) / (6 * h.std() + 1e-6) + .5, 0, 1)
    Image.fromarray((packed * 255).astype(np.uint8)).save(OUT / f'{name}_M.png')
    return name, dict(rough=float(packed[..., 1].mean()), spread=float(flat.std()))


if __name__ == '__main__':
    RAW.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(4) as pool:
        done = dict(pool.map(lambda item: surface(*item), SURFACES.items()))
    for name, (asset, size) in SKIES.items():
        done.update([sky(name, asset, size)])
    (OUT / 'info.json').write_text(json.dumps(done, indent=1))
    print(json.dumps(done, indent=1))
