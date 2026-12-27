"""Puts the frames and sound recorded by the game (?Film=..., see Source/SimulationGame/Film.h) into one video.

python Tools/Film/cut.py --ffmpeg path/to/ffmpeg.exe [--out Saved/Film/demo.mp4]
Needs numpy, scipy and Pillow. Runs from the project folder.
"""
import argparse, glob, os, subprocess
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.io import wavfile
from scipy.signal import butter, sosfiltfilt

RATE, W, H = 60, 1920, 1080
# Section: title, line below it, and its shots as scene/shot.
FILM = [
    ('HELSINKI DRIVE AND FLIGHT', 'Recorded in the game', ['studio/orbit']),
    ('SKYLINE GT-R R34', 'Exterior', ['studio/nose', 'studio/tail']),
    ('INTERIOR', '', ['studio/cabin', 'studio/dials', 'studio/console']),
    ('CITY DRIVE', 'Helsinki', ['city/above', 'city/street:3.5', 'city/chase', 'city/beside', 'city/driver', 'city/cathedral', 'city/motorway']),
    ('WEATHER', 'Clear, shower, fog', ['weather/turning', 'weather/rain', 'weather/wetcabin', 'weather/fog:4.5']),
    ('RACE', 'Ahvenisto circuit', ['race/grid', 'race/chase', 'race/side1', 'race/heli', 'race/driver', 'race/side2', 'race/wheels', 'race/finish:4.5']),
    ('CRASH', 'Brick wall, about 80 km/h', ['crash/wide', 'crash/slow', 'crash/top', 'crash/wreck']),
    ('BOEING 737-800', 'Flight deck', ['fly/ready', 'fly/deck', 'fly/overhead']),
    ('TAKE-OFF', 'Helsinki-Vantaa', ['fly/roll:4.5', 'fly/rotate', 'fly/climb:5.5']),
    ('IN THE AIR', '', ['fly/beside', 'fly/flightdeck', 'fly/downwind']),
    ('LANDING', '', ['fly/final', 'fly/touchdown', 'fly/rollout']),
]
FADE = 24                     # frames of dissolve between sections


def font(name, size):
    return ImageFont.truetype(os.path.join(os.environ['WINDIR'], 'Fonts', name), size)


def title(main, below, big):
    """White lettering on a transparent card, premultiplied with its soft shadow."""
    card = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    draw = ImageDraw.Draw(card)
    head, small = font('bahnschrift.ttf', 92 if big else 60), font('bahnschrift.ttf', 34 if big else 28)
    x, y = 110, H-250 if big else H-190
    for off, colour in ((3, (0, 0, 0, 150)), (0, (255, 255, 255, 255))):
        draw.text((x+off, y+off), main, font=head, fill=colour)
        if below:
            draw.text((x+4+off, y+off+(108 if big else 74)), below, font=small, fill=colour if off else (205, 226, 245, 255))
    draw.rectangle((x-26, y+8, x-20, y+(150 if big else 106) if below else y+(84 if big else 56)), fill=(40, 140, 255, 255))
    return np.asarray(card, dtype=np.float32)


