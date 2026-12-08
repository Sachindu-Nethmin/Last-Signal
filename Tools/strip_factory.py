# Headless: prepare the Overgrown Factory map to be streamed into the island level.
# Removes its sky/sun/fog/post-process/cameras/sequence and the distant backdrop,
# keeping only the factory compound.
import unreal

LEVEL = "/Game/OvergrownFactoryENV/Maps/OvergrownFactory_Map"
KEEP_MIN = (-3900.0, -2700.0)
KEEP_MAX = (1100.0, 1900.0)
DROP_CLASSES = ("DirectionalLight", "SkyAtmosphere", "SkyLight", "ExponentialHeightFog", "VolumetricCloud",
                "PostProcessVolume", "CineCameraActor", "LevelSequenceActor", "CameraActor", "PlayerStart",
                "SphereReflectionCapture", "BoxReflectionCapture", "LightmassImportanceVolume")


def log(*a):
    unreal.log("OOR " + " ".join(str(x) for x in a))


les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level(LEVEL)
acts = eas.get_all_level_actors()
drop = []
big = []
for a in acts:
    cls = a.get_class().get_name()
    if cls in ("WorldSettings", "Brush", "InstancedFoliageActor", "GroupActor", "WorldDataLayers", "WorldPartitionMiniMap"):
        continue
    l = a.get_actor_location()
    o, e = a.get_actor_bounds(False)
    inside = KEEP_MIN[0] <= l.x <= KEEP_MAX[0] and KEEP_MIN[1] <= l.y <= KEEP_MAX[1]
    if cls in DROP_CLASSES or not inside or max(e.x, e.y) > 6000:
        drop.append(a)
        if cls == "StaticMeshActor" and max(e.x, e.y) > 1500:
            big.append((a.get_actor_label(), [round(v) for v in (l.x, l.y, l.z)], [round(v) for v in (e.x, e.y, e.z)]))
log("total", len(acts), "dropping", len(drop))
for b in big[:40]:
    log("drop big", b)

# Foliage outside the compound would float over the island: remove instances outside the box.
for a in acts:
    if a.get_class().get_name() == "InstancedFoliageActor":
        for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            n = comp.get_instance_count()
            rm = []
            for i in range(n):
                t = comp.get_instance_transform(i, True)
                p = t.translation
                if not (KEEP_MIN[0] <= p.x <= KEEP_MAX[0] and KEEP_MIN[1] <= p.y <= KEEP_MAX[1]):
                    rm.append(i)
            if rm:
                comp.remove_instances(rm)
            log("foliage", comp.get_name(), n, "removed", len(rm))

for a in drop:
    eas.destroy_actor(a)

# Lights inside are baked in the demo; make them movable so they work with Lumen on the island.
for a in eas.get_all_level_actors():
    if isinstance(a, unreal.Light):
        rc = a.get_editor_property("root_component")
        if rc:
            rc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
            try:
                lc = a.get_component_by_class(unreal.LightComponent)
                lc.set_editor_property("cast_shadows", False)
            except Exception:
                pass

les.save_current_level()
log("kept", len(eas.get_all_level_actors()))
