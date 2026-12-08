"""Imports the downloaded Fab assets into /Game/OutOfRange.
Run inside the open editor: Tools > Execute Python Script... > pick this file
(or Output Log, Cmd mode 'Python':  py "<path>/import_assets.py")
"""
import os
import unreal

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "_SourceAssets"))

def task(src, dest):
    t = unreal.AssetImportTask()
    t.filename = src
    t.destination_path = dest
    t.automated = True
    t.save = True
    t.replace_existing = True
    return t

tasks = []
def add_dir(sub, dest, exts):
    base = os.path.join(ROOT, sub)
    for dp, _, files in os.walk(base):
        for f in sorted(files):
            if f.lower().endswith(exts):
                tasks.append(task(os.path.join(dp, f), dest))

# Wooden Crate (FBX + PBR PNGs)
add_dir("WoodenCrate/extracted/textures", "/Game/OutOfRange/Props/WoodenCrate/Textures", (".png",))
# Power Cable (FBX high + 4K jpgs)
add_dir("PowerCable/extracted", "/Game/OutOfRange/Props/PowerCable", (".fbx",))
add_dir("PowerCable/extracted", "/Game/OutOfRange/Props/PowerCable/Textures", (".jpg",))
# Bridge (GLB carries its own textures)
tasks.append(task(os.path.join(ROOT, "Bridge", "bridge.glb"), "/Game/OutOfRange/Environment/Bridge"))
# Military Radio (meshes + textures)
add_dir("MilitaryRadio/extracted_textures/MilitaryRadio/SM_Models", "/Game/OutOfRange/Props/MilitaryRadio/Meshes", (".fbx",))
add_dir("MilitaryRadio/extracted_textures/MilitaryRadio/T_Textures", "/Game/OutOfRange/Props/MilitaryRadio/Textures", (".png",))

# Crate FBX is zipped inside Crate.zip; unzip it first (see README) then it is picked up here:
add_dir("WoodenCrate/extracted/source_unzipped", "/Game/OutOfRange/Props/WoodenCrate", (".fbx",))

unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
unreal.log("Imported %d files" % len(tasks))
