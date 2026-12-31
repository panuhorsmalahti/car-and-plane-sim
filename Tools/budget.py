"""Measures what each scene costs the graphics card, holds it against the budget and against an earlier run.

    python Tools/budget.py record before              every scene at the default settings
    python Tools/budget.py record after --levels Low,Default,Epic --scenes Cabin,Rain
    python Tools/budget.py compare before after       what a change did, pass by pass
    python Tools/budget.py show after

Ordinary Python. Recordings are kept in Saved/Budget. Close the game first: two at once share the card.
"""
import argparse, csv, json, os, statistics, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STORE = ROOT/'Saved'/'Budget'
RULES = json.loads((ROOT/'Tools'/'budget.json').read_text())
LEVELS = {'Low': 0, 'Medium': 1, 'High': 2, 'Epic': 3, 'Cinematic': 4, 'Default': -1}
PARTS = {
    'Geometry': 'Prepass RenderVelocities NaniteVisBuffer NaniteBasePass Basepass RenderAnisotropyPass HZB BeginOcclusionTests GPUSceneUpdate CompositionPreLighting VisibilityCommands SubmitBufferUploads NaniteStreaming NaniteReadback BuildRenderingCommandsDeferred NaniteEditor'.split(),
    'Shadows': 'ShadowDepths ShadowProjection DistanceFieldShadows ShadowMaskDenoiser VirtualShadowMaps'.split(),
    'Light': 'Lights RenderDeferredLighting LightGrid LightFunctionAtlasGeneration SSAO SSAOSetup SkyLightDiffuse DistanceFieldAO DistanceFields GlobalDistanceFieldUpdate SubsurfaceScattering DiffuseIndirectAndAO LumenScreenProbeGather LumenSceneUpdate LumenSceneLighting'.split(),
    'Reflections': 'ScreenSpaceReflections ReflectionEnvironment LumenReflections CaptureReflection'.split(),
    'Air': 'VolumetricFog Fog SkyAtmosphere SkyAtmosphereLUTs VolumetricCloud VolumetricCloudShadow LocalFogVolume HeightFog'.split(),
    'Glass, smoke': 'Translucency TranslucentLighting Distortion SingleLayerWater SingleLayerWaterDepthPrepass FrontLayerTranslucencyGBuffer'.split(),
    'Anti-aliasing': 'TemporalSuperResolution TAA SMAA FXAA'.split(),
    'Picture': 'Postprocessing PostProcessing SlateUI CanvasUI DepthOfField Bloom'.split(),
}


def middle(values):
    return statistics.median(values) if values else 0.


def read(path):
    """Medians of one recording: the frame, the processor and every pass."""
    with open(path, newline='') as f:
        rows = list(csv.reader(f))
    # The names come again at the end, with those of passes that turned up late.
    head = max((r for r in rows if 'GPUTime' in r), key=len)
    at = {name: i for i, name in enumerate(head)}
    data = []
    for row in rows:
        try:
            float(row[at['GPUTime']]), float(row[at['FrameTime']])
            data.append(row)
        except (ValueError, IndexError):
            pass
    def column(name):
        i = at.get(name)
        out = []
        for row in data if i is not None else []:
            try: out.append(float(row[i]))
            except (ValueError, IndexError): out.append(0.)
        return out
    frames = sorted(column('FrameTime'))
    return {'frames': len(data), 'gpu': middle(column('GPUTime')), 'frame': statistics.fmean(frames) if frames else 0, 'slow': frames[int(.95*(len(frames)-1))] if frames else 0,
            # Without the time spent waiting for the graphics card.
            'game': middle(column('GameThreadTime_CriticalPath')), 'draw': middle(column('RenderThreadTime_CriticalPath')),
            'passes': {n[4:]: round(statistics.fmean(column(n)), 3) for n in at if n.startswith('GPU/') and data and statistics.fmean(column(n)) > .005}}


def load(name):
    out = {}
    for level in sorted((STORE/name).iterdir(), key=lambda p: list(LEVELS).index(p.name) if p.name in LEVELS else 9):
        if level.name in LEVELS: out[level.name] = {f.stem: read(f) for f in sorted(level.glob('*.csv'), key=os.path.getmtime)}
    return out


