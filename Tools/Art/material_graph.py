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
    Pools=0,        # how far rain has filled the hollows, 0 to 1
    Snow=0,         # cover on open ground
    RoadSnow=0,     # cover on roads, which are ploughed
    Ice=0,          # on the low spots of roads
    Gold=0,         # autumn colours of the birches
    Bare=0,         # how leafless they are
    Faded=0,        # how much of its green the grass has lost
    Dark=0,         # 1 when lamps and windows are lit
    Lamp=1,         # what is left of the light of a lamp for an eye used to the light of the hour (FEyesight)
    Overcast=0,     # how closed the cloud layer is, 0 to 1
    Aloft=0,        # 0 under the photographed sky, 1 among real clouds
)
VECTORS = dict(
    Wind=(3, 1, 0, 0),              # metres a second; W is the strength of gusts
    Shade=(.4, .45, .5, 0),         # light from the sky, for things that light themselves
    Drift=(0, 0, 0, 0),             # how far the clouds have moved, in cm
    SunWay=(0, 0, 1, 0),            # towards the light
    Shadow=(150000, 0, 0, 0),       # height the cloud shade falls from, and how dark it is
    Grid=(0, 0, 10240, 0),           # corner and width of the map of roofs around the camera, height it is relative to
    BoxAt=(0, 0, -100000, 0),       # the vehicle around the player: middle, then axes with half sizes
    BlastAt=(0, 0, 0, 0),           # between the engines of a jet near the ground, and how hard it blows
    BlastWay=(-1, 0, 0, 1000),      # the way it blows, and how far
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


def roof_map():
    """Height of whatever is highest over each square around the camera, drawn by FRainfall. Rain stops there."""
    path = f'{ROOT}/T_Roofs'
    made = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
        'T_Roofs', ROOT, u.TextureRenderTarget2D, u.TextureRenderTargetFactoryNew())
    for key, value in dict(size_x=128, size_y=128, render_target_format=u.TextureRenderTargetFormat.RTF_R32F,
                           clear_color=u.LinearColor(-100000, 0, 0, 0), address_x=u.TextureAddress.TA_CLAMP,
                           address_y=u.TextureAddress.TA_CLAMP, auto_generate_mips=False).items():
        made.set_editor_property(key, value)
    assert assets.save_loaded_asset(made, False)
    return made


roofs = roof_map()


def weather_map():
    """How closed the clouds are over each square of the region, drawn by ASimGameMode::MapClouds."""
    path = f'{ROOT}/T_Weather'
    made = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
        'T_Weather', ROOT, u.TextureRenderTarget2D, u.TextureRenderTargetFactoryNew())
    for key, value in dict(size_x=32, size_y=32, render_target_format=u.TextureRenderTargetFormat.RTF_R32F, clear_color=u.LinearColor(0, 0, 0, 0),
                           address_x=u.TextureAddress.TA_CLAMP, address_y=u.TextureAddress.TA_CLAMP, auto_generate_mips=False).items():
        made.set_editor_property(key, value)
    assert assets.save_loaded_asset(made, False)
    return made


