"""Pictures, materials and meshes of the land around the airport. Run Tools/Land/helsinki.py, Tools/Land/tampere.py and Tools/Land/houses.py first, then this in the editor commandlet."""
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *

HOME = Path(u.Paths.project_dir()).resolve()
FOLDER = '/Game/Land'
for surface in ('Lawn', 'Render'):
    maps[surface] = tuple(assets.load_asset(f'{ROOT}/Photo/T_{surface}_{k}') for k in 'DNM')
patches = assets.load_asset(f'{ROOT}/T_Patches')


def bring(file, name, options=None):
    task = u.AssetImportTask()
    for key, value in dict(filename=str(file), destination_path=FOLDER, destination_name=name, automated=True, replace_existing=True, save=False, options=options).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    return assets.load_asset(f'{FOLDER}/{name}')


PICTURES = ('T_LandPhoto', 'T_LandWide', 'T_LandPirkkala', 'T_LandFar')
for name in PICTURES:
    if (HOME / 'Intermediate' / 'Land' / f'{name}.jpg').exists():
        picture = bring(HOME / 'Intermediate' / 'Land' / f'{name}.jpg', name)
        picture.set_editor_property('srgb', True)
        picture.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_DEFAULT)
        for side in 'xy':
            picture.set_editor_property('address_' + side, u.TextureAddress.TA_CLAMP)
        assert assets.save_loaded_asset(picture, False)

