"""Pieces of a crashed car on the road: M_Shard for plastic, paint and steel, M_ShardClear for glass and lamp lenses.

ACrashShards gives each piece its colour and a kind: 0 plastic, .5 bare steel, 1 painted on its upper side."""
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *


def ink(g):
    return dict(zip('RGBK', (g.node('PerInstanceCustomData', data_index=i) for i in range(4))))


# The painted face looks up in the piece's own axes; the back and the broken edges are bare plastic.
FACE = 'float Coat = K>.75 && N.z>.6 ? 1 : 0;'
g = Graph('M_Shard', '/Game/Vehicles', ('instanced_static_meshes',), shading_model=u.MaterialShadingModel.MSM_CLEAR_COAT)
data = ink(g)
kind = data['K']
_, normal = g.exact()
g.out(BASE_COLOR=g.code(FACE + 'return K>.75 && Coat<.5 ? float3(.024,.024,.026) : float3(R,G,B);', F3, N=normal, **data),
      METALLIC=g.code(FACE + 'return Coat*.42+(K>.25 && K<.75 ? .85 : 0);', F1, N=normal, K=kind),
      ROUGHNESS=g.code(FACE + 'return Coat>.5 ? .29 : K>.25 && K<.75 ? .38 : .62;', F1, N=normal, K=kind),
      CUSTOM_DATA0=g.code(FACE + 'return Coat;', F1, N=normal, K=kind), CUSTOM_DATA1=.06)
g.save()

g = Graph('M_ShardClear', '/Game/Vehicles', ('instanced_static_meshes',), blend_mode=u.BlendMode.BLEND_TRANSLUCENT, two_sided=False,
          translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
data = ink(g)
data.pop('K')
view = dict(N=g.node('VertexNormalWS'), V=g.node('CameraVectorWS'))
g.out(BASE_COLOR=g.code('return float3(R,G,B);', F3, **data), ROUGHNESS=.05, SPECULAR=.6, METALLIC=0,
      # Broken edges scatter the light, so crumbs look white and only a face seen squarely is clear.
      OPACITY=g.code('float F = 1-saturate(dot(N,V)); return .30+.62*F*F;', F1, **view))
g.save()
