"""Keep the rescue helicopter's main rotor locked on its mast.

The four helicopter parts (Heli_Body/Tail/Mast/Rotor) are separate actors that
share one pivot at the body origin. LS_Rescue spun the rotor by yawing its actor
around that pivot, but the rotor's own centre is ~25 cm away from the pivot, so
the blades swung around the hub ("rotation base not stable").

This script re-keys all four parts every frame from one shared path:
  body/tail/mast: location P(f), yaw Y(f)
  rotor:          yaw Y(f) + SPIN * f, and a location that keeps the rotor's
                  centre exactly over the mast:  P + R(Y)*M - R(Y + spin)*C
                  (M = mast centre, C = rotor centre, both in actor-local space)
Keys every frame mean the separate actors can't drift apart between keys.
Run after smooth_rescue.py (it reads the path from Heli_Body's current keys).
"""
import math
import unreal

SEQ_PATH = "/Game/LastSignal/Cinematics/LS_Rescue"
SPIN = 40.0     # rotor degrees per frame (same speed as before: 900 deg per 22.5 frames)

seq = unreal.load_asset(SEQ_PATH)
end = seq.get_playback_end()


def log(m):
    unreal.log("HR " + m)


def chans(name):
    for b in seq.get_bindings():
        if str(b.get_display_name()) == name:
            for t in b.get_tracks():
                if isinstance(t, unreal.MovieScene3DTransformTrack):
                    return {str(c.get_name()).split("_")[0]: c for c in t.get_sections()[0].get_all_channels()}
    raise RuntimeError(name)


def catmull(channel):
    pts = sorted((k.get_time().frame_number.value, float(k.get_value())) for k in channel.get_keys())

    def f(t):
        if t <= pts[0][0]:
            return pts[0][1]
        if t >= pts[-1][0]:
            return pts[-1][1]
        i = max(j for j in range(len(pts) - 1) if pts[j][0] <= t)
        (t1, p1), (t2, p2) = pts[i], pts[i + 1]
        p0 = pts[i - 1][1] if i > 0 else p1
        p3 = pts[i + 2][1] if i + 2 < len(pts) else p2
        u = (t - t1) / float(t2 - t1)
        return 0.5 * ((2 * p1) + (-p0 + p2) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u * u
                      + (-p0 + 3 * p1 - 3 * p2 + p3) * u * u * u)
    return f


# Local centres from the meshes' own bounding boxes.
def mesh_centre(label):
    for a in unreal.EditorLevelLibrary.get_all_level_actors():
        if a.get_actor_label() == label:
            box = a.static_mesh_component.static_mesh.get_bounding_box()
            return ((box.min.x + box.max.x) / 2, (box.min.y + box.max.y) / 2)
    raise RuntimeError(label)


unreal.EditorLoadingAndSavingUtils.load_map("/Game/SeyeonjeongPavilion/Level/Demo")
M = mesh_centre("Heli_Mast")
C = mesh_centre("Heli_Rotor")
log("mast centre %s rotor centre %s" % (M, C))

body = chans("Heli_Body")
px, py, pz = (catmull(body["Location." + a]) for a in "XYZ")
yaw = catmull(body["Rotation.Z"])
path = [(px(f), py(f), pz(f), yaw(f)) for f in range(end + 1)]


def rot(v, deg):
    r = math.radians(deg)
    return (v[0] * math.cos(r) - v[1] * math.sin(r), v[0] * math.sin(r) + v[1] * math.cos(r))


AUTO = unreal.MovieSceneKeyInterpolation.AUTO
for part in ("Heli_Body", "Heli_Tail", "Heli_Mast", "Heli_Rotor"):
    ch = chans(part)
    for name in ("Location.X", "Location.Y", "Location.Z", "Rotation.Z"):
        c = ch[name]
        for k in list(c.get_keys()):
            c.remove_key(k)
    for f, (x, y, z, w) in enumerate(path):
        if part == "Heli_Rotor":
            ry = w + SPIN * f
            m, c_ = rot(M, w), rot(C, ry)
            x, y, w = x + m[0] - c_[0], y + m[1] - c_[1], ry
        ch["Location.X"].add_key(unreal.FrameNumber(f), x, interpolation=AUTO)
        ch["Location.Y"].add_key(unreal.FrameNumber(f), y, interpolation=AUTO)
        ch["Location.Z"].add_key(unreal.FrameNumber(f), z, interpolation=AUTO)
        ch["Rotation.Z"].add_key(unreal.FrameNumber(f), w, interpolation=AUTO)
    log("%s keyed %d frames" % (part, len(path)))

unreal.EditorAssetLibrary.save_loaded_asset(seq, False)
log("saved")
