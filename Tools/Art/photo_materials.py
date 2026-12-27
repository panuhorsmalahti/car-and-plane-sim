"""Import the photographed sky and surfaces made by photo_assets.py and build the materials that use them.

Run with UnrealEditor-Cmd -run=pythonscript. Every surface has albedo, normal, roughness and occlusion.
Surfaces are projected from world space, so procedural meshes need no UVs. The albedo maps hold multipliers
around one half: each object keeps its own Color.
"""
from pathlib import Path
import unreal as u

ROOT, PHOTO = '/Game/Environment', '/Game/Environment/Photo'
SOURCE = Path(u.Paths.project_dir()).resolve() / 'Intermediate' / 'Photo'
assets, graph, P = u.EditorAssetLibrary, u.MaterialEditingLibrary, u.MaterialProperty
tools = u.AssetToolsHelpers.get_asset_tools()
S = u.MaterialSamplerType
C = u.TextureCompressionSettings


def bring(file, compression, srgb=False, clamp=False):
    name = 'T_' + file.split('.')[0]
    path = f'{PHOTO}/{name}'
    if not (SOURCE / file).exists():
        return assets.load_asset(path)
    task = u.AssetImportTask()
    for key, value in dict(filename=str(SOURCE / file), destination_path=PHOTO, destination_name=name,
                           automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    texture = assets.load_asset(path)
    if compression:
        texture.set_editor_property('srgb', srgb)
        texture.set_editor_property('compression_settings', compression)
    if clamp:
        texture.set_editor_property('address_y', u.TextureAddress.TA_CLAMP)
    assert assets.save_loaded_asset(texture, False)
    u.log(f'PHOTO {name} {texture.get_class().get_name()}')
    return texture


maps = {}
for surface in ('Tarmac', 'Lawn', 'Render', 'Concrete', 'Bricks', 'Bark'):
    maps[surface] = (bring(f'{surface}_D.png', C.TC_BC7), bring(f'{surface}_N.png', C.TC_NORMALMAP),
                     bring(f'{surface}_M.png', C.TC_MASKS))
skies = {name: bring(f'Sky{name}.exr', C.TC_HDR_COMPRESSED, clamp=True) for name in ('Clear', 'Overcast')}
for name in ('Clear', 'Overcast'):
    bring(f'Light{name}.hdr', None)
patches = assets.load_asset(f'{ROOT}/T_Patches')
F1, F2, F3 = (getattr(u.CustomMaterialOutputType, f'CMOT_FLOAT{n}') for n in (1, 2, 3))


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


PLAIN = dict(tangent_space_normal=False)
MASK, LIN = S.SAMPLERTYPE_MASKS, S.SAMPLERTYPE_LINEAR_COLOR

# The sky all around: a photograph, crossfaded to an overcast one with the weather, and the real sun disc.
g = Graph('M_Sky', shading_model=u.MaterialShadingModel.MSM_UNLIT, two_sided=True, is_sky=True)
view = g.code('return normalize(P-Eye);', F3, P=g.node('WorldPosition'), Eye=g.node('CameraPositionWS'))
cover = g.scalar('Cover', 0.)
uv = g.code('''
float Up = acos(clamp(D.z,-1,1))/PI;
return float2(frac(atan2(D.y,D.x)/(2*PI)+.75), min(Up/.515625,.998));
''', F2, D=view)
look = []
for name in ('Clear', 'Overcast'):
    tap = g.node('TextureSample', texture=skies[name], sampler_type=LIN, mip_value_mode=u.TextureMipValueMode.TMVM_MIP_LEVEL)
    g.link(uv, tap, 'UVs')
    g.link(g.node('Constant', r=0), tap, 'MipLevel')
    look.append((tap, 'RGB'))
sky = g.code('''
float3 S = lerp(A,B,smoothstep(0,1,Cover))*Level;
float C = dot(D,normalize(Sun.xyz));
// Half a degree of sun, soft at the edge, gone behind cloud.
S += smoothstep(.99996,.999985,C)*float3(1,.93,.82)*90*Level*pow(saturate(1-Cover*1.6),3);
return S;
''', F3, A=look[0], B=look[1], Cover=cover, D=view, Level=g.scalar('Level', .35),
             Sun=g.node('VectorParameter', parameter_name='Sun', default_value=u.LinearColor(-.6, -.28, .74, 0)))
g.out(EMISSIVE_COLOR=sky)
g.save()

# Turf: the photograph at two sizes that do not repeat together, and patches at three more.
g = Graph('M_Ground', two_sided=True, **PLAIN)
TURF = '''
// Each size of patch fades out before its repetition would show as rows from the air.
float Patch = lerp(.70+.6*Q1,1,saturate((Depth-15000)/45000))*lerp(.72+.56*Q2,1,saturate((Depth-120000)/260000))*(.70+.6*Q3);
// Lush in the hollows, straw where it is dry.
float Straw = saturate((lerp(Q2,.5,saturate((Depth-120000)/260000))*.55+Q3*.45-.46)*3.2)*Dry;
float3 Hue = lerp(float3(.86,1.0,.80), float3(1.75,1.22,.95), Straw);
float3 Turf = Color*float3(1.05,.80,.95)*Hue*Patch;
'''
FIELDS = ((3900., .4), (17300., 1.1), (83000., 2.3))
near = g.photo('Lawn', g.plane(210.))
wide = g.photo('Lawn', g.plane(1370., .6))
field = [(g.tap(patches, g.plane(size, turn), MASK), 'R') for size, turn in FIELDS]
dist = g.node('PixelDepth')
color = g.color(.08, .18, .045)
grass = g.code('''
float Far = saturate((Depth-900)/5200);
float3 Fine = lerp(A*2, 1, Far*.85);
float3 Broad = lerp(1, B*2, .55);
''' + TURF + 'return Turf*lerp(1,Fine*1.05,.85)*Broad;', F3, A=(near[0], 'RGB'), B=(wide[0], 'RGB'), Q1=field[0], Q2=field[1], Q3=field[2], Depth=dist, Color=color,
               Dry=g.scalar('Dry', 1.))
relief = g.code('''
float Far = saturate((Depth-900)/7000);
float2 S = A.xy*(1.35-1.2*Far)+B.xy*.55;
return normalize(float3(N.xy+S,max(N.z,.2)));
''', F3, A=(near[1], 'RGB'), B=(wide[1], 'RGB'), Depth=dist, N=g.node('VertexNormalWS'))
g.out(BASE_COLOR=grass, NORMAL=relief, SPECULAR=.22, AMBIENT_OCCLUSION=(near[2], 'R'),
      ROUGHNESS=g.code('return lerp(.72,.97,M);', F1, M=(near[2], 'G')))
g.save()

# Blades of grass around the camera, in the colours of the turf below them. They sink into it with distance.
g = Graph('M_Grass', usage=('nanite', 'instanced_static_meshes'), two_sided=True,
          shading_model=u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE, **PLAIN)
field = [(g.tap(patches, g.plane(size, turn), MASK), 'R') for size, turn in FIELDS]
local = g.node('LocalPosition')
blade = g.code(TURF + '''
float Up = saturate(L.z/9);
return Turf*lerp(.62,1.55,Up)*(.85+.3*R)*lerp(float3(1,1,1),float3(1.05,1.0,.9),Up);
''', F3, Q1=field[0], Q2=field[1], Q3=field[2], Color=g.color(.0656, .148, .0368), Dry=g.scalar('Dry', 1.), L=local, Depth=g.node('PixelDepth'),
               R=g.node('PerInstanceRandom'))
sway = g.code('''
float Far = distance(P,Eye);
float Sink = smoothstep(Reach*.62,Reach*.97,Far);
float2 W = float2(sin(T*1.9+P.x*.011+P.y*.007),cos(T*1.6+P.y*.013))*.5+float2(sin(T*4.3+P.x*.06),0)*.18;
float Up = saturate(L.z/10);
return float3(W*Up*Up*1.6,-L.z*Sink);
''', F3, P=g.node('WorldPosition'), Eye=g.node('CameraPositionWS'), L=local, T=g.node('Time'), Reach=g.scalar('Reach', 3500.))
g.out(BASE_COLOR=blade, SUBSURFACE_COLOR=g.code('return C*float3(.9,1,.5)*.55;', F3, C=blade), ROUGHNESS=.62, SPECULAR=.25,
      WORLD_POSITION_OFFSET=sway, NORMAL=g.code('return normalize(N*float3(1,1,abs(N.z)>.01?sign(N.z):1)+float3(0,0,.6));', F3, N=g.node('VertexNormalWS')))
g.save()
grass_look = g.mat
path = f'{ROOT}/SM_Grass'
options = u.FbxImportUI()
for key, value in dict(import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False).items():
    options.set_editor_property(key, value)
data = options.get_editor_property('static_mesh_import_data')
data.set_editor_property('combine_meshes', True)
data.set_editor_property('auto_generate_collision', False)
data.set_editor_property('normal_import_method', u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
task = u.AssetImportTask()
for key, value in dict(filename=str(SOURCE.parents[1] / 'Tools' / 'Art' / 'Trees' / 'SM_Grass.fbx'), destination_path=ROOT,
                       destination_name='SM_Grass', automated=True, replace_existing=True, save=False, options=options).items():
    task.set_editor_property(key, value)
tools.import_asset_tasks([task])
mesh = assets.load_asset(path)
nanite = mesh.get_editor_property('nanite_settings')
nanite.set_editor_property('enabled', True)
nanite.set_editor_property('shape_preservation', u.NaniteShapePreservation.PRESERVE_AREA)
mesh.set_editor_property('nanite_settings', nanite)
mesh.set_material(0, grass_look)
u.log(f'PHOTO grass {mesh.get_bounding_box()}')
assert assets.save_loaded_asset(mesh, False)

# Concrete paving: cast slabs with joints, stains and wear.
g = Graph('M_Slabs', two_sided=True, **PLAIN)
near = g.photo('Concrete', g.plane(300.))
grit = g.photo('Render', g.plane(430., .5))
stain = [(g.tap(patches, g.plane(size, turn), MASK), 'R') for size, turn in ((1700., .3), (7300., 1.4))]
joint = g.code('''
float2 E = abs(frac(UV)-.5);
float W = max(fwidth(UV.x),fwidth(UV.y));
return smoothstep(.4965-W,.4985,max(E.x,E.y))*saturate(1-W*14);
''', F1, UV=g.plane(500.))
g.out(BASE_COLOR=g.code('return Color*A*2*lerp(1,B*2,.6)*(.72+.56*S1)*(.8+.4*S2)*(1-.6*J);', F3, Color=g.color(.21, .22, .23),
                        A=(near[0], 'RGB'), B=(grit[0], 'RGB'), S1=stain[0], S2=stain[1], J=joint),
      NORMAL=g.code('return normalize(float3(N.xy+A.xy*.8+B.xy*.9,N.z));', F3, A=(near[1], 'RGB'), B=(grit[1], 'RGB'),
                    N=g.node('VertexNormalWS')),
      ROUGHNESS=g.code('return saturate(.55+.5*(M-.5)+.25*S+.1*J);', F1, M=(grit[2], 'G'), S=stain[0], J=joint), SPECULAR=.35)
g.save()

# Asphalt: the scan, broad wear, and water that gathers in the low spots first.
g = Graph('M_Pavement', two_sided=True, **PLAIN)
near = g.photo('Tarmac', g.plane(190.))
wide = g.photo('Tarmac', g.plane(1130., .7))
stain = [(g.tap(patches, g.plane(size, turn), MASK), 'R') for size, turn in ((900., .2), (3100., 1.2), (14300., 2.1))]
wet = g.scalar('Wetness', 0.)
dist = g.node('PixelDepth')
pool = g.code('''
// Low ground fills first; the stones stand out of a shallow film.
float Low = 1-(S1*.30+S2*.45+S3*.25);
float Level = Low*1.15+(.5-H)*.16-.60+Wet*.20;
return smoothstep(.0,.075,Level)*saturate(Wet*2);
''', F1, S1=stain[0], S2=stain[1], S3=stain[2], H=(near[2], 'B'), Wet=wet)
g.out(BASE_COLOR=g.code('''
float Far = saturate((Depth-700)/6000);
float3 T = Color*lerp(A*2,1,Far*.7)*lerp(1,B*2,.45)*(.70+.6*S2)*(.80+.4*S3)*float3(1.10,1.0,.90)*1.12;
T *= lerp(1,.50,saturate(Wet*1.3));
return lerp(T,T*.55,Pool);
''', F3, A=(near[0], 'RGB'), B=(wide[0], 'RGB'), S2=stain[1], S3=stain[2], Color=g.color(.05, .055, .06), Wet=wet, Pool=pool, Depth=dist),
      NORMAL=g.code('''
float Far = saturate((Depth-500)/5000);
float2 S = A.xy*(1.25-.9*Far)+B.xy*.45;
S *= lerp(1,.45,saturate(Wet));
return normalize(float3(N.xy+S*(1-Pool),N.z));
''', F3, A=(near[1], 'RGB'), B=(wide[1], 'RGB'), Wet=wet, Pool=pool, Depth=dist, N=g.node('VertexNormalWS')),
      ROUGHNESS=g.code('return lerp(lerp(lerp(.70,.96,M)-.12*S,.34,saturate(Wet)),.045,Pool);', F1, M=(near[2], 'G'), S=stain[1],
                       Wet=wet, Pool=pool),
      SPECULAR=.42, AMBIENT_OCCLUSION=(near[2], 'R'))
g.save()

# Painted and rendered surfaces: the finish of everything that has only a colour.
for name, usage in (('M_Paint', ('nanite', 'instanced_static_meshes')), ('M_Surface', ('instanced_static_meshes',))):
    g = Graph(name, usage=usage, two_sided=name == 'M_Surface', **PLAIN)
    near = g.photo('Render', g.box(260.))
    stain = (g.tap(patches, g.box(1900.), MASK), 'R')
    g.out(BASE_COLOR=g.code('return Color*lerp(1,A*2,.28)*(.92+.18*S);', F3, Color=g.color(.3, .3, .3), A=(near[0], 'RGB'), S=stain),
          NORMAL=g.bend(near[1], 1.1), SPECULAR=.4,
          ROUGHNESS=g.code('return saturate(.62+.45*(M-.5)+.15*S);', F1, M=(near[2], 'G'), S=stain))
    g.save()

# Brickwork.
g = Graph('M_Brick', usage=('nanite', 'instanced_static_meshes'), **PLAIN)
near = g.photo('Bricks', g.box(230.))
stain = (g.tap(patches, g.box(2300.), MASK), 'R')
g.out(BASE_COLOR=g.code('return Color*A*2.1*(.75+.5*S);', F3, Color=g.color(.37, .103, .052), A=(near[0], 'RGB'), S=stain),
      NORMAL=g.bend(near[1], 1.25), ROUGHNESS=(near[2], 'G'), AMBIENT_OCCLUSION=(near[2], 'R'), SPECULAR=.35)
g.save()

# Pine and spruce bark, wrapped around the trunk of a tree one metre tall.
for name, rgb, share in (('M_TreeBark', (.17, .095, .058), 1.), ('M_TreeBirchBark', (.62, .60, .53), .45)):
    g = Graph(name, usage=('nanite', 'instanced_static_meshes'), **PLAIN)
    local = g.node('LocalPosition')
    around = g.code('return float2(atan2(L.y,L.x)*.32,-L.z*.085);', F2, L=local)
    near = g.photo('Bark', around)
    shade = g.node('PerInstanceRandom')
    band = '1' if share == 1 else 'lerp(.16,1,smoothstep(.10,.32,frac(sin(floor(L.z*1.9)*12.99)*437.5)+abs(frac(L.z*1.9)-.5)))'
    g.out(BASE_COLOR=g.code(f'return Color*lerp(1,A*2,{share})*(.75+.6*R)*{band};', F3, Color=g.color(*rgb), A=(near[0], 'RGB'), R=shade, L=local),
          NORMAL=g.code('float3 U=normalize(cross(float3(0,0,1),N)+1e-4); return normalize(N*R.z+(U*R.x-float3(0,0,1)*R.y)*1.4);', F3,
                        N=g.node('VertexNormalWS'), R=(near[1], 'RGB')),
          ROUGHNESS=(near[2], 'G'), AMBIENT_OCCLUSION=(near[2], 'R'), SPECULAR=.2)
    g.save()

# Crowns: light comes through the leaves, and no two trees are the same green.
for name, rgb, through in (('M_TreeNeedles', (.050, .105, .040), (.9, 1., .45)), ('M_TreeLeaves', (.095, .175, .038), (1.1, 1.1, .4))):
    g = Graph(name, usage=('nanite', 'instanced_static_meshes'), two_sided=True,
              shading_model=u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    tone = g.code('''
float Q = frac(R*7.31);
float Clump = frac(sin(dot(floor(L*float3(23,23,17)),float3(12.9,78.2,37.7)))*4375.5);
return Color*lerp(float3(.80,.86,.9),float3(1.30,1.12,.85),Q)*(.72+.5*Clump);
''', F3, Color=g.color(*rgb), R=g.node('PerInstanceRandom'), L=g.node('LocalPosition'))
    g.out(BASE_COLOR=tone, SUBSURFACE_COLOR=g.code('return C*float3(%s,%s,%s)*1.15;' % through, F3, C=tone), ROUGHNESS=.58, SPECULAR=.28,
          # The authored crown normal on back faces too.
          NORMAL=g.code('return float3(0,0,F);', F3, F=g.node('TwoSidedSign')))
    g.save()

# Lakes and sea: dark water that takes its colour from the sky.
g = Graph('M_Water', two_sided=True, **PLAIN)
water = assets.load_asset(f'{ROOT}/T_Water_N')


def ripple(size, turn, x, y):
    move = g.node('Panner', speed_x=x, speed_y=y)
    g.link(g.plane(size, turn), move, 'Coordinate')
    return (g.tap(water, move, S.SAMPLERTYPE_NORMAL), 'RGB')


gust = (g.tap(patches, g.plane(23000., .8), MASK), 'R')
g.out(NORMAL=g.code('''
float Far = saturate(Depth/60000);
float2 S = (A.xy*.42+B.xy*.30+C.xy*.5)*(.45+.9*G)*lerp(.55,.22,Far);
return normalize(float3(S,1));
''', F3, A=ripple(1700., 0, .021, .008), B=ripple(530., .9, -.013, .027), C=ripple(9100., 1.9, .004, .003), G=gust, Depth=g.node('PixelDepth')),
      BASE_COLOR=g.code('return Color*float3(.55,.34,.26);', F3, Color=g.color(.016, .132, .225)),
      ROUGHNESS=g.code('return lerp(.05,.17,saturate(Depth/70000))+.08*G;', F1, Depth=g.node('PixelDepth'), G=gust), SPECULAR=.255)
g.save()

# Window glass: a dark room behind a sharp reflection, no two panes hung quite alike.
g = Graph('M_Glazing', usage=('nanite', 'instanced_static_meshes'), **PLAIN)
world, normal = g.node('WorldPosition'), g.node('VertexNormalWS')
cell = g.code('float3 K=floor((P+N*3)/float3(130,130,320)); return frac(sin(float3(dot(K,float3(12.9,78.2,37.7)),dot(K,float3(39.3,11.1,83.1)),dot(K,float3(73.1,52.2,9.1))))*4375.5);',
              F3, P=world, N=normal)
g.out(BASE_COLOR=g.code('return Color*(.10+.28*R.x)+(R.z>.72 ? float3(.17,.155,.13) : 0);', F3, Color=g.color(.09, .16, .22), R=cell),
      NORMAL=g.code('return normalize(N+(R-.5)*.022);', F3, N=normal, R=cell), ROUGHNESS=.04, METALLIC=0., SPECULAR=1.)
g.save()
