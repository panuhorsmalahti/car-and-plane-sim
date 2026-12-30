"""Tracks on flat instanced quads: torn turf and mud, and grooves, tread and footprints in snow.

Per-instance custom data 0 is how much the wheel dug in, 0 to 1, plus what it went into:
0 earth, 2 snow on a road, 4 snow on open ground, 6 a footprint.
"""
import unreal as u

assets, graph, P = u.EditorAssetLibrary, u.MaterialEditingLibrary, u.MaterialProperty
PATH = '/Game/Environment/M_Mud'
if assets.does_asset_exist(PATH):
    mat = assets.load_asset(PATH)
else:
    mat = u.AssetToolsHelpers.get_asset_tools().create_asset('M_Mud', '/Game/Environment', u.Material, u.MaterialFactoryNew())
graph.delete_all_material_expressions(mat)
mat.set_editor_property('blend_mode', u.BlendMode.BLEND_MASKED)
mat.set_editor_property('used_with_instanced_static_meshes', True)


def node(cls, x, y, **values):
    expr = graph.create_material_expression(mat, cls, x, y)
    for key, value in values.items():
        expr.set_editor_property(key, value)
    return expr


def custom(code, kind, y, **inputs):
    expr = node(u.MaterialExpressionCustom, -400, y, code=NOISE + code, output_type=kind)
    pins = []
    for name in inputs:
        pin = u.CustomInput()
        pin.set_editor_property('input_name', name)
        pins.append(pin)
    expr.set_editor_property('inputs', pins)
    for name, source in inputs.items():
        assert graph.connect_material_expressions(source, '', expr, name), name
    return expr


snow = node(u.MaterialExpressionCollectionParameter, -900, 600, collection=assets.load_asset('/Game/Environment/MPC_World'), parameter_name='Snow')
road = node(u.MaterialExpressionCollectionParameter, -900, 750, collection=assets.load_asset('/Game/Environment/MPC_World'), parameter_name='RoadSnow')

NOISE = '''
struct FN {
  float Hash(float2 P) { float3 Q = frac(P.xyx*.1031); Q += dot(Q,Q.yzx+33.33); return frac((Q.x+Q.y)*Q.z); }
  float At(float2 P) {
    float2 I = floor(P), F = frac(P); F = F*F*(3-2*F);
    return lerp(lerp(Hash(I),Hash(I+float2(1,0)),F.x),lerp(Hash(I+float2(0,1)),Hash(I+float2(1,1)),F.x),F.y); }
  // How deep the snow is pressed, 0 to 1, and in y the ridge pushed up beside it.
  float2 Groove(float2 UV,float3 World,float Kind) {
    float Off = abs(UV.y*2-1), N = At(World.xy*.22)-.5, M = At(World.xy*.7+11)-.5;
    if (Kind>5) {
      // Sole and heel, narrow between them.
      float X = UV.x, W = X<.34 ? sqrt(saturate(1-pow((X-.18)/.17,2)))*.74 : X<.44 ? .52 : sqrt(saturate(1-pow((X-.68)/.31,2)))*.92;
      return float2(smoothstep(0,.16,W-Off+M*.08),0);
    }
    float In = smoothstep(0,.14,.57+N*.07+M*.05-Off);
    return float2(In,(1-In)*smoothstep(.98,.70,Off+N*.4)*(.55+.9*(M+.5)));
  }
  float Clods(float2 P) { return At(P*.09)*.45+At(P*.27+17)*.33+At(P*.8+5)*.22; }
};
FN Soil;
'''
F1, F3 = u.CustomMaterialOutputType.CMOT_FLOAT1, u.CustomMaterialOutputType.CMOT_FLOAT3
KIND = 'float Kind = floor(Dug0/2+.001)*2, Dug = Dug0-Kind;\n'
uv = node(u.MaterialExpressionTextureCoordinate, -900, 0)
dug = node(u.MaterialExpressionPerInstanceCustomData, -900, 150, data_index=0)
world = node(u.MaterialExpressionWorldPosition, -900, 300)
wet = node(u.MaterialExpressionScalarParameter, -900, 450, parameter_name='Wetness', default_value=0.)

# The quad is wider than the tyre: a rut in the middle, crushed grass either side, and clods thrown over the edge.
SHAPE = '''
float Off = abs(UV.y*2-1);
float N = Soil.Clods(World.xy), Wide = Soil.At(World.xy*.021+3), Patch = Soil.At(World.xy*.055+41);
// The rut wanders in width, and where the wheel hardly dug in the turf holds together.
float Rut = (.40+.22*Dug+(Wide-.5)*.34)-Off;
float Bare = Rut*2.6+(N-.5)*1.5+(Patch-.62)*(1.9-1.2*Dug)+(Dug-.45)*.8;
'''
mask = custom(KIND + SHAPE + '''
// Marks in snow go with the snow, and those in earth lie beneath it.
if (Kind>1) {
  if (max(Snow,RoadSnow)<.3 || (Kind<3 && RoadSnow<.6)) return 0;
  float2 G = Soil.Groove(UV,World,Kind);
  return max(G.x,G.y*1.3)>.34 ? 1 : 0;
}
if (Snow>.55) return 0;
float Clod = Soil.At(World.xy*.55+77);
float Crushed = Rut+.16+(Soil.At(World.xy*.9)-.5)*.75+(Patch-.5)*.3;
return max(Bare, max(Crushed*2.2, (Clod-.86+.05*Dug)*8*(1-Off))) > .30 ? 1 : 0;
''', F1, 0, Snow=snow, RoadSnow=road, UV=uv, Dug0=dug, World=world)
assert graph.connect_material_property(mask, '', P.MP_OPACITY_MASK)

