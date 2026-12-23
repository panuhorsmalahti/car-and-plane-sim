"""Generate the live HDR mirror glass material in an Unreal commandlet."""
from pathlib import Path
import unreal as u

graph = u.MaterialEditingLibrary
assets = u.EditorAssetLibrary
root = Path(__file__).resolve().parents[2]
task = u.AssetImportTask()
task.filename = str(root/'Tools/Art/Textures/T_MIRROR_FALLBACK.png')
task.destination_path = '/Game/Vehicles/Textures'
task.replace_existing = True
task.automated = True
task.save = True
u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
fallback = assets.load_asset('/Game/Vehicles/Textures/T_MIRROR_FALLBACK')
fallback.set_editor_property('srgb',False)
assert assets.save_loaded_asset(fallback,False)

name = 'M_RearView'
path = '/Game/Vehicles/' + name
mat = assets.load_asset(path) if assets.does_asset_exist(path) else u.AssetToolsHelpers.get_asset_tools().create_asset(
    name,'/Game/Vehicles',u.Material,u.MaterialFactoryNew())
graph.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided',False)
mat.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
node = graph.create_material_expression(mat,u.MaterialExpressionTextureSampleParameter2D,-620,0)
node.set_editor_property('parameter_name','Road')
node.set_editor_property('texture',fallback)
node.set_editor_property('sampler_type',u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
reflectance = graph.create_material_expression(mat,u.MaterialExpressionScalarParameter,-620,240)
reflectance.set_editor_property('parameter_name','Reflectance')
reflectance.set_editor_property('default_value',.91)
tint = graph.create_material_expression(mat,u.MaterialExpressionConstant3Vector,-620,360)
tint.set_editor_property('constant',u.LinearColor(.94,.97,.99,1))
gain = graph.create_material_expression(mat,u.MaterialExpressionMultiply,-340,180)
assert graph.connect_material_expressions(reflectance,'',gain,'A')
assert graph.connect_material_expressions(tint,'',gain,'B')
color = graph.create_material_expression(mat,u.MaterialExpressionMultiply,-140,0)
assert graph.connect_material_expressions(node,'RGB',color,'A')
assert graph.connect_material_expressions(gain,'',color,'B')
assert graph.connect_material_property(color,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
assert assets.save_loaded_asset(mat,False)
u.log('Vehicle material saved '+name)
