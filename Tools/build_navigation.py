"""Build and save the island's navigation mesh, then check that a walking route exists from the
player start to the bridge, every radio part and the radio (logged as NAV lines).
Run after Tools/doors_nav.py whenever the level layout changes."""
import unreal

unreal.EditorLoadingAndSavingUtils.load_map("/Game/SeyeonjeongPavilion/Level/Demo")
world = unreal.EditorLevelLibrary.get_editor_world()
tiles = unreal.OOREditorTools.build_navigation(world)
unreal.log("NAV tiles %d" % tiles)

actors = unreal.EditorLevelLibrary.get_all_level_actors()
by = {a.get_actor_label(): a for a in actors}
start = next(a for a in actors if a.get_class().get_name() == "PlayerStart").get_actor_location()
goals = [(n, by[n].get_actor_location()) for n in ("Pickup_Crate", "Pickup_Cable", "Pickup_Battery", "RadioTower") if n in by]
# Radio room floor, reached only by the east stone stair and doorway.
goals.append(("RadioFloor", unreal.Vector(200, -67, 1530)))
for n, g in goals:
    p = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, start, g)
    pts = p.path_points if p else []
    length = sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1)) if len(pts) > 1 else 0
    end_gap = (pts[-1] - g).length() if pts else -1
    unreal.log("NAV %-15s points %3d  length %5.0f m  ends %4.0f m from it  partial %s" %
               (n, len(pts), length / 100, end_gap / 100, p.is_partial() if p else None))
    if n == "RadioFloor":
        for q in pts[-6:]:
            unreal.log("NAV   radio route point (%.0f, %.0f, %.0f)" % (q.x, q.y, q.z))

unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, False)
unreal.log("NAV saved")
