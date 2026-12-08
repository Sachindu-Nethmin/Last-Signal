# Runs inside the Unreal editor (Python). Imports the M84 pistol, UI fonts and
# builds the materials the C++ gameplay code looks up by path.
import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = PROJ + "_SourceAssets/"
at = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
out = []


def imp(files, dest, options=None):
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.filename = f
        t.destination_path = dest
        t.automated = True
        t.save = True
        t.replace_existing = True
        if options:
            t.options = options
        tasks.append(t)
    at.import_asset_tasks(tasks)
    return [p for t in tasks for p in t.imported_object_paths]


# ---- M84 pistol (static mesh + textures)
if not eal.does_asset_exist("/Game/LastSignal/Weapons/M84/sk_m84.sk_m84"):
    o = unreal.FbxImportUI()
    o.import_mesh = True
    o.import_as_skeletal = False
    o.import_materials = False
    o.import_textures = False
    o.import_animations = False
    o.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    o.static_mesh_import_data.combine_meshes = True
    o.static_mesh_import_data.generate_lightmap_u_vs = False
    out += imp([SRC + "M84/sk_m84.fbx"], "/Game/LastSignal/Weapons/M84", o)
    out += imp([SRC + "M84/T_M84_%s.jpg" % n for n in ("BaseColor", "Metallic", "Normal", "Roughness")], "/Game/LastSignal/Weapons/M84")

for n in ("Metallic", "Roughness"):
    tex = eal.load_asset("/Game/LastSignal/Weapons/M84/T_M84_" + n)
    if tex:
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
nt = eal.load_asset("/Game/LastSignal/Weapons/M84/T_M84_Normal")
if nt:
    nt.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    nt.set_editor_property("srgb", False)


def new_mat(path):
    folder, name = path.rsplit("/", 1)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return at.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())


def tex_node(m, tex_path, prop, x, y, sampler=None):
    n = mel.create_material_expression(m, unreal.MaterialExpressionTextureSample, x, y)
    n.set_editor_property("texture", eal.load_asset(tex_path))
    if sampler is not None:
        n.set_editor_property("sampler_type", sampler)
    mel.connect_material_property(n, "RGB" if prop in (unreal.MaterialProperty.MP_BASE_COLOR, unreal.MaterialProperty.MP_NORMAL) else "R", prop)
    return n


m = new_mat("/Game/LastSignal/Weapons/M84/M_M84")
tex_node(m, "/Game/LastSignal/Weapons/M84/T_M84_BaseColor", unreal.MaterialProperty.MP_BASE_COLOR, -500, -200)
tex_node(m, "/Game/LastSignal/Weapons/M84/T_M84_Metallic", unreal.MaterialProperty.MP_METALLIC, -500, 50, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
tex_node(m, "/Game/LastSignal/Weapons/M84/T_M84_Roughness", unreal.MaterialProperty.MP_ROUGHNESS, -500, 300, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
tex_node(m, "/Game/LastSignal/Weapons/M84/T_M84_Normal", unreal.MaterialProperty.MP_NORMAL, -500, 550, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
mel.recompile_material(m)
sm = eal.load_asset("/Game/LastSignal/Weapons/M84/sk_m84")
if sm:
    for i in range(len(sm.static_materials)):
        sm.set_material(i, m)
    b = sm.get_bounding_box()
    out.append("M84 bounds %s %s" % (b.min, b.max))
    eal.save_loaded_asset(sm)


def const3(m, rgb, x, y):
    c = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, x, y)
    c.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
    return c


def scalar(m, v, x, y):
    c = mel.create_material_expression(m, unreal.MaterialExpressionConstant, x, y)
    c.set_editor_property("r", v)
    return c


# ---- Robot body: worn gunmetal with grime from a world-space noise
m = new_mat("/Game/LastSignal/Robots/M_RobotBody")
noise = mel.create_material_expression(m, unreal.MaterialExpressionNoise, -900, 0)
for k, v in (("scale", 0.08), ("levels", 4)):
    try:
        noise.set_editor_property(k, v)
    except Exception as e:
        out.append("noise %s: %s" % (k, e))
dark = const3(m, (0.035, 0.038, 0.04), -600, -200)
light = const3(m, (0.16, 0.15, 0.13), -600, -100)
lerp = mel.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, -300, -150)
mel.connect_material_expressions(dark, "", lerp, "A")
mel.connect_material_expressions(light, "", lerp, "B")
mel.connect_material_expressions(noise, "", lerp, "Alpha")
mel.connect_material_property(lerp, "", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(scalar(m, 0.85, -300, 50), "", unreal.MaterialProperty.MP_METALLIC)
rl = mel.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, -300, 150)
mel.connect_material_expressions(scalar(m, 0.32, -600, 120), "", rl, "A")
mel.connect_material_expressions(scalar(m, 0.75, -600, 200), "", rl, "B")
mel.connect_material_expressions(noise, "", rl, "Alpha")
mel.connect_material_property(rl, "", unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(m)


def emissive_mat(path, default, translucent=False):
    m = new_mat(path)
    if translucent:
        m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    p = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, 0)
    p.set_editor_property("parameter_name", "Color")
    p.set_editor_property("default_value", unreal.LinearColor(*default))
    mel.connect_material_property(p, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)


emissive_mat("/Game/LastSignal/Robots/M_RobotVisor", (5, 30, 40, 1))
emissive_mat("/Game/LastSignal/FX/M_Tracer", (30, 20, 8, 1), translucent=True)


def plain(path, rgb, rough, metal=0.0, emis=None):
    m = new_mat(path)
    mel.connect_material_property(const3(m, rgb, -400, -100), "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(scalar(m, rough, -400, 50), "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(scalar(m, metal, -400, 150), "", unreal.MaterialProperty.MP_METALLIC)
    if emis:
        mel.connect_material_property(const3(m, emis, -400, 250), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)


plain("/Game/LastSignal/Pickups/M_AmmoBox", (0.07, 0.08, 0.04), 0.6, 0.2)
plain("/Game/LastSignal/Pickups/M_MedKit", (0.6, 0.6, 0.58), 0.5, 0.0, (0.25, 0.02, 0.02))

eal.save_directory("/Game/LastSignal")
for a in ("/Game/LastSignal/Robots", "/Game/LastSignal/Audio"):
    out.append("%s: %s" % (a, eal.list_assets(a, False, False)))
unreal.log("OOR " + "\nOOR ".join(str(x) for x in out))
