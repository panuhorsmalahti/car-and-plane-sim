"""Roads: asphalt with its history, gravel verges that run out into the grass, worn paint and wild edges of fields.

Run with UnrealEditor-Cmd -run=pythonscript, after photo_materials.py and road_textures.py. The shapes come from
VehicleMesh::FPanelMesh with their own measures: UV0 is the place across and along in metres, UV1 half the width and half
the length (0 where it goes on), UV2 the kind of surface (VehicleMesh::EWear) and, on the circuit, where the racing line runs.
"""
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *

PLAIN = dict(tangent_space_normal=False)
MASK = S.SAMPLERTYPE_MASKS
for surface in ('Tarmac', 'Lawn', 'Render', 'Concrete'):
    maps[surface] = tuple(assets.load_asset(f'{ROOT}/Photo/T_{surface}_{k}') for k in 'DNM')
patches = assets.load_asset(f'{ROOT}/T_Patches')

task = u.AssetImportTask()
for key, value in dict(filename=str(Path(__file__).resolve().parent / 'Textures' / 'T_RoadWear.png'), destination_path=ROOT,
                       destination_name='T_RoadWear', automated=True, replace_existing=True, save=False).items():
    task.set_editor_property(key, value)
tools.import_asset_tasks([task])
wear = assets.load_asset(f'{ROOT}/T_RoadWear')
wear.set_editor_property('srgb', False)
wear.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_MASKS)
assert assets.save_loaded_asset(wear, False)

HASH = '''
struct FChance
{
  float One(float2 P) { float3 Q = frac(float3(P.xyx)*.1031); Q += dot(Q,Q.yzx+33.33); return frac((Q.x+Q.y)*Q.z); }
};
FChance Chance;
// Metres to the nearest edge.
float Rim = min(H.x-abs(A.x), H.y>.01 ? H.y-abs(A.y) : 1e4);
'''


def place(g):
    """Where on its road a point is: (across, along), (half width, half length), (kind, racing line)."""
    return [g.node('TextureCoordinate', coordinate_index=i) for i in range(3)]


RELIEF = '''
struct FRelief
{
  Texture2D Stone, Worn; SamplerState S; float2 Dx, Dy; float Broken;
  float Tap(Texture2D T,float2 Q,float Size,float Turn,bool Blue)
  {
    float s,c; sincos(Turn,s,c); float2x2 M = float2x2(c,-s,s,c)/Size;
    float4 V = T.SampleGrad(S,mul(M,Q),mul(M,Dx),mul(M,Dy)); return Blue ? V.b : V.r;
  }
  // Centimetres below the tops of the stones: 4 mm between stones, over a centimetre in a crack.
  float Down(float2 Q)
  {
    float D = (1-Tap(Stone,Q,190,0,true))*.55;
    if (Broken>.01) D += max(Tap(Worn,Q,1024,.35,false),Tap(Worn,Q,1710,2.2,false)*.8)*Broken*1.25;
    return D;
  }
};
'''


def relief(g, stain, kind):
    """What the eye sees between the stones and down the cracks: how far to move the pictures (cm), and how much sun gets in."""
    texture = lambda t: g.node('TextureObject', texture=t, sampler_type=MASK)
    return g.code(RELIEF + '''
float3 V = normalize(Eye-P);
float Up = dot(V,N), Fade = saturate((1700-Depth)/900);
if (Fade<=0 || Up<.03 || N.z<.8) return float3(0,0,1);
FRelief R; R.Stone = A; R.Worn = B; R.S = ASampler; R.Dx = ddx(P.xy); R.Dy = ddy(P.xy);
// As in the paint of the cracks below: only old asphalt has them.
float Age = saturate(S2*.9+S3*.5-.25);
bool Smooth = K.x>1.5 && K.x<2.5 || K.x>4.5;
R.Broken = smoothstep(.30,.62,Age)*(Smooth ? .45 : 1);
float Deep = .55+1.25*step(.01,R.Broken);
// At a flat angle the eye runs over the tops; a short step keeps the picture from swimming.
float2 Run = -(V-N*Up).xy/max(Up,.16)*Deep*Fade;
int Steps = (int)lerp(30,12,Up);
float Gap = 1./Steps, T = 0, Was = 0, D = 0;
[loop] for (int I=0; I<Steps; ++I)
{
  D = R.Down(P.xy+Run*T)/Deep;
  if (T>=D) break;
  Was = D-T; T += Gap;
}
float Over = T-D;
T = saturate(T-Gap*saturate(Over/max(Over+Was,1e-4)));
float2 At = P.xy+Run*T;
// Towards the sun: is anything higher in the way?
float Lit = 1;
if (Sun.z>.05)
{
  float Here = R.Down(At); float2 Way = Sun.xy/max(Sun.z,.22);
  [loop] for (int J=1; J<=6; ++J)
  {
    float Rise = Here*J/6.; if (Rise<.02) break;
    Lit = min(Lit,1-saturate((Here-Rise-R.Down(At+Way*Rise)-.03)*7));
  }
}
return float3(Run*T,lerp(1,Lit,Fade));
''', F3, P=g.node('WorldPosition'), Eye=g.node('CameraPositionWS'), N=g.node('VertexNormalWS'), Depth=g.node('PixelDepth'), S2=stain[1], S3=stain[2], K=kind,
                  A=texture(maps['Tarmac'][2]), B=texture(wear), Sun=g.world('SunWay'))


