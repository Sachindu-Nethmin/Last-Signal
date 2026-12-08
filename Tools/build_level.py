# Headless: turns the island (Demo) into the single story level.
#  - raises new land in the sea bay east of the island and streams the stripped
#    Overgrown Factory in on top of it (clear of the original island terrain)
#  - moves the battery inside the factory, places security robots, ammo and med kits
#  - adds the story director, menu camera and widens navigation
import statistics
import unreal

ISLAND = "/Game/SeyeonjeongPavilion/Level/Demo"
FACTORY = "/Game/OvergrownFactoryENV/Maps/OvergrownFactory_Map"
OX, OY = 14900.0, -7100.0         # factory origin (factory local 0,0), out in the east bay
OZ_PAD = 1500.0                   # factory floor height; the sea surface is ~1160
COMPOUND = (OX - 1400.0, OY - 400.0)   # centre of the kept compound in world space
KEEP_MIN = (-3900.0, -2700.0)
KEEP_MAX = (1100.0, 1900.0)


def log(*a):
    unreal.log("OOR " + " ".join(str(x) for x in a))


les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level(ISLAND)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def trace_z(x, y, top, bottom, ignore=()):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, top), unreal.Vector(x, y, bottom),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, list(ignore),
                                                 unreal.DrawDebugTrace.NONE, True)
    if not hit:
        return None
    t = hit.to_tuple()
    return t[4].z if t[0] else None


acts = eas.get_all_level_actors()
by_label = {a.get_actor_label(): a for a in acts}

# Remove anything a previous run of this script placed.
for a in acts:
    if "OOR_Placed" in [str(t) for t in a.tags]:
        eas.destroy_actor(a)

# ---------------------------------------------------------------- new land in the bay
# Raise (never lower) both island landscapes: a plateau for the factory, plus a causeway
# back to the island's east shore so the player can walk over.
LAND = [
    # centre, half size, corner radius, falloff, top z, noise, flat core
    ((COMPOUND[0], COMPOUND[1]), (3400.0, 3100.0), 1200.0, 2600.0, OZ_PAD - 8.0, 45.0, 700.0),
    ((8800.0, COMPOUND[1]), (2300.0, 1300.0), 900.0, 1800.0, OZ_PAD - 60.0, 35.0, 0.0),
]
for ls in [a for a in eas.get_all_level_actors() if isinstance(a, unreal.LandscapeProxy)]:
    for (c, hs, cr, fo, z, noise, flat) in LAND:
        n = unreal.OOREditorTools.raise_landscape_plateau(ls, unreal.Vector2D(*c), unreal.Vector2D(*hs), cr, fo, z, noise, flat)
        log("raised", ls.get_actor_label(), "around", c, "verts", n)

# ---------------------------------------------------------------- factory
levels = [l.get_name() for l in unreal.EditorLevelUtils.get_levels(world)]
log("levels", levels)
fsl = unreal.GameplayStatics.get_streaming_level(world, "OvergrownFactory_Map")
want = unreal.Vector(OX, OY, OZ_PAD)
if fsl is not None:
    t = fsl.get_editor_property("level_transform").translation
    if (t - want).length() > 1.0:
        log("moving factory from", [round(v) for v in (t.x, t.y, t.z)])
        unreal.EditorLevelUtils.remove_level_from_world(fsl.get_loaded_level())
        fsl = None
if fsl is None:
    xf = unreal.Transform(want, unreal.Rotator(0, 0, 0), unreal.Vector(1, 1, 1))
    sl = unreal.EditorLevelUtils.add_level_to_world_with_transform(world, FACTORY, unreal.LevelStreamingAlwaysLoaded, xf)
    log("added factory sublevel at", [round(v) for v in (OX, OY, OZ_PAD)], sl)
OZ = OZ_PAD
# Keep spawning into the island itself, not into the factory sublevel.
log("set current Demo:", les.set_current_level_by_name("Demo"))


