"""Lamp material, tree meshes and the building block. 
Run photo_materials.py first, then this, with UnrealEditor-Cmd -run=pythonscript."""
from pathlib import Path
import unreal as u

ART = Path(u.Paths.project_dir()).resolve() / 'Tools' / 'Art'
assets = u.EditorAssetLibrary
graph = u.MaterialEditingLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
ROOT = '/Game/Environment'


def texture(name, normal):
    task = u.AssetImportTask()
    for key, value in dict(filename=str(ART / 'Textures' / f'{name}.png'), destination_path=ROOT,
                           destination_name=name, automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    tex = assets.load_asset(f'{ROOT}/{name}')
    tex.set_editor_property('srgb', False)
    tex.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_NORMALMAP if normal
                            else u.TextureCompressionSettings.TC_MASKS)
    assert assets.save_loaded_asset(tex, False)
    return tex


def material(name):
    path = f'{ROOT}/{name}'
    mat = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
        name, ROOT, u.Material, u.MaterialFactoryNew())
    graph.delete_all_material_expressions(mat)
    return mat


class Nodes:
    def __init__(self, mat):
        self.mat, self.row = mat, 0

    def make(self, cls, **props):
        self.row += 1
        node = graph.create_material_expression(self.mat, cls, -1400 + (self.row % 7) * 180, self.row * 60)
        for key, value in props.items():
            node.set_editor_property(key, value)
        return node

    def op(self, cls, a, b=None, /, slot_a='A', slot_b='B', out_a='', out_b='', **props):
        node = self.make(cls, **props)
        assert graph.connect_material_expressions(a, out_a, node, slot_a), slot_a
        if b is not None:
            assert graph.connect_material_expressions(b, out_b, node, slot_b), slot_b
        return node

    def output(self, node, prop, pin=''):
        assert graph.connect_material_property(node, pin, prop)


texture('T_Patches', False)
texture('T_Water_N', True)

# Foliage and bark come from photo_materials.py.
made = {slot: assets.load_asset(f'{ROOT}/M_Tree{slot}') for slot in ('Needles', 'Leaves', 'Bark', 'BirchBark')}
assert all(made.values()), 'run photo_materials.py first'

for name in ('Spruce', 'Pine', 'Birch'):
    path = f'{ROOT}/SM_{name}'
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    options = u.FbxImportUI()
    options.set_editor_property('import_mesh', True)
    options.set_editor_property('import_materials', False)
    options.set_editor_property('import_textures', False)
    options.set_editor_property('import_as_skeletal', False)
    data = options.get_editor_property('static_mesh_import_data')
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('normal_import_method', u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = u.AssetImportTask()
    for key, value in dict(filename=str(ART / 'Trees' / f'SM_{name}.fbx'), destination_path=ROOT,
                           destination_name=f'SM_{name}', automated=True, replace_existing=True,
                           save=False, options=options).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    mesh = assets.load_asset(path)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', True)
    # Keep thin foliage from dissolving in the distance.
    nanite.set_editor_property('shape_preservation', u.NaniteShapePreservation.PRESERVE_AREA)
    mesh.set_editor_property('nanite_settings', nanite)
    for index, slot in enumerate(mesh.get_editor_property('static_materials')):
        label = str(slot.get_editor_property('imported_material_slot_name'))
        mesh.set_material(index, made[label.split('.')[0]])
    box = mesh.get_bounding_box()
    u.log(f'SCENERY {name} height {box.max.z:.1f} '
          f'slots {[str(s.get_editor_property("imported_material_slot_name")) for s in mesh.get_editor_property("static_materials")]}')
    assert assets.save_loaded_asset(mesh, False)


def surface(name):
    mat = material(name)
    n = Nodes(mat)
    world = n.make(u.MaterialExpressionWorldPosition)
    color = n.make(u.MaterialExpressionVectorParameter, parameter_name='Color',
                   default_value=u.LinearColor(.3, .3, .3, 1))
    mat.set_editor_property('used_with_instanced_static_meshes', True)
    return mat, n, world, color


def mask(n, node, r=False, g=False, b=False):
    return n.op(u.MaterialExpressionComponentMask, node, slot_a='', r=r, g=g, b=b, a=False)


def constant(n, value, prop):
    n.output(n.make(u.MaterialExpressionConstant, r=value), prop)


def tap(n, tex, uv, kind):
    return n.op(u.MaterialExpressionTextureSample, uv, slot_a='UVs', texture=tex, sampler_type=kind)


# Airfield lamps. With an Elevation set, the lamp shows white from above that angle and red from below.
mat, n, world, color = surface('M_Lamp')
angle = n.make(u.MaterialExpressionScalarParameter, parameter_name='Elevation', default_value=0.)
eye = n.make(u.MaterialExpressionCameraPositionWS)
ray = n.op(u.MaterialExpressionNormalize, n.op(u.MaterialExpressionSubtract, eye, world), slot_a='')
up = mask(n, ray, b=True)
custom = n.make(u.MaterialExpressionCustom)
pins = []
for pin in ('Tint', 'Angle', 'Up'):
    entry = u.CustomInput()
    entry.set_editor_property('input_name', pin)
    pins.append(entry)
custom.set_editor_property('inputs', pins)
custom.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT3)
custom.set_editor_property('code', 'return (Angle > 0 && Up < sin(radians(Angle)) ? float3(1, .012, .004) : Tint) * 1.6;')
for source, pin in ((color, 'Tint'), (angle, 'Angle'), (up, 'Up')):
    assert graph.connect_material_expressions(source, '', custom, pin)
n.output(custom, u.MaterialProperty.MP_EMISSIVE_COLOR)
n.output(n.make(u.MaterialExpressionConstant3Vector, constant=u.LinearColor(0, 0, 0, 1)), u.MaterialProperty.MP_BASE_COLOR)
assert assets.save_loaded_asset(mat, False)

# Building parts: a Nanite copy of the unit cube.
path = f'{ROOT}/SM_Block'
if not assets.does_asset_exist(path):
    assert assets.duplicate_asset('/Engine/BasicShapes/Cube', path)
block = assets.load_asset(path)
nanite = block.get_editor_property('nanite_settings')
nanite.set_editor_property('enabled', True)
block.set_editor_property('nanite_settings', nanite)
block.set_material(0, assets.load_asset(f'{ROOT}/M_Paint'))
assert assets.save_loaded_asset(block, False)
