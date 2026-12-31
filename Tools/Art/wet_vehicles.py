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
        self.mat, self.count, self.outs, self.cold = assets.load_asset(path), 200, {}, None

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


# What driving leaves on a vehicle. Its components carry the amounts (custom primitive data): road dust, mud, brake dust and
# fine scratches on the car (ASkyline::UpdateGrime), and grime streaked along the airflow on the 737.
NOISE = (here / 'damage_materials.py').read_text().split("NOISE = '''")[1].split("'''")[0]
SPECK = NOISE + '''
struct FWear
{
  FN Fine;
  float Cloud(float3 P) { return Fine.At(P)*.5+Fine.At(P*2.1+9)*.3+Fine.At(P*4.7+31)*.2; }
  // Dust in x, mud in y, on the car: P in cm, x forward, z up from the road.
  float2 Car(float3 P,float3 N,float Dust,float Mud)
  {
    float Low = smoothstep(82,12,P.z), Tail = smoothstep(-185,-228,P.x)*.75;
    // The tyres throw it up and back.
    float2 Behind = float2(133,-133)-P.x;
    float2 Fan = smoothstep(8,42,Behind)*smoothstep(135,50,Behind)*smoothstep(26,2,(P.z-24)-Behind*.32);
    float Thrown = max(Fan.x,Fan.y)*step(58,abs(P.y));
    float Film = Cloud(P*.045), Grain = Cloud(P*.33+5), Run = Fine.At(P*float3(.9,.9,.05));
    // Rain and washing leave the most in the corner in front of the windscreen.
    float Scuttle = smoothstep(40,92,P.x)*smoothstep(108,88,P.x)*saturate(N.z*1.6-.5);
    float Lie = .16+.30*saturate(N.z)*Film+.85*Low*Low+.55*Tail+.75*Thrown+.25*Scuttle;
    float A = saturate(Dust*Lie*(.45+.95*Film)*(.7+.6*Run));
    float Reach = saturate(.10+.75*Low+1.3*Thrown+.35*Tail);
    float B = smoothstep(.02,.16,Mud*Reach*1.05-(1-Grain*.62-Fine.At(P*1.9+3)*.38)*.80-.02);
    return float2(A,B);
  }
};
FWear Wear;
'''


def amount(g, name, index):
    return g.node('ScalarParameter', parameter_name=name, default_value=0., use_custom_primitive_data=True, primitive_data_index=index)


def has(g, name):
    return name in map(str, graph.get_scalar_parameter_names(g.mat))


