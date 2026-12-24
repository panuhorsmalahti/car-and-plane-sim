"""Import the R34 clear-coat finish with a linear micro-roughness map."""
from pathlib import Path
import unreal as u

assets = u.EditorAssetLibrary
graph = u.MaterialEditingLibrary
task = u.AssetImportTask()
task.filename = str(Path(__file__).parent / 'Textures/T_R34_Flake.png')
task.destination_path = '/Game/Vehicles/Textures'
task.replace_existing = True
task.automated = True
u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
flake = assets.load_asset('/Game/Vehicles/Textures/T_R34_Flake')
flake.set_editor_property('srgb', False)
flake.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_DEFAULT)
assert assets.save_loaded_asset(flake, False)

name = 'M_R34Paint'
path = '/Game/Vehicles/' + name
mat = assets.load_asset(path) if assets.does_asset_exist(path) else u.AssetToolsHelpers.get_asset_tools().create_asset(
    name, '/Game/Vehicles', u.Material, u.MaterialFactoryNew())
graph.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided', True)
mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_CLEAR_COAT)

def output(node, prop, channel=''):
    assert graph.connect_material_property(node, channel, prop)

def scalar(name, value, y, prop):
    node = graph.create_material_expression(mat, u.MaterialExpressionScalarParameter, -500, y)
    node.set_editor_property('parameter_name', name)
    node.set_editor_property('default_value', value)
    output(node, prop)

tint = graph.create_material_expression(mat, u.MaterialExpressionVectorParameter, -500, -180)
tint.set_editor_property('parameter_name', 'Tint')
tint.set_editor_property('default_value', u.LinearColor(.013, .112, .47, 1))
output(tint, u.MaterialProperty.MP_BASE_COLOR)
scalar('Metal', .42, 0, u.MaterialProperty.MP_METALLIC)
scalar('Rough', .29, 130, u.MaterialProperty.MP_ROUGHNESS)
scalar('Coat', 1., 260, u.MaterialProperty.MP_CUSTOM_DATA0)
sample = graph.create_material_expression(mat, u.MaterialExpressionTextureSample, -500, 400)
sample.set_editor_property('texture', flake)
sample.set_editor_property('sampler_type', u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
output(sample, u.MaterialProperty.MP_CUSTOM_DATA1, 'R')
assert assets.save_loaded_asset(mat, False)
u.log('R34 clear coat saved')
