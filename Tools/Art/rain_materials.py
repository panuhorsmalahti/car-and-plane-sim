"""Falling rain and the splashes it makes. Run with UnrealEditor-Cmd -run=pythonscript. Used by Rainfall.cpp.

Every drop is a card that lives in a box around the camera and wraps from one side to the other as the camera moves,
so the rain stands still in the world. Roofs come from T_Roofs, the vehicle around the player from Box* in MPC_World."""
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *


def carried(g, source):
    made = g.node('VertexInterpolator')
    g.link(source, made, '')
    return made


def way(g, name, x=0., y=0., z=0.):
    return g.node('VectorParameter', parameter_name=name, default_value=u.LinearColor(x, y, z, 0))


def roof(g, uv):
    tap = g.node('TextureSample', texture=roofs, sampler_type=S.SAMPLERTYPE_LINEAR_COLOR,
                 sampler_source=u.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS, mip_value_mode=u.TextureMipValueMode.TMVM_MIP_LEVEL)
    g.link(uv, tap, 'UVs')
    g.link(g.node('Constant', r=0), tap, 'MipLevel')
    return (tap, 'R')


# Eye is the camera and Shift the fall and drift so far, both within the box, worked out in double precision by the game.
PLACE = '''
float3 Rel = frac((Seed*Span+Shift-Wrap)/Span)*Span-Span*.5;
'''
INSIDE = '''
float3 Q = Rel+Eye-At.xyz;
bool Within = abs(dot(Q,AX.xyz))<AX.w && abs(dot(Q,AY.xyz))<AY.w && abs(dot(Q,AZ.xyz))<AZ.w;
'''
LIT = dict(blend_mode=u.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
           translucency_lighting_mode=u.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)


def data(g):
    seeds = [g.node('PerInstanceCustomData', const_default_value=0., data_index=i) for i in range(4)]
    return g.code('return float3(R,G,B);', F3, R=seeds[0], G=seeds[1], B=seeds[2]), seeds[3]


def camera_space(g):
    return g.node('WorldPosition', world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE_NO_OFFSETS)


# Streaks, as long as a drop moves past the eye while the shutter is open.
g = Graph('M_Rain', usage=('instanced_static_meshes',), **LIT)
seed, own = data(g)
span = way(g, 'Span', 2600, 2600, 1500)
box = {k: g.world(n) for k, n in dict(At='BoxAt', AX='BoxX', AY='BoxY', AZ='BoxZ').items()}
eye = way(g, 'Eye')
rel = g.code(PLACE + 'return Rel;', F3, Seed=seed, Span=span, Shift=way(g, 'Shift'), Wrap=way(g, 'Wrap'))
top = roof(g, g.code('return (Rel.xy+Eye.xy-G.xy)/G.z;', F2, Rel=rel, Eye=eye, G=g.world('Grid')))
place = g.code(INSIDE + '''
float Far = length(Rel);
bool Hidden = Own>Rain || Within || Top>Rel.z+Eye.z-G.w+15 || Far<45;
if (Hidden) return -P;
float Speed = length(Fall);
float3 Along = Fall/max(Speed,1);
float3 Side = normalize(cross(Along,Rel)+float3(1e-4,0,0));
float Wide = max(lerp(.11,.42,Flake),Far*Pixel*.62);
Rel += Flake*sin(T*float3(1.7,1.3,.9)*(1+Seed)+Seed.yzx*40)*float3(9,9,3);
return Rel+Along*(L.x*.01*max(Speed*Open,Flake*Wide*2))+Side*(L.y*.02*Wide)-P;
''', F3, Rel=rel, Eye=eye, Own=own, Rain=g.scalar('Much', 0.), Flake=g.scalar('Flake', 0.), T=g.node('Time'), Seed=seed, Top=top, G=g.world('Grid'), Fall=way(g, 'Fall', 0, 0, -850), Open=g.scalar('Open', .021),
               Pixel=g.scalar('Pixel', .0011), P=camera_space(g), L=g.node('LocalPosition'), **box)
thin = carried(g, g.code('float Far=length(Rel); float Own=lerp(.11,.42,Flake); return saturate(Own/max(Own,Far*Pixel*.62)*2.2+.10)*smoothstep(45,140,Far)*(1-smoothstep(Span.x*.36,Span.x*.5,Far));', F1,
                         Rel=rel, Span=span, Pixel=g.scalar('Pixel', .0011), Flake=g.scalar('Flake', 0.)))
