"""Import the Chatterbox clips from Saved/VoiceWav into /Game/LastSignal/Voice (replacing older ones).
Run with the editor commandlet after Tools/voice/make_voice.py."""
import pathlib
import unreal

src = pathlib.Path(unreal.Paths.project_saved_dir()) / "VoiceWav"
tasks = []
for wav in sorted(src.glob("VO_*.wav")):
    t = unreal.AssetImportTask()
    t.filename = str(wav)
    t.destination_path = "/Game/LastSignal/Voice"
    t.destination_name = wav.stem
    t.replace_existing = True
    t.automated = True
    t.save = True
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
ok = [p for t in tasks for p in t.imported_object_paths]
unreal.log("VI imported %d of %d" % (len(ok), len(tasks)))
