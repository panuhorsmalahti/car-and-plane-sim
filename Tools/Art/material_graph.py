"""Building blocks for materials written as code, and the world state they all read (MPC_World)."""
import unreal as u

ROOT = '/Game/Environment'
assets, graph, P = u.EditorAssetLibrary, u.MaterialEditingLibrary, u.MaterialProperty
tools = u.AssetToolsHelpers.get_asset_tools()
S = u.MaterialSamplerType
F1, F2, F3, F4 = (getattr(u.CustomMaterialOutputType, f'CMOT_FLOAT{n}') for n in (1, 2, 3, 4))
maps = {}

# Set by ASimGameMode::UpdateDaylight and FRainfall every frame.
SCALARS = dict(
    Wetness=0,      # water on open ground, 0 to 1
    Rain=0,         # falling now, 0 to 1
    Dark=0,         # 1 when lamps and windows are lit
)
VECTORS = dict(
    Wind=(3, 1, 0, 0),              # metres a second; W is the strength of gusts
    Shade=(.4, .45, .5, 0),         # light from the sky, for things that light themselves
    Grid=(0, 0, 2000, 0),           # corner and width of the map of roofs around the camera, height it is relative to
    BoxAt=(0, 0, -100000, 0),       # the vehicle around the player: middle, then axes with half sizes
    BoxX=(1, 0, 0, 1), BoxY=(0, 1, 0, 1), BoxZ=(0, 0, 1, 1),
)


def collection():
    path = f'{ROOT}/MPC_World'
    made = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
        'MPC_World', ROOT, u.MaterialParameterCollection, u.MaterialParameterCollectionFactoryNew())
    changed = False
    for prop, kind, wanted in (('scalar_parameters', u.CollectionScalarParameter, SCALARS),
                               ('vector_parameters', u.CollectionVectorParameter, VECTORS)):
        have = list(made.get_editor_property(prop))
        names = {str(h.get_editor_property('parameter_name')) for h in have}
        for name, value in wanted.items():
            if name in names:
                continue
            entry = kind()
            entry.set_editor_property('parameter_name', name)
            entry.set_editor_property('default_value', u.LinearColor(*value) if isinstance(value, tuple) else value)
            have.append(entry)
            changed = True
        made.set_editor_property(prop, have)
    if changed:
        assert assets.save_loaded_asset(made, False)
    return made


state = collection()


class Graph:
    def __init__(self, name, folder=ROOT, usage=(), **props):
        path = f'{folder}/{name}'
        self.mat = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
            name, folder, u.Material, u.MaterialFactoryNew())
        graph.delete_all_material_expressions(self.mat)
        for key, value in props.items():
            self.mat.set_editor_property(key, value)
        for key in usage:
            self.mat.set_editor_property('used_with_' + key, True)
        self.count = 0

    def node(self, cls, **props):
        self.count += 1
        made = graph.create_material_expression(self.mat, getattr(u, 'MaterialExpression' + cls),
                                                -1600 + self.count % 8 * 190, self.count // 8 * 220)
        for key, value in props.items():
            made.set_editor_property(key, value)
        return made

    def link(self, source, target, pin):
        out = ''
        if isinstance(source, tuple):
            source, out = source
        assert graph.connect_material_expressions(source, out, target, pin), (pin, out)

    def code(self, text, kind, **inputs):
        made = self.node('Custom', code=text, output_type=kind)
        pins = []
        for name in inputs:
            pin = u.CustomInput()
            pin.set_editor_property('input_name', name)
            pins.append(pin)
        made.set_editor_property('inputs', pins)
        for name, source in inputs.items():
            self.link(source, made, name)
        return made

    def world(self, name):
        made = self.node('CollectionParameter')
        made.set_editor_property('collection', state)
        made.set_editor_property('parameter_name', name)
        return made

    def scalar(self, name, value):
        return self.node('ScalarParameter', parameter_name=name, default_value=value)

    def color(self, *rgb):
        return self.node('VectorParameter', parameter_name='Color', default_value=u.LinearColor(*rgb, 1))

    def plane(self, size, turn=0.):
        """World coordinates on the ground in units of the picture."""
        world = self.node('WorldPosition')
        flat = self.node('ComponentMask', r=True, g=True, b=False, a=False)
        self.link(world, flat, '')
        uv = self.node('Divide', const_b=size)
        self.link(flat, uv, 'A')
        if not turn:
            return uv
        return self.code(f'float s,c; sincos({turn},s,c); return float2(UV.x*c-UV.y*s,UV.x*s+UV.y*c);', F2, UV=uv)

    def tap(self, texture, uv, kind):
        made = self.node('TextureSample', texture=texture, sampler_type=kind,
                         sampler_source=u.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        self.link(uv, made, 'UVs')
        return made

    def photo(self, surface, uv):
        d, n, m = maps[surface]
        return (self.tap(d, uv, S.SAMPLERTYPE_LINEAR_COLOR), self.tap(n, uv, S.SAMPLERTYPE_NORMAL),
                self.tap(m, uv, S.SAMPLERTYPE_MASKS))

    def box(self, size, where=None):
        """Coordinates on whichever axis plane the surface faces, upright on walls."""
        return self.code('''
float3 A = abs(N);
float3 Q = P/Size;
return A.z > .62 ? Q.xy : A.x > A.y ? float2(Q.y,-Q.z) : float2(Q.x,-Q.z);
''', F2, P=where or self.node('WorldPosition'), N=self.node('VertexNormalWS'), Size=self.node('Constant', r=size))

    def bend(self, relief, strength):
        """World normal from a relief picture laid with box()."""
        return self.code('''
float3 A = abs(N);
float3 U = A.z > .62 || A.x <= A.y ? float3(1,0,0) : float3(0,1,0);
float3 V = A.z > .62 ? float3(0,1,0) : float3(0,0,-1);
return normalize(N*R.z + (U*R.x + V*R.y)*Strength);
''', F3, N=self.node('VertexNormalWS'), R=(relief, 'RGB'), Strength=self.node('Constant', r=strength))

    def out(self, **outputs):
        for name, source in outputs.items():
            pin = ''
            if isinstance(source, tuple):
                source, pin = source
            if isinstance(source, (int, float)):
                source = self.node('Constant', r=source)
            assert graph.connect_material_property(source, pin, getattr(P, 'MP_' + name)), name

    def save(self):
        graph.layout_material_expressions(self.mat)
        assert assets.save_loaded_asset(self.mat, False)
        u.log('PHOTO material ' + self.mat.get_name())