for path in ('M_R34Paint', 'M_Coachwork', 'M_Decal', 'M_WheelPBR'):
    g = Old('/Game/Vehicles/' + path)
    if has(g, 'Dust'):
        continue
    keys = ['BASE_COLOR', 'ROUGHNESS', 'METALLIC'] + (['CUSTOM_DATA0', 'CUSTOM_DATA1'] if path == 'M_R34Paint' else [])
    old = {k: g.had(k) or g.node('Constant', r=0) for k in keys}
    dust, mud, brake, scratch, grime = (amount(g, n, i) for i, n in enumerate(('Dust', 'Mud', 'BrakeDust', 'Scratches', 'Grime')))
    place, normal = g.node('LocalPosition'), g.node('VertexNormalWS')
    if path == 'M_WheelPBR':
        # P is about the hub, y along the axle. Pad dust bakes on where the spokes are deep; mud sits on the tyre.
        dirt = g.code(SPECK + '''
float R = length(P.xz), N1 = Wear.Cloud(P*.22), N2 = Wear.Cloud(P*.9+7);
float Pads = saturate(Brake*(.35+.85*N1)*smoothstep(27,20,R)*(.65+.35*smoothstep(23,6,R)));
float Soil = saturate(Dust*.45*(.4+N1)+smoothstep(.0,.25,Mud*(.55+.45*smoothstep(18,31,R))-(1-N2)*.8));
return float3(Pads,Soil,N2);
''', F3, P=place, Brake=brake, Dust=dust, Mud=mud)
        g.out(BASE_COLOR=g.code('return lerp(lerp(Old.rgb,float3(.040,.030,.022)*(.7+.6*D.z),D.x*.80),float3(.125,.093,.060)*(.6+.7*D.z),D.y*.85);', F3, Old=old['BASE_COLOR'], D=dirt),
              ROUGHNESS=g.code('return lerp(Old,.86,max(D.x*.8,D.y));', F1, Old=old['ROUGHNESS'], D=dirt),
              METALLIC=g.code('return Old*(1-max(D.x*.7,D.y));', F1, Old=old['METALLIC'], D=dirt))
        assert assets.save_loaded_asset(g.mat, False)
        continue
    # x dust, y mud, z the dark streaks of the airliner; -1 to 0 in z is brake dust on an alloy.
    dirt = g.code(SPECK + '''
if (Rim>.5)
{
  float R = length(P.xz), N1 = Wear.Cloud(P*.22), N2 = Wear.Cloud(P*.9+7);
  float Pads = saturate(Brake*(.35+.85*N1)*smoothstep(27,20,R)*(.65+.35*smoothstep(23,6,R)));
  float Soil = saturate(Dust*.45*(.4+N1)+smoothstep(.0,.25,Mud*(.55+.45*smoothstep(18,31,R))-(1-N2)*.8));
  return float3(Soil*.6,Soil*.4,-Pads);
}
if (Out<.5) return 0;
float3 D = 0;
if (Dust+Mud>.002) D.xy = Wear.Car(P,N,Dust,Mud);
if (Grime>.002)
{
  // Oil, soot and rain dry in lines along the airflow, most of it underneath.
  float Belly = saturate(.25-N.z), Lines = Wear.Fine.At(P*float3(.0045,.34,.34))*.6+Wear.Fine.At(P*float3(.012,1.1,1.1)+40)*.4;
  float Broken = Wear.Cloud(P*float3(.004,.02,.02)+3);
  D.z = saturate(Grime*(smoothstep(.50,.88,Lines)*(.30+.9*Belly)*smoothstep(.30,.62,Broken)+.10*Broken*Belly));
}
return D;
''', F3, P=place, N=normal, Dust=dust, Mud=mud, Grime=grime, Brake=brake, Rim=amount(g, 'Rim', 5), Out=g.scalar('Outside', 0.))
    g.out(BASE_COLOR=g.code('float3 C = lerp(Old.rgb,float3(.245,.205,.155),D.x*.78); float V = frac(sin(dot(floor(P*2.2),float3(12.99,78.23,37.72)))*4375.5)*.25+.55+.45*sin(P.x*.21+3*sin(P.z*.17))*sin(P.z*.33+P.x*.05); C = lerp(C,float3(.090,.064,.040)*(.75+.5*V),D.y*.94); return D.z<0 ? lerp(C,float3(.040,.030,.022),-D.z*.8) : C*lerp(1,float3(.36,.33,.29),D.z);', F3, Old=old['BASE_COLOR'], D=dirt, P=place),
          METALLIC=g.code('return Old*(1-saturate(D.x*.9+D.y+max(-D.z,0)*.7));', F1, Old=old['METALLIC'], D=dirt),
          ROUGHNESS=g.code('return lerp(lerp(Old,.80,saturate(D.x*1.1)),.92,saturate(D.y))+D.z*(D.z<0 ? -.5 : .2);', F1, Old=old['ROUGHNESS'], D=dirt))
    if path == 'M_R34Paint':
        # Fine swirls from cloths and brushes, seen where light glances off them. The corner by the windscreen is never quite clean.
        fine = g.code(SPECK + '''
float Foot = length(fwidth(P));
float Lines = 0;
for (int I=0; I<3; ++I)
{
  float3 Q = P+3*Wear.Fine.At(P*.07+I*7); float A = I*1.1+.4;
  float Across = dot(Q,normalize(float3(sin(A),cos(A)*.6,cos(A)))), Along = dot(Q,normalize(float3(cos(A),.3,-sin(A))));
  Lines += smoothstep(.80,.97,Wear.Fine.At(float3(Across*9,Along*.22,I*5)));
}
float Corner = smoothstep(30,84,P.x)*saturate(N.z*3-1.6);
return Scratches*(.10*saturate(Lines)*saturate(1.3-Foot*4)+.06)+Corner*.085;
''', F1, P=place, N=normal, Scratches=scratch)
        g.out(CUSTOM_DATA0=g.code('return Old*(1-saturate(D.x*.75+D.y));', F1, Old=old['CUSTOM_DATA0'], D=dirt),
              CUSTOM_DATA1=g.code('return saturate(Old+Fine+D.x*.35);', F1, Old=old['CUSTOM_DATA1'], D=dirt, Fine=fine))
    assert assets.save_loaded_asset(g.mat, False)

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
    skin = had['NORMAL'] or normal
    if coat:
        # Flakes need the place to a tenth of a millimetre. Far from the middle of the world LocalPosition is too coarse, the mesh's own is not.
        exact = g.node('VertexInterpolator')
        g.link(g.node('PreSkinnedPosition'), exact, '')
        fine_uv = g.code('float3 A=abs(cross(ddx(P)*50,ddy(P)*50)); return A.z>A.x*.8 && A.z>A.y*.8 ? P.xy : A.y>A.x ? float2(P.x,-P.z) : float2(P.y,-P.z);', F2, P=exact)
        # Sprayed lacquer dries with a faint dimple, a few millimetres across. It is gone from sight a few metres away.
        skin = g.code(NOISE + '''
float Foot = length(fwidth(P)); float Near = saturate(1.4-Foot*3.2);
if (Near<=0) return Old;
float3 Q = P*2.1; float E = .35;
float H = Fine.At(Q)+.4*Fine.At(Q*2.3+9);
float3 S = float3(Fine.At(Q+float3(E,0,0))+.4*Fine.At((Q+float3(E,0,0))*2.3+9),Fine.At(Q+float3(0,E,0))+.4*Fine.At((Q+float3(0,E,0))*2.3+9),Fine.At(Q+float3(0,0,E))+.4*Fine.At((Q+float3(0,0,E))*2.3+9))-H;
return normalize(Old-(S-N*dot(S,N))*.016*Near);
''', F3, P=exact, N=normal, Old=skin)
    g.out(NORMAL=g.code(TILT + 'return normalize(Old+(U*S.x+V*S.y)*.75);', F3, UV=uv, W=world, S=drops, Old=skin))
    if coat:
        # Aluminium flakes in the colour coat, each lying at its own slant: a few face the eye and flash, and others flash as it moves.
        # Where they are smaller than a pixel only their average is left: brighter seen square on, deeper towards the edges.
        g.out(BASE_COLOR=g.code('''
struct FFlake
{
  float3 Dice(float2 P) { float3 Q = frac(float3(P.xyx)*float3(.1031,.1030,.0973)); Q += dot(Q,Q.yxz+33.33); return frac((Q.xxy+Q.yzz)*Q.zyx); }
  // How brightly the flake at P flashes, about nothing on average; Size is in cm.
  float At(float2 P,float3 V,float3 N,float Size)
  {
    // Every size lies on a net of its own slant.
    float2 Way; sincos(Size*31+.5,Way.x,Way.y);
    float2 Q = float2(dot(P,Way.yx),dot(P,float2(-Way.x,Way.y)))/Size; Q.x += Dice(float2(floor(Q.y),4.2)).x*9;
    float2 Cell = floor(Q); float3 H = Dice(Cell), Lie = Dice(Cell+51.7)-.5;
    float Round = smoothstep(.55,.25,length(frac(Q)-.5-(H.xy-.5)*.4));
    return Round*pow(saturate(dot(normalize(N+Lie*.95),V)),26)*3.2-.35;
  }
};
FFlake Flake;
float Foot = max(length(ddx(UV)),length(ddy(UV))), Square = saturate(dot(N,Eye));
// Flakes never get smaller than two pixels: from further off each stands for a cluster, and flashes less.
float Step = max(0,log2(max(Foot*2,1e-5)/.035)), Size = .035*exp2(floor(Step));
float Flash = lerp(Flake.At(UV,Eye,N,Size),Flake.At(UV,Eye,N,Size*2),frac(Step))*.95*pow(.5,Step*.55)*saturate(4.5-Step);
// Neither dirt, primer nor bare steel has any.
float Metal = saturate(Metallic*1.6);
return saturate(Old.rgb*lerp(1,lerp(.80,1.10,Square*Square)*max(.45,1+Flash),Metal));
''', F3, Old=had['BASE_COLOR'], UV=fine_uv, N=normal, Eye=g.node('CameraVectorWS'), Metallic=g.had('METALLIC') or g.node('Constant', r=.5)))
        g.out(CUSTOM_DATA1=g.code('return lerp(Old,.03,saturate(S.z+Wet*.3));', F1, Old=had['CUSTOM_DATA1'], S=drops, Wet=water))
    else:
        # Dull parts go dark and glossy.
        g.out(ROUGHNESS=g.code('return lerp(Old,min(Old,lerp(.24,.04,S.z)),saturate(Wet));', F1, Old=had['ROUGHNESS'], S=drops, Wet=water),
              BASE_COLOR=g.code('return Old*lerp(1,.62,Wet*saturate(R*1.6-.4));', F3, Old=had['BASE_COLOR'], R=had['ROUGHNESS'], Wet=water))
    assert assets.save_loaded_asset(g.mat, False)

