"""Smoke, dust, steam and flames (M_Smoke), and air that shimmers with heat (M_Heat). Pictures from smoke_textures.py.

UTyreTrace places the puffs and gives each four numbers: thickness, tone, age from 0 to 1, and a seed.
Tone: 0 white to 1 black; 2 to 3 is dust; 3 to 4 is burning fuel that turns to soot.
ASimGameMode::Warm feeds M_Heat with jets of hot gas; it bends the finished picture."""
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *

pictures = []
for name in ('T_SmokeA', 'T_SmokeB'):
    task = u.AssetImportTask()
    for key, value in dict(filename=str(Path(__file__).resolve().parent / 'Textures' / f'{name}.png'), destination_path=ROOT,
                           destination_name=name, automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    made = assets.load_asset(f'{ROOT}/{name}')
    made.set_editor_property('srgb', False)
    made.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_BC7)
    assert assets.save_loaded_asset(made, False)
    pictures.append(made)

g = Graph('M_Smoke', '/Game/Vehicles', ('instanced_static_meshes',), blend_mode=u.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
          translucency_lighting_mode=u.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
thick, tone, age, seed = (g.node('PerInstanceCustomData', data_index=i) for i in range(4))
flat = g.node('TextureCoordinate')
# The puff unrolls as it ages: its picture is pushed about by slow curls, more at the rim than in the middle.
uv = g.code('''
float2 C = UV-.5, Q = C*5.1+Seed*37;
float2 Curl = float2(sin(Q.y+Age*2.3+2*sin(Q.x*.7)),cos(Q.x-Age*1.9+2*sin(Q.y*.6)))*.5+float2(sin(Q.y*2.7-Age*4),cos(Q.x*2.9+Age*3.4))*.2;
C += Curl*Age*.075*saturate(length(C)*3);
float Which = floor(frac(Seed)*3.999);
return (clamp(C+.5,.004,.996)+float2(fmod(Which,2),floor(Which*.5)))*.5;
''', F2, UV=flat, Age=age, Seed=seed)
a, b = (g.tap(p, uv, S.SAMPLERTYPE_LINEAR_COLOR) for p in pictures)


def local(source):
    turn = g.node('Transform', transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                  transform_type=u.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
    g.link(source, turn, '')
    return turn


sun = local(g.code('return normalize(lerp(S,float3(0,0,1),saturate(O)*.9)+float3(0,0,.001));', F3, S=g.world('SunWay'), O=g.world('Overcast')))
up = local(g.node('Constant3Vector', constant=u.LinearColor(0, 0, 1, 0)))
# How far each part is into the smoke as seen from the light, against the average puff.
g.out(BASE_COLOR=g.code('''
struct FSide { float On(float3 D,float3 A,float3 B) { float3 W = D*D; return dot(W,float3(D.x>0 ? A.x : B.x,D.y<0 ? A.y : B.y,D.z>0 ? A.z : B.z)); } };
FSide Side;
float Lit = .62*Side.On(Sun,A,B)+.38*Side.On(Up,A,B);
float3 Ink = Tone<1.5 ? lerp(.86,.030,saturate(Tone)) : Tone<3 ? float3(.36,.285,.19)*(1.1-.5*frac(Tone)) : float3(.03,.028,.027);
// Light that has gone through dark smoke loses more on the way.
float3 Out = Ink*lerp(.38,1.72,pow(saturate(Lit),lerp(.8,1.3,saturate(1-Ink.g))));
// Powder snow is lit from the ground as well.
return saturate(lerp(Out,.35+Out*1.1,Tone<.2 ? Snow : 0));
''', F3, A=(a, 'RGB'), B=(b, 'RGB'), Sun=sun, Up=up, Tone=tone, Snow=g.world('Snow')))
heat = g.code('''
if (Tone<3) return 0;
float Deep = B*.75+A*.35, Left = saturate((Deep*1.15-Age*1.25-.10)*1.9);
return Left*Left*(3-2*Left);
''', F1, A=(a, 'A'), B=(b, 'A'), Age=age, Tone=tone)
# Yellow-white where it burns deepest, red where it goes out.
g.out(EMISSIVE_COLOR=g.code('return float3(1,.34*pow(H,.9)+.02,.050*H*H*H)*(H*lerp(2.5,11,H));', F3, H=heat),
      ROUGHNESS=1, SPECULAR=0)
see = g.code('''
// Thin edges go first, so an old puff is torn, not a fading disc.
float Torn = Age*.62, Left = saturate((A-Torn*(1-B*.72))/(1-Torn*.6));
return saturate(Left*Thick*1.05+Heat*.55*saturate(Thick*2));
''', F1, A=(a, 'A'), B=(b, 'A'), Age=age, Thick=thick, Heat=heat)
# Nothing inside a car: the same body and cabin as UTyreTrace::Outside, up to two of them. Places are relative to the eye.
cars = {}
for i in range(2):
    for k, v in (('At', (0, 0, 0, 0)), ('X', (1, 0, 0, 0)), ('Y', (0, 1, 0, 0))):
        pin = g.node('VectorParameter', parameter_name=f'Car{k}{i}', default_value=u.LinearColor(*v))
        cars[f'{k}{i}'] = g.code('return float4(C,W);', F4, C=(pin, 'RGB'), W=(pin, 'A')) if k == 'At' else (pin, 'RGB')
see = g.code('''
struct FCar
{
  float Box(float3 P,float3 C,float3 H) { float3 Q = abs(P-C)-H; return length(max(Q,0))+min(max(Q.x,max(Q.y,Q.z)),0); }
  float Out(float3 P,float4 At,float3 X,float3 Y)
  {
    if (At.w<.5) return 1;
    P -= At.xyz;
    float3 L = float3(dot(P,X),dot(P,Y),dot(P,cross(X,Y)));
    return saturate(min(Box(L,float3(-8,0,54),float3(226,85,38)),Box(L,float3(-32,0,100),float3(108,66,34)))/26);
  }
};
FCar Car;
if (Tone>=3) return A;
float3 R = P-Eye;
return A*Car.Out(R,At0,X0,Y0)*Car.Out(R,At1,X1,Y1);
''', F1, A=see, Tone=tone, P=g.node('WorldPosition'), Eye=g.node('CameraPositionWS'), **cars)
soft = g.node('DepthFade', fade_distance_default=65.)
g.link(see, soft, 'Opacity')
g.out(OPACITY=soft)
g.save()

# Hot air. Each jet: At is its mouth and strength, Way its direction and length in cm.
g = Graph('M_Heat', material_domain=u.MaterialDomain.MD_POST_PROCESS, blendable_location=u.BlendableLocation.BL_SCENE_COLOR_BEFORE_BLOOM)
screen = g.node('ScreenPosition')
jets = {}
for i in range(3):
    jets[f'At{i}'] = g.node('VectorParameter', parameter_name=f'At{i}', default_value=u.LinearColor(0, 0, 0, 0))
    jets[f'Way{i}'] = g.node('VectorParameter', parameter_name=f'Way{i}', default_value=u.LinearColor(1, 0, 0, 100))
pins = {}
for k, v in jets.items():
    pins[k] = g.code('return float4(C,W);', F4, C=(v, 'RGB'), W=(v, 'A'))
shift = g.code('''
struct FAir
{
  float Hash(float3 P) { P = frac(P*float3(.1031,.1030,.0973)); P += dot(P,P.yzx+33.33); return frac((P.x+P.y)*P.z); }
  float At(float3 P)
  {
    float3 I = floor(P), F = frac(P); F = F*F*(3-2*F);
    return lerp(lerp(lerp(Hash(I),Hash(I+float3(1,0,0)),F.x),lerp(Hash(I+float3(0,1,0)),Hash(I+float3(1,1,0)),F.x),F.y),
      lerp(lerp(Hash(I+float3(0,0,1)),Hash(I+float3(1,0,1)),F.x),lerp(Hash(I+float3(0,1,1)),Hash(I+float3(1,1,1)),F.x),F.y),F.z);
  }
  float2 Wave(float3 P) { return float2(At(P)+.5*At(P*2.3+7),At(P+31)+.5*At(P*2.3+53))-.75; }
  // Where the look passes closest to the middle of the jet, and how much hot air it goes through there.
  float2 Jet(float3 Eye,float3 D,float Far,float4 At,float4 Way,float T)
  {
    if (At.w<=.001) return 0;
    // At is relative to the eye.
    float3 W = -At.xyz; float B = dot(D,Way.xyz), Dd = dot(D,W), E = dot(Way.xyz,W), Den = max(1-B*B,.02);
    float Along = clamp((E-B*Dd)/Den,0,Way.w), Look = clamp(dot(At.xyz+Way.xyz*Along,D),0,Far);
    float3 Spot = D*Look, From = Spot-At.xyz; Along = dot(From,Way.xyz);
    if (Along<0 || Along>Way.w) return 0;
    float R = Way.w*.016+Along*.115, Off = length(From-Way.xyz*Along)/R;
    float Fall = 1-Along/Way.w, Hit = exp(-Off*Off*1.4)*Fall*At.w*saturate(Look/60);
    // The eddies ride with the gas and grow with the jet; a view from far away sees them small.
    float3 Local = (From-Way.xyz*(T*Way.w*1.1))/(R*.9+Way.w*.014);
    return Wave(Local)*Hit*saturate(R*2.2/max(Look,1)*6);
  }
};
FAir Air;
float3 To = P-Eye; float Far = length(To); float3 D = To/max(Far,1);
float2 Sum = (Air.Jet(Eye,D,Far,At0,Way0,T)+Air.Jet(Eye,D,Far,At1,Way1,T)+Air.Jet(Eye,D,Far,At2,Way2,T))*.008;
// Over warm asphalt the air near the ground ripples, seen only at a grazing look from far enough.
if (Ground>.01)
{
  float Low = smoothstep(.030,.004,abs(D.z))*smoothstep(5000,26000,Far)*smoothstep(400,150,Up)*(Far<400000 ? 1 : .0);
  float Turn = atan2(D.y,D.x);
  Sum += Air.Wave(float3(Turn*150,D.z*900-T*1.6,T*.9))*float2(.6,1)*Low*Ground*.0021;
}
return clamp(UV+Sum,.001,.999);
''', F2, UV=(screen, 'ViewportUV'), P=g.node('WorldPosition'), Eye=g.node('CameraPositionWS'), T=g.node('Time'),
              Ground=g.scalar('Ground', 0), Up=g.scalar('Up', 1000), **pins)
scene = g.node('SceneTexture', scene_texture_id=u.SceneTextureId.PPI_POST_PROCESS_INPUT0)
g.link(shift, scene, 'Coordinates')
g.out(EMISSIVE_COLOR=g.code('return C.rgb;', F3, C=(scene, 'Color')))
g.save()