def load(name):
    name, _, limit = name.partition(':')       # 'scene/shot:5' keeps the first five seconds
    files = sorted(glob.glob(f'Saved/Film/{name}/*.jpg'))
    if not files:
        raise SystemExit(f'No frames for {name}')
    if limit:
        files = files[:int(float(limit)*RATE)]
    _, wave = wavfile.read(f'Saved/Film/{name}/sound.wav')
    wave = wave[:len(files)*48000//RATE].astype(np.float32)/32768
    assert len(wave) == len(files)*48000//RATE, name
    return files, wave


def picture(path):
    image = Image.open(path).convert('RGB')
    return np.asarray(image if image.size == (W, H) else image.resize((W, H), Image.LANCZOS))


def main():
    ask = argparse.ArgumentParser()
    ask.add_argument('--ffmpeg', required=True)
    ask.add_argument('--out', default='Saved/Film/demo.mp4')
    ask.add_argument('--crf', default='17')
    args = ask.parse_args()

    # One list of frames, each with an optional second frame it dissolves from and a title.
    timeline, sound, chapters = [], [], []
    for number, (main_, below, names) in enumerate(FILM):
        frames, waves = [], []
        for name in names:
            files, wave = load(name)
            edge = min(480, len(wave)//2)              # ten milliseconds, against clicks at the cuts
            wave[:edge] *= np.linspace(0, 1, edge); wave[-edge:] *= np.linspace(1, 0, edge)
            frames += files; waves.append(wave)
        wave = np.concatenate(waves)
        card = title(main_, below, number == 0)
        shown = min(len(frames)-FADE, 270 if number == 0 else 190)
        entries = []
        for i, f in enumerate(frames):
            a = np.clip(min((i-FADE)/18, (shown-i)/18), 0, 1)
            entries.append([f, None, 0., card if a > 0 else None, float(a)])
        if timeline:
            n = FADE*48000//RATE
            for i in range(FADE):
                old = timeline[-FADE+i]
                entries[i][1], entries[i][2] = old[0], 1-(i+1)/(FADE+1)
            del timeline[-FADE:]
            ramp = np.sin(np.linspace(0, np.pi/2, n))
            sound[-1][-n:] = sound[-1][-n:]*ramp[::-1]+wave[:n]*ramp
            wave = wave[n:]
        chapters.append((len(timeline)/RATE, main_))
        timeline += entries
        sound.append(wave)
    total = len(timeline)
    mix = np.concatenate(sound)

    # Even out the scenes: a parked car should be audible and a take-off should not hurt.
    def level(x, seconds):
        n = int(48000*seconds)
        return np.sqrt(np.maximum(sosfiltfilt(butter(1, 1/seconds, fs=48000, output='sos'), x**2), 1e-10)) if n else x
    mix *= np.clip((.11/level(mix, 2.5))**.55, .25, 3.0)
    mix = np.tanh(mix*1.15)*.92
    ends = np.ones(len(mix)); ends[:24000] = np.linspace(0, 1, 24000); ends[-72000:] = np.linspace(1, 0, 72000)
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    wavfile.write('Saved/Film/mix.wav', 48000, (mix*ends*32000).astype(np.int16))

    def compose(i):
        path, old, share, card, alpha = timeline[i]
        out = picture(path)
        if old is None and card is None and 30 <= i < total-90:
            return out.tobytes()
        out = out.astype(np.float32)
        if old is not None:
            out += (picture(old)-out)*share
        if card is not None:
            a = card[..., 3:]*(alpha/255)
            out += (card[..., :3]-out)*a
        out *= min(1, (i+1)/30, (total-i)/90)
        return np.clip(out+.5, 0, 255).astype(np.uint8).tobytes()

    command = [args.ffmpeg, '-y', '-loglevel', 'error', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{W}x{H}', '-r', str(RATE), '-i', '-',
               '-i', 'Saved/Film/mix.wav', '-vf', 'scale=out_color_matrix=bt709:out_range=tv,format=yuv420p', '-c:v', 'libx264', '-preset', 'medium', '-crf', args.crf,
               '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709', '-color_range', 'tv',
               '-c:a', 'aac', '-b:a', '256k', '-movflags', '+faststart', args.out]
    encoder = subprocess.Popen(command, stdin=subprocess.PIPE)
    with ThreadPoolExecutor(6) as pool:
        for start in range(0, total, 48):
            for data in pool.map(compose, range(start, min(total, start+48))):
                encoder.stdin.write(data)
    encoder.stdin.close()
    if encoder.wait():
        raise SystemExit('ffmpeg failed')
    print(f'{args.out}: {total/RATE:.1f} s')
    for at, name in chapters:
        print(f'  {int(at//60)}:{at%60:04.1f}  {name}')


main()