def floor_at(lx, ly, above=180):
    """World position on the factory floor / ground at factory-local x,y."""
    wx, wy = OX + lx, OY + ly
    z = trace_z(wx, wy, OZ + above, OZ - 1500)
    if z is None:
        z = trace_z(wx, wy, 20000, -5000) or OZ
    return unreal.Vector(wx, wy, z)


def tag(a):
    tags = list(a.tags)
    tags.append(unreal.Name("OOR_Placed"))
    a.tags = tags
    return a


# ---------------------------------------------------------------- battery into the factory
battery = by_label.get("Pickup_Battery")
if battery:
    p = floor_at(-1750, -1250)
    battery.set_actor_location(unreal.Vector(p.x, p.y, p.z + 60), False, False)
    log("battery ->", [round(v) for v in (p.x, p.y, p.z)])

# ---------------------------------------------------------------- robots
ROBOTS = [
    # local x, y, yaw, stationary, hard_only, patrol radius
    (550, 1050, 90, True, False, 0),       # gate sentry
    (-150, 1150, 90, True, False, 0),      # gate sentry
    (-1000, 600, 0, False, False, 1300),   # yard patrol
    (-2600, 450, 180, False, False, 1300), # yard patrol
    (-3300, -500, 0, False, False, 900),   # back yard
    (-1450, -850, 200, True, False, 0),    # battery room guard
    (-2150, -1550, 30, True, False, 0),    # battery room guard
    (-1200, -1650, 90, False, False, 700), # workshop patrol
    (-600, -300, 135, False, True, 900),   # veteran-only
    (-2800, -1850, 60, True, True, 0),     # veteran-only
    (100, -1500, 160, False, True, 800),   # veteran-only
    (1400, 3200, 120, False, False, 1500), # outrider on the approach
]
robots = []
for (lx, ly, yaw, stationary, hard, radius) in ROBOTS:
    p = floor_at(lx, ly)
    r = eas.spawn_actor_from_class(unreal.OORRobot, unreal.Vector(p.x, p.y, p.z + 95), unreal.Rotator(0, 0, yaw))
    r.set_editor_property("stationary", stationary)
    r.set_editor_property("hard_only", hard)
    if radius:
        r.set_editor_property("patrol_radius", float(radius))
    r.set_actor_label("Robot_%02d%s" % (len(robots) + 1, "_Veteran" if hard else ""))
    tag(r)
    robots.append(r)
log("robots", len(robots), "in", robots[0].get_outer().get_path_name())

# ---------------------------------------------------------------- pickups
PICKUPS = [
    ("Ammo", 650, 2400), ("Ammo", -700, 300), ("Ammo", -2300, 200), ("Ammo", -1900, -1700),
    ("Ammo", -3200, -1200), ("Health", -300, -900), ("Health", -3000, 600), ("Health", 1200, 2600),
]
for i, (kind, lx, ly) in enumerate(PICKUPS):
    p = floor_at(lx, ly)
    pk = eas.spawn_actor_from_class(unreal.OORPickup, unreal.Vector(p.x, p.y, p.z + 5), unreal.Rotator(0, 0, 0))
    pk.set_editor_property("type", unreal.OORPickupType.AMMO if kind == "Ammo" else unreal.OORPickupType.HEALTH)
    pk.set_actor_label("Pickup_%s_%02d" % (kind, i + 1))
    tag(pk)

# Two spare clips near the crash site so the player is armed before the factory.
for i, (x, y) in enumerate(((-7300, -7000), (-2600, -3400))):
    z = trace_z(x, y, 20000, -5000) or 1500
    pk = eas.spawn_actor_from_class(unreal.OORPickup, unreal.Vector(x, y, z + 5), unreal.Rotator(0, 0, 0))
    pk.set_actor_label("Pickup_Ammo_Island_%d" % (i + 1))
    tag(pk)

# ---------------------------------------------------------------- menu camera
cam_loc = unreal.Vector(23500, -17500, 4600)
look_at = unreal.Vector(9000, -5500, 1500)
cam_rot = unreal.MathLibrary.find_look_at_rotation(cam_loc, look_at)
cam = eas.spawn_actor_from_class(unreal.CameraActor, cam_loc, cam_rot)
cam.set_actor_label("MenuCamera")
cc = cam.get_component_by_class(unreal.CameraComponent)
cc.set_editor_property("field_of_view", 70.0)
tag(cam)

