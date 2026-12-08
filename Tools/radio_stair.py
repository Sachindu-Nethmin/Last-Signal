# Stone step flight between the radio pavilion base (~1440) and its floor (~1527) at the east doorway.
import unreal
unreal.EditorLoadingAndSavingUtils.load_map("/Game/SeyeonjeongPavilion/Level/Demo")
world = unreal.EditorLevelLibrary.get_editor_world()
acts = unreal.EditorLevelLibrary.get_all_level_actors()
src = [a for a in acts if a.get_actor_label() == "SM_Stonestair_1"][0]
ex = [a for a in acts if a.get_actor_label() == "SM_Stonestair_Door"]
if ex:
    d = ex[0]
else:
    d = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.StaticMeshActor, src.get_actor_location(), src.get_actor_rotation())
    d.static_mesh_component.set_static_mesh(src.static_mesh_component.static_mesh)
    for i, m in enumerate(src.static_mesh_component.get_materials()):
        d.static_mesh_component.set_material(i, m)
    d.set_actor_label("SM_Stonestair_Door")
d.set_actor_rotation(src.get_actor_rotation(), False)
s = src.get_actor_scale3d()
o, e = src.get_actor_bounds(False)
unreal.log("RS src rot=%s scale=%s e=%s" % (src.get_actor_rotation(), s, e))
TOP_X, BOT_Z, TOP_Z = 312.0, 1408.0, 1498.0
sz = (TOP_Z - BOT_Z) / (2 * e.z)
best = None
for cand in (unreal.Vector(s.x * 0.68, s.y, s.z * sz), unreal.Vector(s.x, s.y * 0.68, s.z * sz)):
    d.set_actor_scale3d(cand)
    o2, e2 = d.get_actor_bounds(False)
    if best is None or e2.x < best[1]:
        best = (cand, e2.x)
d.set_actor_scale3d(best[0])
o2, e2 = d.get_actor_bounds(False)
loc = d.get_actor_location()
loc.x += TOP_X - (o2.x - e2.x)
loc.y += o.y - o2.y
loc.z += BOT_Z - (o2.z - e2.z)
d.set_actor_location(loc, False, False)
o3, e3 = d.get_actor_bounds(False)
unreal.log("RS placed scale=%s c=%s e=%s" % (best[0], o3, e3))
for y in (-140, -67, 20):
    row = []
    for x in range(250, 570, 10):
        h = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 1640), unreal.Vector(x, y, 1200), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
        t = h.to_tuple()
        row.append("%d:%.0f" % (x, t[4].z))
    unreal.log("RS y=%d %s" % (y, " ".join(row)))
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
