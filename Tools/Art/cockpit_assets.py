"""Import generated flight-deck textures and build M_Screen / M_Decal.

Run with:
  UnrealEditor-Cmd.exe SimulationGame.uproject -run=pythonscript -script=<abs path>
"""
from pathlib import Path
import unreal as u

ROOT = Path(__file__).resolve().parents[2]
TEXTURE_SRC = ROOT / 'Tools' / 'Art' / 'Textures'
TEXTURE_DST = '/Game/Vehicles/Textures'
# The folder also holds the car's and the scenery's textures, which have importers and settings of their own.
COCKPIT = ('AFT', 'AUX', 'CDU', 'CLOCK', 'EICAS', 'GLARE', 'IRS', 'MCP', 'ND', 'OVERHEAD', 'P18', 'P6', 'PANEL', 'PEDESTAL', 'PFD', 'QUAD', 'SIDE', 'STBY')

graph = u.MaterialEditingLibrary
assets = u.EditorAssetLibrary
props = u.MaterialProperty


def import_textures():
    tasks = []
    for png in sorted(TEXTURE_SRC.glob('T_*.png')):
        if not png.stem[2:].startswith(COCKPIT):
            continue
        task = u.AssetImportTask()
        task.filename = str(png)
        task.destination_path = TEXTURE_DST
        task.destination_name = png.stem
        task.replace_existing = True
        task.automated = True
        task.save = False
        tasks.append(task)
    if not tasks:
        raise RuntimeError('No textures found in ' + str(TEXTURE_SRC))
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    imported = []
    for task in tasks:
        path = TEXTURE_DST + '/' + task.destination_name
        tex = assets.load_asset(path)
        if not tex:
            raise RuntimeError('Import failed: ' + path)
        try:
            tex.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_BC7)
        except Exception as exc:
            u.log_warning('BC7 unavailable for %s: %s' % (path, exc))
        tex.set_editor_property('srgb', True)
        try:
            tex.set_editor_property('mip_gen_settings', u.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
        except Exception:
            pass
        assets.save_loaded_asset(tex, False)
        imported.append(path)
    u.log('Imported %d flight-deck textures' % len(imported))
    return imported


def make_material(name, two_sided):
    folder = '/Game/Vehicles'
    path = folder + '/' + name
    mat = assets.load_asset(path) if assets.does_asset_exist(path) else \
        u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew())
    graph.delete_all_material_expressions(mat)
    mat.set_editor_property('two_sided', two_sided)
    return mat


def node(mat, cls, x, y):
    return graph.create_material_expression(mat, cls, x, y)


def wire(a, b, slot, out=''):
    ok = graph.connect_material_expressions(a, out, b, slot)
    if not ok and out:
        ok = graph.connect_material_expressions(a, '', b, slot)
    assert ok, 'cannot wire %s -> %s' % (out, slot)


def output(expr, prop, out=''):
    ok = graph.connect_material_property(expr, out, prop)
    assert ok, 'cannot connect material output %s' % prop


def scalar(mat, name, value, x, y):
    e = node(mat, u.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property('parameter_name', name)
    e.set_editor_property('default_value', value)
    return e


def const(mat, value, x, y):
    e = node(mat, u.MaterialExpressionConstant, x, y)
    e.set_editor_property('r', value)
    return e


def mul(mat, a, b, x, y, a_out='', b_out=''):
    e = node(mat, u.MaterialExpressionMultiply, x, y)
    wire(a, e, 'A', a_out)
    wire(b, e, 'B', b_out)
    return e


def texture_param(mat, name, texture, x, y):
    e = node(mat, u.MaterialExpressionTextureSampleParameter2D, x, y)
    e.set_editor_property('parameter_name', name)
    e.set_editor_property('texture', texture)
    return e


def make_screen(default_tex):
    mat = make_material('M_Screen', False)
    tex = texture_param(mat, 'Surface', default_tex, -920, -180)
    power = scalar(mat, 'Power', 1.0, -920, 160)
    gain = scalar(mat, 'Gain', 2.0, -920, 270)
    lit = mul(mat, tex, power, -560, -120, 'RGB')
    emis = mul(mat, lit, gain, -300, -120)
    output(emis, props.MP_EMISSIVE_COLOR)
    dim = const(mat, 0.012, -560, 120)
    base = mul(mat, tex, dim, -300, 80, 'RGB')
    output(base, props.MP_BASE_COLOR)
    output(const(mat, 0.11, -300, 220), props.MP_ROUGHNESS)
    output(const(mat, 0.0, -300, 280), props.MP_METALLIC)
    output(const(mat, 0.65, -300, 340), props.MP_SPECULAR)
    assert assets.save_loaded_asset(mat, False)
    u.log('Built M_Screen')


def make_decal(default_tex):
    mat = make_material('M_Decal', True)
    tex = texture_param(mat, 'Surface', default_tex, -980, -180)
    tint = node(mat, u.MaterialExpressionVectorParameter, -980, 130)
    tint.set_editor_property('parameter_name', 'Tint')
    tint.set_editor_property('default_value', u.LinearColor(1, 1, 1, 1))
    rough = scalar(mat, 'Rough', 0.55, -700, 340)
    metal = scalar(mat, 'Metal', 0.0, -700, 430)
    glow = scalar(mat, 'Glow', 0.0, -700, 520)
    base = mul(mat, tex, tint, -520, -120, 'RGB')
    output(base, props.MP_BASE_COLOR)
    emis = mul(mat, base, glow, -220, 130)
    output(emis, props.MP_EMISSIVE_COLOR)
    output(rough, props.MP_ROUGHNESS)
    output(metal, props.MP_METALLIC)
    output(const(mat, 0.5, -220, 360), props.MP_SPECULAR)
    assert assets.save_loaded_asset(mat, False)
    u.log('Built M_Decal')


imported = import_textures()
# wet_vehicles.py adds rain to these afterwards, so they are only made when missing.
if not assets.does_asset_exist('/Game/Vehicles/M_Screen'):
    make_screen(assets.load_asset(TEXTURE_DST + '/T_PFD'))
if not assets.does_asset_exist('/Game/Vehicles/M_Decal'):
    make_decal(assets.load_asset(TEXTURE_DST + '/T_PANEL'))
u.log('Cockpit assets complete')
