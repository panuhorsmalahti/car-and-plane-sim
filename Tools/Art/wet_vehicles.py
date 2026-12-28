"""Rain on vehicles: beads on paint and trim, running drops on glass, and glass wiped clear.

Rebuilds the vehicle materials (damage_materials.py, cockpit decals untouched) and adds the water on top.
Run with UnrealEditor-Cmd -run=pythonscript. FVehicleArt sets Outside on the parts of a vehicle that get wet,
UWetGlass (WetGlass.cpp) moves the drops and the wipers."""
from pathlib import Path
import sys
import unreal as u
here = Path(__file__).resolve().parent
sys.path.insert(0, str(here))
exec(compile((here / 'damage_materials.py').read_text(), 'damage_materials.py', 'exec'), {'__file__': str(here / 'damage_materials.py'), '__name__': '__main__'})
from material_graph import *


class Old(Graph):
    """Adds to a material that is already there."""
    def __init__(self, path):
        self.mat, self.count = assets.load_asset(path), 200

    def had(self, prop):
        node = graph.get_material_property_input_node(self.mat, getattr(P, 'MP_' + prop))
        return (node, graph.get_material_property_input_node_output_name(self.mat, getattr(P, 'MP_' + prop))) if node else None


DROPS = '''
struct FDrops
{
  float3 Dice(float2 P) { float3 Q = frac(float3(P.xyx)*float3(.1031,.1030,.0973)); Q += dot(Q,Q.yxz+33.33); return frac((Q.xxy+Q.yzz)*Q.zyx); }
  // Beads lying still: slope in xy, cover in z. Few is 1 when all places are taken.
  float3 Still(float2 P,float Size,float Few,float Foot)
  {
    // Each size lies on a net of its own slant, with its rows shifted, so that no lines show.
    float2 Way; sincos(Size*2.7+.4,Way.x,Way.y);
    float2 Q = float2(dot(P,Way.yx),dot(P,float2(-Way.x,Way.y)))/Size; Q.x += Dice(float2(floor(Q.y),4.2)).x*9;
    float2 Cell = floor(Q); float3 H = Dice(Cell);
    float R = (.13+.27*H.z*H.z)*step(H.x,Few), Clear = saturate(1.6-Foot/(Size*.22));
    float2 D = frac(Q)-(.36+.28*Dice(Cell+7.7).xy); D *= 1+.35*(H.y-.5)*float2(1,-1);
    float L = length(D)/max(R,.001);
    float2 Tilt = D/max(R,.001)*(.35+.65*L); Tilt = Tilt.x*Way.yx+Tilt.y*float2(-Way.x,Way.y);
    return L<1 ? float3(Tilt,1)*Clear*smoothstep(1,.80,L) : 0;
  }
  // Drops running along +Y, each with a trail of beads it has left behind.
  float3 Run(float2 P,float Wide,float Moved,float Few,float Foot)
  {
    float Lane = floor(P.x/Wide); float3 H = Dice(float2(Lane,3.1));
    float Long = Wide*(7+6*H.y);
    // They stick, then slip.
    float Go = Moved*(.55+.9*H.z)+H.x*Long*9; Go += sin(Go/Long*6.283*2+H.x*9)*Long*.075;
    float Y = (P.y-Go)/Long; float Row = floor(Y); float3 K = Dice(float2(Lane*1.7+2,Row));
    if (K.x>Few) return 0;
    float Sway = sin(P.y*.55+H.z*20)*.10+sin(P.y*.21+K.y*9)*.10;
    float2 D = float2(P.x/Wide-Lane-.5-Sway-(K.y-.5)*.3,(frac(Y)-.86)*Long/Wide);
    float R = .15+.10*K.z, Clear = saturate(1.6-Foot/(Wide*.2));
    float2 E = D*float2(1,D.y<0 ? .62 : 1);
    float L = length(E)/R; float3 Out = 0;
    if (L<1) Out = float3(E/R*(.4+.6*L),1)*smoothstep(1,.8,L);
    // The trail narrows and dries behind the drop.
    float Back = saturate(-D.y/(Long/Wide*.80));
    if (D.y<0 && Back<1)
    {
      float W = R*.62*(1-Back*.7), T = abs(D.x)/W;
      if (T<1) Out = max(abs(Out.z),0)>0 ? Out : float3(D.x/W*.45,0,.45*(1-Back))*smoothstep(1,.6,T);
      float2 B = float2(D.x,frac(D.y*2.3)-.5)/float2(1,1.6); float BR = R*.45*(1-Back)*step(.35,frac(K.z*7+floor(D.y*2.3)*.37));
      float BL = length(B)/max(BR,.001);
      if (BL<1 && Out.z<.5) Out = float3(B/max(BR,.001),.9)*smoothstep(1,.75,BL);
    }
    return Out*Clear;
  }
};
FDrops Drops;
'''
# From a slope along two directions on a panel to a normal in the world.
TILT = '''
float2 Dx = ddx(UV), Dy = ddy(UV); float3 Wx = ddx(W), Wy = ddy(W);
float Det = Dx.x*Dy.y-Dx.y*Dy.x; Det = abs(Det)<1e-9 ? 1e-9 : Det;
float3 U = normalize((Wx*Dy.y-Wy*Dx.y)/Det+1e-6), V = normalize((Wy*Dx.x-Wx*Dy.x)/Det+1e-6);
'''