def tarmac(g):
    """Colour, normal, roughness and occlusion of asphalt in the world, with everything that has happened to it."""
    a, h, k = place(g)
    stain = [(g.tap(patches, g.plane(size, turn), MASK), 'R') for size, turn in ((900., .2), (3100., 1.2), (14300., 2.1))]
    shift = relief(g, stain, k)
    near = g.photo('Tarmac', g.plane(190., 0., shift))
    wide = g.photo('Tarmac', g.plane(1130., .7))
    gravel = g.photo('Render', g.plane(150., .9))
    marks = g.tap(wear, g.plane(1024., .35, shift), MASK)
    # Laid again at another size and turn, so that no crack is seen twice.
    more = g.tap(wear, g.plane(1710., 2.2, shift), MASK)
    wet, dist = g.soak(), g.node('PixelDepth')
    rings = g.code(SOAK + 'float K = saturate(1.3-Depth/2600); return K>0 ? Water.Rings(P.xy,T,Rain)*K : 0;', F2, P=g.node('WorldPosition'),
                   T=g.node('Time'), Rain=g.world('Rain'), Depth=dist)
    # What traffic and road works left: X cracks, Y fresh or dark binder, Z polish by wheels, W loose edge.
    past = g.code(HASH + '''
if (Roads<.5) { H = 1e4; K = 0; }
float Age = saturate(S2*.9+S3*.5-.25);
float Runway = step(1.5,K.x)*step(K.x,2.5), Taxi = step(2.5,K.x)*step(K.x,3.5), Street = step(3.5,K.x)*step(K.x,4.5), Circuit = step(4.5,K.x)*step(K.x,5.5);
float Kept = 1-.55*max(Runway,Circuit);
float Crack = max(M1.r,M2.r*.8)*smoothstep(.30,.62,Age)*Kept;
float Snake = max(M1.g*smoothstep(.52,.60,S3),M2.g*smoothstep(.40,.34,S3))*Kept*(1-Circuit);
float Oil = M1.b*.55+M2.b*.4;
float Lane = K.x>.5 && K.x<1.5 ? H.x*.42 : H.x*.45, Side = abs(abs(A.x)-Lane);
float Wheel = 0, Drip = 0, Repair = 0, Seam = 0;
if (K.x>.5 && K.x<1.5 || Street>.5)
{
  // Two wheel paths in each lane, polished, and drips of oil between them.
  Wheel = exp(-pow((Side-.78)/.26,2))*(.55+.6*S1);
  Drip = exp(-pow(Side/.34,2))*(.35+.6*S2);
  // The joint between two passes of the paver, opened by frost here and there.
  Seam = (1-smoothstep(.006,.016,abs(A.x+.16+.03*sin(A.y*.7)+(S1-.5)*.05)))*smoothstep(.45,.6,S2);
  // Trenches and squares cut out and filled again.
  float2 Cell = float2(floor(A.y/21),K.x), In = float2(A.x,frac(A.y/21)*21);
  float Own = Chance.One(Cell+7.3);
  if (Own<.42)
  {
    float Cross = step(Own,.10);
    float2 Mid = float2((Chance.One(Cell+1.7)-.5)*H.x*1.1,6+9*Chance.One(Cell+3.1)), Size = lerp(float2(.45+.9*Chance.One(Cell+5.9),.8+3.4*Chance.One(Cell+8.2)),float2(20,.38),Cross);
    float2 D = Size-abs(In-Mid*float2(1-Cross,1)); float E = min(D.x,D.y)+(S1-.5)*.03;
    float Inside = smoothstep(-.01,.01,E);
    Repair = Inside*(Chance.One(Cell+9.4)>.35 ? .8 : -.55);
    Seam = max(Seam*(1-Inside),(1-smoothstep(.02,.045,abs(E)))*.9);
    Crack *= 1-Inside*.9; Snake *= 1-Inside;
  }
}
if (Runway>.5)
{
  // Tyres of landing aircraft, thickest some 300 m beyond the threshold, in streaks along the landing direction.
  float In = H.y-abs(A.y);
  float Zone = smoothstep(120,260,In)*(1-smoothstep(420,900,In));
  float Streak = .55+.45*frac(sin(floor(A.x*4+S1*.6)*91.7)*437.5);
  float Fade = saturate(.35+.9*frac(sin(floor(A.x*2.3)*17.3+floor(A.y/47)*5.1)*917.3));
  float Track = exp(-pow((abs(A.x)-3.1)/1.7,2))+.30*exp(-pow(A.x/1.1,2))+.18*exp(-pow(A.x/9,2));
  Repair = 1.25*Zone*Track*lerp(Streak*Fade,.6,saturate(Depth/40000));
  // Grooves across, every few centimetres, seen only close up.
  Seam = max(Seam,.35*smoothstep(.32,.45,abs(frac(A.y*12)-.5))*saturate(1-Depth/900));
}
if (Taxi>.5) { Repair = .30*exp(-pow((abs(A.x)-2.9)/1.1,2)); Drip = .5*exp(-pow(A.x/.9,2)); }
if (Circuit>.5)
{
  // The racing line: a dark band of rubber, with marbles gathered outside it.
  float Off = A.x-K.y;
  Repair = 1.05*exp(-pow(Off/1.5,2))*(.7+.5*S1)+.35*exp(-pow((abs(Off)-.75)/.25,2));
}
float Loose = 1-smoothstep(-.02,.05,Rim-(S1-.35)*.42-M1.b*.12-(Q-.5)*.22);
if (Runway+Taxi>0) Loose *= .8;
if (Street>.5) { Loose *= .25; Repair += .35*exp(-Rim*2.2); }
return float4(saturate(max(Crack,Seam)),Repair+.9*Snake+saturate(Oil*.7+Drip*.35)*.6,Wheel*(1-abs(Repair)*.5),Loose*step(.5,K.x));
''', F4, A=a, H=h, K=k, M1=(marks, 'RGB'), M2=(more, 'RGB'), S1=stain[0], S2=stain[1], S3=stain[2], Q=(near[2], 'B'), Depth=dist, Roads=g.scalar('Roads', 1.))
    # Covers in city streets: a cast iron disc in a square of fresh asphalt.
    lid = g.code(HASH + '''
if (K.x<3.5 || K.x>4.5) return 0;
float2 Cell = float2(floor(A.y/34),3); float Side = Chance.One(Cell)>.5 ? 1 : -1;
float2 D = float2(A.x-Side*H.x*(.30+.3*Chance.One(Cell+4)),frac(A.y/34)*34-8-18*Chance.One(Cell+2));
float R = length(D);
float Iron = 1-smoothstep(.325,.335,R), Ring = smoothstep(.285,.295,R)*Iron;
float2 G = frac(D*14)-.5;
float Stud = smoothstep(.32,.22,max(abs(G.x),abs(G.y)));
float Collar = (1-smoothstep(.52,.54,max(abs(D.x),abs(D.y))))*(1-Iron);
return float3(Iron,max(Stud,Ring),Collar);
''', F3, A=a, H=h, K=k)
    pool = g.code('''
// Low ground fills first and dries last; the stones stand out at its edge. LowSpots.h has the same numbers, so that a tyre feels
// the water that is seen. In winter the same places hold ice.
float Low = 1-(S1*.30+S2*.45+S3*.25)+(.5-H)*.05+Past.z*.012-Past.w*.05;
float Drained = K.x>1.5 && K.x<3.5 ? .07 : K.x>4.5 ? .03 : 0, Fill = max(Pools,Ice);
float Edge = .72-.16*Fill+Drained;
return smoothstep(Edge,Edge+.04,Low)*saturate(Fill*4)*Open;
''', F1, S1=stain[0], S2=stain[1], S3=stain[2], H=(near[2], 'B'), Past=past, K=k, Pools=g.world('Pools'), Ice=g.world('Ice'), Open=g.open())
    # Packed snow between the wheel tracks and a bank along the edge, whiter and wider after a snowfall.
    snow = g.code(HASH + '''
if (RoadSnow<.01) return 0;
float Low = 1-(S1*.30+S2*.45+S3*.25);
float Drained = K.x>1.5 && K.x<3.5 ? .07 : K.x>4.5 ? .03 : 0;
float Bank = K.x>.5 && K.x<5.5 ? 1-smoothstep(.15,K.x>1.5 && K.x<3.5 ? 3.5 : .75,Rim-(S1-.5)*.8) : 0;
float Lie = RoadSnow*1.45+(Low-.5)*1.3-.40-Drained*2-Past.z*.42*(1.15-RoadSnow)+Bank*.8+(.5-H1)*.12;
return smoothstep(0,.30,Lie)*Open;
''', F1, A=a, H=h, K=k, S1=stain[0], S2=stain[1], S3=stain[2], H1=(near[2], 'B'), Past=past, RoadSnow=g.world('RoadSnow'), Open=g.open())
    color = g.code('''
float Far = saturate((Depth-700)/6000);
float3 T = Color*lerp(A*2,1,Far*.7)*lerp(1,B*2,.45)*(.70+.6*S2)*(.80+.4*S3)*float3(1.10,1.0,.90)*1.12;
// Fresh binder is black, an old trench pale.
T *= Past.y>0 ? lerp(1,.40,saturate(Past.y)) : lerp(1,1.42,-Past.y);
T *= 1+.10*Past.z;
T *= 1-.78*Past.x;
float3 Grit = G*2*float3(.128,.119,.106)*(.7+.5*S2);
T = lerp(T,Grit,Past.w);
T = lerp(T,T*.62,Lid.z);
T = lerp(T,float3(.060,.052,.046)*(.45+.9*Lid.y),Lid.x);
T *= lerp(1,.50,saturate(Wet*1.3));
// Small shadows of the stones, open to the sky; standing water hides them.
T *= lerp(1,.45+.55*Relief.z,1-Pool);
T = lerp(T,lerp(T*.55,T*.8+.035,saturate(Ice*2)),Pool);
// Worn snow is grey with sand and exhaust, the last layer is white.
float3 White = lerp(float3(.42,.43,.45)*(.75+.4*S3),float3(.74,.77,.82),saturate(smoothstep(.45,.95,RoadSnow)+(1-saturate(Past.z*1.5))*.35))*lerp(1,A*2,.10);
return lerp(T,White,Snow*lerp(.55+.45*Snow,1,.6));
''', F3, A=(near[0], 'RGB'), B=(wide[0], 'RGB'), G=(gravel[0], 'RGB'), S2=stain[1], S3=stain[2], Color=g.color(.05, .055, .06), Wet=wet,
                   Pool=pool, Depth=dist, Past=past, Lid=lid, Relief=shift, Ice=g.world('Ice'), RoadSnow=g.world('RoadSnow'), Snow=snow)
    normal = g.code('''
float Far = saturate((Depth-500)/5000);
float2 S = A.xy*(1.25-.9*Far)*(1-.45*Past.z)*(1-.5*saturate(Past.y))+B.xy*.45;
S = lerp(S,G.xy*1.6,Past.w);
S = lerp(S,A.xy*.3+(Lid.y-.5)*.25,Lid.x);
S *= lerp(1,.45,saturate(Wet));
S = lerp(S,S*.35+B.xy*.25,Snow);
return normalize(float3(N.xy+S*(1-Pool*(1-Snow))+R*(.11*Pool+.035*saturate(Wet)),N.z));
''', F3, A=(near[1], 'RGB'), B=(wide[1], 'RGB'), G=(gravel[1], 'RGB'), Wet=wet, Pool=pool, Depth=dist, N=g.node('VertexNormalWS'), R=rings,
                    Past=past, Lid=lid, Snow=snow)
    rough = g.code('''
float Dry = lerp(.70,.96,M)-.12*S-.13*Past.z-.05*saturate(Past.y)+.1*Past.x;
Dry = lerp(lerp(Dry,.97,Past.w),.42+.2*Lid.y,Lid.x);
return lerp(lerp(lerp(Dry,.34,saturate(Wet)),lerp(.045,.16,saturate(Ice*2)),Pool),.80,Snow);
''', F1, M=(near[2], 'G'), S=stain[1], Wet=wet, Pool=pool, Past=past, Lid=lid, Ice=g.world('Ice'), Snow=snow)
    return dict(BASE_COLOR=color, NORMAL=normal, ROUGHNESS=rough, METALLIC=g.code('return L*(1-Snow);', F3, L=lid, Snow=snow), AMBIENT_OCCLUSION=(near[2], 'R')), near, stain, wet, pool, past, shift, snow