colour = custom(KIND + SHAPE + '''
float Fine = Soil.At(World.xy*.35), Big = Soil.At(World.xy*.03+9), Blade = Soil.At(float2(World.x*.9,World.y*.9)+30);
float3 Mud = lerp(float3(.052,.033,.018),float3(.150,.102,.060),saturate(Fine*.6+Big*.5));
// Darkest at the bottom of the rut, dry crumbs on its shoulders.
Mud *= lerp(1.25,.72,saturate(Rut*2.4));
float3 Grass = lerp(float3(.040,.075,.018),float3(.095,.120,.036),Blade)*(.75+.5*Fine);
float3 Soil_ = lerp(Grass,Mud,smoothstep(-.05,.45,Bare+(Blade-.5)*.7))*(1-.42*Wet);
if (Kind<1) return Soil_;
// Pressed snow is denser and bluer. On a road the asphalt shows through where the tread has cleared it.
float2 G = Soil.Groove(UV,World,Kind);
float3 Fresh = float3(.80,.83,.87)*(.94+.1*Fine), Pressed = float3(.47,.53,.62)*(.88+.2*Fine);
float3 C = lerp(Fresh,Pressed,G.x);
if (Kind<3) C = lerp(C,float3(.16,.17,.185)*(.8+.4*Fine),G.x*smoothstep(.42,.74,Soil.At(World.xy*float2(.05,.05)+9)*.5+Fine*.3+Dug*.35));
return C;
''', F3, 250, Snow=snow, UV=uv, World=world, Dug0=dug, Wet=wet)
assert graph.connect_material_property(colour, '', P.MP_BASE_COLOR)

rough = custom(KIND + 'if (Kind>1) return .72; return lerp(.95,.34+.3*Soil.At(World.xy*.2),Wet*Dug);', F1, 500, World=world, Dug0=dug, Wet=wet)
assert graph.connect_material_property(rough, '', P.MP_ROUGHNESS)

# Clods and the ridges the tread pushes up.
normal = custom(KIND + '''
if (Kind>1) {
  // The way across and along the track, from how the strip lies on the screen.
  float3 PX = ddx(World), PY = ddy(World);
  float2 TX = ddx(UV), TY = ddy(UV);
  float D = PX.x*PY.y-PX.y*PY.x;
  if (abs(D)<1e-9) return float3(0,0,1);
  float2 GradU = float2(TX.x*PY.y-TY.x*PX.y,TY.x*PX.x-TX.x*PY.x)/D, GradV = float2(TX.y*PY.y-TY.y*PX.y,TY.y*PX.x-TX.y*PY.x)/D;
  float2 AlongWay = normalize(GradU+1e-8), Across = normalize(GradV+1e-8);
  float Step = max(length(PX.xy),length(PY.xy)), Fade = saturate(1.6-Step/1.5);
  float Du = length(GradU), Dv = length(GradV);
  // Two samples each way give the slope of the walls.
  float2 A = Soil.Groove(UV-float2(0,Dv),World,Kind), B = Soil.Groove(UV+float2(0,Dv),World,Kind);
  float Slope = ((B.y*2.2-B.x*3.0)-(A.y*2.2-A.x*3.0))*.5;
  float2 G = Soil.Groove(UV,World,Kind);
  float Way = dot(World.xy,AlongWay), Over = (UV.y*2-1);
  float Bars = Kind>5 ? sin(Way*3.6) : sin((Way+abs(Over)*9)*1.9)*step(.07,abs(frac(Over*2.6)-.5));
  float2 N = -Across*Slope*.55-AlongWay*Bars*.42*G.x*Fade;
  N += (float2(Soil.At(World.xy*.8),Soil.At(World.xy*.8+31))-.5)*.35;
  return normalize(float3(N,1));
}
float E = 1.2;
float H = Soil.Clods(World.xy), X = Soil.Clods(World.xy+float2(E,0)), Y = Soil.Clods(World.xy+float2(0,E));
return normalize(float3((H-X)*3,(H-Y)*3,1));
''', F3, 700, World=world, UV=uv, Dug0=dug)
mat.set_editor_property('tangent_space_normal', False)
assert graph.connect_material_property(normal, '', P.MP_NORMAL)

assert assets.save_loaded_asset(mat, False)
u.log('Mud material saved')
