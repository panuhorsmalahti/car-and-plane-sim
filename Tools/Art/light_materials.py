"""Materials of lamps: the glow around them, their light on far ground and the beam of a headlamp.

Run with UnrealEditor-Cmd -run=pythonscript. Used by Lamps.cpp."""
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *

ADD = dict(blend_mode=u.BlendMode.BLEND_ADDITIVE, shading_model=u.MaterialShadingModel.MSM_UNLIT, two_sided=True)


def carried(g, source):
    made = g.node('VertexInterpolator')
    g.link(source, made, '')
    return made


def near(g):
    """The point being drawn, seen from the camera."""
    return g.node('WorldPosition', world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE_NO_OFFSETS)


# The glow around a lamp: a card that turns to the camera and never gets too small to be seen, so that lamps stay
# points of light all the way to the horizon. Data of each: colour, size in cm, and 1 if it only shines along X.
g = Graph('M_Glow', usage=('instanced_static_meshes',), **ADD)
data = [g.node('PerInstanceCustomData', const_default_value=1., data_index=i) for i in range(5)]
nought = g.node('Constant3Vector', constant=u.LinearColor(0, 0, 0, 0))
at = g.node('TransformPosition', transform_source_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE,
            transform_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_TRANSLATED_WORLD)
g.link(nought, at, '')
way = g.node('Transform', transform_source_type=u.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
             transform_type=u.MaterialVectorCoordTransform.TRANSFORM_WORLD)
g.link(g.node('Constant3Vector', constant=u.LinearColor(1, 0, 0, 0)), way, '')
SIZE = '''
float Far = max(length(O),1);
float Own = Size*(1+.5*Rain);
float Half = max(Own,Far*.0021);
'''
g.out(WORLD_POSITION_OFFSET=g.code(SIZE + '''
float3 Z = -O/Far;
float3 X = normalize(cross(float3(0,0,1),Z)+float3(1e-5,0,0)), Y = cross(Z,X);
float3 To = O+Z*min(Own*.35,Far*.3)+(X*L.x+Y*L.y)*(Half/50);
return To-P;
''', F3, O=at, P=near(g), L=g.node('LocalPosition'), Size=data[3], Rain=g.world('Rain')),
      EMISSIVE_COLOR=g.code('''
float R = length(UV-.5)*2;
float Halo = saturate(1-R);
float Shape = exp(-R*R*26)*1.6+Halo*Halo*Halo*.20*(1+Rain);
return Colour*Shape*Power;
''', F3, UV=g.node('TextureCoordinate'), Rain=g.world('Rain'),
                            Colour=carried(g, g.code('return float3(R,G,B);', F3, R=data[0], G=data[1], B=data[2])),
                            Power=carried(g, g.code(SIZE + '''
float Seen = lerp(1,pow(saturate(dot(normalize(W+1e-6),-O/Far)*1.02),6),Facing);
// Spread over a larger card a lamp is as bright in all, not everywhere.
return Seen*pow(Own/Half,.75)*lerp(1,Dark,Night);
''', F1, O=at, W=way, Size=data[3], Facing=data[4], Rain=g.world('Rain'), Dark=g.world('Dark'), Night=g.scalar('Night', 1.)))))
g.save()

# What a lamp lights on the ground, for those too far away to have a real light. Data: colour.
g = Graph('M_Pool', usage=('instanced_static_meshes',), **ADD)
rgb = g.code('return float3(R,G,B);', F3, **{n: g.node('PerInstanceCustomData', const_default_value=1., data_index=i) for i, n in enumerate('RGB')})
g.out(EMISSIVE_COLOR=g.code('''
float R = length(UV-.5)*2;
float Far = length(P);
float K = saturate(1-R*R);
return Colour*K*K*Dark*Real*smoothstep(Near,Near*1.5+1,Far);
''', F3, UV=g.node('TextureCoordinate'), Colour=carried(g, rgb), P=near(g), Dark=g.world('Dark'), Real=g.world('Lamp'), Near=g.scalar('Near', 9000.)))
g.save()

# Lamps on their own housing. With an Elevation set, one shows white from above that angle and red from below.
g = Graph('M_Lamp', usage=('instanced_static_meshes',))
g.out(EMISSIVE_COLOR=g.code('''
float Up = -normalize(P).z;
float3 Tint = Angle>0 && Up<sin(radians(Angle)) ? float3(1,.012,.004) : Color;
return Tint*lerp(1.6*(1-Night),4.5,Dark);
''', F3, Color=g.color(1, .93, .78), Angle=g.scalar('Elevation', 0.), P=near(g), Dark=g.world('Dark'), Night=g.scalar('Night', 0.)),
      BASE_COLOR=g.node('Constant3Vector', constant=u.LinearColor(.02, .02, .02, 1)), ROUGHNESS=.3)
g.save()

# The diffuser of a ceiling light.
g = Graph('M_Tube')
g.out(EMISSIVE_COLOR=g.code('return C*Glow;', F3, C=g.color(1, .95, .85), Glow=g.scalar('Glow', 0.)), BASE_COLOR=g.node('Constant3Vector', constant=u.LinearColor(.7, .7, .68, 1)), ROUGHNESS=.4)
g.save()

# The beam of a pair of European headlamps, for a spot light with an outer cone of 42 degrees. Dipped light stops at
# a line just under the horizon, which rises to the right, where the verge is. The V axis runs to the right.
g = Graph('M_Beam', material_domain=u.MaterialDomain.MD_LIGHT_FUNCTION)
g.out(EMISSIVE_COLOR=g.code('''
float2 A = (UV-.5)*2*.9004;
float V = A.x, H = A.y;
float Edge = -.012+clamp(H,0,.13)*.268;
float Cut = smoothstep(.006,-.010,V-Edge);
float Wide = exp(-H*H*5.5)*exp(min(0,V+.02)*15);
float Hot = exp(-pow((H-.03)/.13,2)-pow((V+.030)/.040,2));
float Dip = Cut*(Wide*.22+Hot*.85)+.004*exp(-H*H*4);
float Main = exp(-pow(H/.17,2)-pow((V+.004)/.07,2))+.22*exp(-pow(H/.5,2)-pow((V+.03)/.16,2));
// Ribs of the lens leave faint streaks.
float Ribs = 1+.10*sin(H*61)*sin(H*23+1);
return saturate(max(Dip,Main*High)*Ribs);
''', F1, UV=g.node('TextureCoordinate'), High=g.scalar('High', 0.)))
g.save()