g = Graph('M_Pavement', two_sided=True, **PLAIN)
look, *_ = tarmac(g)
look['METALLIC'] = g.code('return L.x*.55;', F1, L=look['METALLIC'])
g.out(SPECULAR=.42, **look)
g.save()

# Road paint: the same asphalt with thermoplastic on top, gone where wheels cross it and in the hollows between the stones.
g = Graph('M_Marking', two_sided=True, **PLAIN)
look, near, stain, wet, pool, past, shift, snow = tarmac(g)
_, _, kind = place(g)
marks = g.tap(wear, g.plane(610., 1.1, shift), MASK)
left = g.code('''
if (K.x<.5) return 1-.95*Snow;
float Old = S1*.5+S2*.35+S3*.3;
float Keep = Old*1.25-Wear+.55-.35*(1-H)-.5*M.r-.25*Past.z-.35*saturate(Past.y);
return smoothstep(.0,.16,Keep)*(1-.6*M.r)*.97*(1-.95*Snow);
''', F1, K=kind, S1=stain[0], S2=stain[1], S3=stain[2], H=(near[2], 'B'), M=(marks, 'RGB'), Past=past, Wear=g.scalar('Wear', .66), Snow=snow)
g.out(BASE_COLOR=g.code('return lerp(Road,Paint*lerp(1,A*2,.35)*(.74+.30*S)*(1-.5*saturate(Past.y))*lerp(1,.72,saturate(Wet)),K);', F3, Road=look['BASE_COLOR'],
                        Paint=g.node('VectorParameter', parameter_name='Paint', default_value=u.LinearColor(.75, .78, .8, 1)), A=(near[0], 'RGB'), S=stain[1], Past=past, Wet=wet, K=left),
      NORMAL=g.code('return normalize(lerp(Road,Flat,K*.55));', F3, Road=look['NORMAL'], Flat=g.node('VertexNormalWS'), K=left),
      ROUGHNESS=g.code('return lerp(Road,lerp(.62,.30,saturate(Wet))*(1-Pool)+.045*Pool,K);', F1, Road=look['ROUGHNESS'], Wet=wet, Pool=pool, K=left),
      AMBIENT_OCCLUSION=look['AMBIENT_OCCLUSION'], SPECULAR=.45)
