"""Move the Overgrown Factory off the island into the east sea bay.

- raises new land (plateau + causeway to the island's east shore) out of the sea by
  lifting the island landscapes there (raise only, so existing island terrain is untouched)
- moves the streamed factory sublevel onto the plateau
- carries the factory's robots, pickups and battery across by the same offset and drops
  each onto the ground; updates the director's factory centre, menu camera and nav bounds

Needs the GPU for the landscape edit-layer merge, so run WITHOUT -nullrhi:
  UnrealEditor Out_of_Range.uproject -run=pythonscript -script=Tools/relocate_factory.py -AllowCommandletRendering -unattended
"""
import unreal

ISLAND = "/Game/SeyeonjeongPavilion/Level/Demo"
FACTORY = "/Game/OvergrownFactoryENV/Maps/OvergrownFactory_Map"
NEW_O = unreal.Vector(14900.0, -7100.0, 1491.32)  # factory local 0,0,0 in the world (sea surface ~1160); lowered onto the land when the yard slab was removed
COMPOUND = unreal.Vector2D(NEW_O.x - 1400.0, NEW_O.y - 400.0)
OLD_O = unreal.Vector(4400.0, -9100.0, 1482.4924)   # where build_level.py first put it, on the island
ISLAND_AMMO = {"Pickup_Ammo_Island_1": (-7300.0, -7000.0), "Pickup_Ammo_Island_2": (-2600.0, -3400.0)}


def log(*a):
    unreal.log("OOR " + " ".join(str(x) for x in a))


les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level(ISLAND)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
acts = eas.get_all_level_actors()
by_label = {a.get_actor_label(): a for a in acts}

# ---------------------------------------------------------------- where is the factory now?
fsl = unreal.GameplayStatics.get_streaming_level(world, "OvergrownFactory_Map")
t = fsl.get_editor_property("level_transform").translation if fsl else None
old_o = unreal.Vector(t.x, t.y, t.z) if t else None   # copy: the struct dies with the streaming level
log("factory now at", old_o)
moved = old_o is not None and (old_o - NEW_O).length() > 1.0

# ---------------------------------------------------------------- new land
LAND = [
    # centre, half size, corner radius, falloff, top z, noise, flat core
    (COMPOUND, unreal.Vector2D(4400.0, 4200.0), 1400.0, 2600.0, NEW_O.z - 10.0, 30.0, 1100.0),
    (unreal.Vector2D(8800.0, COMPOUND.y), unreal.Vector2D(2300.0, 1300.0), 900.0, 1800.0, NEW_O.z - 60.0, 35.0, 0.0),
]
# The island landscape and the big outer one overlap here; keep the outer one a little lower
# so the two surfaces never z-fight.
LAYER_DROP = {"Landscape1": 20.0}
for ls in [a for a in acts if isinstance(a, unreal.LandscapeProxy)]:
    drop = LAYER_DROP.get(ls.get_actor_label(), 0.0)
    for (c, hs, cr, fo, z, noise, flat) in LAND:
        n = unreal.OOREditorTools.raise_landscape_plateau(ls, c, hs, cr, fo, z - drop, noise, flat)
        log("raised", ls.get_actor_label(), "at", round(c.x), round(c.y), "verts", n)

# ---------------------------------------------------------------- move the factory sublevel
if moved:
    unreal.EditorLevelUtils.remove_level_from_world(fsl.get_loaded_level())
    sl = unreal.EditorLevelUtils.add_level_to_world_with_transform(
        world, FACTORY, unreal.LevelStreamingAlwaysLoaded,
        unreal.Transform(NEW_O, unreal.Rotator(0, 0, 0), unreal.Vector(1, 1, 1)))
    log("factory sublevel re-added at", NEW_O, sl)
les.set_current_level_by_name("Demo")
acts = [a for a in eas.get_all_level_actors() if a]   # the old list holds the unloaded factory actors
by_label = {a.get_actor_label(): a for a in acts}


def ground(x, y, top, ignore, depth=3000.0):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, top), unreal.Vector(x, y, top - depth),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, ignore,
                                                 unreal.DrawDebugTrace.NONE, True)
    t = hit.to_tuple() if hit else None
    return t[4].z if t and t[0] else None


# ---------------------------------------------------------------- carry gameplay actors across
# Anything still around the old compound belongs to the factory; carry it by the same offset.
delta = NEW_O - OLD_O
old_c = unreal.Vector(OLD_O.x - 1400.0, OLD_O.y - 400.0, OLD_O.z)
movers = []
for a in acts:
    cls = a.get_class().get_name()
    if a.get_actor_label() in ISLAND_AMMO:
        continue
    near = (a.get_actor_location() - old_c).length() < 6500.0
    if near and (cls in ("OORRobot", "OORPickup") or a.get_actor_label() == "Pickup_Battery"):
        movers.append(a)
if movers:
    pawn_h = {"OORRobot": 95.0, "OORPickup": 5.0}
    for a in movers:
        p = a.get_actor_location() + delta
        cls = a.get_class().get_name()
        lift = pawn_h.get(cls, 60.0)
        z = ground(p.x, p.y, p.z + 250.0, [a])
        if z is not None:
            p.z = z + lift
        a.set_actor_location(p, False, False)
    log("moved", len(movers), "gameplay actors by", delta)