g.out(WORLD_POSITION_OFFSET=place, BASE_COLOR=g.node('Constant3Vector', constant=u.LinearColor(.92, .95, 1, 1)), ROUGHNESS=1., SPECULAR=0.,
      OPACITY=g.code('float2 C=UV*2-1; return Thin*(1-C.y*C.y)*saturate((1-abs(C.x))*3)*lerp(.60,.95,Flake);', F1, Flake=g.scalar('Flake', 0.), UV=g.node('TextureCoordinate'), Thin=thin))
g.save()

# Splashes: a crown of droplets thrown up where a drop has just landed, in a new place each time.
g = Graph('M_Splash', usage=('instanced_static_meshes',), **LIT)
seed, own = data(g)
span = way(g, 'Span', 2000, 2000, 1500)
box = {k: g.world(n) for k, n in dict(At='BoxAt', AX='BoxX', AY='BoxY', AZ='BoxZ').items()}
eye = way(g, 'Eye')
clock = g.code('return T*(2.9+Seed.z*1.6)+Seed.z*50;', F1, T=g.node('Time'), Seed=seed)
flat = g.code('''
float Turn = floor(Clock);
float2 Where = frac(Seed.xy+frac(sin(float2(Turn*12.9898+Seed.z*78.2,Turn*39.3468+Seed.z*11.1))*43758.5453));
return frac((Where*Span.xy-Wrap.xy)/Span.xy)*Span.xy-Span.xy*.5;
''', F2, Clock=clock, Seed=seed, Span=span, Wrap=way(g, 'Wrap'))
top = roof(g, g.code('return (Rel+Eye.xy-G.xy)/G.z;', F2, Rel=flat, Eye=eye, G=g.world('Grid')))
rel = g.code('return float3(Flat,Top+G.w-Eye.z);', F3, Flat=flat, Top=top, G=g.world('Grid'), Eye=eye)
SIZE = 'float Size = lerp(2.6,6.5,Seed.z*Seed.z);\n'
g.out(WORLD_POSITION_OFFSET=g.code(INSIDE + SIZE + '''
float Far = length(Rel);
if (Own>Rain || Within || Far>Span.x*.5 || Rel.z<-3000) return -P;
float3 Z = normalize(-Rel), X = normalize(cross(float3(0,0,1),Z)+float3(1e-4,0,0)), Y = normalize(cross(Z,X)+float3(0,0,.6));
return Rel+(X*L.x+Y*(L.y+48))*.02*Size-P;
''', F3, Rel=rel, Eye=eye, Own=own, Rain=g.world('Rain'), Seed=seed, Span=span, P=camera_space(g), L=g.node('LocalPosition'), **box),
      BASE_COLOR=g.node('Constant3Vector', constant=u.LinearColor(.95, .97, 1, 1)), ROUGHNESS=1., SPECULAR=0.,
      OPACITY=g.code('''
float Age = frac(Clock)*2.6;
if (Age>1) return 0;
float2 C = float2(UV.x*2-1,1-UV.y);
float Sum = 0;
for (int I=0; I<7; ++I)
{
  float H = frac(sin(I*37.7+floor(Clock)*5.3)*911.3), Side = (I-3)*.27+(H-.5)*.5;
  float2 At = float2(Side*Age,(1.2+1.1*H)*Age-(1.9+.4*H)*Age*Age);
  Sum += smoothstep((.03+.05*frac(H*7))*(1.35-Age),.0,length((C-At)*float2(1,.8)));
}
// The film thrown up at the start.
Sum += smoothstep(.10,.0,abs(C.y-.30*Age-.18*C.x*C.x*Age))*smoothstep(.55*Age+.12,.1,abs(C.x))*(1-Age)*(1-Age)*.9;
return saturate(Sum)*(1-Age*.7)*.34*Near;
''', F1, Clock=carried(g, clock), UV=g.node('TextureCoordinate'),
                     Near=carried(g, g.code('float Far=length(Rel); return smoothstep(30,90,Far)*(1-smoothstep(Span.x*.25,Span.x*.48,Far));', F1, Rel=rel, Span=span))))
g.save()
