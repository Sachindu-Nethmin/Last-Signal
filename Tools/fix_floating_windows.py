"""Remove the two window frames that float in the open bay of the factory's west
building (under the terrace edge at about 10892,-5870), with no wall around them.
Found by checking that every SM_FactoryWindows piece sits inside an SM_Wall piece."""
import unreal

STRAYS = ("SM_FactoryWindows_68", "SM_FactoryWindows_69")
unreal.EditorLoadingAndSavingUtils.load_map("/Game/SeyeonjeongPavilion/Level/Demo")
gone = 0
for a in unreal.EditorLevelLibrary.get_all_level_actors():
    if a.get_actor_label() in STRAYS and a.get_level().get_outer().get_name() == "OvergrownFactory_Map":
        loc = a.get_actor_bounds(False)[0]
        if abs(loc.x - 10892) < 50 and abs(loc.y + 5870) < 50:
            unreal.EditorLevelLibrary.destroy_actor(a)
            gone += 1
unreal.log("FW removed %d" % gone)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, False)