# The land: a satellite picture from afar, and close by the turf of M_Ground (photo_materials.py) in the picture's colours.
def country(name, pictures, places):
    pictures = [assets.load_asset(f'{FOLDER}/{picture}') for picture in pictures]
    g = Graph(name, FOLDER, tangent_space_normal=False)
    world = g.node('WorldPosition')
    spot = [g.code('return (P.xy-float2(%f,%f))/%f;' % at, F2, P=world) for at in places]
    near_photo, far_photo = (g.tap(p, uv, S.SAMPLERTYPE_COLOR) for p, uv in zip(pictures, spot))
    for tap in (near_photo, far_photo):
        tap.set_editor_property('sampler_source', u.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
    near, wide = g.photo('Lawn', g.plane(210.)), g.photo('Lawn', g.plane(1370., .6))
    field = [(g.tap(patches, g.plane(size, turn), S.SAMPLERTYPE_MASKS), 'R') for size, turn in ((3900., .4), (17300., 1.1))]
    dist = g.node('PixelDepth')
    color = g.code('''
float2 E = abs(UV-.5);
float3 C = lerp(I,O,smoothstep(.492,.499,max(E.x,E.y)));
float Close = 1-smoothstep(4000,60000,Depth), Far = saturate((Depth-900)/5200);
// Ten metres to a dot is too coarse at walking distance: there grass is grass and soil is soil, only the shade is the picture's.
float Green = saturate((C.g-C.r*1.02)/max(C.g,.004)*4), Light = dot(C,float3(.3,.6,.1));
float3 Grass = float3(.069,.128,.035)*clamp(Light/.085,.45,1.35)*(.70+.6*Q1)*(.72+.56*Q2);
float3 Soil = float3(.15,.135,.115)*clamp(Light/.13,.4,1.5)*(.75+.5*Q1);
float3 Near = lerp(Soil,Grass,saturate(Green*1.4+.35))*lerp(1,lerp(A*2,1,Far*.85)*1.05,.85)*lerp(1,B*2,.55);
// Further out the picture is too smooth: tufts and patches in its own colours.
C *= lerp(1,(.80+.40*Q1)*(.84+.32*Q2)*lerp(1,B*2,.5),.9*(1-smoothstep(120000,420000,Depth)));
return lerp(C,Near,Close*.85);
''', F3, UV=spot[0], I=(near_photo, 'RGB'), O=(far_photo, 'RGB'), A=(near[0], 'RGB'), B=(wide[0], 'RGB'), Q1=field[0], Q2=field[1], Depth=dist)
    g.soaked(color, g.code('return lerp(.78,.97,M);', F1, M=(near[2], 'G')), g.soak(), .30, .5, .2)
    g.out(NORMAL=g.code('float Far = saturate((Depth-900)/7000); return normalize(float3(N.xy+A.xy*(1.35-1.35*Far)+B.xy*.55*(1-Far),max(N.z,.2)));', F3,
                        A=(near[1], 'RGB'), B=(wide[1], 'RGB'), Depth=dist, N=g.node('VertexNormalWS')))
    # In the picture a forest is dark. From afar it stays so in winter, with some snow showing between the trees.
    g.seasons('ground', g.code('float2 E = abs(UV-.5); float3 C = lerp(I,O,smoothstep(.492,.499,max(E.x,E.y))); return .62*(1-smoothstep(.040,.075,dot(C,float3(.3,.6,.1))))*smoothstep(60000,300000,Depth);', F1,
                                UV=spot[0], I=(near_photo, 'RGB'), O=(far_photo, 'RGB'), Depth=dist))
    g.save()


country('M_Land', PICTURES[:2], ((-2600000, -1400000, 4096000), (-4648000, -3448000, 8192000)))
country('M_LandNorth', PICTURES[2:], ((11424000, -7636000, 2048000), (0, -12000000, 16384000)))

# Every other building of the region: storeys of windows worked out from its size. Custom data: finish, height of the walls in cm, chance.
g = Graph('M_House', FOLDER, usage=('nanite', 'instanced_static_meshes'), tangent_space_normal=False)
own = []
for index in range(3):
    across = g.node('VertexInterpolator')
    g.link(g.node('PerInstanceCustomData', data_index=index), across, '')
    own.append(across)
size = []
for axis in ((1, 0, 0), (0, 1, 0), (0, 0, 1)):
    turn = g.node('Transform', transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
                  transform_type=u.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(g.node('Constant3Vector', constant=u.LinearColor(*axis, 0)), turn, '')
    across = g.node('VertexInterpolator')
    g.link(g.code('return length(V);', F1, V=turn), across, '')
    size.append(across)
local, normal = g.node('LocalPosition'), g.node('VertexNormalWS')
grain, dirt = g.photo('Render', g.box(260.)), (g.tap(patches, g.box(1900.), S.SAMPLERTYPE_MASKS), 'R')
FACE = '''
bool End = abs(L.x)>49.6;
float Wide = (End ? Sy : Sx)*100, U = (End ? L.y : L.x)*(End ? Sy : Sx)+Wide*.5, V = L.z*Sz;
float Step = Wide/max(1,ceil(Wide/(K.x>4.5 ? 640 : 350)));
float Storeys = max(1,floor((K.y+30)/305)), Rise = K.y/Storeys;
float2 Q = float2(U/Step,V/Rise), I = floor(Q), F = Q-I;
bool Wall = abs(N.z)<.25 && V>0 && V<Storeys*Rise;
float4 H = frac(sin((I.x*7.1+I.y*31.7+K.z*997+(End ? 13 : 0)+(dot(N.xy,float2(1,2))>0 ? 5 : 0))*float4(127.1,311.7,74.7,269.5))*43758.5);
float2 Half = K.x>4.5 ? float2(.40,.13) : float2(.22,.24);
float2 D = abs(F-float2(.5,K.x>4.5 ? .72 : .52)), W = max(fwidth(Q),1e-4);
float2 In = saturate((Half-D)/W+.5);
// Where a window is smaller than a dot, its share of the wall.
float Pane = Wall ? lerp(In.x*In.y,Half.x*Half.y*4,saturate(max(W.x,W.y)*1.6-.5)) : 0;
if (Rise<200) Pane = 0;
// Boards around the windows of houses.
float2 Rim = saturate((Half+float2(.045,.04)-D)/W+.5);
float Trim = Wall && Rise>=200 && K.x<3.5 ? saturate(Rim.x*Rim.y-In.x*In.y)*(1-saturate(max(W.x,W.y)*4-.5)) : 0;
'''
inputs = dict(L=local, N=normal, Sx=size[0], Sy=size[1], Sz=size[2], K=g.code('return float3(A,B,C);', F3, A=own[0], B=own[1], C=own[2]))
pane = g.code(FACE + 'return Pane;', F1, **inputs)
trim = g.code(FACE + 'return Trim;', F1, **inputs)
colour = g.code('''
float R = frac(K.z*7.77), R2 = frac(K.z*37.7);
float3 C;
if (N.z>.25)
{
  // Roofs: felt, sheet and tile; gravel and felt on the flat ones.
  float3 Pitch = R<.42 ? float3(.055,.058,.064) : R<.68 ? float3(.22,.075,.045) : R<.86 ? float3(.115,.12,.125) : float3(.10,.045,.032);
  C = N.z>.97 ? lerp(float3(.075,.077,.08),float3(.26,.255,.24),smoothstep(.2,.8,R)) : Pitch;
}
else if (K.x<2.5) C = R<.24 ? float3(.62,.60,.52) : R<.44 ? float3(.55,.40,.17) : R<.60 ? float3(.27,.045,.028) : R<.78 ? float3(.36,.37,.35) : R<.9 ? float3(.20,.25,.24) : float3(.44,.33,.22);
else if (K.x<3.5) C = R<.4 ? float3(.60,.57,.49) : R<.65 ? float3(.47,.47,.45) : R<.85 ? float3(.52,.40,.24) : float3(.48,.33,.25);
else if (K.x<4.5) C = lerp(float3(.25,.085,.05),float3(.36,.20,.12),R);
else C = R<.5 ? float3(.48,.50,.51) : R<.75 ? float3(.24,.28,.33) : float3(.60,.60,.57);
C *= (.86+.28*R2)*lerp(1,A*2,.25)*(.84+.32*S);
return lerp(lerp(C,float3(.60,.59,.55),Trim),float3(.028,.036,.044),Pane);
''', F3, K=inputs['K'], N=normal, A=(grain[0], 'RGB'), S=dirt, Pane=pane, Trim=trim)
g.soaked(colour, g.code('return lerp(.82,.10,Pane);', F1, Pane=pane), g.code('return W*(N.z>.3 ? 1 : .35);', F1, W=g.world('Wetness'), N=normal), .3, .2, .4)
g.out(NORMAL=g.bend(grain[1], .7),
      EMISSIVE_COLOR=g.code(FACE + '''
float3 Tone = H.y<.62 ? float3(1,.62,.30) : H.y<.92 ? float3(1,.80,.58) : float3(.55,.72,1);
float Lit = lerp(step(H.x,.34)*(.35+.9*H.z),.27,saturate(max(W.x,W.y)*1.6-.5));
return Tone*Pane*Lit*.5*Dark;
''', F3, Dark=g.world('Dark'), **inputs))
g.seasons('wall')
g.save()

look = assets.load_asset(f'{FOLDER}/M_House')
for name in ('SM_HouseFlat', 'SM_HouseGable'):
    options = u.FbxImportUI()
    for key, value in dict(import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False).items():
        options.set_editor_property(key, value)
    data = options.get_editor_property('static_mesh_import_data')
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        data.set_editor_property(key, value)
    mesh = bring(HOME / 'Tools' / 'Land' / 'Meshes' / f'{name}.fbx', name, options)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', True)
    mesh.set_editor_property('nanite_settings', nanite)
    mesh.set_material(0, look)
    u.log(f'LAND {name} {mesh.get_bounding_box()}')
    assert assets.save_loaded_asset(mesh, False)
