"""Lakes and the sea: a wet, trodden shore, shallows over sand, deep water in the colour of the sky, ripples, foam and whitecaps.

UV0 and UV1 as in road_materials.py: how far a point is from the shore, in metres. Run in the editor commandlet."""
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *
ART = Path(__file__).resolve().parent
MASK = S.SAMPLERTYPE_MASKS
for surface in ('Tarmac', 'Lawn', 'Render'):
    maps[surface] = tuple(assets.load_asset(f'{ROOT}/Photo/T_{surface}_{k}') for k in 'DNM')
patches, waves = assets.load_asset(f'{ROOT}/T_Patches'), assets.load_asset(f'{ROOT}/T_Water_N')
TURF = (ART / 'road_materials.py').read_text(encoding='utf-8').split("TURF = '''")[1].split("'''")[0]

g = Graph('M_Water', two_sided=True, tangent_space_normal=False)
a, h = (g.node('TextureCoordinate', coordinate_index=i) for i in range(2))
wind, time, depth, spot = g.world('Wind'), g.node('Time'), g.node('PixelDepth'), g.node('WorldPosition')


def ripple(size, turn, x, y):
    move = g.node('Panner', speed_x=x, speed_y=y)
    g.link(g.plane(size, turn), move, 'Coordinate')
    return (g.tap(waves, move, S.SAMPLERTYPE_NORMAL), 'RGB')


gust = (g.tap(patches, g.plane(23000., .8), MASK), 'R')
soft = (g.tap(patches, g.plane(760., .4), MASK), 'R')
fine = g.photo('Render', g.plane(170., 1.3))
turf_near, turf_wide = g.photo('Lawn', g.plane(210.)), g.photo('Lawn', g.plane(1370., .6))
field = [(g.tap(patches, g.plane(size, turn), MASK), 'R') for size, turn in ((3900., .4), (17300., 1.1), (83000., 2.3))]
drift = g.node('Panner', speed_x=.012, speed_y=.007)
g.link(g.plane(420., .9), drift, 'Coordinate')
lace = (g.tap(patches, drift, MASK), 'R')

# X metres to the water's edge (minus on the beach), Y foam, Z how deep it looks, W strength of the waves.
state_ = g.code('''
float Rim = min(H.x-abs(A.x), H.y>.01 ? H.y-abs(A.y) : 1e4);
float Speed = length(Wind.xy);
// A ragged shore, and small waves that run up it and drain away.
float Edge = Rim-1.9-(S1-.5)*3.4-(D.g-.5)*.5;
float Phase = T*.75+S1*5+(P.x+P.y)*.0021;
Edge += (.10+.05*min(Speed,10))*sin(Phase);
float Wave = saturate(.30+Speed*.075)*lerp(.45,1.15,G)*smoothstep(-.2,9,Edge);
// A line of froth at the edge, and the last breaking ripples behind it.
float Bubbles = smoothstep(.35,.75,D.b*.6+L*.75);
float Froth = (1-smoothstep(.0,.16+.03*Speed,Edge))*.75;
float Break = smoothstep(.72,.98,sin(Edge*2.6+Phase*1.3))*(1-smoothstep(1,4.5,Edge))*saturate(Speed*.09);
// Whitecaps where gusts are strong enough.
float Cap = smoothstep(.80-.022*max(Speed-6,0),.92,L*.55+S1*.25+G*.35)*saturate((Speed-6)*.16)*smoothstep(8,40,Edge);
float Foam = saturate((Froth+Break)*Bubbles+Cap*.8)*step(0,Edge);
return float4(Edge,Foam,1-exp(-max(Edge,0)*.16),Wave);
''', F4, A=a, H=h, S1=soft, D=(fine[0], 'RGB'), G=gust, L=lace, T=time, P=spot, Wind=wind)

