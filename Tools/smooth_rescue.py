"""Slow the rescue ending down and give it a smooth camera.

LS_Rescue was keyed at 30 fps over 720 frames (24 s). Everything happened too fast
and RescueCam's look-at was keyed every 15 frames from raw positions, so it
snapped between the pilot and the helicopter (pitch 21 -> 6 -> 35 -> 3 in two seconds).

This script:
  1. Stretches every key and section in the sequence by STRETCH (only once:
     it checks the playback end is still the original 720).
  2. Rebuilds RescueCam's pitch/yaw from a look-at target that blends the
     helicopter and the running pilot, smoothed with a wide gaussian, keyed
     every 15 frames with auto tangents, yaw unwrapped so it never flips.

Run with the editor commandlet:
  UnrealEditor Out_of_Range.uproject -run=pythonscript -script=Tools/smooth_rescue.py
"""
import math
import unreal

SEQ_PATH = "/Game/LastSignal/Cinematics/LS_Rescue"
ORIG_END = 720
STRETCH = 1.5
CAM_POS = (2392.0, 1197.0, 2220.0)   # clear view of the landing (found with SEARCH)
SEARCH = False                       # True: trace for a new spot (results vary with streaming)
SIGMA = 15.0          # smoothing, in original frames (0.5 s)
KEY_EVERY = 15        # camera key spacing, in new frames

seq = unreal.load_asset(SEQ_PATH)


def log(msg):
    unreal.log("SR " + msg)


def all_tracks():
    for t in seq.get_tracks():
        yield "<master>", t
    for b in seq.get_bindings():
        for t in b.get_tracks():
            yield str(b.get_display_name()), t


# ---- 1. retime ------------------------------------------------------------
end = seq.get_playback_end()
if end == ORIG_END:
    new_end = int(round(ORIG_END * STRETCH))
    for owner, track in all_tracks():
        for s in track.get_sections():
            if s.has_end_frame():
                s.set_end_frame(int(round(s.get_end_frame() * STRETCH)))
            if s.has_start_frame():
                s.set_start_frame(int(round(s.get_start_frame() * STRETCH)))
            n = 0
            for c in s.get_all_channels():
                if not hasattr(c, "get_keys"):
                    continue
                keys = sorted(c.get_keys(), key=lambda k: -k.get_time().frame_number.value)
                for k in keys:
                    k.set_time(unreal.FrameNumber(int(round(k.get_time().frame_number.value * STRETCH))))
                    n += 1
            log("retimed %s %s keys=%d" % (owner, track.get_class().get_name(), n))
    seq.set_playback_end(new_end)
    log("playback end %d -> %d" % (end, new_end))
else:
    log("already retimed (end %d)" % end)

end = seq.get_playback_end()
K = end / float(ORIG_END)   # original frame -> current frame


# ---- 2. sample heli and pilot paths ---------------------------------------
def transform_channels(name):
    for b in seq.get_bindings():
        if str(b.get_display_name()) != name:
            continue
        for t in b.get_tracks():
            if isinstance(t, unreal.MovieScene3DTransformTrack):
                out = {}
                for c in t.get_sections()[0].get_all_channels():
                    out[str(c.get_name()).split("_")[0]] = c
                return out
    raise RuntimeError("no transform for " + name)


def sampler(channel):
    pts = sorted((k.get_time().frame_number.value, float(k.get_value())) for k in channel.get_keys())

    def f(t):
        if t <= pts[0][0]:
            return pts[0][1]
        for (t0, v0), (t1, v1) in zip(pts, pts[1:]):
            if t <= t1:
                a = (t - t0) / float(t1 - t0) if t1 > t0 else 1.0
                a = a * a * (3 - 2 * a)
                return v0 + (v1 - v0) * a
        return pts[-1][1]
    return f


# ---- 1b. fly the approach higher so it clears the tree-covered hill ------
APPROACH_LIFT = 2500.0
HELI_PARTS = ("Heli_Body", "Heli_Tail", "Heli_Mast", "Heli_Rotor")


def _ramp(t, a, b):
    if t <= a:
        return 0.0
    if t >= b:
        return 1.0
    x = (t - a) / float(b - a)
    return x * x * (3 - 2 * x)


z0 = [k for k in transform_channels("Heli_Body")["Location.Z"].get_keys() if k.get_time().frame_number.value == 0][0]
if abs(float(z0.get_value()) - 3686.5) < 5:
    for part in HELI_PARTS:
        for k in transform_channels(part)["Location.Z"].get_keys():
            f = k.get_time().frame_number.value
            k.set_value(float(k.get_value()) + APPROACH_LIFT * (1.0 - _ramp(f, 0, int(330 * K))))
    log("approach lifted by %d" % APPROACH_LIFT)
else:
    log("approach already lifted")

heli = transform_channels("Heli_Body")
pilot = transform_channels("Pilot")
hx, hy, hz = (sampler(heli["Location." + a]) for a in "XYZ")
px, py, pz = (sampler(pilot["Location." + a]) for a in "XYZ")


def ramp(t, a, b):
    if t <= a:
        return 0.0
    if t >= b:
        return 1.0
    x = (t - a) / (b - a)
    return x * x * (3 - 2 * x)


def raw_target(f):
    """Look-at point for current frame f (thresholds in original frames * K)."""
    o = f / K
    # pilot in shot from when he starts running (150) until he boards (~404)
    w = ramp(o, 130, 190) * (1.0 - ramp(o, 380, 440))
    h = (hx(f), hy(f), hz(f) - 150.0)          # aim a bit under the rotor
    p = (px(f), py(f), pz(f) + 60.0)            # chest height
    m = 0.0 * w          # camera always on the helicopter
    return tuple(h[i] * (1 - m) + p[i] * m for i in range(3))


