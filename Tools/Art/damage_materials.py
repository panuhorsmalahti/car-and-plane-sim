"""Crash damage in the car materials, and the sparks and smoke that go with it.

Red in the vertex colour is the state of the surface: 1 as new, 0 ruined. The base materials are
rebuilt first by skyline_paint.py and materials.py; this adds the damaged look on top of them.
"""
from pathlib import Path
import unreal as u

here = Path(__file__).resolve().parent
for script in ('materials.py', 'skyline_paint.py'):
    exec(compile((here / script).read_text(), script, 'exec'), {'__file__': str(here / script), '__name__': '__main__'})

assets, graph, P = u.EditorAssetLibrary, u.MaterialEditingLibrary, u.MaterialProperty


def load(name, blend=None):
    path = '/Game/Vehicles/' + name
    if assets.does_asset_exist(path):
        mat = assets.load_asset(path)
    else:
        mat = u.AssetToolsHelpers.get_asset_tools().create_asset(name, '/Game/Vehicles', u.Material, u.MaterialFactoryNew())
        graph.delete_all_material_expressions(mat)
    if blend is not None:
        graph.delete_all_material_expressions(mat)
        mat.set_editor_property('blend_mode', blend)
        mat.set_editor_property('used_with_instanced_static_meshes', True)
        mat.set_editor_property('two_sided', True)
    return mat


class Graph:
    def __init__(self, mat):
        self.mat, self.y = mat, 900

    def node(self, cls, **values):
        self.y += 90
        expr = graph.create_material_expression(self.mat, cls, -900, self.y)
        for key, value in values.items():
            expr.set_editor_property(key, value)
        return expr

    def wire(self, a, b, slot='', out=''):
        assert graph.connect_material_expressions(a, out, b, slot), (a, b, slot)

    def output(self, a, prop, out=''):
        assert graph.connect_material_property(a, out, prop)

    def custom(self, code, kind, **inputs):
        expr = self.node(u.MaterialExpressionCustom, code=code, output_type=kind)
        pins = []
        for name in inputs:
            pin = u.CustomInput()
            pin.set_editor_property('input_name', name)
            pins.append(pin)
        expr.set_editor_property('inputs', pins)
        for name, source in inputs.items():
            source = source if isinstance(source, tuple) else (source, '')
            self.wire(source[0], expr, name, source[1])
        return expr

    def existing(self, prop):
        return graph.get_material_property_input_node(self.mat, prop)


F1, F2, F3 = (getattr(u.CustomMaterialOutputType, f'CMOT_FLOAT{n}') for n in (1, 2, 3))

# Scratches run along the car; bare metal and primer show where the paint is gone.
NOISE = '''
struct FN {
  float Hash(float3 P) { P = frac(P*float3(.1031,.1030,.0973)); P += dot(P,P.yzx+33.33); return frac((P.x+P.y)*P.z); }
  float At(float3 P) {
    float3 I = floor(P), F = frac(P); F = F*F*(3-2*F);
    return lerp(lerp(lerp(Hash(I),Hash(I+float3(1,0,0)),F.x),lerp(Hash(I+float3(0,1,0)),Hash(I+float3(1,1,0)),F.x),F.y),
      lerp(lerp(Hash(I+float3(0,0,1)),Hash(I+float3(1,0,1)),F.x),lerp(Hash(I+float3(0,1,1)),Hash(I+float3(1,1,1)),F.x),F.y),F.z); }
};
FN Fine;
'''
SCUFF = NOISE + '''
float Harm = 1-State;
if (Harm<.01) return 0;
// Long scratches first; the paint only flakes in patches where the metal has folded hard.
float Streak = Fine.At(P*float3(.10,.30,4.5)+7)*.55+Fine.At(P*float3(.28,.8,11))*.45;
float Patch = Fine.At(P*.13+31)*.55+Fine.At(P*.45)*.3+Fine.At(P*1.6)*.15;
float Paint = max(smoothstep(.03,-.03,Streak-Harm*.70),smoothstep(.02,-.02,Patch-(Harm-.35)*.75));
float Bare = smoothstep(.03,-.03,Patch*.5+Streak*.5-Harm*.42)*Paint;
return float3(Paint,Bare,Streak);
'''