bed = '''
float3 Sand = D*2*float3(.150,.128,.092)*(.75+.5*S1);
'''
g.out(BASE_COLOR=g.code(TURF.replace('Color*', 'Green*') + bed + '''
float E = W.x;
// Deep water is dark; peat stains the shallows brown before the bottom shows.
float3 Deep = Color*float3(.55,.34,.26);
float3 Shallow = Sand*.55*float3(.80,.88,.62);
float3 Pool = lerp(Shallow,lerp(float3(.030,.040,.028),Deep,saturate(W.z*1.4-.4)),W.z);
Pool = lerp(Pool,float3(.72,.75,.76),W.y);
// The beach: dark where the last wave reached, dry sand above, then grass.
float3 Beach = Sand*lerp(1,.48,smoothstep(-.75,-.15,E));
float Grown = smoothstep(-.9,-1.7,E+(A.g-.5)*1.1);
Beach = lerp(Beach,Turf,Grown);
return lerp(Beach,Pool,smoothstep(-.03,.05,E));
''', F3, W=state_, D=(fine[0], 'RGB'), S1=soft, Color=g.color(.016, .132, .225), Green=g.node('Constant3Vector', constant=u.LinearColor(.0656, .148, .0368)),
                       A=(turf_near[0], 'RGB'), B=(turf_wide[0], 'RGB'), Q1=field[0], Q2=field[1], Q3=field[2], Depth=depth),
      NORMAL=g.code(SOAK + '''
float Far = saturate(Depth/60000);
float2 S = (A.xy*.42+B.xy*.34+C.xy*.6)*(.35+1.25*W.w)*lerp(.62,.24,Far);
float K = saturate(1.2-Depth/3000);
if (K>0) S += Water.Rings(P.xy,T,Rain)*K*.16;
S = lerp(S,F.xy*1.1,W.y*.7);
float2 Ground = lerp(F.xy,L.xy,saturate(-W.x-.6))*1.2;
return normalize(float3(lerp(Ground,S,smoothstep(-.03,.05,W.x)),1));
''', F3, P=spot, T=time, Rain=g.world('Rain'), A=ripple(1700., 0, .021, .008), B=ripple(530., .9, -.013, .027), C=ripple(9100., 1.9, .004, .003),
                    F=(fine[1], 'RGB'), L=(turf_near[1], 'RGB'), W=state_, Depth=depth),
      ROUGHNESS=g.code('''
float Lake = lerp(.05,.17,saturate(Depth/70000))+.08*G+.5*W.y;
float Beach = lerp(.92,.30,smoothstep(-.7,-.1,W.x));
return lerp(Beach,Lake,smoothstep(-.03,.05,W.x));
''', F1, Depth=depth, G=gust, W=state_),
      SPECULAR=.255)
# Winter: ice under wind-blown snow, bare and dark in streaks.
streak = (g.tap(patches, g.code('return float2(dot(P.xy,float2(.8,.6))/52000,dot(P.xy,float2(-.6,.8))/9000);', F2, P=spot), MASK), 'R')
lies = g.code('return smoothstep(.15,.5,Snow)*saturate(.12+smoothstep(.30,.52,S*.65+G*.35));', F1, Snow=g.world('Snow'), S=streak, G=gust)
frozen = g.code('return smoothstep(.15,.5,Snow);', F1, Snow=g.world('Snow'))
g.out(BASE_COLOR=g.code('return lerp(Old,lerp(float3(.105,.135,.15)*(.7+.6*G),float3(.78,.81,.86),K),F);', F3, Old=g.outs['BASE_COLOR'], K=lies, F=frozen, G=soft),
      NORMAL=g.code('return normalize(lerp(Old,float3(0,0,1),F*.985));', F3, Old=g.outs['NORMAL'], F=frozen),
      ROUGHNESS=g.code('return lerp(Old,lerp(.20,.78,K),F);', F1, Old=g.outs['ROUGHNESS'], K=lies, F=frozen))
g.save()
