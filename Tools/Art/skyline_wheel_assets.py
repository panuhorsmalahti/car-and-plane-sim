"""Import wheel maps and build a dedicated tangent-space PBR material."""
from pathlib import Path
import unreal as u

ROOT=Path(__file__).resolve().parents[2]
FOLDER='/Game/Vehicles/Textures'
assets=u.EditorAssetLibrary
graph=u.MaterialEditingLibrary
for p in sorted((ROOT/'Tools/Art/Textures').glob('T_WHEEL_*.png')):
    task=u.AssetImportTask()
    task.filename=str(p)
    task.destination_path=FOLDER
    task.destination_name=p.stem
    task.replace_existing=True
    task.automated=True
    task.save=False
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex=assets.load_asset(FOLDER+'/'+p.stem)
    if not tex:raise RuntimeError('Import failed: '+p.name)
    if p.stem.endswith('_N'):
        tex.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property('srgb',False)
    elif p.stem.endswith('_R'):
        tex.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property('srgb',False)
    else:
        tex.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_BC7)
        tex.set_editor_property('srgb',True)
    assets.save_loaded_asset(tex,False)
name='M_WheelPBR'
path='/Game/Vehicles/'+name
mat=assets.load_asset(path) if assets.does_asset_exist(path) else u.AssetToolsHelpers.get_asset_tools().create_asset(
    name,'/Game/Vehicles',u.Material,u.MaterialFactoryNew())
graph.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided',True)
def node(cls,x,y):
    return graph.create_material_expression(mat,cls,x,y)
def output(expr,prop,out=''):
    assert graph.connect_material_property(expr,out,prop)
def tex_param(label,texture,sampler,y):
    e=node(u.MaterialExpressionTextureSampleParameter2D,-720,y)
    e.set_editor_property('parameter_name',label)
    e.set_editor_property('texture',assets.load_asset(FOLDER+'/'+texture))
    e.set_editor_property('sampler_type',sampler)
    return e
surface=tex_param('Surface','T_WHEEL_SIDE',u.MaterialSamplerType.SAMPLERTYPE_COLOR,-200)
normal=tex_param('NormalMap','T_WHEEL_SIDE_N',u.MaterialSamplerType.SAMPLERTYPE_NORMAL,40)
rough=tex_param('RoughMap','T_WHEEL_SIDE_R',u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR,280)
output(surface,u.MaterialProperty.MP_BASE_COLOR,'RGB')
output(normal,u.MaterialProperty.MP_NORMAL,'RGB')
output(rough,u.MaterialProperty.MP_ROUGHNESS,'R')
metal=node(u.MaterialExpressionScalarParameter,-350,500)
metal.set_editor_property('parameter_name','Metal')
metal.set_editor_property('default_value',0.)
output(metal,u.MaterialProperty.MP_METALLIC)
assert assets.save_loaded_asset(mat,False)
u.log('Wheel PBR textures and material imported')