def record(name, levels, scenes, console='', tries=''):
    tasks = subprocess.run(['tasklist'], capture_output=True, text=True, errors='replace').stdout
    if 'UnrealEditor' in tasks: sys.exit('Close the game and the editor first.')
    engine = Path((ROOT/'Binaries'/'EngineRoot.txt').read_text().strip())
    for level in levels:
        folder = STORE/name/level
        folder.mkdir(parents=True, exist_ok=True)
        for old in folder.glob('*.csv'):
            if not scenes or old.stem.split('-')[0] in scenes: old.unlink()
        log = ROOT/'Saved'/'Logs'/f'Budget-{level}.log'
        subprocess.run([engine/'Engine/Binaries/Win64/UnrealEditor-Cmd.exe', ROOT/'SimulationGame.uproject', '/Engine/Maps/Entry?Airport', '-game', '-RenderOffscreen',
            '-windowed', '-ForceRes', '-ResX=1920', '-ResY=1080', '-unattended', '-nosound', '-nosplash', '-nopause', '-NoP4', '-csvGpuStats', f'-Into={folder.as_posix()}',
            f'-Level={LEVELS[level]}', '-abslog='+str(log), '-ExecCmds=r.VSync 0,t.MaxFPS 0,'+(console+',' if console else '')+'Automation RunTests Simulation.Performance.Budget',
            '-TestExit=Automation Test Queue Empty']+(['-Scenes='+','.join(scenes)] if scenes else [])+(['-Tries='+Path(tries).resolve().as_posix()] if tries else []), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if not any(folder.glob('*.csv')): sys.exit(f'Nothing was recorded. See {log}')


def parts(scene):
    left = dict(scene['passes'])
    out = {title: sum(left.pop(n, 0) for n in names) for title, names in PARTS.items()}
    out['Rest'] = sum(left.values())
    return out


def show(name):
    over = 0
    for level, scenes in load(name).items():
        most = RULES['levels'].get(level)
        print(f'\n{level}'+(f', budget {most} ms' if most else ', no budget: for pictures')+'\n')
        print('| Scene | GPU ms | FPS | Slowest 5 % ms | Processor ms | '+' | '.join(list(PARTS)+['Rest'])+' | |')
        print('|---|'+'---:|'*(len(PARTS)+5)+'---|')
        for title, s in scenes.items():
            cpu = max(s['game'], s['draw'])
            bad = bool(most and s['gpu'] > most)
            over += bad
            print(f"| {title} | {s['gpu']:.1f} | {1000/max(s['frame'], .01):.0f} | {s['slow']:.1f} | {cpu:.1f} | "
                  +' | '.join(f'{v:.1f}' for v in parts(s).values())+f" | {'over' if bad else ''} |")
    return over


def compare(old, new):
    a, b = load(old), load(new)
    worse = 0
    for level in b:
        for title, now in b[level].items():
            was = a.get(level, {}).get(title)
            if not was: continue
            more = now['gpu']-was['gpu']
            bad = more > max(.3, was['gpu']*RULES['worse'])
            worse += bad
            moved = sorted(((now['passes'].get(p, 0)-was['passes'].get(p, 0), p) for p in {*now['passes'], *was['passes']}), key=lambda m: -abs(m[0]))[:4]
            print(f"{level:9}{title:10}{was['gpu']:6.1f} ->{now['gpu']:6.1f} ms  {more:+5.1f}  {'WORSE ' if bad else '      '}"
                  +', '.join(f'{p} {d:+.2f}' for d, p in moved if abs(d) >= .1))
    return worse


if __name__ == '__main__':
    ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ask.add_argument('what', choices=['record', 'show', 'compare'])
    ask.add_argument('names', nargs='+')
    ask.add_argument('--levels', default='Default')
    ask.add_argument('--scenes', default='')
    ask.add_argument('--console', default='', help='console commands to try, such as "ShowFlag.RectLights 0"')
    ask.add_argument('--tries', default='', help='a file: each line a name and console commands, split by semicolons, recorded after one another')
    got = ask.parse_args()
    if got.what == 'record':
        levels = got.levels.split(',')
        if set(levels)-set(LEVELS): sys.exit('Levels: '+', '.join(LEVELS))
        record(got.names[0], levels, [s for s in got.scenes.split(',') if s], got.console, got.tries)
    if got.what == 'compare':
        if len(got.names) != 2: sys.exit('Name two recordings.')
        sys.exit(1 if compare(*got.names) else 0)
    sys.exit(1 if show(got.names[0]) else 0)
