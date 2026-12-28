"""Import the photographed sky and surfaces made by photo_assets.py and build the materials that use them.

Run with UnrealEditor-Cmd -run=pythonscript. Every surface has albedo, normal, roughness and occlusion.
Surfaces are projected from world space, so procedural meshes need no UVs. The albedo maps hold multipliers
around one half: each object keeps its own Color.
"""
from pathlib import Path
import os
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *

PHOTO = '/Game/Environment/Photo'
SOURCE = Path(u.Paths.project_dir()).resolve() / 'Intermediate' / 'Photo'
C = u.TextureCompressionSettings


def bring(file, compression, srgb=False, clamp=False):
    name = 'T_' + file.split('.')[0]
    path = f'{PHOTO}/{name}'
    # Pictures are imported once. Set PHOTO_IMPORT=1 after making new ones.
    if not (SOURCE / file).exists() or (assets.does_asset_exist(path) and not os.environ.get('PHOTO_IMPORT')):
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


for surface in ('Tarmac', 'Lawn', 'Render', 'Concrete', 'Bricks', 'Bark'):
    maps[surface] = (bring(f'{surface}_D.png', C.TC_BC7), bring(f'{surface}_N.png', C.TC_NORMALMAP),
                     bring(f'{surface}_M.png', C.TC_MASKS))
skies = {name: bring(f'Sky{name}.exr', C.TC_HDR_COMPRESSED, clamp=True) for name in ('Clear', 'Overcast')}
for name in ('Clear', 'Overcast'):
    bring(f'Light{name}.hdr', None)
patches = assets.load_asset(f'{ROOT}/T_Patches')


PLAIN = dict(tangent_space_normal=False)
MASK, LIN = S.SAMPLERTYPE_MASKS, S.SAMPLERTYPE_LINEAR_COLOR

# The sky all around. By day a photograph, crossfaded to an overcast one with the weather. The picture turns with
# the sun. As the sun gets low only its clouds are kept, over a sky in the colours Daylight.cpp gives for the hour.
g = Graph('M_Sky', shading_model=u.MaterialShadingModel.MSM_UNLIT, two_sided=True, is_sky=True)
view = g.code('return normalize(P-Eye);', F3, P=g.node('WorldPosition'), Eye=g.node('CameraPositionWS'))
cover = g.scalar('Cover', 0.)


def way(name, x, y, z, w=0.):
    return g.node('VectorParameter', parameter_name=name, default_value=u.LinearColor(x, y, z, w))


uv = g.code('''
float Up = acos(clamp(D.z,-1,1))/PI;
return float2(frac(atan2(D.y,D.x)/(2*PI)+.75-Turn), min(Up/.515625,.998));
''', F2, D=view, Turn=g.scalar('Turn', 0.))
look = []
for name in ('Clear', 'Overcast'):
    tap = g.node('TextureSample', texture=skies[name], sampler_type=LIN, mip_value_mode=u.TextureMipValueMode.TMVM_MIP_LEVEL)
    g.link(uv, tap, 'UVs')
    g.link(g.node('Constant', r=0), tap, 'MipLevel')
    look.append((tap, 'RGB'))
