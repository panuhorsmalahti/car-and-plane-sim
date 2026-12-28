"""Cabin trim: leather, moulded plastic and rubber (M_Trim) and fabrics (M_Cloth), measured in the mesh's own centimetres.

Two sizes of grain lie over each other. Each fades before it gets smaller than a pixel and leaves its share as roughness,
so that it neither shimmers nor turns into a pattern. FVehicleArt::Dress sets the numbers of each finish."""
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *

RELIEF = '''
struct FRelief
{
  float Hash(float2 P) { float3 Q = frac(float3(P.xyx)*.1031); Q += dot(Q,Q.yzx+33.33); return frac((Q.x+Q.y)*Q.z); }
  float At(float2 P)
  {
    float2 I = floor(P), F = frac(P); F = F*F*(3-2*F);
    return lerp(lerp(Hash(I),Hash(I+float2(1,0)),F.x),lerp(Hash(I+float2(0,1)),Hash(I+float2(1,1)),F.x),F.y);
  }
  // Threads over and under each other, one unit apart, with stray fibres.
  float Threads(float2 P)
  {
    float2 Cell = floor(P), F = frac(P)-.5;
    bool Over = fmod(abs(Cell.x+Cell.y),2)<.5;
    float A = Over ? F.x : F.y, L = Over ? F.y : F.x;
    return sqrt(saturate(1-A*A*3.2))*(.55+.45*cos(L*3.1416))*.8+At(P*float2(3.1,2.7)+7)*.35;
  }
};
FRelief Relief;
'''


