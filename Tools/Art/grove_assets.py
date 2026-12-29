"""The material and meshes of the distant groves. Run after groves.py, in the editor commandlet."""
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *
ART = Path(__file__).resolve().parent

# Colours come with the mesh. Light passes through the crowns as it does in M_TreeNeedles.
g = Graph('M_Grove', usage=('nanite', 'instanced_static_meshes'), two_sided=True, shading_model=u.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
tone = g.code('return V.rgb*.25;', F3, V=(g.node('VertexColor'), ''))
g.soaked(tone, .58, g.world('Wetness'), .22, .24, .28)
g.out(SUBSURFACE_COLOR=g.code('return C*float3(.95,1.03,.44)*1.15;', F3, C=tone),
      NORMAL=g.code('return float3(0,0,F);', F3, F=g.node('TwoSidedSign')))
g.seasons('grove')
g.save()

look = assets.load_asset(f'{ROOT}/M_Grove')
for name in [f'{group}{kind}{variant}' for group in ('Grove', 'Sparse') for kind in ('Pine', 'Spruce', 'Birch', 'Under') for variant in range(2) if (group, kind) != ('Sparse', 'Under')]:
    options = u.FbxImportUI()
    for key, value in dict(import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False).items():
        options.set_editor_property(key, value)
    data = options.get_editor_property('static_mesh_import_data')
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, normal_import_method=u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                           vertex_color_import_option=u.VertexColorImportOption.REPLACE).items():
        data.set_editor_property(key, value)
    task = u.AssetImportTask()
    for key, value in dict(filename=str(ART / 'Trees' / f'SM_{name}.fbx'), destination_path=ROOT, destination_name=f'SM_{name}', automated=True,
                           replace_existing=True, save=False, options=options).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    mesh = assets.load_asset(f'{ROOT}/SM_{name}')
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', True)
    nanite.set_editor_property('shape_preservation', u.NaniteShapePreservation.PRESERVE_AREA)
    mesh.set_editor_property('nanite_settings', nanite)
    for index in range(len(mesh.get_editor_property('static_materials'))):
        mesh.set_material(index, look)
    u.log(f'GROVE {name} {mesh.get_bounding_box()}')
    assert assets.save_loaded_asset(mesh, False)
