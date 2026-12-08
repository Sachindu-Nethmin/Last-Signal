"""Place the official GAMORA Bridge across the river gorge between the crash site and the factory,
and hand it to the StoryDirector (waypoint routing, crossing checkpoint, current hazard).
Run headless:  UnrealEditor Out_of_Range.uproject -run=pythonscript -script=Tools/place_bridge.py
"""
import unreal

L = lambda m: unreal.log("OOR " + str(m))
MAP = "/Game/SeyeonjeongPavilion/Level/Demo"
MESH = "/Game/OutOfRange/Environment/Bridge/SM_Bridge"
CY = -9000.0          # gorge crossing line (both banks ~z 2740 here)
WEST, EAST = -5100.0, -3300.0
TAG = "OOR_Bridge"

mesh = unreal.load_asset(MESH)
bs = mesh.get_editor_property("body_setup")
bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
unreal.EditorAssetLibrary.save_loaded_asset(mesh)

unreal.EditorLoadingAndSavingUtils.load_map(MAP)
world = unreal.EditorLevelLibrary.get_editor_world()
for a in unreal.EditorLevelLibrary.get_all_level_actors():
    if a.actor_has_tag(TAG):
        unreal.EditorLevelLibrary.destroy_actor(a)

def trace(x, y, z0=6000, z1=-2000, ignore=()):
    h = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, z0), unreal.Vector(x, y, z1),
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, list(ignore), unreal.DrawDebugTrace.NONE, True)
    if not h:
        return None, None
    t = h.to_tuple()
    return t[4].z, t[9]

unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).set_current_level_by_name("Demo")
import math
best = None
for cy in range(-9400, -8600, 50):
    zw, _ = trace(WEST, cy)
    ze, _ = trace(EAST, cy)
    if zw is None or ze is None or zw < 2300 or ze < 2300:
        continue
    if best is None or abs(zw - ze) < best[0]:
        best = (abs(zw - ze), cy, zw, ze)
_, CY, zw, ze = best
L("crossing y %.0f banks west %.0f east %.0f" % (CY, zw, ze))
pitch = math.degrees(math.atan2(ze - zw, EAST - WEST))

b = mesh.get_bounding_box()
length = b.max.y - b.min.y
scale_len = (EAST - WEST) / length
cx = (WEST + EAST) / 2
actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(cx, CY, 0), unreal.Rotator(0, pitch, 90))
actor.static_mesh_component.set_static_mesh(mesh)
actor.set_actor_scale3d(unreal.Vector(1.0, scale_len, 1.0))
actor.set_actor_label("Official_Bridge")
actor.tags = [unreal.Name(TAG)]
smc = actor.static_mesh_component
smc.set_collision_profile_name("BlockAll")

# Find the walkable deck height in actor space by tracing straight down onto the bridge only.
deck = None
for dx in (0, 200, -200):
    h = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(cx + dx, CY, 2000), unreal.Vector(cx + dx, CY, -2000),
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
    if h and h.to_tuple()[9] == actor:
        deck = h.to_tuple()[4].z
        break
if deck is None:
    deck = b.max.z * 0.5
    L("deck trace missed; using half height")
actor.set_actor_location(unreal.Vector(cx, CY, (zw + ze) / 2 + 4 - deck), False, False)
L("bridge at %s pitch %.1f scale_len %.2f deck_off %.0f" % (actor.get_actor_location(), pitch, scale_len, deck))

# Sanity: walkable along the span?
for x in (WEST + 150, cx, EAST - 150):
    z, a = trace(x, CY)
    L("  x %.0f top %.0f on %s" % (x, z, a.get_actor_label() if a else None))

for a in unreal.EditorLevelLibrary.get_all_level_actors():
    if a.get_class().get_name() == "OORDirector":
        a.set_editor_property("bridge_actor", actor)
        L("director bridge set")

unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
L("saved")
