"""Take out the factory pack's concrete/metal yard slab so the compound stands on the island land.

- deletes the SM_Floor_Metal yard plane and the asphalt-patch decals that were projected onto it
- lowers the whole factory sublevel by the slab's height so the buildings sit on the land (flat at 1490)
- moves the robots / pickups inside the compound down by the same amount
Run headless:  UnrealEditor Out_of_Range.uproject -run=pythonscript -script=Tools/remove_factory_floor.py -unattended -nullrhi
"""
import unreal

ISLAND = "/Game/SeyeonjeongPavilion/Level/Demo"
FACTORY = "/Game/OvergrownFactoryENV/Maps/OvergrownFactory_Map"
YARD = (10000.0, 16800.0, -10600.0, -4200.0)   # x0, x1, y0, y1 around the compound


def log(*a):
    unreal.log("OORFLOOR " + " ".join(str(x) for x in a))


les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level(ISLAND)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
acts = eas.get_all_level_actors()
fac = [a for a in acts if "OvergrownFactory" in a.get_outer().get_outer().get_name()]

floor = next((a for a in fac if a.get_actor_label() == "SM_Floor_Metal"), None)
if floor is None:
    log("no yard floor left; nothing to do")
    raise SystemExit
o, e = floor.get_actor_bounds(False)
land = 1490.0
drop = round((o.z + e.z) - land, 2)
log("floor top", round(o.z + e.z, 2), "land", land, "drop", drop)

doomed = [floor] + [a for a in fac if a.get_actor_label().startswith("MI_AsphaltPatch")]
for a in doomed:
    log("delete", a.get_actor_label())
    eas.destroy_actor(a)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)   # factory map keeps the deletions

fsl = unreal.GameplayStatics.get_streaming_level(world, "OvergrownFactory_Map")
t = fsl.get_editor_property("level_transform").translation
new_o = unreal.Vector(t.x, t.y, t.z - drop)
unreal.EditorLevelUtils.remove_level_from_world(fsl.get_loaded_level())
unreal.EditorLevelUtils.add_level_to_world_with_transform(
    world, FACTORY, unreal.LevelStreamingAlwaysLoaded, unreal.Transform(new_o, unreal.Rotator(0, 0, 0), unreal.Vector(1, 1, 1)))
log("factory sublevel", t, "->", new_o)
les.set_current_level_by_name("Demo")

moved = 0
for a in eas.get_all_level_actors():
    if not a or "OvergrownFactory" in a.get_outer().get_outer().get_name():
        continue
    cls = a.get_class().get_name()
    if not (cls.startswith("OORRobot") or cls.startswith("OORPickup") or "Battery" in a.get_actor_label()):
        continue
    p = a.get_actor_location()
    if YARD[0] <= p.x <= YARD[1] and YARD[2] <= p.y <= YARD[3]:
        a.set_actor_location(unreal.Vector(p.x, p.y, p.z - drop), False, False)
        moved += 1
log("moved down", moved, "robots/pickups")
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
log("done")
