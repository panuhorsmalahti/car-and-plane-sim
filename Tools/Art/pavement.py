"""Broad low spots gather water first on the fixed Helsinki pavement mesh."""
import unreal as u
graph = u.MaterialEditingLibrary
assets = u.EditorAssetLibrary
name = 'M_Pavement'
path = '/Game/Environment/' + name
mat = assets.load_asset(path) if assets.does_asset_exist(path) else u.AssetToolsHelpers.get_asset_tools().create_asset(
    name,'/Game/Environment',u.Material,u.MaterialFactoryNew())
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
noise.set_editor_property('scale',0.003)
noise.set_editor_property('turbulence',False)
noise.set_editor_property('output_min',0.)
noise.set_editor_property('output_max',1.)
link(surface,noise,'')

wet = create(u.MaterialExpressionScalarParameter,-920,0)
wet.set_editor_property('parameter_name','Wetness')
wet.set_editor_property('default_value',0.)
pool = create(u.MaterialExpressionMultiply,-680,110)
link(noise,pool,'A')
link(wet,pool,'B')
boost = create(u.MaterialExpressionMultiply,-470,100)
boost.set_editor_property('const_b',1.65)
link(pool,boost,'A')
mask = create(u.MaterialExpressionSaturate,-250,130)
link(boost,mask,'')
rough = create(u.MaterialExpressionLinearInterpolate,-30,230)
rough.set_editor_property('const_a',.81)
rough.set_editor_property('const_b',.08)
link(mask,rough,'Alpha')
output(rough,u.MaterialProperty.MP_ROUGHNESS)
# Aggregate grain and patched-over variation in world space.
world = create(u.MaterialExpressionWorldPosition,-1240,-520)
plane = create(u.MaterialExpressionComponentMask,-1060,-520)
for channel, used in (('r',True),('g',True),('b',False),('a',False)):
    plane.set_editor_property(channel,used)
link(world,plane,'')

def sample(name,size,kind,y):
    uv = create(u.MaterialExpressionDivide,-880,y)
    uv.set_editor_property('const_b',size)
    link(plane,uv,'A')
    tap = create(u.MaterialExpressionTextureSample,-700,y)
    tap.set_editor_property('texture',assets.load_asset('/Game/Environment/'+name))
    tap.set_editor_property('sampler_type',kind)
    link(uv,tap,'UVs')
    return tap

def spread(tap,low,high,y):
    node = create(u.MaterialExpressionLinearInterpolate,-480,y)
    node.set_editor_property('const_a',low)
    node.set_editor_property('const_b',high)
    assert graph.connect_material_expressions(tap,'R',node,'Alpha')
    return node

masks = u.MaterialSamplerType.SAMPLERTYPE_MASKS
grain = spread(sample('T_Asphalt',220.,masks,-520),.35,1.65,-520)
worn = spread(sample('T_Asphalt',3100.,masks,-700),.6,1.4,-700)
mix = create(u.MaterialExpressionMultiply,-300,-600)
link(grain,mix,'A')
link(worn,mix,'B')
relief = sample('T_Asphalt_N',220.,u.MaterialSamplerType.SAMPLERTYPE_NORMAL,-900)
assert graph.connect_material_property(relief,'RGB',u.MaterialProperty.MP_NORMAL)
tone = create(u.MaterialExpressionLinearInterpolate,-30,-90)
tone.set_editor_property('const_a',1.)
tone.set_editor_property('const_b',.32)
link(mask,tone,'Alpha')
color = create(u.MaterialExpressionVectorParameter,-30,-360)
color.set_editor_property('parameter_name','Color')
color.set_editor_property('default_value',u.LinearColor(.05,.06,.07,1.))
albedo = create(u.MaterialExpressionMultiply,220,-220)
grit = create(u.MaterialExpressionMultiply,90,-260)
link(color,grit,'A')
link(mix,grit,'B')
link(grit,albedo,'A')
link(tone,albedo,'B')
output(albedo,u.MaterialProperty.MP_BASE_COLOR)
assert assets.save_loaded_asset(mat,False)
