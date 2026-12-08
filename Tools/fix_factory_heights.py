"""Stand the factory's robots and pickups (battery included) on the floor they are actually over.

They were dropped to the island land (z ~1490) when the yard slab went (remove_factory_floor.py), but
inside the buildings the floor is ~1 m higher (~1586), so the warehouse bots stood waist-deep in it.
For each one: trace down from just above it to the first surface under it and move it so its feet
(capsule bottom for robots, bounds bottom for pickups) rest on that surface.

Run headless:
  UnrealEditor Out_of_Range.uproject -run=pythonscript -script=Tools/fix_factory_heights.py -unattended -nullrhi
"""
import unreal

LEVEL = "/Game/SeyeonjeongPavilion/Level/Demo"
YARD = (10000.0, 16800.0, -10600.0, -4200.0)   # x0, x1, y0, y1 around the compound


def log(*a):
    unreal.log("OORHEIGHT " + " ".join(str(x) for x in a))


les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level(LEVEL)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def floor_under(actor, x, y, bottom):
    # Start a little above the feet (below any ceiling), look down 4 m.
    h = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, bottom + 150), unreal.Vector(x, y, bottom - 400),
                                               unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [actor],
                                               unreal.DrawDebugTrace.NONE, True)
    t = h.to_tuple() if h else None
    if not t or not t[0]:
        return None, None
    hit_actor = next((o for o in t if isinstance(o, unreal.Actor)), None)
    return t[4].z, hit_actor.get_actor_label() if hit_actor else "?"


# Pivot height above the floor, as build_level.py places them: battery 60, ammo/health pickups 5.
def pivot_above_floor(a):
    return 60.0 if "Battery" in a.get_actor_label() else 5.0


for a in eas.get_all_level_actors():
    if a and a.get_actor_label() == "Robot_11_Veteran" and a.get_actor_location().z > 1700:
        q = a.get_actor_location()
        a.set_actor_location(unreal.Vector(q.x, q.y, q.z - 152), False, False)
        log("undo first pass on Robot_11_Veteran", [round(v) for v in (q.x, q.y, q.z - 152)])

# Two that need moving sideways first: a veteran standing inside the east building's end wall (x 14988),
# and an ammo box under a light truck.
acts = {a.get_actor_label(): a for a in eas.get_all_level_actors() if a}
r11 = acts.get("Robot_11_Veteran")
if r11 and r11.get_actor_location().x > 14900:
    q = r11.get_actor_location()
    r11.set_actor_location(unreal.Vector(14820, q.y, q.z + 120), False, False)   # raised: re-floored below
    log("Robot_11_Veteran out of the wall ->", 14820, round(q.y))
am3 = acts.get("Pickup_Ammo_03")
truck = next((a for a in acts.values() if a.get_actor_label().startswith("SM_LightTruck")), None)
if am3 and truck:
    o, e = truck.get_actor_bounds(False)
    q = am3.get_actor_location()
    if o.x - e.x < q.x < o.x + e.x and o.y - e.y < q.y < o.y + e.y:
        am3.set_actor_location(unreal.Vector(q.x, o.y - e.y - 90, q.z + 120), False, False)
        log("Pickup_Ammo_03 out from under the truck ->", round(q.x), round(o.y - e.y - 90))

moved = 0
for a in eas.get_all_level_actors():
    if not a or "OvergrownFactory" in a.get_outer().get_outer().get_name():
        continue
    cls = a.get_class().get_name()
    if not (cls.startswith("OORRobot") or cls.startswith("OORPickup") or cls.startswith("BP_Pickup") or "Battery" in a.get_actor_label()):
        continue
    p = a.get_actor_location()
    if not (YARD[0] <= p.x <= YARD[1] and YARD[2] <= p.y <= YARD[3]):
        continue
    if isinstance(a, unreal.Character):
        lift = a.capsule_component.get_scaled_capsule_half_height()
    else:
        lift = pivot_above_floor(a)   # (pickup bounds include their big trigger volume, so not those)
    bottom = p.z - lift
    fz, on = floor_under(a, p.x, p.y, bottom)
    # A start point inside a mesh reports a hit at/above the start: no real floor found there.
    if fz is None or fz > bottom + 140:
        log("no clear floor under", a.get_actor_label(), [round(v) for v in (p.x, p.y, p.z)], on)
        continue
    dz = fz + 2.0 - bottom
    if abs(dz) > 8.0:
        a.set_actor_location(unreal.Vector(p.x, p.y, p.z + dz), False, False)
        moved += 1
        log("moved %s by %+.0f onto %s (floor %.0f)" % (a.get_actor_label(), dz, on, fz))
    else:
        log("ok %s on %s" % (a.get_actor_label(), on))

log("moved", moved)
les.save_current_level()
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
log("done")
