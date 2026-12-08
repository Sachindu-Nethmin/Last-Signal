"""Encode frames written by the game's -dumpmovie into an MP4 while the game runs, deleting each
frame once encoded, so a long 30 fps capture never fills the disk.

usage: python3 stream_frames.py <frames dir> <out.mp4> <pid of the game> [fps] [segment seconds]

With a segment length the video is written as <out>_000.mp4, <out>_001.mp4 ... (each file is
complete and playable once the next one starts), so clips can be cut while the game still runs.
Segment k starts at frame first + k * fps * segment seconds.

Frames are fed in numeric order. A frame is only taken once a newer one exists (the game has
finished writing it) or the game has exited. The frame number of the first frame is written to
<out.mp4>.first so the audio can be lined up with GFrameCounter from the OORREC log lines.
"""
import os, re, subprocess, sys, time

src, out, pid = sys.argv[1], sys.argv[2], int(sys.argv[3])
fps = sys.argv[4] if len(sys.argv) > 4 else "30"
seg = sys.argv[5] if len(sys.argv) > 5 else None
num = re.compile(r"(\d+)\.(png|bmp|jpg)$", re.I)


def alive():
    try:
        os.kill(pid, 0)
        return True
    except OSError:
        return False


def frames():
    try:
        names = os.listdir(src)
    except FileNotFoundError:
        return []
    got = [(int(m.group(1)), n) for n in names if (m := num.search(n))]
    return sorted(got)


enc = ["-c:v", "libx264", "-preset", "medium", "-crf", "16", "-pix_fmt", "yuv420p"]
if seg:
    base = out[:-4] if out.endswith(".mp4") else out
    enc += ["-force_key_frames", "expr:gte(t,n_forced*%s)" % seg, "-f", "segment", "-segment_time", seg,
            "-reset_timestamps", "1", base + "_%03d.mp4"]
else:
    enc += [out]
ff = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "image2pipe", "-framerate", fps, "-i", "-"] + enc,
                      stdin=subprocess.PIPE)
fed, first, last_report = 0, None, time.time()
while True:
    fs = frames()
    running = alive()
    ready = fs if not running else fs[:-1]
    for n, name in ready:
        p = os.path.join(src, name)
        try:
            with open(p, "rb") as f:
                data = f.read()
        except OSError:
            continue
        if first is None:
            first = n
            open(out + ".first", "w").write(str(n))
        ff.stdin.write(data)
        os.remove(p)
        fed += 1
    if time.time() - last_report > 60:
        last_report = time.time()
        print("encoded %d frames (%.1f s of video)" % (fed, fed / float(fps)), flush=True)
    if not running and not frames():
        break
    time.sleep(0.5)
ff.stdin.close()
ff.wait()
print("done: %d frames -> %s (first frame %s)" % (fed, out, first), flush=True)
