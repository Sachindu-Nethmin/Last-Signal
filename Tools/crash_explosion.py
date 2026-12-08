"""Arrival cutscene: the jet disappears when it hits the mountainside, and the hit is a layered
explosion: three fireballs (spheres with rolling-noise fire), a column of smoke puffs (the gun's smoke
flipbook on camera-facing cards) and a blast sound. The camera holds its opening spot and pans to it.
Also hides Official_Bridge during the cutscene and blanks its green water/earth disc. The rest of LS_Arrival is unchanged.

Run headless:
  UnrealEditor Out_of_Range.uproject -run=pythonscript -script=Tools/crash_explosion.py -unattended -nullrhi
"""
import unreal

LEVEL = "/Game/SeyeonjeongPavilion/Level/Demo"
SEQ = "/Game/LastSignal/Cinematics/LS_Arrival"
CRASH = 270          # frame the jet reaches the mountainside (30 fps)
SIZE = 1.3           # blast scale: seen from the wide opening camera
END = 360            # 12 s: room for the blast to play out
X, Y = -8000.0, -7600.0

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level(LEVEL)
actors = {a.get_actor_label(): a for a in eas.get_all_level_actors()}
mel = unreal.MaterialEditingLibrary
TU = unreal.MovieSceneTimeUnit.DISPLAY_RATE
LIN = unreal.MovieSceneKeyInterpolation.LINEAR


