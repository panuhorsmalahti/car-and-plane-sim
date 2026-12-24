"""Import the Skyline reference-based interior textures only."""
from pathlib import Path
import unreal as u
root=Path(__file__).resolve().parents[2]
for source in sorted((root/'Tools/Art/Textures').glob('T_R34_*.png')):
    # The paint flake is a linear data map owned by skyline_paint.py.
    if source.stem=='T_R34_Flake': continue
    task=u.AssetImportTask()
    task.filename=str(source)
    task.destination_path='/Game/Vehicles/Textures'
    task.destination_name=source.stem
    task.replace_existing=True
    task.automated=True
    task.save=True
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex=u.EditorAssetLibrary.load_asset('/Game/Vehicles/Textures/'+source.stem)
    if not tex: raise RuntimeError('Import failed: '+source.name)
    tex.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_BC7)
    tex.set_editor_property('srgb',True)
    u.EditorAssetLibrary.save_loaded_asset(tex,False)
