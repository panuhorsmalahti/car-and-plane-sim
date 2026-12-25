"""Scenery materials and tree meshes. Run with UnrealEditor-Cmd -run=pythonscript."""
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


grass = texture('T_Grass', False)
grass_n = texture('T_Grass_N', True)
patches = texture('T_Patches', False)
texture('T_Asphalt', False)
texture('T_Asphalt_N', True)
texture('T_Water', False)
water_n = texture('T_Water_N', True)
brick = texture('T_Brick', False)
brick_n = texture('T_Brick_N', True)

# Ground: detail, patches and field-scale variation from one texture, so no tiling shows from the air.
mat = material('M_Ground')
n = Nodes(mat)
world = n.make(u.MaterialExpressionWorldPosition)
plane = n.op(u.MaterialExpressionComponentMask, world, slot_a='', r=True, g=True, b=False, a=False)


def sample(tex, size, kind=u.MaterialSamplerType.SAMPLERTYPE_MASKS):
    uv = n.op(u.MaterialExpressionDivide, plane, const_b=size)
    return n.op(u.MaterialExpressionTextureSample, uv, slot_a='UVs', texture=tex, sampler_type=kind)


def spread(node, low, high):
    lerp = n.make(u.MaterialExpressionLinearInterpolate, const_a=low, const_b=high)
    assert graph.connect_material_expressions(node, 'R', lerp, 'Alpha')
    return lerp


detail = spread(sample(grass, 260.), .25, 1.75)
patch = spread(sample(patches, 4700.), .72, 1.28)
field = sample(patches, 61000.)
tone = n.op(u.MaterialExpressionMultiply, detail, patch)
tone = n.op(u.MaterialExpressionMultiply, tone, spread(field, .25, 1.35))
color = n.make(u.MaterialExpressionVectorParameter, parameter_name='Color',
               default_value=u.LinearColor(.08, .18, .045, 1))
# Drier, yellower ground where the large pattern is bright.
dry = n.make(u.MaterialExpressionScalarParameter, parameter_name='Dry', default_value=1.)
amount = n.op(u.MaterialExpressionSubtract, field, out_a='R', slot_a='A', const_b=.46)
amount = n.op(u.MaterialExpressionMultiply, amount, const_b=4.)
amount = n.op(u.MaterialExpressionSaturate, amount, slot_a='')
amount = n.op(u.MaterialExpressionMultiply, amount, dry)
straw = n.op(u.MaterialExpressionMultiply, color,
             n.make(u.MaterialExpressionConstant3Vector, constant=u.LinearColor(1.45, 1.12, .8, 1)))
hue = n.make(u.MaterialExpressionLinearInterpolate)
for source, slot in ((color, 'A'), (straw, 'B'), (amount, 'Alpha')):
    assert graph.connect_material_expressions(source, '', hue, slot)
n.output(n.op(u.MaterialExpressionMultiply, hue, tone), u.MaterialProperty.MP_BASE_COLOR)
n.output(sample(grass_n, 260., u.MaterialSamplerType.SAMPLERTYPE_NORMAL), u.MaterialProperty.MP_NORMAL, 'RGB')
n.output(n.make(u.MaterialExpressionConstant, r=.92), u.MaterialProperty.MP_ROUGHNESS)
n.output(n.make(u.MaterialExpressionConstant, r=.18), u.MaterialProperty.MP_SPECULAR)
mat.set_editor_property('two_sided', True)
assert assets.save_loaded_asset(mat, False)

# Foliage and bark, each tree instance a slightly different shade.
looks = dict(Needles=((.022, .072, .030), True), Leaves=((.055, .125, .022), True),
             Bark=((.16, .085, .045), False), BirchBark=((.62, .60, .53), False))
made = {}
for slot, (rgb, leafy) in looks.items():
    mat = material(f'M_Tree{slot}')
    n = Nodes(mat)
    color = n.make(u.MaterialExpressionConstant3Vector, constant=u.LinearColor(*rgb, 1))
    pick = n.make(u.MaterialExpressionPerInstanceRandom)
    shade = n.make(u.MaterialExpressionLinearInterpolate, const_a=.7, const_b=1.4)
    assert graph.connect_material_expressions(pick, '', shade, 'Alpha')
    tinted = n.op(u.MaterialExpressionMultiply, color, shade)
    if not leafy:
        # Bands of darker and lighter bark up the trunk.
        local = n.make(u.MaterialExpressionLocalPosition)
        band = n.op(u.MaterialExpressionNoise, n.op(u.MaterialExpressionMultiply, local,
                    n.make(u.MaterialExpressionConstant3Vector, constant=u.LinearColor(.12, .12, .55, 1))),
                    slot_a='', scale=1., levels=1, output_min=.25 if slot == 'BirchBark' else .6,
                    output_max=1.25)
        tinted = n.op(u.MaterialExpressionMultiply, tinted, band)
    n.output(tinted, u.MaterialProperty.MP_BASE_COLOR)
    n.output(n.make(u.MaterialExpressionConstant, r=.85), u.MaterialProperty.MP_ROUGHNESS)
    n.output(n.make(u.MaterialExpressionConstant, r=.15), u.MaterialProperty.MP_SPECULAR)
    if leafy:
        mat.set_editor_property('two_sided', True)
        mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        through = n.op(u.MaterialExpressionMultiply, tinted, const_b=.9)
        n.output(through, u.MaterialProperty.MP_SUBSURFACE_COLOR)
        # Keep the authored crown normal on back faces too.
        sign = n.make(u.MaterialExpressionTwoSidedSign)
        flat = n.make(u.MaterialExpressionConstant2Vector, r=0., g=0.)
        normal = n.op(u.MaterialExpressionAppendVector, flat, sign)
        n.output(normal, u.MaterialProperty.MP_NORMAL)
    mat.set_editor_property('used_with_instanced_static_meshes', True)
    mat.set_editor_property('used_with_nanite', True)
    assert assets.save_loaded_asset(mat, False)
    made[slot] = mat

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


