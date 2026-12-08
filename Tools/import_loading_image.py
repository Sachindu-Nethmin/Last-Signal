"""Import the loading-screen image (first shot of the arrival cutscene) as /Game/LastSignal/UI/T_LoadingMap.
Usage: -script="Tools/import_loading_image.py <png>"
"""
import sys, unreal
src = sys.argv[1]
t = unreal.AssetImportTask()
t.filename = src
t.destination_path = "/Game/LastSignal/UI"
t.destination_name = "T_LoadingMap"
t.automated = True
t.replace_existing = True
t.save = False
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
tex = unreal.load_asset("/Game/LastSignal/UI/T_LoadingMap")
tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
tex.set_editor_property("never_stream", True)
tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
unreal.EditorAssetLibrary.save_loaded_asset(tex, False)
unreal.log("LOADIMG imported %dx%d" % (tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))