# Island spare clips stay on the island (an earlier run of this script moved one by mistake).
for label, (x, y) in ISLAND_AMMO.items():
    a = by_label.get(label)
    if a:
        z = ground(x, y, 20000.0, [a], 25000.0) or 1500.0
        a.set_actor_location(unreal.Vector(x, y, z + 5.0), False, False)

if True:
    d = next((a for a in acts if a.get_class().get_name() == "OORDirector"), None)
    if d:
        d.set_editor_property("factory_center", unreal.Vector(COMPOUND.x, COMPOUND.y, NEW_O.z))
        log("director factory centre ->", d.get_editor_property("factory_center"))

# ---------------------------------------------------------------- trim the factory's yard floor
# The pack's yard is one 100 m metal-floor plane; cut it to what the compound actually covers so
# everything outside the walls is island ground.
SKIP = ("DecalActor", "InstancedFoliageActor", "PointLight", "SpotLight", "RectLight", "GroupActor", "LevelInstance")
floor, lo, hi = None, [1e9, 1e9], [-1e9, -1e9]
for a in acts:
    if "OvergrownFactory" not in a.get_outer().get_outer().get_name():
        continue
    if a.get_actor_label() == "SM_Floor_Metal":
        floor = a
        continue
    if a.get_class().get_name() in SKIP:
        continue
    o, e = a.get_actor_bounds(False)
    if e.x == 0 or max(e.x, e.y) > 3000:
        continue
    lo = [min(lo[0], o.x - e.x), min(lo[1], o.y - e.y)]
    hi = [max(hi[0], o.x + e.x), max(hi[1], o.y + e.y)]
YARD_C = unreal.Vector2D((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2)
YARD_H = unreal.Vector2D((hi[0] - lo[0]) / 2 + 350.0, (hi[1] - lo[1]) / 2 + 350.0)
log("compound content", [round(v) for v in lo], [round(v) for v in hi])
if floor:
    o, e = floor.get_actor_bounds(False)
    sc = floor.get_actor_scale3d()
    floor.set_actor_scale3d(unreal.Vector(sc.x * YARD_H.x / e.x, sc.y * YARD_H.y / e.y, sc.z))
    o, e = floor.get_actor_bounds(False)
    loc = floor.get_actor_location()
    floor.set_actor_location(unreal.Vector(loc.x + YARD_C.x - o.x, loc.y + YARD_C.y - o.y, loc.z), False, False)
    o, e = floor.get_actor_bounds(False)
    log("yard floor", [round(v) for v in (o.x, o.y, o.z)], [round(v) for v in (e.x, e.y, e.z)])

# ---------------------------------------------------------------- paint the new land like the island
# Sample the island's natural ground (the grassy flat where the factory used to stand) and blend
# that mix over the plateau and causeway so the new land reads as part of the island.
island = next((a for a in acts if isinstance(a, unreal.LandscapeProxy) and a.get_actor_label() == "Landscape"), None)
SAMPLE = unreal.Vector2D(2500.0, -8500.0)
for ls in [a for a in acts if isinstance(a, unreal.LandscapeProxy)]:
    for (c, hs, cr, fo, z, noise, flat) in LAND:
        n = unreal.OOREditorTools.paint_landscape_like_sample(ls, island, SAMPLE, 1500.0, c, hs, cr, fo)
        log("painted", ls.get_actor_label(), "at", round(c.x), round(c.y), "verts", n)

# ---------------------------------------------------------------- menu camera looks over the bay
cam = by_label.get("MenuCamera")
if cam:
    loc = unreal.Vector(23500, -17500, 4600)
    cam.set_actor_location(loc, False, False)
    cam.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(loc, unreal.Vector(9000, -5500, 1500)), False)

# ---------------------------------------------------------------- navigation covers the bay
nav = by_label.get("TmpNav")
if nav:
    nav.set_actor_location(unreal.Vector(2000, -5000, 2500), False, False)
    b = nav.get_actor_scale3d()
    o, e = nav.get_actor_bounds(False)
    nav.set_actor_scale3d(unreal.Vector(15800.0 / max(1.0, e.x) * b.x, 10500.0 / max(1.0, e.y) * b.y, b.z))
    o, e = nav.get_actor_bounds(False)
    log("nav bounds", [round(v) for v in (o.x, o.y, o.z)], [round(v) for v in (e.x, e.y, e.z)])

# ---------------------------------------------------------------- report the new ground
for (x, y) in ((COMPOUND.x, COMPOUND.y), (COMPOUND.x + 3000, COMPOUND.y), (COMPOUND.x, COMPOUND.y + 2800),
               (8800, COMPOUND.y), (7000, COMPOUND.y), (11000, COMPOUND.y - 2500)):
    log("ground at", round(x), round(y), "->", ground(x, y, 6000.0, [], 8000.0))

les.save_current_level()
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
log("saved")
