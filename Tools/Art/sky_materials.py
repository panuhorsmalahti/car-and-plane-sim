"""Clouds to fly through and the shade they throw, from one drifting pattern. Run in the editor commandlet."""
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *
patches = assets.load_asset(f'{ROOT}/T_Patches')
NOISE = '/Engine/EngineSky/VolumetricClouds/'
shape, erosion = u.load_asset(NOISE + 'T_VolumeNoiseShape128'), u.load_asset(NOISE + 'T_VolumeNoiseErosion32')


def cover(g, where):
    """0 in the open, 1 under the middle of a cloud. The same pattern for the clouds and their shade."""
    taps = []
    for size, turn in ((1300000., .3), (520000., 1.7)):
        uv = g.code(f'float s,c; sincos({turn},s,c); float2 Q = (P.xy-D.xy)/{size}; return float2(Q.x*c-Q.y*s,Q.x*s+Q.y*c);', F2, P=where, D=g.world('Drift'))
        tap = g.tap(patches, uv, S.SAMPLERTYPE_MASKS)
        tap.set_editor_property('mip_value_mode', u.TextureMipValueMode.TMVM_MIP_LEVEL)
        g.link(g.node('Constant', r=4.5), tap, 'MipLevel')  # broad heaps; the noise gives the edges
        taps.append((tap, 'R'))
    over = g.node('TextureSample', texture=weather, sampler_type=S.SAMPLERTYPE_LINEAR_COLOR,
                  sampler_source=u.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS, mip_value_mode=u.TextureMipValueMode.TMVM_MIP_LEVEL)
    # Side, Square, South and West in SimWeather.h.
    g.link(g.code('return float2(P.x+1600000,P.y+2600000)/5120000;', F2, P=where), over, 'UVs')
    g.link(g.node('Constant', r=0), over, 'MipLevel')
    return g.code('float C = A*.58+B*.42, T = lerp(.52,.16,O); return smoothstep(T,T+.16,C);', F1, A=taps[0], B=taps[1], O=(over, 'R'))


# Cumulus: flat below, piled up where the pattern is thickest, and eaten into at the edges.
g = Graph('M_Clouds', material_domain=u.MaterialDomain.MD_VOLUME, blend_mode=u.BlendMode.BLEND_ADDITIVE)
g.mat.set_editor_property('used_with_volumetric_cloud', True)
spot = g.node('WorldPosition')
mask = cover(g, spot)
profile = g.code('''
// Height in the layer; the layer follows the curve of the Earth.
float H = (P.z+dot(P.xy,P.xy)/1.272e9-B.x)/max(B.z,1);
// Domed: the higher up, the nearer the middle of the pattern it has to be.
float Reach = 1-pow(saturate(H),1.5);
return saturate(H/.10)*saturate((M-(1-Reach))*1.8)*step(0,H)*step(H,1)*Aloft;
''', F1, M=mask, P=spot, B=g.world('Shadow'), Aloft=g.world('Aloft'))


def volume(texture, size):
    tap = g.node('TextureSample', texture=texture, mip_value_mode=u.TextureMipValueMode.TMVM_MIP_LEVEL, sampler_type=(
        S.SAMPLERTYPE_COLOR if texture.get_editor_property('srgb') else S.SAMPLERTYPE_MASKS if 'MASKS' in str(texture.get_editor_property('compression_settings'))
        else S.SAMPLERTYPE_LINEAR_COLOR if 'ALPHA' not in str(texture.get_editor_property('compression_settings')).upper() and 'GRAYSCALE' not in str(texture.get_editor_property('compression_settings')).upper()
        else S.SAMPLERTYPE_LINEAR_GRAYSCALE))
    g.link(g.code(f'return (P-float3(D.xy,0))/{size};', F3, P=spot, D=g.world('Drift')), tap, 'UVs')
    g.link(g.node('Constant', r=0), tap, 'MipLevel')
    return (tap, 'R')


lumps, wisps = volume(shape, 170000.), volume(erosion, 38000.)
density = g.code('''
if (F<=0) return 0;
S = saturate((S-.80)/.15); E = saturate((E-.45)/.42);
float D = saturate((F-(1-S)*.85)/.35);
D = saturate(D-E*.45*(1-D));
return D*D*(3-2*D)*.016;
''', F1, F=profile, S=lumps, E=wisps)
more = g.node('VolumetricAdvancedMaterialOutput', const_phase_g=.55, const_phase_g2=-.25, const_phase_blend=.35, multi_scattering_approximation_octave_count=2,
              const_multi_scattering_contribution=.75, const_multi_scattering_occlusion=.22, const_multi_scattering_eccentricity=.5, ground_contribution=False)
g.link(g.code('return F.xxx;', F3, F=profile), more, 'ConservativeDensity')
g.out(SUBSURFACE_COLOR=g.code('return D.xxx;', F3, D=density), BASE_COLOR=g.code('return float3(.98,.98,.98);', F3))
g.save()

# The sun through the gaps: each point looks along the light to where it passed the clouds.
g = Graph('M_CloudShade', material_domain=u.MaterialDomain.MD_LIGHT_FUNCTION)
spot = g.node('WorldPosition')
through = g.code('float Up = max(H.x-P.z,0); return P+Way.xyz/max(Way.z,.08)*Up;', F3, P=spot, Way=g.world('SunWay'), H=g.world('Shadow'))
g.out(EMISSIVE_COLOR=g.code('return 1-M*H.y*step(P.z,H.x);', F1, M=cover(g, through), P=spot, H=g.world('Shadow')))
g.save()