# Small things sit in the shade of what is around them, and curved edges a pixel wide do not sparkle (all the vehicle materials).
# Brushed and turned metal stretches its highlights across the lines; the engine does that on meshes without Nanite.
for path in ('M_R34Paint', 'M_Coachwork', 'M_WheelPBR', 'M_Decal', 'M_Window'):
    g = Old('/Game/Vehicles/' + path)
    g.mat.set_editor_property('normal_curvature_to_roughness', True)
    if path in ('M_Coachwork', 'M_WheelPBR', 'M_Decal') and not g.had('AMBIENT_OCCLUSION'):
        light, _ = g.nearby()
        g.out(AMBIENT_OCCLUSION=light)
    if path in ('M_Coachwork', 'M_WheelPBR') and 'BrushAxis' not in map(str, graph.get_vector_parameter_names(g.mat)):
        place, normal = g.exact()
        axis = g.node('VectorParameter', parameter_name='BrushAxis', default_value=u.LinearColor(1, 0, 0, 0))
        middle = g.node('VectorParameter', parameter_name='BrushAt', default_value=u.LinearColor(0, 0, 0, 0))
        # The way the lines run, and how far across them this point lies.
        lines = g.code('''
if (Much<.01) return float4(1,0,0,0);
float Flip = Kind>1.5 && P.y<0 ? -1 : 1; float3 Q = P*float3(1,Flip,1)-At;
float3 T = Kind>.5 ? cross(Axis,Q) : Axis-N*dot(Axis,N); T.y *= Kind>.5 ? Flip : 1;
float Across = Kind>.5 ? length(Q-Axis*dot(Q,Axis))+dot(Q,Axis) : dot(P,cross(N,T));
return float4(normalize(T+1e-5),Across);
''', F4, P=place, N=normal, Axis=(axis, 'RGB'), Much=(axis, 'A'), At=(middle, 'RGB'), Kind=(middle, 'A'))
        streak = g.code('''
if (Much<.01) return 0;
float Foot = fwidth(Way.w), Sum = 0;
for (int I=0; I<3; ++I)
{
  float Size = I==0 ? .11 : I==1 ? .038 : .014, X = Way.w/Size, F = frac(X), C = floor(X)+I*57;
  Sum += (lerp(frac(sin(C*12.9898)*43758.5453),frac(sin((C+1)*12.9898)*43758.5453),F*F*(3-2*F))-.5)*saturate(1.4-Foot/(Size*.6));
}
return Sum*Much;
''', F1, Way=lines, Much=(axis, 'A'))
        turned = g.node('Transform', transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                        transform_type=u.MaterialVectorCoordTransform.TRANSFORM_WORLD)
        g.link(g.code('return Way.xyz;', F3, Way=lines), turned, '')
        rough = g.had('ROUGHNESS')
        g.out(TANGENT=turned, ANISOTROPY=(axis, 'A'), ROUGHNESS=g.code('return clamp(Old+S*.16,.04,1);', F1, Old=rough, S=streak))
    if path == 'M_WheelPBR' and 'Pores' not in map(str, graph.get_scalar_parameter_names(g.mat)):
        # The skin of rubber and castings: pores of half a millimetre, gone before they are smaller than a pixel.
        pores = g.scalar('Pores', .10)
        place, _ = g.exact()
        slope = g.code('''
struct FSkin
{
  float Hash(float3 P) { P = frac(P*.1031); P += dot(P,P.zyx+31.32); return frac((P.x+P.y)*P.z); }
  float At(float3 P)
  {
    float3 I = floor(P), F = frac(P); F = F*F*(3-2*F); float2 E = float2(0,1);
    return lerp(lerp(lerp(Hash(I),Hash(I+E.yxx),F.x),lerp(Hash(I+E.xyx),Hash(I+E.yyx),F.x),F.y),
                lerp(lerp(Hash(I+E.xxy),Hash(I+E.yxy),F.x),lerp(Hash(I+E.xyy),Hash(I+E.yyy),F.x),F.y),F.z);
  }
} Skin;
float Foot = max(length(ddx(P)),length(ddy(P))); float3 Sum = 0; float2 E = float2(.2,0);
for (int I=0; I<2; ++I)
{
  float Size = I ? .17 : .05, Seen = saturate(1.6-Foot/(Size*.45)); if (Seen<=0) continue;
  float3 Q = P/Size; float H = Skin.At(Q);
  Sum += (float3(Skin.At(Q+E.xyy),Skin.At(Q+E.yxy),Skin.At(Q+E.yyx))-H)/E.x*Seen;
}
return Sum*Pores*(1-Metal*.7);
''', F3, P=place, Pores=pores, Metal=g.had('METALLIC'))
        flat = g.node('Transform', transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                      transform_type=u.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
        g.link(slope, flat, '')
        g.out(NORMAL=g.code('return normalize(float3(N.xy-S.xy,N.z));', F3, N=g.had('NORMAL'), S=flat))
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
# Road film, except where the blades have been.
film = g.code(SPECK + '''
if (Dust+Mud<.002 || Out<.5) return 0;
float2 D = Wear.Car(P,N,Dust,Mud*.6);
return saturate(D.x*.34+Dust*.05+D.y*.6)*(UV.z>.5 ? (Ago<90 ? .08 : .35) : 1);
''', F1, P=local, N=normal, Dust=amount(g, 'Dust', 0), Mud=amount(g, 'Mud', 1), Out=g.scalar('Outside', 0.), UV=uv, Ago=wiped)
# Breath and damp on the inside of an unheated windscreen, left and right half: thickest along the edges and in blotches.
fog = g.code('''
float F = UV.z>.5 ? lerp(Fog.x,Fog.y,smoothstep(-2,2,UV.x)) : 0;
if (F<.005) return 0;
float2 Q = UV.xy*.09; float Blot = .5+.25*sin(Q.x*2.1+sin(Q.y*3.7)*1.3)+.25*sin(Q.y*2.9+sin(Q.x*1.7+2)*1.6);
float Low = saturate(1-UV.y/26);
return saturate(F*1.5-(.5-.5*max(Blot,Low)))*F*.82;
''', F1, UV=uv, Fog=(way('Fog', 0, 0, 0, 0), 'RGBA'))
g.out(NORMAL=g.code(TILT.replace('ddx(UV)', 'ddx(UV.xy)').replace('ddy(UV)', 'ddy(UV.xy)') + 'return normalize(N+(U*S.x+V*S.y)*1.1);', F3, UV=uv, W=world, S=drops, N=normal),
      REFRACTION=g.code('return lerp(1,1.33,saturate(S.z*1.3));', F1, S=drops),
      ROUGHNESS=g.code('return lerp(lerp(lerp(Old,.55,Film),.03,S.z),.95,saturate(Fog*2));', F1, Old=had['ROUGHNESS'], S=drops, Film=film, Fog=fog),
      BASE_COLOR=g.code('return lerp(lerp(Old,float3(.30,.26,.20),saturate(Film*2.5)),float3(.62,.66,.70),saturate(Fog*3));', F3, Old=had['BASE_COLOR'], Film=film, Fog=fog),
      SPECULAR=g.code('return .5*lerp(Clear,1,S.z);', F1, Clear=clear, S=drops),
      # A drop is clear, a little darker at its rim. A thin film of the finest drops fogs what is not wiped.
      OPACITY=g.code('''
float Rim = saturate(length(S.xy)); float Film = Wet*Rain*saturate(Ago*.8)*.02;
return max(saturate(Old*Clear+S.z*(.05+.22*Rim*Rim*Rim)+Film+Dirt),Fog);
''', F1, Fog=fog, Dirt=film, Old=had['OPACITY'], Clear=clear, S=drops, Wet=water, Rain=g.world('Rain'), Ago=wiped),
      )
assert assets.save_loaded_asset(g.mat, False)
# The skin of the 737's wings and all that is fixed to them: coachwork that bends as FWingFlex tells it, in numbers of its own for each part.
if assets.does_asset_exist('/Game/Vehicles/M_Airframe'):
    assets.delete_asset('/Game/Vehicles/M_Airframe')
assert assets.duplicate_asset('/Game/Vehicles/M_Coachwork', '/Game/Vehicles/M_Airframe')
g = Old('/Game/Vehicles/M_Airframe')
bent = g.node('Transform', transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
              transform_type=u.MaterialVectorCoordTransform.TRANSFORM_WORLD)
g.link(g.code('''
float Y = P.y+Hinge, U = max(0,(abs(Y)-190)/1526), Tip = Y>0 ? Right : Left, D = Tip*U*U*(3-U)*.5;
float3 Up = float3(UpX,UpY,UpZ); if (dot(Up,Up)<.5) Up = float3(0,0,1);
// The wing keeps its length, so its tip also comes in a little.
return Up*D+float3(0,-sign(Y)*.6*D*D/max(abs(Y),400),0);
''', F3, P=g.node('PreSkinnedPosition'), Left=amount(g, 'BendLeft', 8), Right=amount(g, 'BendRight', 9), Hinge=amount(g, 'HingeY', 10),
              UpX=amount(g, 'UpX', 11), UpY=amount(g, 'UpY', 12), UpZ=amount(g, 'UpZ', 13)), bent, '')
g.out(WORLD_POSITION_OFFSET=bent)
g.mat.set_editor_property('max_world_position_offset_displacement', 270.)
assert assets.save_loaded_asset(g.mat, False)
# The vehicles are Nanite meshes (VehicleMeshes.cpp).
for path in [f'/Game/Vehicles/M_{n}' for n in ('R34Paint', 'Coachwork', 'Airframe', 'Decal', 'WheelPBR', 'Trim', 'Screen')] + ['/Game/Environment/M_Surface']:
    solid = assets.load_asset(path)
    if not solid.get_editor_property('used_with_nanite'):
        solid.set_editor_property('used_with_nanite', True)
        assert assets.save_loaded_asset(solid, False)
u.log('Wet vehicle materials saved')