# ---------------------------------------------------------------- director
parts, names = [], []
for label in ("Pickup_Crate", "Pickup_Cable", "Pickup_Battery"):
    a = by_label.get(label)
    if a:
        parts.append(a)
names = ["Fuse", "Power Cable", "Battery"][: len(parts)]
for a in acts:
    try:
        if a.get_class().get_name() == "BP_Pickup_C" and a.get_editor_property("IsRadioPart") and a not in parts:
            log("extra radio part", a.get_actor_label())
    except Exception:
        pass

d = eas.spawn_actor_from_class(unreal.OORDirector, unreal.Vector(0, 0, 3000), unreal.Rotator(0, 0, 0))
d.set_actor_label("StoryDirector")
tag(d)
d.set_editor_property("radio_parts", parts)
d.set_editor_property("radio_part_names", names)
d.set_editor_property("radio_actor", by_label.get("RadioTower"))
d.set_editor_property("rescue_sequence", by_label.get("Seq_Rescue"))
d.set_editor_property("menu_camera", cam)
d.set_editor_property("factory_center", unreal.Vector(OX - 1400, OY - 400, OZ))
d.set_editor_property("factory_radius", 3300.0)
load = unreal.EditorAssetLibrary.load_asset
d.set_editor_property("pistol_mesh", load("/Game/LastSignal/Weapons/M84/sk_m84"))
d.set_editor_property("pistol_fire_sound", load("/Game/LastSignal/Audio/FirstPersonTemplateWeaponFire02"))
d.set_editor_property("pistol_muzzle_flash", load("/Game/AdvancedCompanionDroneSystem/Particles/NS_MuzzleFlash"))
d.set_editor_property("ui_click_sound", load("/Game/LastSignal/Audio/Click_on_Button"))
log("director parts", [p.get_actor_label() for p in parts])

# ---------------------------------------------------------------- navigation
nav = by_label.get("TmpNav")
if nav:
    # Cover crash site, radio, bridge, causeway and the factory in the bay.
    nav.set_actor_location(unreal.Vector(2000, -5000, 2500), False, False)
    b = nav.get_actor_scale3d()
    o, e = nav.get_actor_bounds(False)
    sx = 15800.0 / max(1.0, e.x) * b.x
    sy = 10500.0 / max(1.0, e.y) * b.y
    nav.set_actor_scale3d(unreal.Vector(sx, sy, b.z))
    o, e = nav.get_actor_bounds(False)
    log("nav bounds", [round(v) for v in (o.x, o.y, o.z)], [round(v) for v in (e.x, e.y, e.z)])

les.save_current_level()
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
log("saved")

# ---------------------------------------------------------------- game mode HUD
gm_bp = unreal.EditorAssetLibrary.load_asset("/Game/FirstPerson/Blueprints/BP_FirstPersonGameMode")
gm_cdo = unreal.get_default_object(gm_bp.generated_class())
hud = gm_cdo.get_editor_property("hud_class")
log("game mode HUD was", hud)
if hud and hud.get_name().startswith("BP_MiniMapHUD"):
    hud_bp = unreal.EditorAssetLibrary.load_asset("/Game/LastSignal/UI/BP_MiniMapHUD")
    unreal.BlueprintEditorLibrary.reparent_blueprint(hud_bp, unreal.OORHUD)
    unreal.BlueprintEditorLibrary.compile_blueprint(hud_bp)
    unreal.EditorAssetLibrary.save_loaded_asset(hud_bp)
    log("reparented BP_MiniMapHUD to OORHUD")
else:
    gm_cdo.set_editor_property("hud_class", unreal.OORHUD)
    unreal.BlueprintEditorLibrary.compile_blueprint(gm_bp)
    unreal.EditorAssetLibrary.save_loaded_asset(gm_bp)
    log("game mode HUD set to OORHUD")
