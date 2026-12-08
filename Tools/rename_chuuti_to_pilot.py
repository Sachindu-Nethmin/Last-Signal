"""Rename the MetaHuman "chuuti" to "pilot": folder, asset names, referencers, actor labels.

Run headless:
  UnrealEditor Out_of_Range.uproject -run=pythonscript -script=Tools/rename_chuuti_to_pilot.py -unattended -nosplash -nullrhi
"""
import unreal

OLD, NEW = "chuuti", "pilot"
SRC = "/Game/MetaHumans/" + OLD
DST = "/Game/MetaHumans/" + NEW

reg = unreal.AssetRegistryHelpers.get_asset_registry()
reg.scan_paths_synchronous(["/Game"], True)
assets = reg.get_assets_by_path(SRC, recursive=True)
unreal.log("RENAME found %d assets under %s" % (len(assets), SRC))

tools = unreal.AssetToolsHelpers.get_asset_tools()
data = []
for a in assets:
    if str(a.asset_class_path.asset_name) == "ObjectRedirector":
        continue
    pkg = str(a.package_path)
    name = str(a.asset_name)
    obj = a.get_asset()
    if obj is None:
        unreal.log_warning("RENAME could not load %s.%s" % (pkg, name))
        continue
    data.append(unreal.AssetRenameData(obj, pkg.replace(SRC, DST, 1), name.replace(OLD, NEW)))

ok = tools.rename_assets(data) if data else True
unreal.log("RENAME rename_assets -> %s (%d assets)" % (ok, len(data)))

# Collapse redirectors left at the old paths so nothing points at chuuti any more.
reg.scan_paths_synchronous(["/Game"], True)
redirs = [r.get_asset() for r in reg.get_assets_by_path(SRC, recursive=True)
          if str(r.asset_class_path.asset_name) == "ObjectRedirector"]
redirs = [r for r in redirs if r]
if redirs:
    tools.fixup_referencers(redirs)
    unreal.log("RENAME fixed %d redirectors" % len(redirs))

# Relabel placed actors in the story levels.
for level in ["/Game/SeyeonjeongPavilion/Level/Demo", "/Game/LastSignal/Levels/Lvl_Island"]:
    if not unreal.EditorAssetLibrary.does_asset_exist(level):
        continue
    unreal.EditorLoadingAndSavingUtils.load_map(level)
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    n = 0
    for act in sub.get_all_level_actors():
        lab = act.get_actor_label()
        if OLD in lab.lower():
            act.set_actor_label(lab.replace(OLD, NEW).replace(OLD.capitalize(), NEW.capitalize()))
            n += 1
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    unreal.log("RENAME relabelled %d actors in %s" % (n, level))

unreal.EditorAssetLibrary.save_directory("/Game", only_if_is_dirty=True, recursive=True)
left = reg.get_assets_by_path(SRC, recursive=True)
unreal.log("RENAME done; %d assets still under %s" % (len(left), SRC))
