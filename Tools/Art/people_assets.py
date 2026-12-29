"""Brings the people made by people.py into the project: textures, materials, skeletal meshes with levels of detail.

UnrealEditor-Cmd SimulationGame.uproject -run=pythonscript -script=Tools/Art/people_assets.py"""
import json
from pathlib import Path
import sys
import unreal as u
sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_graph import *

here = Path(__file__).resolve().parents[2]/'Intermediate'/'People'
book = json.loads((here/'people.json').read_text())
FOLDER = '/Game/People'


def bring(path, name, options=None):
    task = u.AssetImportTask()
    for key, value in dict(filename=str(path), destination_path=FOLDER, destination_name=name, automated=True, replace_existing=True,
                           save=False, options=options).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    made = assets.load_asset(f'{FOLDER}/{name}')
    assert made, name
    return made


textures = {}
for name in sorted({t for p in book.values() for _, kinds in p['looks'] for t in kinds.values()}):
    made = bring(here/f'{name}.png', name)
    if any(kinds.get('N') == name for p in book.values() for _, kinds in p['looks']):
        made.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_NORMALMAP)
        made.set_editor_property('srgb', False)
        made.set_editor_property('flip_green_channel', True)
    assert assets.save_loaded_asset(made, False)
    textures[name] = made

white = assets.load_asset('/Engine/EngineResources/WhiteSquareTexture')
flat = next(t for t in (u.load_object(None, f'/Engine/EngineMaterials/{n}.{n}') for n in ('T_Default_Normal', 'FlatNormal', 'DefaultNormal_Uncompressed')) if isinstance(t, u.Texture2D))
assert white and flat
usage = ('skeletal_mesh',)


def base(name, code_rough, **props):
    g = Graph(name, FOLDER, usage, **props)
    picture = g.node('TextureSampleParameter2D', parameter_name='Picture', texture=white, sampler_type=S.SAMPLERTYPE_COLOR)
    relief = g.node('TextureSampleParameter2D', parameter_name='Relief', texture=flat, sampler_type=S.SAMPLERTYPE_NORMAL)
    tint = g.node('VectorParameter', parameter_name='Tint', default_value=u.LinearColor(1, 1, 1, 1))
    wet = g.soak()
    colour = g.code('float3 T = C*Tint; return T*lerp(1,.55,W*Soak);', F3, C=(picture, 'RGB'), Tint=(tint, 'RGB'), W=wet, Soak=g.scalar('Soak', 1.))
    rough = g.code(code_rough, F1, C=(picture, 'RGB'), Rough=g.scalar('Rough', .8), W=wet)
    g.out(BASE_COLOR=colour, ROUGHNESS=rough, NORMAL=(relief, 'RGB'), SPECULAR=g.scalar('Shine', .35))
    return g, picture, tint


cloth, picture, tint = base('M_PersonCloth', 'return lerp(Rough,Rough*.55,W);', shading_model=u.MaterialShadingModel.MSM_CLOTH, two_sided=True)
cloth.out(SUBSURFACE_COLOR=cloth.code('return C*Tint*.35+.012;', F3, C=(picture, 'RGB'), Tint=(tint, 'RGB')), CUSTOM_DATA0=cloth.scalar('Fuzz', .55))
cloth.save()
skin, picture, tint = base('M_PersonSkin', 'return saturate(Rough-.10*dot(C,.333));', shading_model=u.MaterialShadingModel.MSM_SUBSURFACE_PROFILE)
skin.out(OPACITY=1)
skin.save()
hard, picture, tint = base('M_PersonHard', 'return lerp(Rough,Rough*.5,W);')
hard.save()
hair, picture, tint = base('M_PersonHair', 'return lerp(Rough,.28,W);', two_sided=True, blend_mode=u.BlendMode.BLEND_MASKED, opacity_mask_clip_value=.33)
hair.out(OPACITY_MASK=(picture, 'A'))
hair.save()