def trim(name, cloth):
    more = dict(shading_model=u.MaterialShadingModel.MSM_CLOTH) if cloth else dict(shading_model=u.MaterialShadingModel.MSM_DEFAULT_LIT)
    g = Graph(name, '/Game/Vehicles', ('nanite',), two_sided=True, tangent_space_normal=False, normal_curvature_to_roughness=True, **more)
    place, normal = g.exact()
    light, way = g.nearby()
    tint = g.node('VectorParameter', parameter_name='Tint', default_value=u.LinearColor(.08, .07, .07, 1))
    grain, rough, specular, bump = (g.scalar(k, v) for k, v in (('Grain', 1.), ('Rough', .55), ('Specular', .5), ('Bump', 0.)))
    picture = g.node('TextureObject', texture=assets.load_asset('/Game/Vehicles/Textures/T_R34_GRAIN'), sampler_type=S.SAMPLERTYPE_LINEAR_COLOR)
    extra = dict(Weave=g.scalar('Weave', .12)) if cloth else {}
    # Slope of the surface in the mesh's own axes in xyz, height from 0 to 1 in w. The slope lost to distance comes out as Lost.
    size = 'float Fine = Weave;' if cloth else 'float Fine = .75;'
    tall = ('return Relief.Threads(Q/Fine);' if cloth else '')
    relief = g.code(RELIEF + size + '''
float3 G = normalize(cross(ddx(P)*40,ddy(P)*40)+1e-6), W = pow(abs(G),4); W /= W.x+W.y+W.z+1e-5;
float3 Slope = 0; float H = 0;
for (int I=0; I<3; ++I)
{
  if (W[I]<.04) continue;
  float2 Q = I==0 ? P.yz : I==1 ? P.xz : P.xy, Dx = ddx(Q), Dy = ddy(Q);
  float Foot = max(length(Dx),length(Dy));
  // The pebbles, then the skin of each pebble.
  float2 S = 0; float Level = 0;
  for (int K=0; K<2; ++K)
  {
    ''' + ('''
    // Cloth lies in soft folds of its pile; the threads run across them.
    float Tile = K ? 0 : 4., E = K ? Fine*.16 : .016, Deep = K ? Fine*.20 : Depth, Seen = K ? saturate(1.6-Foot/(Fine*.30)) : saturate(1.7-Foot*36);
    if (Seen<=0) continue;
    float2 C = Q/4.; float A,B,D;
    if (K) { A = Relief.Threads(Q/Fine); B = Relief.Threads((Q+float2(E,0))/Fine); D = Relief.Threads((Q+float2(0,E))/Fine); }
    else { A = Pic.SampleGrad(PicSampler,C,Dx/4,Dy/4).r; B = Pic.SampleGrad(PicSampler,C+float2(E/4,0),Dx/4,Dy/4).r; D = Pic.SampleGrad(PicSampler,C+float2(0,E/4),Dx/4,Dy/4).r; }
    ''' if cloth else '''
    float Tile = K ? Fine : 4., E = Tile/256, Deep = K ? Depth*.16+.0006 : Depth, Seen = saturate(1.7-Foot/Tile*144);
    if (Seen<=0) continue;
    float2 C = K ? float2(Q.x*.8-Q.y*.6,Q.x*.6+Q.y*.8)/Tile : Q/Tile;
    float2 Gx = Dx/Tile, Gy = Dy/Tile;
    float A = Pic.SampleGrad(PicSampler,C,Gx,Gy).r, B = Pic.SampleGrad(PicSampler,C+float2(E/Tile,0),Gx,Gy).r, D = Pic.SampleGrad(PicSampler,C+float2(0,E/Tile),Gx,Gy).r;
    ''') + '''
    float2 T = float2(B-A,D-A)/E*Deep*Seen;
    if (''' + ('false' if cloth else 'K') + ''') T = float2(T.x*.8+T.y*.6,-T.x*.6+T.y*.8);
    S += T; Level += (A-.5)*Seen*(K ? .35 : 1);
  }
  Slope += W[I]*(I==0 ? float3(0,S) : I==1 ? float3(S.x,0,S.y) : float3(S,0)); H += W[I]*Level;
}
Slope -= N*dot(Slope,N);
return float4(Slope,H);
''', F4, P=place, N=normal, Pic=picture, Depth=bump, **extra)
    bent = g.code('return normalize(N-R.xyz*min(1,1.2/max(length(R.xyz),.001)));', F3, N=normal, R=relief)
    turned = g.node('Transform', transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                    transform_type=u.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(bent, turned, '')
    side = g.node('TwoSidedSign')
    # Broad patches in tone, then dust and shade in the hollows of the grain.
    patch = g.code(RELIEF + 'float3 Q = P*.31; return (Relief.At(Q.xy+Q.z*1.7)+.5*Relief.At(Q.yz*2.3+Q.x+9)-.75)*.34*Grain;', F1, P=place, Grain=grain)
    colour = g.code('return Tint*(1+Patch)*(1+clamp(R.w,-.5,.5)*Dark);', F3, Tint=(tint, 'RGB'), Patch=patch, R=relief, Dark=g.node('Constant', r=.55 if cloth else .22))
    out = dict(BASE_COLOR=colour, ROUGHNESS=g.code('return clamp(Rough-Patch*.5-R.w*.10,.05,1);', F1, Rough=rough, Patch=patch, R=relief),
               AMBIENT_OCCLUSION=light, NORMAL=turned)
    # Nothing shines in a corner: a reflection is lost where it points out of the cone the light comes in by.
    eye = g.node('Transform', transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                 transform_type=u.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    g.link(g.node('CameraVectorWS'), eye, '')
    seen = '''
float Seen = 1;
if (dot(Way,Way)>.5)
{
  float3 M = N*(dot(N,Eye)<0 ? -1 : 1), Back = normalize(reflect(-Eye,M));
  float Cone = cos(asin(sqrt(saturate(Open))));
  Seen = lerp(1,smoothstep(Cone-.45,Cone+.35,dot(Back,Way)),saturate((1-Open)*1.8));
}
'''
    if cloth:
        fuzz = g.node('VectorParameter', parameter_name='Fuzz', default_value=u.LinearColor(.1, .1, .1, 1))
        out.update(SUBSURFACE_COLOR=g.code(seen + 'return Fuzz*Seen*(1+clamp(R.w,-.5,.5)*.8);', F3, Fuzz=(fuzz, 'RGB'), R=relief, Open=light, Way=way, N=normal, Eye=eye),
                   CUSTOM_DATA0=g.scalar('Sheen', .8))
        out.update(SPECULAR=specular)
    else:
        out.update(SPECULAR=g.code(seen + 'return Specular*Seen;', F1, Specular=specular, Open=light, Way=way, N=normal, Eye=eye))
    g.out(**out)
    g.save()


trim('M_Trim', False)
trim('M_Cloth', True)
