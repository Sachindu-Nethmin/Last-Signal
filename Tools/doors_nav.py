"""Doors must not block the navigation mesh: the mesh runs through every doorway and whoever
walks it (the playtest bot, a player) opens the door with E. Marks every DoorExit leaf (not its
frame) as not affecting navigation, in whichever level it lives, and saves."""
import unreal
unreal.EditorLoadingAndSavingUtils.load_map("/Game/SeyeonjeongPavilion/Level/Demo")
n = 0
for a in unreal.EditorLevelLibrary.get_all_level_actors():
    if not isinstance(a, unreal.StaticMeshActor):
        continue
    m = a.static_mesh_component.static_mesh
    if m and "DoorExit" in m.get_name() and "Frame" not in m.get_name():
        a.static_mesh_component.set_editor_property("can_ever_affect_navigation", False)
        a.modify()
        n += 1
        unreal.log("DN door %s in %s" % (a.get_actor_label(), a.get_level().get_outer().get_name()))
unreal.log("DN doors %d" % n)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, False)
