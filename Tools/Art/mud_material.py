"""Tyre tracks on grass: torn turf and mud with ragged edges on flat instanced quads.

Per-instance custom data 0 is how much the wheel dug in, 0 to 1.
"""
import unreal as u

assets, graph, P = u.EditorAssetLibrary, u.MaterialEditingLibrary, u.MaterialProperty
PATH = '/Game/Environment/M_Mud'
if assets.does_asset_exist(PATH):
    mat = assets.load_asset(PATH)
else:
    mat = u.AssetToolsHelpers.get_asset_tools().create_asset('M_Mud', '/Game/Environment', u.Material, u.MaterialFactoryNew())
graph.delete_all_material_expressions(mat)
mat.set_editor_property('blend_mode', u.BlendMode.BLEND_MASKED)
mat.set_editor_property('used_with_instanced_static_meshes', True)


def node(cls, x, y, **values):
    expr = graph.create_material_expression(mat, cls, x, y)
    for key, value in values.items():
        expr.set_editor_property(key, value)
    return expr


def custom(code, kind, y, **inputs):
    expr = node(u.MaterialExpressionCustom, -400, y, code=NOISE + code, output_type=kind)
    pins = []
    for name in inputs:
        pin = u.CustomInput()
        pin.set_editor_property('input_name', name)
        pins.append(pin)
    expr.set_editor_property('inputs', pins)
    for name, source in inputs.items():
        assert graph.connect_material_expressions(source, '', expr, name), name
    return expr


snow = node(u.MaterialExpressionCollectionParameter, -900, 600, collection=assets.load_asset('/Game/Environment/MPC_World'), parameter_name='Snow')

NOISE = '''
struct FN {
  float Hash(float2 P) { float3 Q = frac(P.xyx*.1031); Q += dot(Q,Q.yzx+33.33); return frac((Q.x+Q.y)*Q.z); }
  float At(float2 P) {
    float2 I = floor(P), F = frac(P); F = F*F*(3-2*F);
    return lerp(lerp(Hash(I),Hash(I+float2(1,0)),F.x),lerp(Hash(I+float2(0,1)),Hash(I+float2(1,1)),F.x),F.y); }
  float Clods(float2 P) { return At(P*.09)*.45+At(P*.27+17)*.33+At(P*.8+5)*.22; }
};
FN Soil;
'''
F1, F3 = u.CustomMaterialOutputType.CMOT_FLOAT1, u.CustomMaterialOutputType.CMOT_FLOAT3
uv = node(u.MaterialExpressionTextureCoordinate, -900, 0)
dug = node(u.MaterialExpressionPerInstanceCustomData, -900, 150, data_index=0)
world = node(u.MaterialExpressionWorldPosition, -900, 300)
wet = node(u.MaterialExpressionScalarParameter, -900, 450, parameter_name='Wetness', default_value=0.)

# The quad is wider than the tyre: a rut in the middle, crushed grass either side, and clods thrown over the edge.
SHAPE = '''
float Off = abs(UV.y*2-1);
float N = Soil.Clods(World.xy), Wide = Soil.At(World.xy*.021+3), Patch = Soil.At(World.xy*.055+41);
// The rut wanders in width, and where the wheel hardly dug in the turf holds together.
float Rut = (.40+.22*Dug+(Wide-.5)*.34)-Off;
float Bare = Rut*2.6+(N-.5)*1.5+(Patch-.62)*(1.9-1.2*Dug)+(Dug-.45)*.8;
'''
mask = custom(SHAPE + '''
float Clod = Soil.At(World.xy*.55+77);
float Crushed = Rut+.16+(Soil.At(World.xy*.9)-.5)*.75+(Patch-.5)*.3;
return max(Bare, max(Crushed*2.2, (Clod-.86+.05*Dug)*8*(1-Off))) > .30 ? 1 : 0;
''', F1, 0, UV=uv, Dug=dug, World=world)
assert graph.connect_material_property(mask, '', P.MP_OPACITY_MASK)

colour = custom(SHAPE + '''
float Fine = Soil.At(World.xy*.35), Big = Soil.At(World.xy*.03+9), Blade = Soil.At(float2(World.x*.9,World.y*.9)+30);
float3 Mud = lerp(float3(.052,.033,.018),float3(.150,.102,.060),saturate(Fine*.6+Big*.5));
// Darkest at the bottom of the rut, dry crumbs on its shoulders.
Mud *= lerp(1.25,.72,saturate(Rut*2.4));
float3 Grass = lerp(float3(.040,.075,.018),float3(.095,.120,.036),Blade)*(.75+.5*Fine);
float3 Soil_ = lerp(Grass,Mud,smoothstep(-.05,.45,Bare+(Blade-.5)*.7))*(1-.42*Wet);
// In snow the wheel leaves a pressed, bluish groove with loose crumbs beside it.
float3 White = lerp(float3(.70,.74,.80),float3(.46,.51,.59),saturate(Rut*2.2))*(.84+.26*Fine);
return lerp(Soil_,White,smoothstep(.2,.5,Snow));
''', F3, 250, Snow=snow, UV=uv, World=world, Dug=dug, Wet=wet)
assert graph.connect_material_property(colour, '', P.MP_BASE_COLOR)

rough = custom('return lerp(.95,.34+.3*Soil.At(World.xy*.2),Wet*Dug);', F1, 500, World=world, Dug=dug, Wet=wet)
assert graph.connect_material_property(rough, '', P.MP_ROUGHNESS)

# Clods and the ridges the tread pushes up.
normal = custom('''
float E = 1.2;
float H = Soil.Clods(World.xy), X = Soil.Clods(World.xy+float2(E,0)), Y = Soil.Clods(World.xy+float2(0,E));
return normalize(float3((H-X)*3,(H-Y)*3,1));
''', F3, 700, World=world)
mat.set_editor_property('tangent_space_normal', False)
assert graph.connect_material_property(normal, '', P.MP_NORMAL)

assert assets.save_loaded_asset(mat, False)
u.log('Mud material saved')