raw = [raw_target(f) for f in range(end + 1)]
sig = SIGMA * K
rad = int(sig * 3)
weights = [math.exp(-0.5 * (i / sig) ** 2) for i in range(-rad, rad + 1)]


def smoothed(f):
    acc = [0.0, 0.0, 0.0]
    wsum = 0.0
    for i, w in zip(range(-rad, rad + 1), weights):
        j = min(max(f + i, 0), end)
        for a in range(3):
            acc[a] += raw[j][a] * w
        wsum += w
    return [v / wsum for v in acc]


# ---- 3. find a camera spot with a clear view of the whole flight ----------
unreal.EditorLoadingAndSavingUtils.load_map("/Game/SeyeonjeongPavilion/Level/Demo")
world = unreal.EditorLevelLibrary.get_editor_world()
ignore = [a for a in unreal.EditorLevelLibrary.get_all_level_actors()
          if a.get_actor_label().startswith(("Heli", "Pilot", "Rescue", "Seq_"))]
log("ignoring %s" % [a.get_actor_label() for a in ignore])
VIS = unreal.TraceTypeQuery.TRACE_TYPE_QUERY1


def blocked(a, b):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(*a), unreal.Vector(*b), VIS, True,
                                                 ignore, unreal.DrawDebugTrace.NONE, True)
    return hit is not None and hit.to_tuple()[0]


def ground(x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -5000),
                                                 VIS, True, ignore, unreal.DrawDebugTrace.NONE, True)
    if hit is None or not hit.to_tuple()[0]:
        return None
    return hit.to_tuple()[4].z      # impact point


samples = [(hx(f), hy(f), hz(f)) for f in range(0, end + 1, 15)]


def score(c):
    seen = 0
    for (x, y, z) in samples:
        if not blocked(c, (x, y, z)) or not blocked(c, (x, y, z - 120)):
            seen += 1
    return seen / float(len(samples))


log("camera sees heli %.0f%%" % (100 * score(CAM_POS)))
LAND = (hx(int(300 * K)), hy(int(300 * K)))
best = None
for r in ((2500, 3500, 4500, 6000) if SEARCH else ()):
    for ang in range(0, 360, 20):
        x = LAND[0] + r * math.cos(math.radians(ang))
        y = LAND[1] + r * math.sin(math.radians(ang))
        g = ground(x, y)
        if g is None or abs(g - 1260) > 500:
            continue
        for up in (300, 600, 1000):
            c = (x, y, g + up)
            s_ = score(c) - 0.02 * abs(r - 3500) / 1000.0 - 0.01 * up / 300.0
            if best is None or s_ > best[0]:
                best = (s_, c)
                log("candidate %.2f at %s" % (s_, tuple(round(v) for v in c)))
if best:
    CAM_POS = best[1]
log("using camera at %s sees heli %.0f%%" % (tuple(round(v) for v in CAM_POS), 100 * score(CAM_POS)))

# ---- 4. rebuild camera keys ------------------------------------------------
cam = transform_channels("RescueCam")
# The approach is behind treetops seen from the ground (leaves have no collision,
# so the traces miss them): start high above the trees and ease down for the landing.
LIFT_START, LIFT_END = 1800.0, 500.0
LAND_F = int(270 * K)


def cam_at(f):
    if f <= LAND_F:
        up = LIFT_START * (1.0 - ramp(f, 0, LAND_F))
    else:
        up = LIFT_END * ramp(f, int(500 * K), end)
    return (CAM_POS[0], CAM_POS[1], CAM_POS[2] + up)


for axis in "XYZ":
    c = cam["Location." + axis]
    for k in list(c.get_keys()):
        c.remove_key(k)
for f in list(range(0, end + 1, KEY_EVERY)) + ([end] if end % KEY_EVERY else []):
    for i, axis in enumerate("XYZ"):
        if axis != "Z" and f:
            continue
        cam["Location." + axis].add_key(unreal.FrameNumber(f), cam_at(f)[i],
                                        interpolation=unreal.MovieSceneKeyInterpolation.AUTO)
pitch_c, yaw_c = cam["Rotation.Y"], cam["Rotation.Z"]
for c in (pitch_c, yaw_c):
    for k in list(c.get_keys()):
        c.remove_key(k)

prev_yaw = None
frames = list(range(0, end + 1, KEY_EVERY))
if frames[-1] != end:
    frames.append(end)
for f in frames:
    tx, ty, tz = smoothed(f)
    cx, cy, cz = cam_at(f)
    dx, dy, dz = tx - cx, ty - cy, tz - cz
    yaw = math.degrees(math.atan2(dy, dx))
    if prev_yaw is not None:
        while yaw - prev_yaw > 180:
            yaw -= 360
        while yaw - prev_yaw < -180:
            yaw += 360
    prev_yaw = yaw
    pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
    pitch = max(-35.0, min(40.0, pitch))
    for c, v in ((pitch_c, pitch), (yaw_c, yaw)):
        c.add_key(unreal.FrameNumber(f), v, interpolation=unreal.MovieSceneKeyInterpolation.AUTO)
    log("cam %4d pitch %6.1f yaw %6.1f" % (f, pitch, yaw))

unreal.EditorAssetLibrary.save_loaded_asset(seq, False)
log("saved")