DARK = (.10, .085, .075)
TINTS = {'T_BootsAnkle': DARK, 'T_shirt_knit': (.75, .62, .55), 'T_bob02_diffuse': (.62, .55, .46), 'T_DB_suit_Fem': (.85, .92, 1.05)}
kits = {'Skin': ('M_PersonSkin', dict(Rough=.52, Shine=.35, Soak=.25)), 'Eyes': ('M_PersonHard', dict(Rough=.12, Shine=.5, Soak=0)),
        'Brows': ('M_PersonHair', dict(Rough=.7, Shine=.2)), 'Lashes': ('M_PersonHair', dict(Rough=.7, Shine=.2)), 'Hair': ('M_PersonHair', dict(Rough=.46, Shine=.45))}
edit = u.MaterialEditingLibrary
looks = {}


def look(person, slot, kinds):
    name = f'MI_{person}_{slot}'
    parent, numbers = kits.get(slot, ('M_PersonCloth', dict(Rough=.85)))
    d = kinds['D'].lower()
    if any(k in d for k in ('shoes', 'boots', 'flat')):
        parent, numbers = 'M_PersonHard', dict(Rough=.42, Shine=.45)
    path = f'{FOLDER}/{name}'
    made = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(name, FOLDER, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
    edit.set_material_instance_parent(made, assets.load_asset(f'{FOLDER}/{parent}'))
    edit.set_material_instance_texture_parameter_value(made, 'Picture', textures[kinds['D']])
    if 'N' in kinds:
        edit.set_material_instance_texture_parameter_value(made, 'Relief', textures[kinds['N']])
    for key, value in numbers.items():
        edit.set_material_instance_scalar_parameter_value(made, key, value)
    if kinds['D'] in TINTS:
        edit.set_material_instance_vector_parameter_value(made, 'Tint', u.LinearColor(*TINTS[kinds['D']], 1))
    assert assets.save_loaded_asset(made, False)
    return made


skeleton = assets.load_asset(FOLDER+'/SKEL_Person') if assets.does_asset_exist(FOLDER+'/SKEL_Person') else None
for person, info in book.items():
    ui = u.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=True, import_animations=False, import_materials=False, import_textures=False,
                           create_physics_asset=False, mesh_type_to_import=u.FBXImportType.FBXIT_SKELETAL_MESH, automated_import_should_detect_type=False).items():
        ui.set_editor_property(key, value)
    if skeleton:
        ui.set_editor_property('skeleton', skeleton)
    more = ui.get_editor_property('skeletal_mesh_import_data')
    more.set_editor_property('normal_import_method', u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    more.set_editor_property('use_t0_as_ref_pose', False)
    made = bring(here/f'SK_{person}.fbx', f'SK_{person}', ui)
    if not skeleton:
        skeleton = made.get_editor_property('skeleton')
        old = skeleton.get_path_name().split('.')[0]
        assert assets.rename_asset(old, FOLDER+'/SKEL_Person')
        skeleton = assets.load_asset(FOLDER+'/SKEL_Person')
    slots = {str(m.get_editor_property('imported_material_slot_name')): i for i, m in enumerate(made.get_editor_property('materials'))}
    filled = list(made.get_editor_property('materials'))
    for slot, kinds in info['looks']:
        i = slots[f'{person}_{slot}']
        filled[i].set_editor_property('material_interface', look(person, slot, kinds))
    made.set_editor_property('materials', filled)
    # Half and a fifth of the triangles further away.
    assert u.EditorSkeletalMeshLibrary.regenerate_lod(made, 3, True, False) if hasattr(u, 'EditorSkeletalMeshLibrary') else True
    assert assets.save_loaded_asset(made, False)
    box = made.get_bounds()
    u.log(f'PEOPLE {person}: {len(filled)} finishes, half size {box.box_extent}, middle {box.origin}')
assert assets.save_loaded_asset(skeleton, False)

ui = u.FbxImportUI()
for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False,
                       mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH, automated_import_should_detect_type=False).items():
    ui.set_editor_property(key, value)
made = bring(here/'SM_Umbrella.fbx', 'SM_Umbrella', ui)
made.set_material(0, assets.load_asset(FOLDER+'/M_PersonCloth'))
made.set_material(1, assets.load_asset(FOLDER+'/M_PersonHard'))
assert assets.save_loaded_asset(made, False)
u.log(f'PEOPLE umbrella {made.get_bounding_box()}')
