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
# Pebbled grain without UVs or tangents: the height map is projected along the
# local axes and the normal is bent by its screen-space slope.
mat.set_editor_property('tangent_space_normal',False)
specular = create(u.MaterialExpressionScalarParameter,-590,600)
specular.set_editor_property('parameter_name','Specular')
specular.set_editor_property('default_value',.5)
output(specular,u.MaterialProperty.MP_SPECULAR)
bump = create(u.MaterialExpressionScalarParameter,-900,760)
bump.set_editor_property('parameter_name','Bump')
bump.set_editor_property('default_value',0.)
texture = create(u.MaterialExpressionTextureObject,-900,900)
texture.set_editor_property('texture',assets.load_asset('/Game/Vehicles/Textures/T_R34_GRAIN'))
texture.set_editor_property('sampler_type',u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
local = create(u.MaterialExpressionLocalPosition,-900,1040)
world = create(u.MaterialExpressionWorldPosition,-900,1160)
normal = create(u.MaterialExpressionVertexNormalWS,-900,1280)
grain_normal = create(u.MaterialExpressionCustom,-420,900)
inputs = []
for label in ('Grain','Local','World','Normal','Depth'):
    pin = u.CustomInput()
    pin.set_editor_property('input_name',label)
    inputs.append(pin)
grain_normal.set_editor_property('inputs',inputs)
grain_normal.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT3)
grain_normal.set_editor_property('code',"""
float3 N = normalize(Normal);
float3 P = Local / 4.0;
float3 w = abs(normalize(cross(ddx(Local), ddy(Local))));
w = pow(w, 4.0);
w /= w.x + w.y + w.z + 1e-5;
float h = w.x * Grain.Sample(GrainSampler, P.yz).r
        + w.y * Grain.Sample(GrainSampler, P.xz).r
        + w.z * Grain.Sample(GrainSampler, P.xy).r;
// Fade the relief before its pebbles get smaller than a pixel, or they turn into moire.
float texels = 512.0 * max(length(ddx(P)), length(ddy(P)));
h *= Depth * saturate(1.7 - texels * 0.28);
float3 px = ddx(World), py = ddy(World);
float3 r1 = cross(py, N), r2 = cross(N, px);
float det = dot(px, r1);
float3 slope = sign(det) * (ddx(h) * r1 + ddy(h) * r2);
return normalize(abs(det) * N - slope);
""")
for source,pin in ((texture,'Grain'),(local,'Local'),(world,'World'),(normal,'Normal'),(bump,'Depth')):
    link(source,grain_normal,pin)
output(grain_normal,u.MaterialProperty.MP_NORMAL)
assert assets.save_loaded_asset(mat,False)
u.log('Vehicle material saved '+name)
