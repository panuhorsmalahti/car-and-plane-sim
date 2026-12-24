"""Non-sliding leather and moulded polymer grain in mesh-local centimetres."""
import unreal as u
graph = u.MaterialEditingLibrary
assets = u.EditorAssetLibrary
name = 'M_Trim'
path = '/Game/Vehicles/' + name
mat = assets.load_asset(path) if assets.does_asset_exist(path) else u.AssetToolsHelpers.get_asset_tools().create_asset(
    name,'/Game/Vehicles',u.Material,u.MaterialFactoryNew())
graph.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided',True)

def create(cls,x,y):
    return graph.create_material_expression(mat,cls,x,y)

def link(a,b,slot):
    assert graph.connect_material_expressions(a,'',b,slot),slot

def output(expr,prop):
    assert graph.connect_material_property(expr,'',prop)

surface = create(u.MaterialExpressionLocalPosition,-1240,260)
noise = create(u.MaterialExpressionNoise,-935,260)
noise.set_editor_property('levels',2)
noise.set_editor_property('scale',3.6)
noise.set_editor_property('turbulence',False)
noise.set_editor_property('output_min',-.21)
noise.set_editor_property('output_max',.21)
link(surface,noise,'')
# Cabins with fine-grained trim turn the variation down per finish.
strength = create(u.MaterialExpressionScalarParameter,-935,520)
strength.set_editor_property('parameter_name','Grain')
strength.set_editor_property('default_value',1.)
grain = create(u.MaterialExpressionMultiply,-720,260)
link(noise,grain,'A')
link(strength,grain,'B')
variation = create(u.MaterialExpressionAdd,-580,50)
variation.set_editor_property('const_b',1.)
link(grain,variation,'A')
color = create(u.MaterialExpressionVectorParameter,-590,-230)
color.set_editor_property('parameter_name','Tint')
color.set_editor_property('default_value',u.LinearColor(.08,.07,.07,1.))
albedo = create(u.MaterialExpressionMultiply,-210,-120)
link(color,albedo,'A')
link(variation,albedo,'B')
output(albedo,u.MaterialProperty.MP_BASE_COLOR)
rough = create(u.MaterialExpressionScalarParameter,-590,440)
rough.set_editor_property('parameter_name','Rough')
rough.set_editor_property('default_value',.55)
mix = create(u.MaterialExpressionSubtract,-210,320)
link(rough,mix,'A')
link(grain,mix,'B')
output(mix,u.MaterialProperty.MP_ROUGHNESS)
assert assets.save_loaded_asset(mat,False)
u.log('Vehicle material saved '+name)
