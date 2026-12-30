"""The see-through car of the quickest lap: a pale blue shell drawn on every other dot, brighter towards its edges."""
import unreal as u

assets, graph, P = u.EditorAssetLibrary, u.MaterialEditingLibrary, u.MaterialProperty
PATH = '/Game/Vehicles/M_Ghost'
if assets.does_asset_exist(PATH):
    mat = assets.load_asset(PATH)
else:
    mat = u.AssetToolsHelpers.get_asset_tools().create_asset('M_Ghost', '/Game/Vehicles', u.Material, u.MaterialFactoryNew())
graph.delete_all_material_expressions(mat)
mat.set_editor_property('blend_mode', u.BlendMode.BLEND_MASKED)
mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property('used_with_nanite', True)
solid = graph.create_material_expression(mat, u.MaterialExpressionScalarParameter, -900, 200)
solid.set_editor_property('parameter_name', 'Solid')
solid.set_editor_property('default_value', 1.)
rim = graph.create_material_expression(mat, u.MaterialExpressionFresnel, -900, 0)
rim.set_editor_property('exponent', 2.5)
eye = graph.create_material_expression(mat, u.MaterialExpressionEyeAdaptationInverse, -900, 350)


def custom(code, kind, y, **inputs):
    expr = graph.create_material_expression(mat, u.MaterialExpressionCustom, -500, y)
    expr.set_editor_property('code', code)
    expr.set_editor_property('output_type', kind)
    pins = []
    for name in inputs:
        pin = u.CustomInput()
        pin.set_editor_property('input_name', name)
        pins.append(pin)
    expr.set_editor_property('inputs', pins)
    for name, source in inputs.items():
        assert graph.connect_material_expressions(source, '', expr, name), name
    return expr


K = u.CustomMaterialOutputType
glow = custom('return lerp(float3(.03,.10,.22),float3(.45,.75,1.),Rim)*Eye;', K.CMOT_FLOAT3, 0, Rim=rim, Eye=eye)
assert graph.connect_material_property(glow, '', P.MP_EMISSIVE_COLOR)
# Which dots are drawn changes every frame, and the anti-aliasing blends them.
mask = custom('''float2 Dot = Parameters.SvPosition.xy+5.588238*(View.StateFrameIndexMod8);
return (.22+.6*Rim)*Solid > frac(52.9829189*frac(dot(Dot,float2(.06711056,.00583715)))) ? 1 : 0;''', K.CMOT_FLOAT1, 200, Rim=rim, Solid=solid)
assert graph.connect_material_property(mask, '', P.MP_OPACITY_MASK)
assert assets.save_loaded_asset(mat, False)
u.log('Ghost material saved')