weather = weather_map()
# Water on a surface: how much there is, given which way it faces, and what that does to its colour and gloss.
SOAK = '''
struct FWater
{
  float On(float3 N,float Wet,float Open) { return Wet*Open*lerp(.40,1,saturate(N.z*1.4))*smoothstep(-.35,.05,N.z); }
  float Hash(float2 P) { float3 Q = frac(float3(P.xyx)*.1031); Q += dot(Q,Q.yzx+33.33); return frac((Q.x+Q.y)*Q.z); }
  // Rings where drops land, as a slope. Each square has one drop at a time, never twice in the same place.
  float2 Rings(float2 P,float T,float Rain)
  {
    float2 Sum = 0;
    for (int I=0; I<3; ++I)
    {
      float2 Q = P/(17+I*6)+I*float2(3.7,8.1), Cell = floor(Q);
      float Own = Hash(Cell+I*17), Clock = T*(1.35+.3*I)+Own*7, Turn = floor(Clock), Age = frac(Clock);
      float2 Mid = .3+.4*float2(Hash(Cell+Turn*1.7),Hash(Cell+Turn*2.3+9));
      float2 D = frac(Q)-Mid; float R = length(D)+1e-4;
      float Wave = sin((R-Age*.42)*70)*smoothstep(.075,.0,abs(R-Age*.38))*(1-Age)*(1-Age);
      Sum += D/R*Wave*step(Hash(Cell*1.3+Turn),Rain*.95);
    }
    return Sum;
  }
};
FWater Water;
'''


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
        self.count, self.outs, self.cold = 0, {}, None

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

    def open(self, where=None):
        """1 under the sky, 0 under a roof."""
        where = where or self.node('WorldPosition')
        grid = self.world('Grid')
        uv = self.code('return (P.xy-G.xy)/G.z;', F2, P=where, G=grid)
        roof = self.node('TextureSample', texture=roofs, sampler_type=S.SAMPLERTYPE_LINEAR_COLOR,
                         sampler_source=u.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS, mip_value_mode=u.TextureMipValueMode.TMVM_MIP_LEVEL)
        self.link(uv, roof, 'UVs')
        self.link(self.node('Constant', r=0), roof, 'MipLevel')
        return self.code('return any(abs(UV-.5)>.49) ? 1 : 1-saturate((Roof-(P.z-G.w)-30)/40);', F1, UV=uv, Roof=(roof, 'R'), P=where, G=grid)

    def soak(self, normal=None):
        """How much water lies on this point, 0 to 1."""
        return self.code(SOAK + 'return Water.On(N,Wet,Open);', F1, N=normal or self.node('VertexNormalWS'), Wet=self.world('Wetness'), Open=self.open())

    def soaked(self, color, rough, water, porous, gloss, specular):
        """Outputs for a surface under rain: porous ones darken, and all of them shine."""
        if isinstance(rough, float):
            rough = self.node('Constant', r=rough)
        self.out(BASE_COLOR=self.code(f'return Old*lerp(1,{1-porous},saturate(W*1.25));', F3, Old=color, W=water),
                 ROUGHNESS=self.code(f'return lerp(Old,min(Old,{gloss}),saturate(W*1.1));', F1, Old=rough, W=water),
                 SPECULAR=self.code(f'return lerp({specular},.5,W);', F1, W=water))

    def exact(self):
        """Place and normal in the mesh's own axes, in cm. LocalPosition is worked out from the place in the world, and rounds
        to about a third of a millimetre at the airport: too coarse for grain, which then breaks up into dashes."""
        made = []
        for name in ('PreSkinnedPosition', 'PreSkinnedNormal'):
            across = self.node('VertexInterpolator')
            self.link(self.node(name), across, '')
            made.append(across)
        return made

    def nearby(self):
        """How open each point is to the light, 0 to 1, and the way it comes in, in the mesh's own axes (zero if unknown).
        FVehicleArt::Occlusion bakes both into the vertex colours; red is crash damage."""
        shade = self.node('VertexColor')
        way = self.code('''
if (B>.998 && A>.998) return 0;
float2 O = float2(B,A)*2-1; float3 D = float3(O,1-abs(O.x)-abs(O.y));
if (D.z<0) D.xy = (1-abs(D.yx))*float2(D.x<0 ? -1 : 1,D.y<0 ? -1 : 1);
return normalize(D);
''', F3, B=(shade, 'B'), A=(shade, 'A'))
        return (shade, 'G'), way

    def lean(self, foot, tall):
        """Which way grass and plants are pushed from upright, in xy, and in z how far down, 0 to 1 (FTrodden). Tall ones also bend under a car."""
        picture = self.node('TextureObjectParameter', parameter_name='Trod', texture=assets.load_asset('/Game/Vehicles/Textures/T_R34_GRAIN'),
                            sampler_type=S.SAMPLERTYPE_LINEAR_COLOR)
        return self.code('''
float2 Push = 0;
if (On>.5)
{
  float2 Off = abs(P.xy-Eye.xy);
  float4 T = Pic.SampleLevel(PicSampler,frac(P.xy/6400),0);
  float Down = %s*saturate((2800-max(Off.x,Off.y))/300);
  Push = normalize(T.rg*2-1+1e-4)*Down;
}
if (At.w>.01)
{
  // Two jets side by side. They spread, reach the ground some metres behind the engines and die away; the blades beat in them.
  float3 Q = P-At.xyz; float Along = dot(Q.xy,Way.xy), Wide = 170+max(Along,0)*.13;
  float Aside = (abs(dot(Q.xy,float2(-Way.y,Way.x)))-575)/Wide;
  float Blow = At.w*exp(-Aside*Aside)*saturate((Along-150)/900)*saturate(1.15-Along/Way.w)*saturate(1.6-abs(Q.z)/Wide);
  float Beat = .78+.16*sin(T1*31+Along*.021+P.y*.05)+.10*sin(T1*47+P.x*.083);
  Push += Way.xy*Blow*Beat;
}
float Much = length(Push);
return Much<.004 ? 0 : float3(Push/Much,saturate(Much));
''' % ('max(T.b,T.a)' if tall else 'T.b'), F3, P=foot, Eye=self.node('CameraPositionWS'), On=self.scalar('Trodden', 0.), Pic=picture,
                         At=self.world('BlastAt'), Way=self.world('BlastWay'), T1=self.node('Time'))

    def scalar(self, name, value):
        return self.node('ScalarParameter', parameter_name=name, default_value=value)

    def color(self, *rgb):
        return self.node('VectorParameter', parameter_name='Color', default_value=u.LinearColor(*rgb, 1))

    def plane(self, size, turn=0., shift=None):
        """World coordinates on the ground in units of the picture, moved by so many centimetres."""
        world = self.node('WorldPosition')
        if shift:
            world = self.code('return P+float3(S.xy,0);', F3, P=world, S=shift)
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
            self.outs[name] = (source, pin)

    def seasons(self, kind, woods=None):
        """Winter and autumn on top of what the material looks like in summer. Call it last, before save(). woods: how much of the ground is hidden under trees.
        'ground' fades and is covered, 'wall' holds snow where it is flat, 'leaf' and 'birch' are crowns, 'plant' is undergrowth."""
        normal, snow = self.node('VertexNormalWS'), self.world('Snow')
        crown = kind in ('leaf', 'birch', 'grove', 'plant')
        drift = (self.tap(assets.load_asset(f'{ROOT}/T_Patches'), self.box(210.) if kind == 'wall' else self.plane(2600., 1.7), S.SAMPLERTYPE_MASKS), 'R')
        old = {name: self.outs.get(name) for name in ('BASE_COLOR', 'ROUGHNESS', 'NORMAL', 'SUBSURFACE_COLOR', 'SPECULAR')}
        base = old['BASE_COLOR']
        if kind in ('ground', 'plant', 'blade'):
            base = self.code('''
float Green = saturate((Old.g-max(Old.r,Old.b))/max(Old.g,.004)*2.6);
return lerp(Old,dot(Old,float3(.35,.55,.1))*float3(1.45,1.02,.56),Green*Faded*.85);
''', F3, Old=base, Faded=self.world('Faded'))
        if kind in ('birch', 'grove'):
            base = self.code(('float Birch = 1-smoothstep(.24,.29,Old.b/max(Old.g,.002));' if kind == 'grove' else 'float Birch = 1;') + '''
float Light = dot(Old,float3(.3,.6,.1));
float3 C = lerp(Old,Light*float3(3.6,2.0,.22),Gold*Birch*.92);
// Without leaves only a haze of brown twigs is left.
return lerp(C,Light*float3(1.35,1.10,.98),Bare*Birch);
''', F3, Old=base, Gold=self.world('Gold'), Bare=self.world('Bare'))
            # The light through the crown takes the same colour, and there is little to shine through without leaves.
            old['SUBSURFACE_COLOR'] = (self.code('float Turned = max(Gold,Bare)*(dot(abs(New-Old),1)>.0005 ? 1 : 0); return lerp(Under,New*(1.1-1.0*Bare),Turned);', F3, Under=old['SUBSURFACE_COLOR'],
                                                 Old=old['BASE_COLOR'], New=base, Gold=self.world('Gold'), Bare=self.world('Bare')), '')
        if kind == 'blade':
            self.out(BASE_COLOR=base)
            return
        if crown:
            lies = self.code('return saturate(Snow*1.1)*smoothstep(-.15,.75,N.z)*%s;' % ('.86' if kind == 'birch' else '.95' if kind == 'plant' else '.74'), F1, N=normal, Snow=snow)
        else:
            lies = self.code('return Open*smoothstep(%s,N.z+(S-.5)*.2)*smoothstep(.12,.42,Snow*1.25-(1-S)*.42);' % ('.72,.93' if kind == 'wall' else '.45,.80'), F1,
                             N=normal, S=drift, Snow=snow, Open=self.open())
        if woods:
            lies = self.code('return K*(1-W);', F1, K=lies, W=woods)
        self.covered(lies, drift, base, old, crown)

    def covered(self, lies, drift, base, old, crown=False):
        self.out(BASE_COLOR=self.code('return lerp(Old,float3(.80,.83,.88)*(.88+.14*S),K);', F3, Old=base, S=drift, K=lies))
        if old['ROUGHNESS']:
            self.out(ROUGHNESS=self.code('return lerp(Old,.78,K);', F1, Old=old['ROUGHNESS'], K=lies))
        if old['SUBSURFACE_COLOR']:
            self.out(SUBSURFACE_COLOR=self.code('return lerp(Old,float3(.30,.32,.36),K);', F3, Old=old['SUBSURFACE_COLOR'], K=lies))
        if old['NORMAL'] and not crown:
            self.out(NORMAL=self.code('''
// Wind has smoothed it into low waves.
float2 Dx = ddx(P.xy), Dy = ddy(P.xy); float D = Dx.x*Dy.y-Dx.y*Dy.x; float2 G = float2(ddx(S)*Dy.y-ddy(S)*Dx.y,ddy(S)*Dx.x-ddx(S)*Dy.x)/(abs(D)<1e-6 ? 1e6 : D);
return normalize(lerp(Old,normalize(N+float3(-clamp(G*28,-.25,.25),0)),K*.9));
''', F3, Old=old['NORMAL'], N=self.node('VertexNormalWS'), P=self.node('WorldPosition', world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE), S=drift, K=lies))

    def save(self):
        graph.layout_material_expressions(self.mat)
        assert assets.save_loaded_asset(self.mat, False)
        u.log('PHOTO material ' + self.mat.get_name())