g.save()

# Turf as in photo_materials.py M_Ground, so that verges and fields end in it without a line.
TURF = '''
float Patch = lerp(.70+.6*Q1,1,saturate((Depth-15000)/45000))*lerp(.72+.56*Q2,1,saturate((Depth-120000)/260000))*(.70+.6*Q3);
float Straw = saturate((lerp(Q2,.5,saturate((Depth-120000)/260000))*.55+Q3*.45-.46)*3.2);
float3 Hue = lerp(float3(.86,1.0,.80), float3(1.75,1.22,.95), Straw);
float Far = saturate((Depth-900)/5200);
float3 Turf = Color*float3(1.05,.80,.95)*Hue*Patch*lerp(1,lerp(A*2,1,Far*.85)*1.05,.85)*lerp(1,B*2,.55);
'''


def turf(g):
    near, wide = g.photo('Lawn', g.plane(210.)), g.photo('Lawn', g.plane(1370., .6))
    field = [(g.tap(patches, g.plane(size, turn), MASK), 'R') for size, turn in ((3900., .4), (17300., 1.1), (83000., 2.3))]
    return near, wide, dict(A=(near[0], 'RGB'), B=(wide[0], 'RGB'), Q1=field[0], Q2=field[1], Q3=field[2], Depth=g.node('PixelDepth'))


