"""Materials and meshes of the buildings and the street furniture. Run after buildings.py and props.py, in the editor commandlet.
Set ONLY=Name,Name in the environment to import just those meshes."""
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *
ART = Path(__file__).resolve().parent
PLAIN = dict(tangent_space_normal=False)
MASK = S.SAMPLERTYPE_MASKS
USE = ('nanite', 'instanced_static_meshes')
for surface in ('Tarmac', 'Render', 'Concrete', 'Bricks'):
    maps[surface] = tuple(assets.load_asset(f'{ROOT}/Photo/T_{surface}_{k}') for k in 'DNM')
patches = assets.load_asset(f'{ROOT}/T_Patches')

# Painted things: the colour is in the vertices; dust settles on top and rain leaves streaks.
g = Graph('M_Prop', usage=USE, **PLAIN)
near = g.photo('Render', g.box(140.))
stain = (g.tap(patches, g.box(700.), MASK), 'R')
paint = g.code('''
float Dust = saturate(N.z*.8)*S*.35+saturate(.25-S)*.5;
return lerp(V.rgb*lerp(1,A*2,.16)*(.9+.2*S),float3(.20,.18,.15),Dust);
''', F3, V=(g.node('VertexColor'), ''), A=(near[0], 'RGB'), S=stain, N=g.node('VertexNormalWS'))
g.out(NORMAL=g.bend(near[1], .35))
g.soaked(paint, g.code('return saturate(.46+.35*(M-.5)+.25*S);', F1, M=(near[2], 'G'), S=stain), g.soak(), .22, .10, .45)
g.seasons('wall')
g.save()

# Zinc, steel and painted sheet metal.
g = Graph('M_PropMetal', usage=USE, **PLAIN)
near = g.photo('Render', g.box(90.))
stain = (g.tap(patches, g.box(260.), MASK), 'R')
g.out(METALLIC=g.code('return saturate((min(V.r,min(V.g,V.b))-.12)*3)*.85;', F1, V=(g.node('VertexColor'), '')), NORMAL=g.bend(near[1], .22))
g.soaked(g.code('return V.rgb*(.82+.36*S)*lerp(1,A*2,.12);', F3, V=(g.node('VertexColor'), ''), A=(near[0], 'RGB'), S=stain),
         g.code('return saturate(.36+.28*S+.3*(M-.5));', F1, M=(near[2], 'G'), S=stain), g.soak(), .16, .06, .4)
g.save()

# Lamps and lit signs: the colour of the vertices glows after dark.
g = Graph('M_PropLamp', usage=USE, **PLAIN)
g.out(BASE_COLOR=g.code('return V.rgb*.75;', F3, V=(g.node('VertexColor'), '')), ROUGHNESS=.35,
      EMISSIVE_COLOR=g.code('return V.rgb*(.02+2.6*Dark);', F3, V=(g.node('VertexColor'), ''), Dark=g.world('Dark')))
g.save()

# Glass with a room behind it: the ray goes on to the walls, floor and ceiling of a box as wide as the bay.
g = Graph('M_Pane', usage=USE, **PLAIN)
room = g.code('''
float3 T = normalize(cross(float3(0,0,1),N)+float3(1e-4,0,0));
float3 D = float3(dot(C,T),-C.z,max(dot(C,N),.04));
D.xy += .0001*(step(0,D.xy)*2-1);
float2 Q = UV*100;
float4 H = frac(sin(I*float4(127.1,311.7,74.7,269.5)+float4(1,3,7,9))*float4(437.5,158.5,853.4,221.7));
float3 Lo = float3(-205,6,0), Hi = float3(205,285,330+220*H.x), P = float3(Q,0);
float3 K = (lerp(Lo,Hi,step(0,D))-P)/D;
float F = min(K.x,min(K.y,K.z));
P += D*F;
float3 Wall = lerp(float3(.60,.57,.50),H.y<.5 ? float3(.55,.60,.57) : float3(.66,.52,.40),H.z);
float3 Col = K.y<=F ? (D.y<0 ? float3(.24,.14,.075)*(.8+.4*frac(floor(P.x/14)*.37)) : float3(.72,.71,.68)) : Wall;
// Furniture against the back wall: a shelf or a picture, and a door.
if (K.z<=F)
{
    float2 B = P.xy-float2(lerp(-110,60,H.w),0);
    if (abs(B.x)<62 && B.y<95+90*H.y) Col = float3(.13,.085,.05)*(1+.6*step(.5,frac(B.y/38)));
    else if (abs(P.x-120*(H.w>.5 ? -1 : 1))<42 && P.y<215) Col = float3(.62,.61,.57);
}
float3 Lamp = float3(0,255,170);
float3 Tone = H.y<.62 ? float3(1,.62,.30) : H.y<.92 ? float3(1,.80,.58) : float3(.55,.72,1);
float Glow = 1/(1+dot(P-Lamp,P-Lamp)/26000)*step(H.x,.38);
// Daylight reaches in from the window and dies away.
float3 Day = Shade*(.16+.75*exp(-P.z/140));
float3 Lit = Col*(Day*(1-Dark)+Tone*Glow*1.5*Dark+Shade*.05);
// Curtains hang at the sides of about two rooms in three.
float Side = 205-lerp(125,155,H.z), Cloth = step(H.w,.66)*smoothstep(Side-1.5,Side+1.5,abs(Q.x)-0*Q.y);
float Fold = .72+.28*sin(Q.x*.55+2*sin(Q.x*.13));
float3 Linen = lerp(float3(.74,.71,.64),H.y>.7 ? float3(.42,.18,.12) : float3(.36,.44,.47),step(.5,H.z))*Fold;
Lit = lerp(Lit,Linen*(Shade*.45*(1-Dark)+Tone*step(H.x,.38)*.42*Dark+Shade*.05),Cloth);
return Lit;
''', F3, N=g.node('VertexNormalWS'), C=g.node('CameraVectorWS'), UV=g.node('TextureCoordinate'), I=g.node('PerInstanceRandom'), Dark=g.world('Dark'),
              Shade=g.world('Shade'))
