"""Open the way into the factory building that holds the battery.

The factory's exit doors (SM_DoorExit_*) are made Movable so the director can swing them open (E / F).
The building's only ground-floor entrance is a door frame (SM_Wall_01_400CM_DoorFrame) on its north wall.
- The pack's door-frame meshes carry three convex collision hulls, and the hulls fill the opening:
  the player walks into an invisible "closed door". Switch those meshes to complex-as-simple collision
  (per-triangle), so the hole in the frame is a hole for the player too.
- Since the yard slab was removed (remove_factory_floor.py) the foundation wall piece under that doorway
  pokes up through the ground into the opening: no collision on it (it's below ground visually anyway).
Then traces through the doorway to check it's clear.

Run headless:
  UnrealEditor Out_of_Range.uproject -run=pythonscript -script=Tools/open_battery_door.py -unattended -nullrhi
"""
import unreal

LEVEL = "/Game/SeyeonjeongPavilion/Level/Demo"
FRAMES = [
    "/Game/OvergrownFactoryENV/Meshes/Architecture/SM_Wall_01_400CM_DoorFrame",
    "/Game/OvergrownFactoryENV/Meshes/Architecture/SM_Wall_GroundDoor_Frame_02",
    "/Game/OvergrownFactoryENV/Meshes/Props/SM_Steel_ShutterDoor_Frame_02",
]
DOOR = unreal.Vector(13751.0, -7410.0, 1602.0)     # the battery building's door frame


def log(*a):
    unreal.log("OORDOOR " + " ".join(str(x) for x in a))


for path in FRAMES:
    m = unreal.load_asset(path)
    bs = m.get_editor_property("body_setup")
    bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    m.set_editor_property("body_setup", bs)
    unreal.EditorAssetLibrary.save_loaded_asset(m, False)
    log("complex collision:", path)

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level(LEVEL)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
ivy = 0
for a in eas.get_all_level_actors():
    if not isinstance(a, unreal.StaticMeshActor):
        continue
    p = a.get_actor_location()
    mesh = a.static_mesh_component.static_mesh
    # Foundation piece directly under the door frame (top below the ground at ~1490, but its collision isn't).
    if mesh and mesh.get_name() == "SM_Wall_01_300CM" and abs(p.x - DOOR.x) < 60 and abs(p.y - DOOR.y) < 60 and p.z < DOOR.z:
        a.set_actor_enable_collision(False)
        a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        a.static_mesh_component.modify()
        a.get_outer().modify()
        log("no collision:", a.get_actor_label(), [round(v) for v in (p.x, p.y, p.z)], a.get_outer().get_outer().get_name())
    # Ivy is decoration: two ivy modules hang across this doorway with blocking collision.
    if mesh and "ivy" in mesh.get_name().lower() and a.static_mesh_component.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION:
        a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        a.set_actor_enable_collision(False)
        ivy += 1

log("ivy without collision:", ivy)

# The factory's exit doors open with E / F (AOORDirector swings them on their hinge pivot): they must be
# Movable in the level, a static actor can't be rotated at runtime.
for a in eas.get_all_level_actors():
    if isinstance(a, unreal.StaticMeshActor) and a.static_mesh_component.static_mesh:
        n = a.static_mesh_component.static_mesh.get_name()
        if "DoorExit" in n and "Frame" not in n:
            a.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
            a.modify()
            log("movable door:", a.get_actor_label(), a.get_outer().get_outer().get_name())
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)


def trace(a, b):
    h = unreal.SystemLibrary.line_trace_single(world, a, b, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
    t = h.to_tuple() if h else None
    if not t or not t[0]:
        return "clear"
    names = [x.get_name() for x in t if hasattr(x, "get_name")]
    return "HIT %s at %s" % (names[:1], [round(v) for v in (t[4].x, t[4].y, t[4].z)])


# The frame's pivot is its corner: the wall piece spans x 13351..13751, z 1602..2002 (entered from the loading dock).
for z in (1650, 1750, 1850):
    row = []
    for x in range(13370, 13750, 30):
        row.append("." if trace(unreal.Vector(x, -7300, z), unreal.Vector(x, -7600, z)) == "clear" else "#")
    log("z=%d x13370..13740 %s" % (z, "".join(row)))
for x in (13450, 13550, 13650):
    log("dock floor x=%d" % x, trace(unreal.Vector(x, -7340, 2100), unreal.Vector(x, -7340, 1300)))
    log("inside floor x=%d" % x, trace(unreal.Vector(x, -7550, 1900), unreal.Vector(x, -7550, 1300)))
log("done")