def outside(g):
    """Water on this vehicle's skin, 0 in a garage and 0 on everything inside."""
    return g.code('return Wet*Open*Outside;', F1, Wet=g.world('Wetness'), Open=g.open(), Outside=g.scalar('Outside', 0.))


# Paint, bright trim and the printed livery: beads above, streaks running down the sides.
for path, coat in (('/Game/Vehicles/M_R34Paint', True), ('/Game/Vehicles/M_Coachwork', False), ('/Game/Vehicles/M_Decal', False)):
    g = Old(path)
    if not coat and path.endswith('Decal') and 'Outside' in map(str, graph.get_scalar_parameter_names(g.mat)):
        continue        # cockpit_assets.py makes this one, and it has its water already
    g.mat.set_editor_property('tangent_space_normal', False)
    had = {k: g.had(k) for k in ('NORMAL', 'ROUGHNESS', 'BASE_COLOR', 'CUSTOM_DATA1')}
    water = outside(g)
    local, world, normal = g.node('LocalPosition'), g.node('WorldPosition', world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE), g.node('VertexNormalWS')
    uv = g.code('float3 A=abs(cross(ddx(P),ddy(P))); return A.z>A.x*.8 && A.z>A.y*.8 ? P.xy : A.y>A.x ? float2(P.x,-P.z) : float2(P.y,-P.z);', F2, P=local)
    drops = g.code(DROPS + '''
if (Wet<.01) return 0;
float Foot = max(length(ddx(UV)),length(ddy(UV)));
if (Foot>1.2) return 0;
float Up = saturate(N.z*1.5);
float3 S = Drops.Still(UV,1.15,Wet*.55,Foot);
float3 S2 = Drops.Still(UV+31,.62,Wet*.55,Foot); if (S.z<.05) S = S2;
if (Up<.75) { float3 R = Drops.Run(UV,2.4,T*9,Rain*.55*(1-Up),Foot); if (R.z>.05) S = R; }
return S;
''', F3, UV=uv, Wet=water, Rain=g.world('Rain'), N=normal, T=g.node('Time'))
    g.out(NORMAL=g.code(TILT + 'return normalize(Old+(U*S.x+V*S.y)*.75);', F3, UV=uv, W=world, S=drops, Old=had['NORMAL'] or normal))
    if coat:
        g.out(CUSTOM_DATA1=g.code('return lerp(Old,.03,saturate(S.z+Wet*.3));', F1, Old=had['CUSTOM_DATA1'], S=drops, Wet=water))
    else:
        # Dull parts go dark and glossy.
        g.out(ROUGHNESS=g.code('return lerp(Old,min(Old,lerp(.24,.04,S.z)),saturate(Wet));', F1, Old=had['ROUGHNESS'], S=drops, Wet=water),
              BASE_COLOR=g.code('return Old*lerp(1,.62,Wet*saturate(R*1.6-.4));', F3, Old=had['BASE_COLOR'], R=had['ROUGHNESS'], Wet=water))
    assert assets.save_loaded_asset(g.mat, False)

