"""Pistol used the Starter Content campfire crackle (Fire01) as its shot. Point it at the real gunshot
and remove any ambient campfire sound from the story level."""
import unreal
LEVEL = "/Game/SeyeonjeongPavilion/Level/Demo"
SHOT = unreal.load_asset("/Game/LastSignal/Audio/FirstPersonTemplateWeaponFire02")
unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for a in sub.get_all_level_actors():
    cls = a.get_class().get_name()
    if cls.startswith("OORDirector"):
        old = a.get_editor_property("pistol_fire_sound")
        a.set_editor_property("pistol_fire_sound", SHOT)
        unreal.log("GUNFIX director %s fire sound %s -> %s" % (a.get_actor_label(), old.get_name() if old else None, SHOT.get_name()))
    for c in a.get_components_by_class(unreal.AudioComponent):
        s = c.get_editor_property("sound")
        if s and "Fire01" in s.get_name():
            unreal.log("GUNFIX removing campfire sound on %s (%s)" % (a.get_actor_label(), cls))
            if isinstance(a, unreal.AmbientSound):
                sub.destroy_actor(a)
            else:
                c.set_editor_property("sound", None)
                c.set_editor_property("auto_activate", False)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
unreal.log("GUNFIX done")
