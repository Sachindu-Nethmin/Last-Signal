"""Join what a recorded playtest has captured so far (or all of it) into a video + aligned WAV.

usage: python3 mux_progress.py <run dir> <game log> [--all]

<run dir> holds video_000.mp4, video_001.mp4 ... and video.mp4.first from stream_frames.py (segment
mode). Audio comes from Saved/Capture.nosync/audio.pcm, written by the game with -OORRecord.
Without --all the newest video segment is skipped (it is still being written).

Writes <run dir>/gameplay_raw.mp4 and <run dir>/gameplay.wav, the WAV starting at the video's
first frame (audio_offset 0 for edit.py), and prints the lengths.

Alignment: -dumpmovie frame n is game frame n (GFrameCounter). The log has
"OORREC audio first clock C0 rate R channels N" (audio.pcm sample 0 is at audio clock C0) and
"OORREC sync frame F clock C" lines; with -deterministicaudio the clock moves 1/fps per frame.
"""
import glob, os, re, subprocess, sys

FPS = 30.0
run, log = sys.argv[1], sys.argv[2]
final = "--all" in sys.argv
pcm = os.path.join(run, "audio.pcm") if os.path.exists(os.path.join(run, "audio.pcm")) else os.path.join(os.path.dirname(os.path.abspath(run)), "audio.pcm")

text = open(log, errors="replace").read()
m = re.search(r"OORREC audio first clock ([\d.]+) rate (\d+) channels (\d+)", text)
if not m:
    sys.exit("no 'audio first clock' line in the log yet")
c0, rate, ch = float(m.group(1)), int(m.group(2)), int(m.group(3))
syncs = [(int(f), float(c)) for f, c in re.findall(r"OORREC sync frame (\d+) clock ([\d.]+)", text)]
if not syncs:
    sys.exit("no sync lines yet")
fs, cs = syncs[-1]
drift = max(abs((c - cs) - (f - fs) / FPS) for f, c in syncs)
frame_at_c0 = fs - (cs - c0) * FPS

segs = sorted(glob.glob(os.path.join(run, "video_[0-9][0-9][0-9].mp4")))
if not final:
    segs = segs[:-1]
if not segs:
    sys.exit("no finished video segment yet")
first = int(open(os.path.join(run, "video.mp4.first")).read().strip() or 0)

lst = os.path.join(run, "_segments.txt")
open(lst, "w").write("".join("file '%s'\n" % os.path.abspath(s) for s in segs))
vid = os.path.join(run, "gameplay_raw.mp4")
subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "concat", "-safe", "0", "-i", lst, "-c", "copy", vid], check=True)
os.remove(lst)
vlen = float(subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", vid],
                            capture_output=True, text=True).stdout)

# Seconds of video before audio sample 0 (negative: audio started before the first video frame).
offset = (frame_at_c0 - first) / FPS
wav = os.path.join(run, "gameplay.wav")
af = "adelay=%d:all=1" % round(offset * 1000) if offset > 0 else "atrim=start=%.4f,asetpts=PTS-STARTPTS" % -offset
subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "s16le", "-ar", str(rate), "-ac", str(ch), "-i", pcm,
                "-af", af + ",apad", "-t", "%.3f" % vlen, wav], check=True)
print("video %.1f s from %d segment(s); audio offset %.3f s; clock drift %.3f s; wrote %s and %s" % (
    vlen, len(segs), offset, drift, vid, wav))
