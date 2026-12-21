"""Generate the live rear-view mirror material in a headless Unreal commandlet."""
import unreal as u
graph = u.MaterialEditingLibrary
assets = u.EditorAssetLibrary
name = 'M_RearView'
path = '/Game/Vehicles/' + name
mat = assets.load_asset(path) if assets.does_asset_exist(path) else u.AssetToolsHelpers.get_asset_tools().create_asset(
    name,'/Game/Vehicles',u.Material,u.MaterialFactoryNew())
graph.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided',True)
mat.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
node = graph.create_material_expression(mat,u.MaterialExpressionTextureSampleParameter2D,-420,0)
node.set_editor_property('parameter_name','Road')
node.set_editor_property('texture',u.load_asset('/Engine/EngineResources/DefaultTexture.DefaultTexture'))
assert graph.connect_material_property(node,'RGB',u.MaterialProperty.MP_EMISSIVE_COLOR)
assert assets.save_loaded_asset(mat,False)
u.log('Vehicle material saved '+name)
