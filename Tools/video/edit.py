"""Cut the Out of Range trailer (16:9) and vertical social clips (9:16) from a recorded run.

usage: python3 edit.py <edit.json>

edit.json:
{
  "video": "Saved/Capture.nosync/recording/gameplay_raw.mp4",
  "audio": "Saved/Capture.nosync/recording/gameplay.wav",   # optional; null = silent
  "audio_offset": 0.0,          # seconds of video before the audio starts
  "out_dir": "Saved/Capture.nosync/out",
  "outputs": [
    {"name": "trailer", "format": "16:9", "pieces": [
        {"card": "OUT OF RANGE", "sub": "A SURVIVAL ADVENTURE", "dur": 3},
        {"clip": [12.0, 18.5], "caption": "Shot down."},
        ...]},
    {"name": "short_01", "format": "9:16", "title": "Your jet is down.", "pieces": [...]}
  ]
}
Pieces are encoded one by one into a temp folder and joined; temp files are removed.
"""
import json, os, shutil, subprocess, sys

FONT = "/System/Library/Fonts/Supplemental/DIN Condensed Bold.ttf"
FPS = 30


def esc(t):
    return t.replace("\\", "\\\\").replace(":", "\\:").replace("'", "’").replace("%", "\\%")


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit("ffmpeg failed:\n" + " ".join(cmd) + "\n" + r.stderr[-2000:])


def text(t, size, y, fade_in=0.25, dur=None, color="white", box=False, at=0.0):
    T = "(t-%.2f)" % at if at else "t"
    a = "if(lt(%s,%.2f),%s/%.2f,1)" % (T, fade_in, T, fade_in)
    if dur:
        a = "if(lt(%s,%.2f),%s/%.2f,if(gt(%s,%.2f),(%.2f-%s)/0.3,1))" % (T, fade_in, T, fade_in, T, dur - 0.3, dur, T)
    s = "drawtext=fontfile='%s':text='%s':fontsize=%d:fontcolor=%s:x=(w-text_w)/2:y=%s:alpha='%s'" % (
        FONT, esc(t), size, color, y, a)
    if box:
        s += ":box=1:boxcolor=black@0.45:boxborderw=18"
    else:
        s += ":shadowcolor=black@0.7:shadowx=3:shadowy=3"
    return s


def piece(cfg, p, fmt, i, tmp):
    out = os.path.join(tmp, "%03d.mp4" % i)
    W, H = (1920, 1080) if fmt == "16:9" else (1080, 1920)
    aud = cfg.get("audio")
    if "card" in p:
        d = p["dur"]
        vf = [text(p["card"], 150 if fmt == "16:9" else 130, "(h-text_h)/2-40", 0.6, d)]
        if p.get("sub"):
            vf.append(text(p["sub"], 54, "(h)/2+70", 0.9, d, color="0xE8B04A"))
        # Extra small lines under the card (credits, links), one per row.
        for k, line in enumerate(p.get("lines", [])):
            vf.append(text(line, 40 if fmt == "16:9" else 38, "(h)/2+%d" % (160 + k * 56), 1.2, d, color="0xB8B2FF"))
        cmd = ["ffmpeg", "-y", "-f", "lavfi", "-i", "color=c=0x07090c:s=%dx%d:r=%d:d=%.2f" % (W, H, FPS, d),
               "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", "%.2f" % d,
               "-vf", ",".join(vf), "-c:v", "libx264", "-crf", "17", "-pix_fmt", "yuv420p",
               "-c:a", "aac", "-b:a", "192k", "-shortest", out]
        run(cmd)
        return out
    s, e = p["clip"]
    d = e - s
    ins = ["-ss", "%.3f" % s, "-t", "%.3f" % d, "-i", cfg["video"]]
    if aud:
        ins += ["-ss", "%.3f" % max(0.0, s - cfg.get("audio_offset", 0.0)), "-t", "%.3f" % d, "-i", aud]
    else:
        ins += ["-f", "lavfi", "-t", "%.3f" % d, "-i", "anullsrc=r=48000:cl=stereo"]
    vol = p.get("volume", 1.0)
    af = "volume=%.2f,afade=t=in:d=0.15,afade=t=out:st=%.3f:d=0.25,aresample=48000" % (vol, max(0, d - 0.25))
    cap = []
    if p.get("caption"):
        # The game draws its own dialogue bar across the lower fifth of the frame (about 80-88% down)
        # and the objective in the top-left corner, so 16:9 captions sit top-centre, clear of both.
        # In 9:16 the game picture is a band in the middle; the caption goes under it.
        at = p.get("caption_at", 0.0)
        cd = min(d - at, p.get("caption_dur", d))
        cap.append(text(p["caption"], 62 if fmt == "16:9" else 84, "h*0.115" if fmt == "16:9" else "h*0.70", 0.3, cd, box=True, at=at)
                   + ":enable='between(t,%.2f,%.2f)'" % (at, at + cd))
    if fmt == "16:9":
        vf = "[0:v]scale=%d:%d:flags=lanczos,setsar=1,fps=%d%s,fade=t=in:d=0.12,fade=t=out:st=%.3f:d=0.12[v]" % (
            W, H, FPS, ("," + ",".join(cap)) if cap else "", max(0, d - 0.12))
    else:
        title = cfg["_title"]
        top = text(title, 92, "h*0.11", 0.3, None)
        brand = text("OUT OF RANGE", 70, "h*0.86", 0.3, None, color="0xE8B04A")
        vf = ("[0:v]split[a][b];[a]scale=%d:%d:force_original_aspect_ratio=increase,crop=%d:%d,boxblur=30:3,eq=brightness=-0.12[bg];"
              "[b]scale=%d:-2:flags=lanczos[fg];[bg][fg]overlay=(W-w)/2:(H-h)/2-40,setsar=1,fps=%d,%s,%s%s[v]") % (
            W, H, W, H, W, FPS, top, brand, ("," + ",".join(cap)) if cap else "")
    cmd = ["ffmpeg", "-y"] + ins + ["-filter_complex", vf + ";[1:a]" + af + "[a]", "-map", "[v]", "-map", "[a]",
                                    "-c:v", "libx264", "-crf", "17", "-preset", "medium", "-pix_fmt", "yuv420p",
                                    "-c:a", "aac", "-b:a", "192k", "-ac", "2", out]
    run(cmd)
    return out


def main():
    cfg = json.load(open(sys.argv[1]))
    os.makedirs(cfg["out_dir"], exist_ok=True)
    only = sys.argv[2:] or None
    for o in cfg["outputs"]:
        if only and o["name"] not in only:
            continue
        tmp = os.path.join(cfg["out_dir"], "_tmp_" + o["name"])
        os.makedirs(tmp, exist_ok=True)
        cfg["_title"] = o.get("title", "")
        parts = [piece(cfg, p, o["format"], i, tmp) for i, p in enumerate(o["pieces"])]
        lst = os.path.join(tmp, "list.txt")
        open(lst, "w").write("".join("file '%s'\n" % os.path.abspath(x) for x in parts))
        final = os.path.join(cfg["out_dir"], o["name"] + ".mp4")
        joined = os.path.join(tmp, "joined.mp4")
        run(["ffmpeg", "-y", "-f", "concat", "-safe", "0", "-i", lst, "-c", "copy", joined])
        # Social platforms play at about -14 LUFS; the game's mix is much quieter.
        run(["ffmpeg", "-y", "-i", joined, "-c:v", "copy", "-af", "loudnorm=I=-14:TP=-1.5:LRA=11", "-ar", "48000",
             "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", final])
        shutil.rmtree(tmp)
        print("wrote", final, flush=True)


main()