# Tyres and wheels.
g = Old('/Game/Vehicles/M_WheelPBR')
rough, base = g.had('ROUGHNESS'), g.had('BASE_COLOR')
wet_already = 'Outside' in map(str, graph.get_scalar_parameter_names(g.mat))
water = g.code('return Wet*Outside;', F1, Wet=g.world('Wetness'), Outside=g.scalar('Outside', 1.))
if not wet_already:
    g.out(ROUGHNESS=g.code('return lerp(Old,min(Old,.30),Wet*.9);', F1, Old=rough, Wet=water), BASE_COLOR=g.code('return Old.rgb*lerp(1,.62,Wet);', F3, Old=base, Wet=water))
assert assets.save_loaded_asset(g.mat, False)

# Glass. The windscreen is laid out across and up its slope, side windows along the car and up.
g = Old('/Game/Vehicles/M_Window')
g.mat.set_editor_property('tangent_space_normal', False)
g.mat.set_editor_property('refraction_method', u.RefractionMode.RM_PIXEL_NORMAL_OFFSET)
had = {k: g.had(k) for k in ('ROUGHNESS', 'BASE_COLOR', 'OPACITY')}
water = outside(g)
local, world, normal = g.node('LocalPosition'), g.node('WorldPosition', world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE), g.node('VertexNormalWS')


def way(name, *v):
    return g.node('VectorParameter', parameter_name=name, default_value=u.LinearColor(*v))