def finish(g, ripple, haze, metal=None):
    """No panel is a perfect mirror: a slight ripple in the surface and wiping marks in the gloss, from one scan."""
    place = g.node(u.MaterialExpressionLocalPosition)
    normal = g.node(u.MaterialExpressionVertexNormalWS)
    # The larger two of the local axes the panel spans; a seam between them is far too faint to see.
    uv = g.custom('float3 A=abs(cross(ddx(P),ddy(P))); return (A.z>A.x && A.z>A.y ? P.xy : A.y>A.x ? P.xz : P.yz)/90;', F2, P=place)
    taps = []
    for name, kind in (('T_Render_N', u.MaterialSamplerType.SAMPLERTYPE_NORMAL), ('T_Render_M', u.MaterialSamplerType.SAMPLERTYPE_MASKS)):
        tap = g.node(u.MaterialExpressionTextureSample, texture=assets.load_asset('/Game/Environment/Photo/' + name), sampler_type=kind)
        g.wire(uv, tap, 'UVs')
        taps.append(tap)
    g.mat.set_editor_property('tangent_space_normal', False)
    # Polished reflectors and alloys stay clean: on them the scan reads as dirt.
    metal = metal or g.node(u.MaterialExpressionConstant, r=0.)
    g.output(g.custom(f'return normalize(N+float3(R.x,R.y,-R.x)*{ripple}*saturate(1-Metal*3));', F3,
                      N=normal, R=(taps[0], 'RGB'), Metal=metal), P.MP_NORMAL)
    return g.custom(f'return (M-.77)*{haze}*saturate(1-Metal*3);', F1, M=(taps[1], 'G'), Metal=metal)


mat = load('M_R34Paint')
g = Graph(mat)
state = g.node(u.MaterialExpressionVertexColor)
place = g.node(u.MaterialExpressionLocalPosition)
scuff = g.custom(SCUFF, F3, State=(state, 'R'), P=place)
# Primer under the colour, steel under the primer.
g.output(g.custom('return lerp(lerp(Tint,float3(.085,.088,.092)*(.7+.6*S.z),S.x),float3(.24,.235,.23)*(.5+.8*S.z),S.y);',
                  F3, Tint=g.existing(P.MP_BASE_COLOR), S=scuff), P.MP_BASE_COLOR)
g.output(g.custom('return lerp(lerp(Old,.05,S.x),.75,S.y);', F1, Old=g.existing(P.MP_METALLIC), S=scuff), P.MP_METALLIC)
g.output(g.custom('return lerp(lerp(Old,.68,S.x),.5,S.y);', F1, Old=g.existing(P.MP_ROUGHNESS), S=scuff), P.MP_ROUGHNESS)
g.output(g.custom('return Old*(1-S.x);', F1, Old=g.existing(P.MP_CUSTOM_DATA0), S=scuff), P.MP_CUSTOM_DATA0)
g.output(g.custom('return clamp(Old+Haze,.02,1);', F1, Old=g.existing(P.MP_CUSTOM_DATA1), Haze=finish(g, .007, .05)), P.MP_CUSTOM_DATA1)
assert assets.save_loaded_asset(mat, False)

# Trim and lamps: scraped and dull, and a broken lamp is dark.
mat = load('M_Coachwork')
g = Graph(mat)
state = g.node(u.MaterialExpressionVertexColor)
g.output(g.custom('return lerp(float3(.022,.022,.024)+Tint*.12,Tint,State);', F3,
                  Tint=g.existing(P.MP_BASE_COLOR), State=(state, 'R')), P.MP_BASE_COLOR)
g.output(g.custom('return Old*State;', F1, Old=g.existing(P.MP_METALLIC), State=(state, 'R')), P.MP_METALLIC)
g.output(g.custom('return clamp(lerp(.72,Old+Haze*(.3+Old),State),.03,1);', F1, Old=g.existing(P.MP_ROUGHNESS), State=(state, 'R'),
                  Haze=finish(g, .012, .10, g.existing(P.MP_METALLIC))), P.MP_ROUGHNESS)
g.output(g.custom('return Old*State*State;', F3, Old=g.existing(P.MP_EMISSIVE_COLOR), State=(state, 'R')), P.MP_EMISSIVE_COLOR)
assert assets.save_loaded_asset(mat, False)