sky = g.code('''
float C = dot(D,normalize(Sun.xyz));
float3 Photo = lerp(A,B,smoothstep(0,1,Cover));
float Up = saturate(D.z);
// The same sky without its daylight: air by height, the glow over the sun, and clouds lit from one side.
float3 Air = lerp(Low.rgb,High.rgb,pow(Up,.42));
float2 Flat = normalize(D.xy+1e-5), Toward = normalize(Sun.xy+1e-5);
float Side = saturate(dot(Flat,Toward)*.5+.5);
Air += Glow.rgb*pow(Side,5)*exp(-Up*5.5);
Air += Glow.rgb*.8*pow(saturate(C),90);
float Light = dot(Photo,float3(.25,.6,.15));
float Cloud = lerp(smoothstep(.62,1.02,A.r/max(A.b,1e-4)),1,smoothstep(.1,.8,Cover));
float3 Lit = (lerp(Low.rgb,High.rgb,.55)*1.25+Glow.rgb*(.10+.55*pow(Side,4))*exp(-Up*2.2)+Moon.w*.05)*clamp(Light,.35,1.5);
// Stars, each somewhere in its own cell of the sky, fainter ones far more common.
float3 Q = D*170, Cell = floor(Q);
float3 H = frac(sin(float3(dot(Cell,float3(127.1,311.7,74.7)),dot(Cell,float3(269.5,183.3,246.1)),dot(Cell,float3(113.5,271.9,124.6))))*43758.5453);
float Spot = saturate(1-length(Q-Cell-.2-.6*H)*7.5);
float Star = Spot*Spot*(pow(H.x,26)*2.6+pow(H.y,9)*.16)*Stars*saturate(Up*5);
float3 Night = Air+Star*lerp(float3(1,.86,.7),float3(.75,.87,1),H.z);
// The moon, a little larger than life, three quarters full.
float3 M = normalize(Moon.xyz), Right = normalize(cross(float3(0,0,1),M)), Top = cross(M,Right);
float2 Disc = float2(dot(D,Right),dot(D,Top))/.0068;
float R = length(Disc), Face = step(0,dot(D,M))*(1-smoothstep(.93,1.,R));
float3 Ball = float3(Disc,sqrt(saturate(1-R*R)));
float Phase = saturate(dot(Ball,normalize(float3(.62,.18,.70)))*1.7);
float Sea = .72+.28*sin(Disc.x*5.1+sin(Disc.y*4.3)*1.4)*sin(Disc.y*3.7+1.1);
Night = lerp(Night,float3(1,.96,.88)*1.5*Phase*Sea+Air,Face*saturate(Moon.w*3));
Night += float3(.6,.72,1)*.10*Moon.w*pow(saturate(dot(D,M)),260);
float3 S = lerp(lerp(Night,Lit,Cloud),min(Photo,lerp(8,1000,Day))*Level,Day);
// Half a degree of sun, soft at the edge, gone behind cloud, red when low.
float Clear = pow(saturate(1-Cover*1.6),3)*lerp(1-.8*Cloud,1,Day);
// The sun itself is a light: in views caught for reflections it would shine twice.
S += smoothstep(.99996,.999985,C)*Disk.rgb*Clear*(1-View.RenderingReflectionCaptureMask);
if (View.RenderingReflectionCaptureMask>0) S = min(S,4);
return S;
''', F3, A=look[0], B=look[1], Cover=cover, D=view, Level=g.scalar('Level', .35), Day=g.scalar('Day', 1.), Stars=g.scalar('Stars', 0.),
             Sun=way('Sun', -.6, -.28, .74), Moon=(way('Moon', .5, .5, .5), 'RGBA'), Low=way('Low', .5, .6, .8), High=way('High', .1, .2, .5),
             Glow=way('Glow', 0, 0, 0), Disk=way('Disk', 42, 39, 34))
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
g.out(NORMAL=relief, AMBIENT_OCCLUSION=(near[2], 'R'))
g.soaked(grass, g.code('return lerp(.72,.97,M);', F1, M=(near[2], 'G')), g.soak(), .38, .46, .22)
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
float Speed = length(Wind.xy); float2 Way = Wind.xy/max(Speed,.1);
// Gusts roll over the turf with the wind.
float Gust = .5+.5*sin(dot(P.xy,Way)*.006-T*(1.2+Speed*.18))*sin(dot(P.xy,float2(-Way.y,Way.x))*.0043+T*.4);
float2 W = float2(sin(T*1.9+P.x*.011+P.y*.007),cos(T*1.6+P.y*.013))*.35+float2(sin(T*4.3+P.x*.06),0)*.18;
W += Way*min(Speed,14)*.16*(.25+Gust*Wind.w*1.3);
float Up = saturate(L.z/10);
return float3(W*Up*Up*1.6,-L.z*Sink);
''', F3, P=g.node('WorldPosition'), Eye=g.node('CameraPositionWS'), L=local, T=g.node('Time'), Reach=g.scalar('Reach', 3500.), Wind=g.world('Wind'))
g.soaked(blade, .62, g.world('Wetness'), .30, .30, .25)
g.out(SUBSURFACE_COLOR=g.code('return C*float3(.9,1,.5)*.55;', F3, C=blade), WORLD_POSITION_OFFSET=sway, NORMAL=g.code('return normalize(N*float3(1,1,abs(N.z)>.01?sign(N.z):1)+float3(0,0,.6));', F3, N=g.node('VertexNormalWS')))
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
water = g.soak()
pool = g.code('return smoothstep(0,.09,(1-S1*.55-S2*.45)*1.05+J*.25-.62+W*.16)*saturate(W*2);', F1, S1=stain[0], S2=stain[1], J=joint, W=water)
rings = g.code(SOAK + 'float K = saturate(1.3-Depth/2600); return K>0 ? Water.Rings(P.xy,T,Rain)*K : 0;', F2, P=g.node('WorldPosition'), T=g.node('Time'),
               Rain=g.world('Rain'), Depth=g.node('PixelDepth'))
g.soaked(g.code('return Color*A*2*lerp(1,B*2,.6)*(.72+.56*S1)*(.8+.4*S2)*(1-.6*J);', F3, Color=g.color(.21, .22, .23),
                A=(near[0], 'RGB'), B=(grit[0], 'RGB'), S1=stain[0], S2=stain[1], J=joint),
         g.code('return saturate(.55+.5*(M-.5)+.25*S+.1*J);', F1, M=(grit[2], 'G'), S=stain[0], J=joint),
         g.code('return max(W,Pool*1.5);', F1, W=water, Pool=pool), .42, .07, .35)
g.out(NORMAL=g.code('return normalize(float3(N.xy+(A.xy*.8+B.xy*.9)*(1-Pool)*(1-.4*W)+R*(.10*Pool+.03*W),N.z));', F3, A=(near[1], 'RGB'), B=(grit[1], 'RGB'),
                    N=g.node('VertexNormalWS'), Pool=pool, W=water, R=rings))
g.save()

# Asphalt: the scan, broad wear, and water that gathers in the low spots first.
g = Graph('M_Pavement', two_sided=True, **PLAIN)
near = g.photo('Tarmac', g.plane(190.))
wide = g.photo('Tarmac', g.plane(1130., .7))
stain = [(g.tap(patches, g.plane(size, turn), MASK), 'R') for size, turn in ((900., .2), (3100., 1.2), (14300., 2.1))]
wet = g.soak()
rings = g.code(SOAK + 'float K = saturate(1.3-Depth/2600); return K>0 ? Water.Rings(P.xy,T,Rain)*K : 0;', F2, P=g.node('WorldPosition'), T=g.node('Time'),
               Rain=g.world('Rain'), Depth=g.node('PixelDepth'))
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
return normalize(float3(N.xy+S*(1-Pool)+R*(.11*Pool+.035*saturate(Wet)),N.z));
''', F3, A=(near[1], 'RGB'), B=(wide[1], 'RGB'), Wet=wet, Pool=pool, Depth=dist, N=g.node('VertexNormalWS'), R=rings),
      ROUGHNESS=g.code('return lerp(lerp(lerp(.70,.96,M)-.12*S,.34,saturate(Wet)),.045,Pool);', F1, M=(near[2], 'G'), S=stain[1],
                       Wet=wet, Pool=pool),
      SPECULAR=.42, AMBIENT_OCCLUSION=(near[2], 'R'))