# The verge: packed gravel beside the road, thinning out into soil, weeds and grass.
g = Graph('M_Verge', two_sided=True, **PLAIN)
a, h, k = place(g)
near, wide, taps = turf(g)
stone, sand = g.photo('Render', g.plane(150., .9)), g.photo('Concrete', g.plane(410., .3))
clump = [(g.tap(patches, g.plane(size, turn), MASK), 'R') for size, turn in ((310., .5), (1270., 1.9))]
grown = g.code(HASH + '''
// How far the grass has come in: tongues and tufts, not a line. The blades of the photograph lead the way.
float Reach = (C1-.5)*.75+(C2-.5)*.9+(dot(A2,float3(.3,.5,.2))-.5)*.55;
float Weeds = smoothstep(.70,.80,C1*.6+C2*.5)*.7;
return saturate(max(smoothstep(.10,-.10,Rim-.42-Reach),Weeds));
''', F1, A=a, H=h, C1=clump[0], C2=clump[1], A2=(near[0], 'RGB'))
rough = (stone[2], 'G')
wet = g.soak()
g.soaked(g.code(TURF + '''
float3 Grit = S*2*lerp(1,T*2,.6)*float3(.128,.119,.106)*(.62+.7*C2)*(.8+.4*C1);
// Dark, trodden soil between the two.
Grit *= lerp(1,.62,smoothstep(0,.35,G)*(1-G));
return lerp(Grit,Turf,G);
''', F3, S=(stone[0], 'RGB'), T=(sand[0], 'RGB'), G=grown, C1=clump[0], C2=clump[1], Color=g.color(.0656, .148, .0368), **taps),
         g.code('return lerp(.80+.18*M,.93,G);', F1, M=rough, G=grown), wet, .45, .40, .25)