uv = g.code('''
float3 A = abs(normalize(cross(ddx(P),ddy(P))));
bool Front = A.y<.72 && P.x>Screen.w;
return Front ? float3(P.y,(P.x-Screen.x)*Screen.y+P.z*Screen.z,1) : A.y>.72 ? float3(P.x,-P.z,0) : float3(P.y,-P.z,0);
''', F3, P=local, Screen=(way('Screen', 88, 0, 1, 1e6), 'RGBA'))
# Seconds since a blade last passed. Each has a pivot, an inner and outer reach; Beat is time into the stroke, how long
# a stroke lasts there and back, the time between the last two strokes, and 1 once it has run.
wiped = g.code('''
if (UV.z<.5) return 99;
float Ago = 99;
for (int I=0; I<2; ++I)
{
  float4 W = I ? WipeB : WipeA, Beat = I ? BeatB : BeatA;
  if (Beat.w<.5) continue;
  float2 D = UV.xy-W.xy; float R = length(D);
  if (R<W.z || R>W.w) continue;
  // The angle from the parked position, both turning the same way or towards each other.
  float A = degrees(atan2(D.y,D.x*(I ? Arc.z : Arc.y)))-Arc.w;
  float K = A/Arc.x; if (K<0 || K>1) continue;
  float First = acos(clamp(1-2*K,-1,1))/6.2831853*Beat.y, Second = Beat.y-First;
  float2 Since = Beat.x-float2(First,Second);
  Since += Beat.z*(Since<0);
  Ago = min(Ago,min(Since.x,Since.y));
}
return Ago;
''', F1, UV=uv, WipeA=(way('WipeA', 0, 0, 0, 0), 'RGBA'), WipeB=(way('WipeB', 0, 0, 0, 0), 'RGBA'), Arc=(way('Arc', 90, 1, 1, 0), 'RGBA'), BeatA=(way('BeatA', 0, 1, 0, 0), 'RGBA'), BeatB=(way('BeatB', 0, 1, 0, 0), 'RGBA'))
# From the seat the glass mirrors a dark cabin, not the bright world its lighting is taken from.
facing = g.node('TwoSidedSign')
whole = g.node('VertexColor')
clear = g.code('return Sign<0 ? lerp(1,.22,State) : 1;', F1, Sign=facing, State=(whole, 'R'))
drops = g.code(DROPS + '''
if (Wet<.01) return 0;
float2 Q = UV.xy; float Foot = max(length(ddx(Q)),length(ddy(Q)));
bool Front = UV.z>.5;
// Rain refills what the blades have cleared.
float Back = saturate(Ago*(.35+Rain*1.3)-.05), Big = saturate(Ago*.55-.25);
float3 S = Drops.Still(Q,1.35,Wet*.62*Big,Foot);
if (S.z<.05) S = Drops.Still(Q+13,.72,Wet*.75*Back,Foot);
if (S.z<.05) S = Drops.Still(Q+57,.36,Wet*.85*Back,Foot);
// Down when standing, up the screen and back along the sides at speed.
float2 Dir = Front ? float2(0,Move.w>.5 ? 1 : -1) : normalize(float2(-Move.z,1));
float2 P = Front ? float2(Q.x,Q.y*Dir.y) : float2(Q.x*Dir.y-Q.y*Dir.x,dot(Q,Dir));
float Gone = Front ? Move.x : Move.y;
float3 R = Drops.Run(P,3.1,Gone,(Rain*.6+Wet*.15)*Big,Foot);
if (R.z<.05) R = Drops.Run(P+float2(40,7),1.7,Gone*.7,(Rain*.6+Wet*.1)*Big,Foot);
if (R.z>.05) S = Front ? float3(R.x,R.y*Dir.y,R.z) : float3(R.x*Dir.y+R.y*Dir.x,-R.x*Dir.x+R.y*Dir.y,R.z);
return S;
''', F3, UV=uv, Wet=water, Rain=g.world('Rain'), Ago=wiped, Move=(way('Move', 0, 0, 0, 0), 'RGBA'))
g.out(NORMAL=g.code(TILT.replace('ddx(UV)', 'ddx(UV.xy)').replace('ddy(UV)', 'ddy(UV.xy)') + 'return normalize(N+(U*S.x+V*S.y)*1.1);', F3, UV=uv, W=world, S=drops, N=normal),
      REFRACTION=g.code('return lerp(1,1.33,saturate(S.z*1.3));', F1, S=drops),
      ROUGHNESS=g.code('return lerp(Old,.03,S.z);', F1, Old=had['ROUGHNESS'], S=drops),
      SPECULAR=g.code('return .5*lerp(Clear,1,S.z);', F1, Clear=clear, S=drops),
      # A drop is clear, a little darker at its rim. A thin film of the finest drops fogs what is not wiped.
      OPACITY=g.code('''
float Rim = saturate(length(S.xy)); float Film = Wet*Rain*saturate(Ago*.8)*.02;
return saturate(Old*Clear+S.z*(.05+.22*Rim*Rim*Rim)+Film);
''', F1, Old=had['OPACITY'], Clear=clear, S=drops, Wet=water, Rain=g.world('Rain'), Ago=wiped),
      )
assert assets.save_loaded_asset(g.mat, False)
# The vehicles are Nanite meshes (VehicleMeshes.cpp).
for path in [f'/Game/Vehicles/M_{n}' for n in ('R34Paint', 'Coachwork', 'Decal', 'WheelPBR', 'Trim', 'Screen')] + ['/Game/Environment/M_Surface']:
    solid = assets.load_asset(path)
    if not solid.get_editor_property('used_with_nanite'):
        solid.set_editor_property('used_with_nanite', True)
        assert assets.save_loaded_asset(solid, False)
u.log('Wet vehicle materials saved')