g.save()

# Painted and rendered surfaces: the finish of everything that has only a colour.
for name, usage in (('M_Paint', ('nanite', 'instanced_static_meshes')), ('M_Surface', ('instanced_static_meshes',))):
    g = Graph(name, usage=usage, two_sided=name == 'M_Surface', **PLAIN)
    near = g.photo('Render', g.box(260.))
    stain = (g.tap(patches, g.box(1900.), MASK), 'R')
    # Rain runs down walls in streaks and darkens the render; flat roofs hold a film of it.
    water = g.code('return W*(N.z>.5 ? 1 : saturate(.25+S*1.5));', F1, W=g.soak(), S=stain, N=g.node('VertexNormalWS'))
    g.out(NORMAL=g.bend(near[1], 1.1))
    g.soaked(g.code('return Color*lerp(1,A*2,.28)*(.92+.18*S);', F3, Color=g.color(.3, .3, .3), A=(near[0], 'RGB'), S=stain),
             g.code('return saturate(.62+.45*(M-.5)+.15*S);', F1, M=(near[2], 'G'), S=stain), water, .34, .16, .4)
    g.save()

# Brickwork.
g = Graph('M_Brick', usage=('nanite', 'instanced_static_meshes'), **PLAIN)
near = g.photo('Bricks', g.box(230.))
stain = (g.tap(patches, g.box(2300.), MASK), 'R')
g.out(NORMAL=g.bend(near[1], 1.25), AMBIENT_OCCLUSION=(near[2], 'R'))
g.soaked(g.code('return Color*A*2.1*(.75+.5*S);', F3, Color=g.color(.37, .103, .052), A=(near[0], 'RGB'), S=stain), (near[2], 'G'),
         g.code('return W*saturate(.3+S*1.4);', F1, W=g.soak(), S=stain), .40, .30, .35)
