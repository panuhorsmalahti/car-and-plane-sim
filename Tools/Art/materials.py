"""Run with UnrealEditor-Cmd -run=pythonscript -script=<absolute path>."""
import unreal as u

graph = u.MaterialEditingLibrary
assets = u.EditorAssetLibrary
props = u.MaterialProperty

for name, glazing in [('M_Coachwork', False), ('M_Window', True)]:
    path = '/Game/Vehicles/' + name
    mat = assets.load_asset(path) if assets.does_asset_exist(path) else u.AssetToolsHelpers.get_asset_tools().create_asset(
        name, '/Game/Vehicles', u.Material, u.MaterialFactoryNew())
    graph.delete_all_material_expressions(mat)
    mat.set_editor_property('two_sided', True)

    def node(cls, x, y):
        return graph.create_material_expression(mat, cls, x, y)

    def param(label, value, y):
        expr = node(u.MaterialExpressionScalarParameter, -480, y)
        expr.set_editor_property('parameter_name', label)
        expr.set_editor_property('default_value', value)
        return expr

    def wire(a, b, slot):
        assert graph.connect_material_expressions(a, '', b, slot)

    def output(expr, prop):
        assert graph.connect_material_property(expr, '', prop)

    tint = node(u.MaterialExpressionVectorParameter, -800, -280)
    tint.set_editor_property('parameter_name', 'Tint')
    tint.set_editor_property('default_value', u.LinearColor(0.15, 0.18, 0.21, 1))
    output(tint, props.MP_BASE_COLOR)
    output(param('Metal', 0., -50), props.MP_METALLIC)
    output(param('Rough', 0.32, 90), props.MP_ROUGHNESS)
    if glazing:
        mat.set_editor_property('blend_mode', u.BlendMode.BLEND_TRANSLUCENT)
        mat.set_editor_property('translucency_lighting_mode', u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
        angle = node(u.MaterialExpressionFresnel, -750, 510)
        lerp = node(u.MaterialExpressionLinearInterpolate, -230, 430)
        lerp.set_editor_property('const_b', 0.86)
        wire(param('Density', 0.18, 320), lerp, 'A')
        wire(angle, lerp, 'Alpha')
        output(lerp, props.MP_OPACITY)
    else:
        glow = node(u.MaterialExpressionMultiply, -210, 230)
        wire(tint, glow, 'A')
        wire(param('Glow', 0., 240), glow, 'B')
        output(glow, props.MP_EMISSIVE_COLOR)
    # Let the game compile only the shaders it needs when the saved material loads.
    assert assets.save_loaded_asset(mat, False)
    u.log('Vehicle material saved ' + name)
