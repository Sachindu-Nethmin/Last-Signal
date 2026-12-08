"""Re-save every package that still references /Game/MetaHumans/chuuti so it points at the pilot paths,
then delete the now-unused redirectors."""
import unreal
SRC = "/Game/MetaHumans/chuuti"
reg = unreal.AssetRegistryHelpers.get_asset_registry()
reg.scan_paths_synchronous(["/Game"], True)
redirs = [str(a.package_name) for a in reg.get_assets_by_path(SRC, recursive=True)]
refs = set()
opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
for r in redirs:
    for p in reg.get_referencers(r, opts) or []:
        if not str(p).startswith(SRC):
            refs.add(str(p))
unreal.log("RESAVE redirectors %s" % redirs)
unreal.log("RESAVE referencers %s" % sorted(refs))
pkgs = []
for p in sorted(refs):
    pkg = unreal.load_package(p)
    if pkg:
        pkgs.append(pkg)
ok = unreal.EditorLoadingAndSavingUtils.save_packages(pkgs, False)
unreal.log("RESAVE saved %d packages -> %s" % (len(pkgs), ok))
# Check nothing outside the old folder still references it, then drop the redirectors.
reg.scan_paths_synchronous(["/Game"], True)
left = set()
for r in redirs:
    for p in reg.get_referencers(r, opts) or []:
        if not str(p).startswith(SRC):
            left.add(str(p))
unreal.log("RESAVE still referencing: %s" % sorted(left))
if not left:
    for r in redirs:
        unreal.EditorAssetLibrary.delete_asset(r)
    unreal.EditorAssetLibrary.delete_directory(SRC)
    unreal.log("RESAVE deleted redirectors")