g.save()

# Trees in the wind. Each leans and swings as a whole, its boughs lag behind, and the leaves flutter. The meshes are one
# unit tall, scaled up by the instance.
SWAY = '''
float Speed = length(Wind.xy); float2 Way = Wind.xy/max(Speed,.1);
float High = max(P.z-Foot.z,0), Tall = High/max(L.z,.02), Own = frac(dot(Foot.xy,float2(.00137,.00211)))*6.28;
float Gust = .5+.5*sin(dot(Foot.xy,Way)*.0009-T*(.35+Speed*.03)+Own*.15)*sin(T*.23+Own);
float Force = min(Speed,16)*(.35+Gust*Wind.w);
float Beat = T*(2.6-.9*saturate(Tall/1800))+Own;
float Up = pow(saturate(L.z),1.6);
float3 Move = 0;
Move.xy = Way*Force*Tall*.0026*Up*(1+.55*sin(Beat))+float2(-Way.y,Way.x)*Force*Tall*.0007*Up*sin(Beat*.83+1.3);
Move.z = -length(Move.xy)*.12;
float Out = length(L.xy);
'''
BOUGH = SWAY + '''
float Turn = atan2(L.y,L.x), Bough = sin(T*3.3+Own+Turn*3+L.z*19)*.6+sin(T*5.1+Turn*5+L.z*31)*.4;
Move.z += Bough*Out*Tall*.010*min(Force,9);
float3 Seed = floor(L*float3(23,23,17));
float2 Flut = sin(T*float2(8.3,9.7)+dot(Seed,float3(3.1,5.7,7.3)))*min(Force,9)*.30*saturate(Out*6);
Move.xy += Flut; Move.z += Flut.x*.6;
return Move;
'''


