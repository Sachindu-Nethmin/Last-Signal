"""Fix materials that fell back to the default (grey) material in game.
- M_RobotBody: used on the robots' skeletal mesh but lacked the SkeletalMesh usage flag.
- M_PowerCable: its roughness/AO textures were 'Masks' compression while the material samples
  them as 'Linear Color', so it failed to compile on Metal. Use default (non-sRGB) compression."""
import unreal

m = unreal.load_asset("/Game/LastSignal/Robots/M_RobotBody")
m.set_editor_property("used_with_skeletal_mesh", True)
unreal.MaterialEditingLibrary.recompile_material(m)
unreal.EditorAssetLibrary.save_loaded_asset(m, False)
unreal.log("FM robot body skeletal flag set")

for t in ("/Game/OutOfRange/Props/PowerCable/T_PowerCable_Roughness", "/Game/OutOfRange/Props/PowerCable/T_PowerCable_AO"):
    tx = unreal.load_asset(t)
    tx.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    tx.set_editor_property("srgb", False)
    unreal.EditorAssetLibrary.save_loaded_asset(tx, False)
cable = unreal.load_asset("/Game/OutOfRange/Props/PowerCable/M_PowerCable")
unreal.MaterialEditingLibrary.recompile_material(cable)
unreal.EditorAssetLibrary.save_loaded_asset(cable, False)
unreal.log("FM power cable textures fixed")
