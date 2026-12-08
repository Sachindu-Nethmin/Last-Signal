"""Voice every story line in the game with Chatterbox (Resemble AI, open source, local).

Lines are read straight from the C++ source (every Say(TEXT("SPEAKER"), TEXT("line")) call),
so the script and the game can't drift apart. Each clip is named VO_<fnv1a32 of the line's
UTF-8 text>, the same name AOORDirector::FindVoice looks up at runtime.

Voices
  KITE        the survival drone: Chatterbox's own built-in voice, lightly band-limited
  PILOT       the player (Falcon One): Chatterbox cloned from a macOS "Daniel" reference
  RESCUE 2-1  the helicopter crew: Chatterbox cloned from macOS "Ralph", through a radio filter

Run with the Chatterbox environment already on this Mac (from Flowcast):
  ~/Desktop/Project/Flowcast/.venv-voice.nosync/bin/python Tools/voice/make_voice.py
WAVs go to Saved/VoiceWav (clips already there are kept); then import them with
Tools/voice/import_voice.py. Tools/voice/script.txt lists every line in order.
"""
import os
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "Saved" / "VoiceWav"
REFS = OUT / "refs"
SRC = ROOT / "Source" / "Out_of_Range" / "Private"

SAY = re.compile(r'Say\(TEXT\("([^"]+)"\),\s*(?:[^;]*?\?\s*)?(?:FString\()?TEXT\("((?:[^"\\]|\\.)*)"\)')
ALT = re.compile(r':\s*FString\(TEXT\("((?:[^"\\]|\\.)*)"\)\)')   # the ": FString(TEXT(...))" side of a ternary

STYLE = {
    "KITE": dict(ref=None, exaggeration=0.45, cfg=0.5, fx="highpass=f=160,lowpass=f=7500"),
    "PILOT": dict(ref=("Daniel", "Daniel"), exaggeration=0.55, cfg=0.45, fx="highpass=f=90"),
    "RESCUE 2-1": dict(ref=("Ralph", "Ralph"), exaggeration=0.5, cfg=0.5,
                       fx="highpass=f=380,lowpass=f=3200,volume=2.2,alimiter=limit=0.7"),
}
REF_TEXT = ("This is a test of the emergency broadcast system. We are flying low over the water, "
            "heading north toward the islands. Keep the channel clear and stand by for further instructions. "
            "All stations, check in when you are ready.")


def fnv1a32(text):
    h = 2166136261
    for b in text.encode("utf-8"):
        h ^= b
        h = (h * 16777619) & 0xFFFFFFFF
    return h


def unescape(s):
    return s.encode("utf-8").decode("unicode_escape").encode("latin-1").decode("utf-8")


def lines():
    seen, out = set(), []
    for cpp in sorted(SRC.glob("*.cpp")):
        for line in cpp.read_text(encoding="utf-8").splitlines():
            for m in SAY.finditer(line):
                spk, text = m.group(1), unescape(m.group(2))
                found = [text] + [unescape(t) for t in ALT.findall(line[m.start():])]
                for t in found:
                    if (spk, t) not in seen:
                        seen.add((spk, t))
                        out.append((spk, t))
    return out


def reference(voice, name):
    REFS.mkdir(parents=True, exist_ok=True)
    wav = REFS / f"{name}.wav"
    if not wav.exists():
        aiff = REFS / f"{name}.aiff"
        subprocess.run(["say", "-v", voice, "-r", "165", "-o", str(aiff), REF_TEXT], check=True)
        subprocess.run(["ffmpeg", "-y", "-v", "error", "-i", str(aiff), "-ac", "1", "-ar", "24000", str(wav)], check=True)
        aiff.unlink()
    return str(wav)


MAX_WPS = 3.0     # Chatterbox's default voice runs fast (up to ~4.4 words/s); natural is ~2.5-3


def pace(todo):
    """Slow any clip faster than MAX_WPS with ffmpeg's atempo (pitch unchanged). Clips already at
    a natural pace are left alone, so running this again changes nothing."""
    for spk, text in todo:
        wav = OUT / ("VO_%08x.wav" % fnv1a32(text))
        if not wav.exists():
            continue
        dur = float(subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0",
                                    str(wav)], capture_output=True, text=True).stdout or 0)
        wps = len(text.split()) / dur if dur else 0
        if wps <= MAX_WPS + 0.05:
            continue
        tempo = max(0.75, MAX_WPS / wps)
        tmp = wav.with_suffix(".pace.wav")
        subprocess.run(["ffmpeg", "-y", "-v", "error", "-i", str(wav), "-af", "atempo=%.3f" % tempo,
                        "-c:a", "pcm_s16le", str(tmp)], check=True)
        tmp.replace(wav)
        print("paced %.1f -> %.1f words/s: %s" % (wps, wps * tempo, text), flush=True)


def main():
    todo = lines()
    OUT.mkdir(parents=True, exist_ok=True)
    script = ["%-11s VO_%08x  %s" % (s, fnv1a32(t), t) for s, t in todo]
    (ROOT / "Tools" / "voice" / "script.txt").write_text("\n".join(script) + "\n", encoding="utf-8")
    missing = [(s, t) for s, t in todo if not (OUT / ("VO_%08x.wav" % fnv1a32(t))).exists()]
    print(f"{len(todo)} lines, {len(missing)} to synthesize", flush=True)
    if not missing:
        pace(todo)
        return

    import torch
    import torchaudio
    device = "mps" if torch.backends.mps.is_available() else "cpu"
    real_load = torch.load

    def load(*a, **k):                      # weights were saved on CUDA
        k.setdefault("map_location", torch.device(device))
        return real_load(*a, **k)
    torch.load = load
    from chatterbox.tts import ChatterboxTTS
    model = ChatterboxTTS.from_pretrained(device=device)
    print("model on", device, flush=True)

    for i, (spk, text) in enumerate(missing, 1):
        st = STYLE.get(spk, STYLE["KITE"])
        kw = dict(exaggeration=st["exaggeration"], cfg_weight=float(os.environ.get("VO_CFG", st["cfg"])))
        if st["ref"]:
            kw["audio_prompt_path"] = reference(*st["ref"])
        torch.manual_seed(int(os.environ.get("VO_SEED", "7")))   # delete a clip and rerun with another seed to redo it
        wav = model.generate(text, **kw)
        raw = OUT / "raw.wav"
        torchaudio.save(str(raw), wav.cpu(), model.sr)
        dst = OUT / ("VO_%08x.wav" % fnv1a32(text))
        fx = ("silenceremove=start_periods=1:start_silence=0.05:start_threshold=-50dB,areverse,"
              "silenceremove=start_periods=1:start_silence=0.1:start_threshold=-50dB,areverse,"
              + st["fx"] + ",loudnorm=I=-16:TP=-1.5:LRA=11")
        subprocess.run(["ffmpeg", "-y", "-v", "error", "-i", str(raw), "-af", fx, "-ar", "44100", "-ac", "1",
                        "-c:a", "pcm_s16le", str(dst)], check=True)
        raw.unlink()
        print(f"[{i}/{len(missing)}] {spk}: {text}", flush=True)
    pace(todo)


if __name__ == "__main__":
    sys.exit(main())