def windy(g, code, local):
    foot = g.node('TransformPosition', transform_source_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE,
                  transform_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    g.link(g.node('Constant3Vector', constant=u.LinearColor(0, 0, 0, 0)), foot, '')
    return g.code(code, F3, P=g.node('WorldPosition', world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS),
                  Foot=foot, L=local, T=g.node('Time'), Wind=g.world('Wind'))


# Pine and spruce bark, wrapped around the trunk of a tree one metre tall.
for name, rgb, share in (('M_TreeBark', (.17, .095, .058), 1.), ('M_TreeBirchBark', (.62, .60, .53), .45)):
    g = Graph(name, usage=('nanite', 'instanced_static_meshes'), **PLAIN)
    local = g.node('LocalPosition')
    around = g.code('return float2(atan2(L.y,L.x)*.32,-L.z*.085);', F2, L=local)
    near = g.photo('Bark', around)
    shade = g.node('PerInstanceRandom')
    band = '1' if share == 1 else 'lerp(.16,1,smoothstep(.10,.32,frac(sin(floor(L.z*1.9)*12.99)*437.5)+abs(frac(L.z*1.9)-.5)))'
    g.soaked(g.code(f'return Color*lerp(1,A*2,{share})*(.75+.6*R)*{band};', F3, Color=g.color(*rgb), A=(near[0], 'RGB'), R=shade, L=local),
             (near[2], 'G'), g.world('Wetness'), .42, .42, .2)
    g.out(WORLD_POSITION_OFFSET=windy(g, SWAY + 'return Move;', local),
          NORMAL=g.code('float3 U=normalize(cross(float3(0,0,1),N)+1e-4); return normalize(N*R.z+(U*R.x-float3(0,0,1)*R.y)*1.4);', F3,
                        N=g.node('VertexNormalWS'), R=(near[1], 'RGB')),
          AMBIENT_OCCLUSION=(near[2], 'R'))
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
    g.soaked(tone, .58, g.world('Wetness'), .22, .24, .28)
    g.out(SUBSURFACE_COLOR=g.code('return C*float3(%s,%s,%s)*1.15;' % through, F3, C=tone),
          WORLD_POSITION_OFFSET=windy(g, BOUGH, g.node('LocalPosition')),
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
g.out(NORMAL=g.code(SOAK + '''
float Far = saturate(Depth/60000);
float2 S = (A.xy*.42+B.xy*.30+C.xy*.5)*(.45+.9*G)*lerp(.55,.22,Far);
float K = saturate(1.2-Depth/3000);
if (K>0) S += Water.Rings(P.xy,T,Rain)*K*.16;
return normalize(float3(S,1));
''', F3, P=g.node('WorldPosition'), T=g.node('Time'), Rain=g.world('Rain'), A=ripple(1700., 0, .021, .008), B=ripple(530., .9, -.013, .027), C=ripple(9100., 1.9, .004, .003), G=gust, Depth=g.node('PixelDepth')),
      BASE_COLOR=g.code('return Color*float3(.55,.34,.26);', F3, Color=g.color(.016, .132, .225)),
      ROUGHNESS=g.code('return lerp(.05,.17,saturate(Depth/70000))+.08*G;', F1, Depth=g.node('PixelDepth'), G=gust), SPECULAR=.255)
g.save()

# Window glass: a dark room behind a sharp reflection, no two panes hung quite alike.
g = Graph('M_Glazing', usage=('nanite', 'instanced_static_meshes'), **PLAIN)
world, normal = g.node('WorldPosition'), g.node('VertexNormalWS')
cell = g.code('float3 K=floor((P+N*3)/float3(130,130,320)); return frac(sin(float3(dot(K,float3(12.9,78.2,37.7)),dot(K,float3(39.3,11.1,83.1)),dot(K,float3(73.1,52.2,9.1))))*4375.5);',
              F3, P=world, N=normal)
g.out(BASE_COLOR=g.code('return Color*(.10+.28*R.x)+(R.z>.72 ? float3(.17,.155,.13) : 0);', F3, Color=g.color(.09, .16, .22), R=cell),
      NORMAL=g.code('return normalize(N+(R-.5)*.022);', F3, N=normal, R=cell), ROUGHNESS=.04, METALLIC=0., SPECULAR=1.,
      # After dark somebody is at home behind about a third of them: ceiling lamps, curtains, a television.
      EMISSIVE_COLOR=g.code('''
float2 Q = float2(abs(N.x)>abs(N.y) ? L.y : L.x, L.z)/50;
float4 H = frac(sin(I*float4(127.1,311.7,74.7,269.5)+float4(1,3,7,9))*float4(437.5,158.5,853.4,221.7));
float3 Tone = H.y<.62 ? float3(1,.62,.30) : H.y<.92 ? float3(1,.80,.58) : float3(.55,.72,1);
float Up = saturate(Q.y*.5+.5);
float Room = (.30+.70*Up*Up)*(1-.35*abs(Q.x));
float Curtain = smoothstep(.12,.10,abs(abs(Q.x)-.86));
float3 Home = Tone*(Room*(.35+.9*H.z)+0*Curtain)*lerp(1,float3(.75,.5,.35),Curtain*.8)*step(H.x,.36);
// A hall is lit from end to end, in bays between its frames.
float Bay = .55+.45*step(.12,frac((P.x+P.y)/400));
float Tall = lerp(.35,1,Up)*(.8+.2*sin((P.x+P.y)/173));
float3 Lit = lerp(Home*.55,float3(1,.90,.72)*.34*Bay*Tall,Hall);
return abs(N.z)>.5 ? 0 : Lit*Dark;
''', F3, N=normal, L=g.node('LocalPosition'), I=g.node('PerInstanceRandom'), P=world, Dark=g.world('Dark'), Hall=g.scalar('Hall', 0.)))
g.save()
