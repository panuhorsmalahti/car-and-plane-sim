"""Materials and meshes of the undergrowth, and the floor of the forest. Run after plants.py, in the editor commandlet."""
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *
ART = Path(__file__).resolve().parent
PLAIN = dict(tangent_space_normal=False)
MASK = S.SAMPLERTYPE_MASKS
for surface in ('Tarmac', 'Lawn', 'Render', 'Concrete', 'Bark'):
    maps[surface] = tuple(assets.load_asset(f'{ROOT}/Photo/T_{surface}_{k}') for k in 'DNM')
patches = assets.load_asset(f'{ROOT}/T_Patches')

# Everything green or in flower: the colour is in the vertices, and it bends in the wind like the lawn does.
g = Graph('M_Plant', usage=('nanite', 'instanced_static_meshes'), two_sided=True, shading_model=u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE, **PLAIN)
local = g.node('LocalPosition')
tone = g.code('return V.rgb*lerp(float3(.78,.84,.9),float3(1.25,1.1,.9),R)*lerp(.55,1.1,saturate(L.z/22));', F3, V=(g.node('VertexColor'), ''),
              R=g.node('PerInstanceRandom'), L=local)
foot = g.node('TransformPosition', transform_source_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE,
              transform_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
g.link(g.node('Constant3Vector', constant=u.LinearColor(0, 0, 0, 0)), foot, '')
sway = g.code('''
float Speed = length(Wind.xy); float2 Way = Wind.xy/max(Speed,.1);
float Gust = .5+.5*sin(dot(P.xy,Way)*.006-T*(1.2+Speed*.18))*sin(dot(P.xy,float2(-Way.y,Way.x))*.0043+T*.4);
float Up = max(L.z,0)/50, Bend = Up*Up/(1+Up*.6);
float2 W = float2(sin(T*2.1+P.x*.013+P.y*.009),cos(T*1.7+P.y*.017))*.5+Way*min(Speed,14)*.42*(.25+Gust*Wind.w*1.3);
W += float2(sin(T*6.1+P.x*.21+L.z*.3),sin(T*7.3+P.y*.19+L.z*.2))*.14*min(Speed,9)*.3;
float High = max(L.z,0), Turn = Lean.z*1.38;
return float3(W*Bend*2.2*(1-Lean.z)+Lean.xy*High*sin(Turn),-length(W)*Bend*.35*(1-Lean.z)+(cos(Turn)-1)*High-min(Snow*32,30));   // snowed in
''', F3, Snow=g.world('Snow'), P=g.node('WorldPosition', world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS), L=local, T=g.node('Time'), Wind=g.world('Wind'), Lean=g.lean(foot, True))
g.soaked(tone, .60, g.world('Wetness'), .28, .28, .25)
g.out(SUBSURFACE_COLOR=g.code('return C*float3(1,1,.55)*.7;', F3, C=tone), WORLD_POSITION_OFFSET=sway,
      NORMAL=g.code('return normalize(N*float3(1,1,sign(N.z+.01))+float3(0,0,.35));', F3, N=g.node('VertexNormalWS')))
g.seasons('plant')
g.save()

# Granite with lichen, and moss where rain stays.
g = Graph('M_Stone', usage=('nanite', 'instanced_static_meshes'), **PLAIN)
near, grit = g.photo('Concrete', g.box(170.)), g.photo('Tarmac', g.box(95.))
turf = g.photo('Lawn', g.box(120.))
patch = (g.tap(patches, g.box(260.), MASK), 'R')
moss = g.code('return smoothstep(.55,.85,N.z*.75+(S-.5)*1.1+(A.g-.5)*.5-.1);', F1, N=g.node('VertexNormalWS'), S=patch, A=(turf[0], 'RGB'))
g.out(NORMAL=g.bend(near[1], 1.6), AMBIENT_OCCLUSION=(near[2], 'R'))
g.soaked(g.code('''
float3 Rock = lerp(float3(.17,.158,.15),float3(.21,.165,.14),R)*A*2*lerp(1,B*2,.8);
Rock = lerp(Rock,float3(.33,.34,.27),smoothstep(.62,.72,1-S)*.5);
return lerp(Rock,float3(.052,.082,.018)*T*2.2,M);
''', F3, A=(near[0], 'RGB'), B=(grit[0], 'RGB'), T=(turf[0], 'RGB'), S=patch, M=moss, R=g.node('PerInstanceRandom')),
         g.code('return lerp(.62+.35*Q,.95,M);', F1, Q=(near[2], 'G'), M=moss), g.soak(), .45, .22, .35)
g.seasons('ground')
g.save()

# The forest floor: needles and litter between cushions of moss, fading into the turf outside.
HASH = Path(ART / 'road_materials.py').read_text(encoding='utf-8')
TURF = HASH.split("TURF = '''")[1].split("'''")[0]
g = Graph('M_Forest', two_sided=True, **PLAIN)
a, h = (g.node('TextureCoordinate', coordinate_index=i) for i in range(2))
near, wide = g.photo('Lawn', g.plane(210.)), g.photo('Lawn', g.plane(1370., .6))
field = [(g.tap(patches, g.plane(size, turn), MASK), 'R') for size, turn in ((3900., .4), (17300., 1.1), (83000., 2.3))]
bark, sand = g.photo('Bark', g.plane(130., .8)), g.photo('Render', g.plane(190., 2.1))
clump = [(g.tap(patches, g.plane(size, turn), MASK), 'R') for size, turn in ((420., .5), (1570., 1.9))]
inside = g.code('return smoothstep(0,4,H.x-abs(A.x)-6*Q+(L.g-.5)*2);', F1, A=a, H=h, Q=clump[1], L=(near[0], 'RGB'))
moss = g.code('return smoothstep(.42,.60,C1*.55+C2*.6+(L.g-.5)*.35);', F1, C1=clump[0], C2=clump[1], L=(near[0], 'RGB'))
g.soaked(g.code(TURF + '''
float3 Litter = lerp(float3(.088,.062,.038),float3(.062,.048,.032),C1)*lerp(1,K*2,.8*(1-Far))*lerp(1,D*2,.6);
float3 Moss = float3(.060,.092,.020)*lerp(A*2,1,Far*.85)*(.65+.8*C2);
return lerp(Turf,lerp(Litter,Moss,M)*(.75+.5*Q1),In);
''', F3, A=(near[0], 'RGB'), B=(wide[0], 'RGB'), Q1=field[0], Q2=field[1], Q3=field[2], Depth=g.node('PixelDepth'), Color=g.color(.0656, .148, .0368),
                K=(bark[0], 'RGB'), D=(sand[0], 'RGB'), C1=clump[0], C2=clump[1], M=moss, In=inside), .93, g.soak(), .42, .5, .2)
g.out(NORMAL=g.code('''
float Far = saturate((Depth-900)/7000);
float2 S = lerp(lerp(K.xy*.7+D.xy*.8,A.xy*1.6,M),A.xy*1.3,1-In)*(1-.8*Far);
return normalize(float3(N.xy+S,max(N.z,.2)));
''', F3, A=(near[1], 'RGB'), K=(bark[1], 'RGB'), D=(sand[1], 'RGB'), M=moss, In=inside, Depth=g.node('PixelDepth'), N=g.node('VertexNormalWS')))
g.seasons('ground')
g.save()

looks = dict(Plant=assets.load_asset(f'{ROOT}/M_Plant'), Stone=assets.load_asset(f'{ROOT}/M_Stone'))
for name in ('TallGrass', 'Lupin', 'Flowers', 'Fern', 'Bilberry', 'Bush', 'Reed', 'Deadwood', 'Stone'):
    options = u.FbxImportUI()
    for key, value in dict(import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False).items():
        options.set_editor_property(key, value)
    data = options.get_editor_property('static_mesh_import_data')
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                           vertex_color_import_option=u.VertexColorImportOption.REPLACE).items():
        data.set_editor_property(key, value)
    task = u.AssetImportTask()
    for key, value in dict(filename=str(ART / 'Trees' / f'SM_{name}.fbx'), destination_path=ROOT, destination_name=f'SM_{name}', automated=True,
                           replace_existing=True, save=False, options=options).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    mesh = assets.load_asset(f'{ROOT}/SM_{name}')
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', True)
    nanite.set_editor_property('shape_preservation', u.NaniteShapePreservation.PRESERVE_AREA if name != 'Stone' else u.NaniteShapePreservation.NONE)
    mesh.set_editor_property('nanite_settings', nanite)
    for index in range(len(mesh.get_editor_property('static_materials'))):
        mesh.set_material(index, looks['Stone' if name == 'Stone' else 'Plant'])
    u.log(f'PLANT {name} {mesh.get_bounding_box()}')
    assert assets.save_loaded_asset(mesh, False)