def noise_material(path, dark, bright, glow, edge, rise, noise_scale, lit=False, rim=0.55, turbulence=True, soft=False):
    """Unlit masked sphere skin: rolling 3D noise drifting upwards, dark->bright colour by noise and
    by facing (fresnel), ragged edge cut by the same noise. Reads as fire or as smoke by colour."""
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    pkg, name = path.rsplit("/", 1)
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, pkg, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT if soft else unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT if lit else unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    X_ = lambda cls, x, y: mel.create_material_expression(m, cls, x, y)
    wp = X_(unreal.MaterialExpressionWorldPosition, -1400, 0)
    tm = X_(unreal.MaterialExpressionTime, -1400, 150)
    up = X_(unreal.MaterialExpressionConstant3Vector, -1400, 250)
    up.set_editor_property("constant", unreal.LinearColor(0.0, 0.0, -rise, 1.0))
    tv = X_(unreal.MaterialExpressionMultiply, -1200, 200)
    mel.connect_material_expressions(tm, "", tv, "A")
    mel.connect_material_expressions(up, "", tv, "B")
    pos = X_(unreal.MaterialExpressionAdd, -1000, 100)
    mel.connect_material_expressions(wp, "", pos, "A")
    mel.connect_material_expressions(tv, "", pos, "B")
    nz = X_(unreal.MaterialExpressionNoise, -800, 100)
    nz.set_editor_property("scale", noise_scale)
    nz.set_editor_property("levels", 5)
    nz.set_editor_property("output_min", 0.0)
    nz.set_editor_property("output_max", 1.0)
    nz.set_editor_property("turbulence", turbulence)
    mel.connect_material_expressions(pos, "", nz, "Position")
    fr = X_(unreal.MaterialExpressionFresnel, -800, 400)
    fr.set_editor_property("exponent", 0.7)   # wide falloff: the noise eats the outline
    inv = X_(unreal.MaterialExpressionOneMinus, -600, 400)
    mel.connect_material_expressions(fr, "", inv, "")
    heat = X_(unreal.MaterialExpressionMultiply, -450, 250)
    mel.connect_material_expressions(nz, "", heat, "A")
    mel.connect_material_expressions(inv, "", heat, "B")
    cd = X_(unreal.MaterialExpressionConstant3Vector, -450, -150)
    cd.set_editor_property("constant", unreal.LinearColor(*dark, 1.0))
    cb = X_(unreal.MaterialExpressionConstant3Vector, -450, -50)
    cb.set_editor_property("constant", unreal.LinearColor(*bright, 1.0))
    lp = X_(unreal.MaterialExpressionLinearInterpolate, -250, 0)
    mel.connect_material_expressions(cd, "", lp, "A")
    mel.connect_material_expressions(cb, "", lp, "B")
    mel.connect_material_expressions(heat, "", lp, "Alpha")
    g = X_(unreal.MaterialExpressionMultiply, -100, 0)
    g.set_editor_property("const_b", glow)
    mel.connect_material_expressions(lp, "", g, "A")
    mel.connect_material_property(g, "", unreal.MaterialProperty.MP_BASE_COLOR if lit else unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if lit:
        r = X_(unreal.MaterialExpressionConstant, -100, 150)
        r.set_editor_property("r", 1.0)
        mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    # Mask: noise plus a bias towards the middle of the sphere, so the rim breaks up.
    rw = X_(unreal.MaterialExpressionMultiply, -450, 450)
    rw.set_editor_property("const_b", rim)
    mel.connect_material_expressions(inv, "", rw, "A")
    mk = X_(unreal.MaterialExpressionAdd, -250, 400)
    mel.connect_material_expressions(nz, "", mk, "A")
    mel.connect_material_expressions(rw, "", mk, "B")
    if soft:
        # Soft cloud: opacity rises from 0 at the cut level to full well inside it.
        sb = X_(unreal.MaterialExpressionSubtract, -100, 400)
        sb.set_editor_property("const_b", edge)
        mel.connect_material_expressions(mk, "", sb, "A")
        sc = X_(unreal.MaterialExpressionMultiply, 50, 400)
        sc.set_editor_property("const_b", 2.0)
        mel.connect_material_expressions(sb, "", sc, "A")
        sat = X_(unreal.MaterialExpressionSaturate, 200, 400)
        mel.connect_material_expressions(sc, "", sat, "")
        op = X_(unreal.MaterialExpressionMultiply, 350, 400)
        op.set_editor_property("const_b", 0.7)   # never fully solid: the fire glows through
        mel.connect_material_expressions(sat, "", op, "A")
        mel.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    else:
        mel.connect_material_property(mk, "", unreal.MaterialProperty.MP_OPACITY_MASK)
        m.set_editor_property("opacity_mask_clip_value", edge)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m


def flipbook_smoke(path, tint, opacity=0.9, frames=40, rate=0.22):
    """The gun's smoke puff (T_SmokeUV: 8x8 flipbook, shape in alpha, shading in RGB) on a flat card.
    Plays the dense first `frames` frames back and forth (no pop at the loop), each card offset in
    time by its position so they don't billow in step. Lit translucent so the sun shades it."""
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    pkg, name = path.rsplit("/", 1)
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, pkg, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    m.set_editor_property("two_sided", True)
    E = lambda cls, x, y: mel.create_material_expression(m, cls, x, y)
    C = mel.connect_material_expressions
    def mul(a, b, x, y, ai="", bi=""):
        e = E(unreal.MaterialExpressionMultiply, x, y)
        if isinstance(b, float): e.set_editor_property("const_b", b); C(a, ai, e, "A")
        else: C(a, ai, e, "A"); C(b, bi, e, "B")
        return e
    def add(a, b, x, y, ai="", bi=""):
        e = E(unreal.MaterialExpressionAdd, x, y)
        if isinstance(b, float): e.set_editor_property("const_b", b); C(a, ai, e, "A")
        else: C(a, ai, e, "A"); C(b, bi, e, "B")
        return e
    def one(cls, a, x, y):
        e = E(cls, x, y); C(a, "", e, ""); return e
    tm = E(unreal.MaterialExpressionTime, -1800, 0)
    op = E(unreal.MaterialExpressionObjectPositionWS, -1800, 120)
    ox = E(unreal.MaterialExpressionComponentMask, -1650, 120); [ox.set_editor_property(k, k == "r") for k in "rgba"]; C(op, "", ox, "")
    oy = E(unreal.MaterialExpressionComponentMask, -1650, 220); [oy.set_editor_property(k, k == "g") for k in "rgba"]; C(op, "", oy, "")
    ph = add(mul(ox, 0.0017, -1500, 120), mul(oy, 0.0029, -1500, 220), -1350, 160)
    t = one(unreal.MaterialExpressionFrac, add(mul(tm, rate, -1500, 0), ph, -1200, 60), -1050, 60)
    tri = one(unreal.MaterialExpressionAbs, add(mul(t, 2.0, -900, 60), -1.0, -750, 60), -600, 60)
    fr = one(unreal.MaterialExpressionFloor, mul(tri, frames - 0.01, -450, 60), -300, 60)
    row = one(unreal.MaterialExpressionFloor, mul(fr, 0.125, -150, 140), 0, 140)
    col = E(unreal.MaterialExpressionSubtract, 150, 60); C(fr, "", col, "A"); C(mul(row, 8.0, 150, 160), "", col, "B")
    cr = E(unreal.MaterialExpressionAppendVector, 300, 100); C(col, "", cr, "A"); C(row, "", cr, "B")
    uv = E(unreal.MaterialExpressionTextureCoordinate, 150, -80)
    uvs = mul(add(uv, cr, 450, 0), 0.125, 600, 0)
    tx = E(unreal.MaterialExpressionTextureSample, 750, 0)
    # Own copy of the gun's flipbook that never streams: the cards sit tiny underground until the crash,
    # so a streamed texture is still at a blurry low mip when they appear (alpha smeared -> solid squares).
    TEX = "/Game/LastSignal/Materials/T_CrashSmokeUV"
    if not unreal.EditorAssetLibrary.does_asset_exist(TEX):
        unreal.EditorAssetLibrary.duplicate_asset("/Game/AdvancedCompanionDroneSystem/Particles/Textures/T_SmokeUV", TEX)
    tex = unreal.load_asset(TEX)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    tx.set_editor_property("texture", tex)
    C(uvs, "", tx, "UVs")
    tc = E(unreal.MaterialExpressionConstant3Vector, 750, 250); tc.set_editor_property("constant", unreal.LinearColor(*tint, 1.0))
    mel.connect_material_property(mul(tx, tc, 1000, 0, "RGB"), "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(mul(tx, opacity, 1000, 150, "A"), "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m


def sphere_actor(label, mat, mesh="/Engine/BasicShapes/Sphere"):
    a = actors.get(label)
    if not a:
        a = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(X, Y, 1700))
        a.set_actor_label(label)
        actors[label] = a
    smc = a.static_mesh_component
    smc.set_mobility(unreal.ComponentMobility.MOVABLE)
    smc.set_static_mesh(unreal.load_asset(mesh))
    smc.set_material(0, mat)
    smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    smc.set_editor_property("cast_shadow", False)
    # Left rendering (parked tiny, deep underground) rather than hidden, so their shaders and PSOs are
    # prepared during the loading screen; hidden ones first drew as a plain grey sphere.
    a.set_actor_location(unreal.Vector(X, Y, -20000), False, False)
    a.set_actor_scale3d(unreal.Vector(0.05, 0.05, 0.05))
    a.set_actor_hidden_in_game(False)
    return a


# Fire: spheres wearing the shooter template's animated explosion material (copied into the project).
# The level runs physical sunlight (exposure ~EV 14), so fire glow needs emissive in the tens of thousands.
FIRE = noise_material("/Game/LastSignal/Cinematics/M_CrashFire", (0.5, 0.02, 0.0), (1.0, 0.42, 0.04), 14000.0, 0.5, 350.0, 0.003, rim=0.6)
SMOKE = noise_material("/Game/LastSignal/Cinematics/M_CrashSmoke", (0.05, 0.048, 0.045), (0.1, 0.097, 0.094), 1.0, 0.45, 200.0, 0.0018,
                       lit=True, rim=0.6, turbulence=True, soft=True)
sphere_actor("Crash_Fireball", FIRE)
fire2 = sphere_actor("Crash_Fireball2", FIRE)
fire3 = sphere_actor("Crash_Fireball3", FIRE)
# Smoke: the gun's smoke-puff flipbook on flat cards turned to face the (fixed) camera.
SMOKE_FB = flipbook_smoke("/Game/LastSignal/Cinematics/M_CrashSmokePuff", (0.12, 0.115, 0.11))
CARD = "/Engine/BasicShapes/Plane"
smoke = sphere_actor("Crash_Smoke", SMOKE_FB, CARD)
puffs = [sphere_actor("Crash_Smoke%d" % i, SMOKE_FB, CARD) for i in range(2, 10)]
for path in ("/Game/LastSignal/Cinematics/MI_CrashFire_A", "/Game/LastSignal/Cinematics/MI_CrashFire_B", "/Game/LastSignal/Cinematics/MI_CrashFire_C"):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
# Official_Bridge (the gorge crossing, used by AOORDirector) hangs in the crash shot. The model also
# carries a "water" disc and an "earth" base that showed as a green circle: blank those two slots on
# this actor, and hide the bridge while the cutscene plays (see the sequence below).
def invisible_material(path):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    pkg, name = path.rsplit("/", 1)
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, pkg, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    z = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -300, 200)
    mel.connect_material_property(z, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m


bridge = actors.get("Official_Bridge")
if bridge:
    nothing = invisible_material("/Game/LastSignal/Materials/M_Invisible")
    bsmc = bridge.static_mesh_component
    for slot in ("water", "earth"):
        idx = bsmc.get_material_index(slot)
        if idx >= 0:
            bsmc.set_material(idx, nothing)

# Leftovers of a particle attempt (sprites ignore actor scale, so they were too small to see).
for label in [l for l in actors if l.startswith("Crash_Blast_")]:
    eas.destroy_actor(actors.pop(label))
if unreal.EditorAssetLibrary.does_asset_exist("/Game/LastSignal/FX/NS_CrashExplosion"):
    unreal.EditorAssetLibrary.delete_asset("/Game/LastSignal/FX/NS_CrashExplosion")

# After the crash the jet is gone: the wreck no longer sits on the mountainside in gameplay.
jet_actor = actors["Jet_Fighter"]
jet_actor.set_actor_hidden_in_game(True)
if unreal.Name("OOR_IntroOnly") not in list(jet_actor.tags):
    jet_actor.tags = list(jet_actor.tags) + [unreal.Name("OOR_IntroOnly")]   # AOORDirector hides it after the cutscene
# ...and so is its wreckage: the Part_* jet-piece pickups at the crash site (not radio objectives).
# BP_Pickup shows itself at runtime, so hiding isn't enough: park them 200 m underground with
# collision off. The original spot is kept in a tag "OOR_WreckFrom=x,y,z" to bring them back.
for label, a in actors.items():
    if label.startswith("Part_"):
        tags = [str(t) for t in a.tags]
        if not any(t.startswith("OOR_WreckFrom=") for t in tags):
            p0 = a.get_actor_location()
            a.tags = list(a.tags) + [unreal.Name("OOR_WreckFrom=%d,%d,%d" % (p0.x, p0.y, p0.z))]
            a.set_actor_location(unreal.Vector(p0.x, p0.y, p0.z - 20000), False, False)
        a.set_actor_hidden_in_game(True)
        a.set_actor_enable_collision(False)

seq = unreal.load_asset(SEQ)
seq.set_playback_end(END)
# Re-make every Crash_* binding from its actor each run: an old binding can outlive the actor it was made
# for and resolve to a different one in game (the smoke keys ended up moving the fireball).
for bnd in list(seq.get_bindings()):
    if str(bnd.get_display_name()).startswith("Crash_"):
        bnd.remove()
for t in seq.get_tracks():
    if isinstance(t, unreal.MovieSceneCameraCutTrack):
        for s in t.get_sections():
            s.set_range(0, END)


def binding(name, actor=None):
    for b in seq.get_bindings():
        if str(b.get_display_name()) == name:
            return b
    return seq.add_possessable(actor)


def fresh(b, cls):
    for t in list(b.get_tracks()):
        if isinstance(t, cls):
            b.remove_track(t)
    s = b.add_track(cls).add_section()
    s.set_range(0, END + 1)
    s.set_completion_mode(unreal.MovieSceneCompletionMode.KEEP_STATE)
    return s


def visibility(b, keys):
    c = fresh(b, unreal.MovieSceneVisibilityTrack).get_all_channels()[0]
    for f, v in keys:
        c.add_key(unreal.FrameNumber(f), v, 0.0, TU)


import math
CAM = (11500.0, -11500.0, 7500.0)
# Card facing the camera: plane normal (+Z) pitched over to horizontal, tipped up by the view's elevation,
# then yawed round to the camera.
FACE = (-90.0 + math.degrees(math.atan2(CAM[2] - 3800, math.hypot(CAM[0] - X, CAM[1] - Y))),
        math.degrees(math.atan2(CAM[1] - Y, CAM[0] - X)))
CARD_K = 1.8     # the puff fills ~60% of its flipbook cell: cards are drawn bigger than the old spheres


def blast(b, keys, face=False):
    """keys: [(frame, dx, dy, z, scale_xy, scale_z)] around the crash point."""
    s = fresh(b, unreal.MovieScene3DTransformTrack)
    ch = {"%s.%s" % tuple(str(c.get_name()).split("_")[0].rsplit(".", 1)): c for c in s.get_all_channels()}
    for f, dx, dy, z, sxy, sz in keys:
        # The camera watches from ~20 km (no push-in), so the whole blast is scaled up around its base.
        dx, dy, z, sxy, sz = dx * SIZE, dy * SIZE, 3000 + (z - 3000) * SIZE, sxy * SIZE, sz * SIZE
        fn = unreal.FrameNumber(f)
        rot = (0.0, FACE[0], FACE[1]) if face else (0.0, 0.0, f * 0.6)
        if face:
            sxy = sz = max(sxy, sz) * CARD_K
        for k, v in (("Location.X", X + dx), ("Location.Y", Y + dy), ("Location.Z", z),
                     ("Rotation.X", rot[0]), ("Rotation.Y", rot[1]), ("Rotation.Z", rot[2]),
                     ("Scale.X", sxy), ("Scale.Y", sxy), ("Scale.Z", sz)):
            ch[k].add_key(fn, v, 0.0, TU, LIN)


# Jet: vanishes the moment it hits (two frames in, the fireball already covers it).
visibility(binding("Jet_Fighter"), [(0, True), (CRASH + 2, False)])

# Pilot: stays in shot to the new end instead of vanishing at 10.4 s.
visibility(binding("Pilot"), [(0, False), (135, True), (END, False)])

# All above the forest canopy (~34 m): anything lower is hidden from the camera.
# Main fireball: flash, swell, burn down while it lifts.
b = binding("Crash_Fireball", actors["Crash_Fireball"])
blast(b, [(CRASH, 0, 0, 3000, 0.5, 0.5), (CRASH + 5, 0, 0, 3200, 22, 20), (CRASH + 14, 0, 0, 3500, 32, 28),
          (CRASH + 40, 0, 0, 3900, 24, 22), (CRASH + 70, 0, 0, 4200, 11, 10), (CRASH + 85, 0, 0, 4300, 3, 3)])
visibility(b, [(0, False), (CRASH, True), (CRASH + 85, False)])

# Secondary bursts as the fuel goes up.
b = binding("Crash_Fireball2", fire2)
blast(b, [(CRASH + 8, 600, -450, 3100, 0.5, 0.5), (CRASH + 14, 620, -470, 3300, 18, 16), (CRASH + 26, 650, -500, 3600, 22, 20),
          (CRASH + 52, 680, -520, 3900, 10, 9), (CRASH + 64, 690, -530, 4000, 2, 2)])
visibility(b, [(0, False), (CRASH + 8, True), (CRASH + 64, False)])
b = binding("Crash_Fireball3", fire3)
blast(b, [(CRASH + 20, -500, 400, 3200, 0.5, 0.5), (CRASH + 27, -520, 420, 3450, 16, 15), (CRASH + 40, -540, 440, 3800, 20, 18),
          (CRASH + 70, -560, 460, 4100, 9, 8), (CRASH + 82, -570, 470, 4200, 2, 2)])
visibility(b, [(0, False), (CRASH + 20, True), (CRASH + 82, False)])

# Smoke: a column of overlapping puffs climbing out of the fire, each billowing and drifting.
b = binding("Crash_Smoke", smoke)
blast(b, [(CRASH + 10, 0, 0, 3600, 10, 9), (CRASH + 30, -100, 50, 4300, 24, 20), (CRASH + 60, -250, 120, 5100, 32, 26),
          (END, -450, 220, 5900, 40, 30)], face=True)
visibility(b, [(0, False), (CRASH + 10, True), (END, True)])
PUFFS = [(CRASH + 16, (500, -300), 3500, 4600, 8, 22), (CRASH + 24, (-450, 350), 3600, 4900, 9, 24),
         (CRASH + 34, (200, 400), 3800, 5600, 7, 26), (CRASH + 46, (-300, -350), 3700, 5300, 8, 22),
         (CRASH + 12, (250, 150), 3400, 4400, 6, 18), (CRASH + 28, (-200, -150), 3500, 5000, 7, 20),
         (CRASH + 40, (400, 100), 3600, 5400, 6, 22), (CRASH + 55, (-100, 300), 3600, 5000, 6, 18)]
for a, (f, (dx, dy), z0, z1, s0, s1) in zip(puffs, PUFFS):
    b = binding(a.get_actor_label(), a)
    blast(b, [(f, dx, dy, z0, s0, s0 * 0.9), (f + 30, dx * 1.4, dy * 1.4, (z0 + z1) / 2, s1 * 0.7, s1 * 0.6),
              (END, dx * 2.0 - 300, dy * 2.0 + 150, z1, s1, s1 * 0.8)], face=True)
    visibility(b, [(0, False), (f, True), (END, True)])

for bnd in list(seq.get_bindings()):
    if str(bnd.get_display_name()).startswith("Crash_Blast_"):
        bnd.remove()

if bridge:
    b = binding("Official_Bridge", bridge)
    s_ = fresh(b, unreal.MovieSceneVisibilityTrack)
    s_.set_completion_mode(unreal.MovieSceneCompletionMode.RESTORE_STATE)   # back for gameplay
    s_.get_all_channels()[0].add_key(unreal.FrameNumber(0), False, 0.0, TU)

# The old start (-6800,-7600) was wedged between trees and rocks. Start in the open, flat clearing on
# the slope south of the crash (nothing blocking within 6 m, open sky), facing the gorge bridge.
for a in eas.get_all_level_actors():
    if isinstance(a, unreal.PlayerStart):
        a.set_actor_location_and_rotation(unreal.Vector(-7300, -10600, 2084 + 100), unreal.Rotator(0, 0, 30), False, False)

# Camera: no zoom. It stays at the opening spot and only pans round to watch the crash
# (yaw 168.7 looks straight at the crash point). The blast bursts up through the tall forest canopy.
b = binding("ArrivalCam")
s = fresh(b, unreal.MovieScene3DTransformTrack)
ch = {"%s.%s" % tuple(str(c.get_name()).split("_")[0].rsplit(".", 1)): c for c in s.get_all_channels()}
AUTO = unreal.MovieSceneKeyInterpolation.AUTO
for f, loc, pitch, yaw in [(0, (11500, -11500, 7500), -17.9, 127.6), (135, (11500, -11500, 7500), -19.3, 137.5),
                           (200, (11500, -11500, 7500), -19.3, 143.0), (CRASH - 5, (11500, -11500, 7500), -11.0, 168.7),
                           (END, (11500, -11500, 7500), -10.0, 168.7)]:
    fn = unreal.FrameNumber(f)
    for k, v in zip(("Location.X", "Location.Y", "Location.Z", "Rotation.X", "Rotation.Y", "Rotation.Z", "Scale.X", "Scale.Y", "Scale.Z"),
                    loc + (0.0, pitch, yaw, 1.0, 1.0, 1.0)):
        ch[k].add_key(fn, float(v), 0.0, TU, AUTO)

# Blast sound
for t in list(seq.get_tracks()):
    if isinstance(t, unreal.MovieSceneAudioTrack):
        seq.remove_track(t)
snd = unreal.load_asset("/Game/AdvancedCompanionDroneSystem/Sounds/Cues/SC_SmallExplosion")
if snd:
    s = seq.add_track(unreal.MovieSceneAudioTrack).add_section()
    s.set_sound(snd)
    s.set_range(CRASH, CRASH + 90)

# Base rate 1; AOORDirector plays the flight in at IntroFlightRate (2.4x) and the crash at 1x.
PLAY_RATE = 1.0
for a in eas.get_all_level_actors():
    if isinstance(a, unreal.LevelSequenceActor) and a.get_sequence() == seq:
        ps = a.get_editor_property("playback_settings")
        ps.set_editor_property("play_rate", PLAY_RATE)
        ps.set_editor_property("auto_play", False)   # AOORDirector starts it after New Game and loading
        a.set_editor_property("playback_settings", ps)
        unreal.log("CX play rate %.2f on %s" % (PLAY_RATE, a.get_actor_label()))

unreal.EditorAssetLibrary.save_loaded_asset(seq)
les.save_current_level()
unreal.log("CX done")