# Laminated glass: a star of cracks with rings between them, from the second UV set in centimetres.
CRACK = '''
float Reach = (1-State)*200;
if (Reach<1) return 0;
struct FH { float R(float2 P) { float3 Q = frac(float3(P.xyx)*.1031); Q += dot(Q,Q.yzx+33.33); return frac((Q.x+Q.y)*Q.z); } };
FH Dice;
float R = length(UV), Turn = atan2(UV.y,UV.x)/6.2831853+.5;
float Wide = max(fwidth(UV.x),fwidth(UV.y))*.8;
float Line = 0;
for (int Set=0; Set<2; ++Set)
{
  float Count = Set ? 31 : 17;
  // Spokes wander as they run outwards.
  float A = Turn*Count+.22*sin(R*.21+Set*2)+.12*sin(R*.57+Set*5);
  float Spoke = floor(A), Own = Dice.R(float2(fmod(Spoke+Count,Count),Set*7+3));
  float Off = abs(frac(A)-.25-.5*Own)*6.2831853*R/Count;
  float Long = Reach*(Set ? .18+.35*Own : .45+.75*Own);
  Line = max(Line,smoothstep(.05+Wide,.01,Off)*smoothstep(Long,Long*.8,R));
  // Rings break between neighbouring spokes.
  float Ring = pow(R,.72)*(Set ? 1.05 : .62)+Own*.8, Which = floor(Ring);
  float Shown = step(.42+R/Reach*.6,Dice.R(float2(Spoke+Set*50,Which)));
  Line = max(Line,Shown*.8*smoothstep(.10+Wide*.8,.02,abs(frac(Ring)-.5)/max(.72*(Set ? 1.05 : .62)*pow(max(R,.5),-.28),.01))*step(R,Reach*.6));
}
float Crushed = smoothstep(7,1.5,R+3*Dice.R(floor(UV*1.7)))*.85;
return saturate(max(Line*.65,Crushed));
'''
mat = load('M_Window')
g = Graph(mat)
state = g.node(u.MaterialExpressionVertexColor)
uv = g.node(u.MaterialExpressionTextureCoordinate, coordinate_index=1)
crack = g.custom(CRACK, F1, State=(state, 'R'), UV=uv)
g.output(g.custom('return lerp(Tint,.62,C);', F3, Tint=g.existing(P.MP_BASE_COLOR), C=crack), P.MP_BASE_COLOR)
g.output(g.custom('return lerp(Old,.55,C);', F1, Old=g.existing(P.MP_ROUGHNESS), C=crack), P.MP_ROUGHNESS)
g.output(g.custom('return saturate(max(Old,C*.8));', F1, Old=g.existing(P.MP_OPACITY), C=crack), P.MP_OPACITY)
assert assets.save_loaded_asset(mat, False)

mat = load('M_Spark', u.BlendMode.BLEND_OPAQUE)
mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
g = Graph(mat)
g.output(g.node(u.MaterialExpressionConstant3Vector, constant=u.LinearColor(28, 11, 2.2, 1)), P.MP_EMISSIVE_COLOR)
assert assets.save_loaded_asset(mat, False)

# Steam and smoke puffs on quads that face the camera.
mat = load('M_Smoke', u.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property('translucency_lighting_mode', u.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
g = Graph(mat)
uv = g.node(u.MaterialExpressionTextureCoordinate)
thick = g.node(u.MaterialExpressionPerInstanceCustomData, data_index=0)
dark = g.node(u.MaterialExpressionPerInstanceCustomData, data_index=1)
shape = g.custom(NOISE + '''
float2 C = UV*2-1; float R = length(C);
float3 Q = float3(C*2.1,Dark*9+3);
float Cloud = Fine.At(Q)*.55+Fine.At(Q*2.3+4)*.3+Fine.At(Q*4.9)*.15;
return saturate(smoothstep(1,.1,R+(.5-Cloud)*.9)*Cloud*1.5)*Thick*.62;
''', F1, UV=uv, Thick=thick, Dark=dark)
fade = g.node(u.MaterialExpressionDepthFade, fade_distance_default=30.)
g.wire(shape, fade, 'Opacity')
g.output(fade, P.MP_OPACITY)
g.output(g.custom('return Dark>1.5 ? float3(.33,.26,.175)*(1.1-.5*frac(Dark)) : lerp(.82,.035,Dark);', F3, Dark=dark), P.MP_BASE_COLOR)
g.output(g.node(u.MaterialExpressionConstant, r=1.), P.MP_ROUGHNESS)
assert assets.save_loaded_asset(mat, False)
u.log('Damage materials saved')