# Water: two sets of ripples crossing each other, mirror-like between them.
mat, n, world, color = surface('M_Water')
plane = mask(n, world, r=True, g=True)


def ripple(size, x, y):
    uv = n.op(u.MaterialExpressionDivide, plane, const_b=size)
    moving = n.op(u.MaterialExpressionPanner, uv, slot_a='Coordinate', speed_x=x, speed_y=y)
    return tap(n, water_n, moving, u.MaterialSamplerType.SAMPLERTYPE_NORMAL)


both = n.op(u.MaterialExpressionAdd, ripple(1900., .021, .008), ripple(700., -.013, .027), out_a='RGB', out_b='RGB')
n.output(n.op(u.MaterialExpressionNormalize, both, slot_a=''), u.MaterialProperty.MP_NORMAL)
n.output(n.op(u.MaterialExpressionMultiply, color, const_b=.55), u.MaterialProperty.MP_BASE_COLOR)
constant(n, .16, u.MaterialProperty.MP_ROUGHNESS)
# Low enough that the pale horizon does not turn the lake white at eye level.
constant(n, .03, u.MaterialProperty.MP_SPECULAR)
mat.set_editor_property('two_sided', True)
assert assets.save_loaded_asset(mat, False)

# Brick walls, projected along whichever horizontal axis the wall runs.
mat, n, world, color = surface('M_Brick')
along = n.op(u.MaterialExpressionAdd, mask(n, world, r=True), mask(n, world, g=True))
uv = n.op(u.MaterialExpressionAppendVector, along, mask(n, world, b=True))
uv = n.op(u.MaterialExpressionDivide, uv, const_b=100.)
face = tap(n, brick, uv, u.MaterialSamplerType.SAMPLERTYPE_MASKS)
tone = n.make(u.MaterialExpressionLinearInterpolate, const_a=.1, const_b=1.9)
assert graph.connect_material_expressions(face, 'R', tone, 'Alpha')
n.output(n.op(u.MaterialExpressionMultiply, color, tone), u.MaterialProperty.MP_BASE_COLOR)
n.output(tap(n, brick_n, uv, u.MaterialSamplerType.SAMPLERTYPE_NORMAL), u.MaterialProperty.MP_NORMAL, 'RGB')
constant(n, .88, u.MaterialProperty.MP_ROUGHNESS)
constant(n, .2, u.MaterialProperty.MP_SPECULAR)
assert assets.save_loaded_asset(mat, False)

# Window glass: dark, sharp sky reflection, each pane a slightly different shade.
mat, n, world, color = surface('M_Glazing')
cell = n.op(u.MaterialExpressionFloor, n.op(u.MaterialExpressionDivide, world,
            n.make(u.MaterialExpressionConstant3Vector, constant=u.LinearColor(130, 130, 320, 1))), slot_a='')
pick = n.op(u.MaterialExpressionNoise, cell, slot_a='', scale=1., levels=1, output_min=.35, output_max=1.8)
n.output(n.op(u.MaterialExpressionMultiply, color, pick), u.MaterialProperty.MP_BASE_COLOR)
constant(n, .05, u.MaterialProperty.MP_ROUGHNESS)
constant(n, .75, u.MaterialProperty.MP_METALLIC)
assert assets.save_loaded_asset(mat, False)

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

# Building parts: a Nanite copy of the unit cube with a plain tinted finish.
mat, n, world, color = surface('M_Paint')
mat.set_editor_property('used_with_nanite', True)
n.output(color, u.MaterialProperty.MP_BASE_COLOR)
constant(n, .72, u.MaterialProperty.MP_ROUGHNESS)
assert assets.save_loaded_asset(mat, False)
for name in ('M_Brick', 'M_Glazing'):
    other = assets.load_asset(f'{ROOT}/{name}')
    other.set_editor_property('used_with_nanite', True)
    assert assets.save_loaded_asset(other, False)
path = f'{ROOT}/SM_Block'
if not assets.does_asset_exist(path):
    assert assets.duplicate_asset('/Engine/BasicShapes/Cube', path)
block = assets.load_asset(path)
nanite = block.get_editor_property('nanite_settings')
nanite.set_editor_property('enabled', True)
block.set_editor_property('nanite_settings', nanite)
block.set_material(0, assets.load_asset(f'{ROOT}/M_Paint'))
assert assets.save_loaded_asset(block, False)