g.out(BASE_COLOR=g.code('return float3(.012,.014,.015);', F3), ROUGHNESS=.05, SPECULAR=.62, EMISSIVE_COLOR=room,
      NORMAL=g.code('return normalize(N+(frac(sin(I*float3(91.7,37.3,57.1))*4375.5)-.5)*.014);', F3, N=g.node('VertexNormalWS'), I=g.node('PerInstanceRandom')))
g.save()

# Clear glass and wire mesh let part of what is behind through, dithered.
g = Graph('M_PropGlass', usage=USE, blend_mode=u.BlendMode.BLEND_MASKED, dither_opacity_mask=True, **PLAIN)
g.out(BASE_COLOR=g.code('return float3(.02,.03,.03);', F3), ROUGHNESS=.04, SPECULAR=.7,
      OPACITY_MASK=g.code('return lerp(.40,.95,pow(1-abs(dot(C,N)),3));', F1, C=g.node('CameraVectorWS'), N=g.node('VertexNormalWS')))
g.save()
g = Graph('M_PropMesh', usage=USE, blend_mode=u.BlendMode.BLEND_MASKED, dither_opacity_mask=True, **PLAIN)
g.out(BASE_COLOR=g.code('return float3(.30,.32,.33);', F3), ROUGHNESS=.42, METALLIC=.7, OPACITY_MASK=g.code('''
float2 Q = float2(UV.x+UV.y,UV.x-UV.y)*14, W = fwidth(Q)+.001, E = abs(frac(Q)-.5);
float2 L = smoothstep(.5-.055-W,.5-.055+W*.3,E);
return lerp(max(L.x,L.y),.2,saturate(max(W.x,W.y)*1.4));
''', F1, UV=g.node('TextureCoordinate')))
g.save()

LOOKS = dict(Glazing='M_PropGlass', Mesh='M_PropMesh', Skin='M_Paint', Chimney='M_Brick', Paint='M_Prop', Metal='M_PropMetal', Lamp='M_PropLamp', Pane='M_Pane')
import os
only = os.environ["ONLY"].split(",") if os.environ.get("ONLY") else None
for file in sorted((ART / 'Props').glob('SM_*.fbx')):
    name = file.stem
    if only and name[3:] not in only:
        continue
    options = u.FbxImportUI()
    for key, value in dict(import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False).items():
        options.set_editor_property(key, value)
    data = options.get_editor_property('static_mesh_import_data')
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                           vertex_color_import_option=u.VertexColorImportOption.REPLACE).items():
        data.set_editor_property(key, value)
    task = u.AssetImportTask()
    for key, value in dict(filename=str(file), destination_path=f'{ROOT}/Props', destination_name=name, automated=True,
                           replace_existing=True, save=False, options=options).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    mesh = assets.load_asset(f'{ROOT}/Props/{name}')
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', True)
    mesh.set_editor_property('nanite_settings', nanite)
    for index, slot in enumerate(mesh.get_editor_property('static_materials')):
        mesh.set_material(index, assets.load_asset(f"{ROOT}/{LOOKS[str(slot.get_editor_property('material_slot_name')).split('_')[0]]}"))
    u.log(f'PROP {name} {mesh.get_bounding_box()}')
    assert assets.save_loaded_asset(mesh, False)