g.out(NORMAL=g.code('return normalize(float3(N.xy+lerp(S.xy*1.7,L.xy*1.3,G),N.z));', F3, N=g.node('VertexNormalWS'), S=(stone[1], 'RGB'), L=(near[1], 'RGB'), G=grown))
g.seasons('ground')
g.save()

# Fields and meadows on the same turf: crops in rows, with an unmown strip of wild edge.
g = Graph('M_Field', two_sided=True, **PLAIN)
a, h, k = place(g)
near, wide, taps = turf(g)
edge = (g.tap(patches, g.plane(2600., .7), MASK), 'R')
g.soaked(g.code(HASH.replace('A.x', 'A2.x').replace('A.y', 'A2.y') + TURF + '''
float Own = Chance.One(K.yy*.37+.5);
float In = smoothstep(0,5,Rim-3-7*(E-.35)-3*(Q1-.5));
float2 D = Own>.5 ? A2.xy : A2.yx;
float Rows = lerp(1,.80+.4*abs(frac(D.x*2.2)-.5)*2,saturate(1-Depth/16000)*step(.35,Own));
float Tram = 1-.35*smoothstep(.35,.2,abs(abs(frac(D.x/24)*24-12)-.9))*saturate(1-Depth/90000);
float3 Crop = Fill*lerp(.82,1.25,frac(Own*7.3))*lerp(1,float3(1.6,1.25,.8),step(.75,frac(Own*3.7)))*(.72+.56*Q2)*(.75+.5*Q1)*lerp(1,lerp(A*2,1,Far*.85),.8)*Rows*Tram;
return lerp(Turf,Crop,In);
''', F3, A2=a, H=h, K=k, E=edge, Color=g.color(.0656, .148, .0368),
                Fill=g.node('VectorParameter', parameter_name='Fill', default_value=u.LinearColor(.034, .086, .030, 1)), **taps), .9, g.soak(), .38, .46, .22)
g.out(NORMAL=g.code('float Far = saturate((Depth-900)/7000); return normalize(float3(N.xy+A.xy*(1.35-1.2*Far)+B.xy*.55,max(N.z,.2)));', F3,
                    A=(near[1], 'RGB'), B=(wide[1], 'RGB'), Depth=g.node('PixelDepth'), N=g.node('VertexNormalWS')))
g.seasons('ground')
g.save()
