"""Runs inside the Unreal editor (headless): one material per effect shader file (docs/unreal/modules/Fx.md, 5.3).

    remote.sh fx [--only=<Kit>/<Pool>] [--force]

For every `Source/CyberlaneFx/Shaders/<Kit>/<Pool>.ush` (remote.sh copies them to the project's `Shaders/CyberlaneFx/`,
which the engine serves as `/Project/CyberlaneFx/`) it builds `/Game/Fx/M_<Kit><Pool>`: translucent, unlit,
two-sided, for instanced meshes, premultiplied (the function returns rgb times alpha, and alpha). The material is
nothing but glue: it fills the pixel record from the instance's data and calls `Fx<Kit><Pool>(P)`.

The glue's contract with the runtime (Fx.md 5.2 and 5.4; `Runtime/MeshPools.cpp` writes the instance floats,
`Runtime/FigureWindows.cpp` the collection):
  per-instance custom floats   0 T, 1 P1, 2 Intensity, 3 Mode (a ground-fade pool: its fade), 4-7 Extra,
                               8-10 Team, 11-13 Accent, 14-16 Size in metres
  material parameters          T, P1, Intensity, Mode (scalars), Extra, Team, Accent, Size (vectors): what the
                               record gets where the mesh is not instanced (a socket trail's strip, a ghost)
  /Game/Fx/MPC_FxFigures       scalars Count and Aspect; vectors Seg0..Seg11 (foot x, y, head x, y in clip space
                               -1..1, y up) and Ring0..Ring11 (foot x, y, half width, half height); scalar Time,
                               the effect clock mod 600 s (`Runtime/MeshPools.cpp` writes it every frame: a shader's
                               `P.Time` stands still when the match's clock does)
  /Game/Fx/T_FxNoiseFlow       the shared flow noise (art/vfx/gen/sudo/fx_noise_flow.webp, sent as PNG)
A shader file says what its material needs beyond that in a line of its head comment, `// material: <words>`:
  soft      the picture fades out over the last 20 cm before it meets the scene (a billboard that would otherwise
            be cut by the road in a hard line); not for what lies on the road
  front     front faces only
  skinned   the material is put on a skinned mesh (a copied body)
A material is rebuilt when its shader file, the record's file or this script is newer than the asset, or with --force. One line
"CYBERLANE_FX {json}" per file says what happened; a shader that does not compile is reported by the engine's
own error lines, which remote.sh prints.
"""
import glob
import json
import os
import sys

import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

args = sys.argv[1:]
force = "--force" in args
only = [a.split("=", 1)[1] for a in args if a.startswith("--only=")]
shaders = os.path.join(unreal.Paths.project_dir(), "Shaders", "CyberlaneFx")
MAX_FIGURES = 12
# Shader files that are put on a skinned mesh without saying so themselves (written before the `material:` line existed).
SKINNED = ("Lux/Afterimage",)
SOFT_CENTIMETRES = 20.0
SCALARS = (("Count", 0.0), ("Aspect", 16.0 / 9.0), ("Time", 0.0))


def collection():
    """MPC_FxFigures: where figures stand on the screen (the runtime sets it every frame)."""
    path = "/Game/Fx/MPC_FxFigures"
    if eal.does_asset_exist(path):
        mpc = eal.load_asset(path)
        have = [str(p.get_editor_property("parameter_name")) for p in mpc.get_editor_property("scalar_parameters")]
        if all(name in have for name, _ in SCALARS):
            return mpc
        # A collection of an earlier contract gets the scalars it lacks, in place (its other parameters keep their
        # ids); every material is then built again, see `fresh`.
        scalars = list(mpc.get_editor_property("scalar_parameters"))
        for name, value in SCALARS:
            if name not in have:
                p = unreal.CollectionScalarParameter()
                p.set_editor_property("parameter_name", name)
                p.set_editor_property("default_value", value)
                scalars.append(p)
        mpc.set_editor_property("scalar_parameters", scalars)
        eal.save_loaded_asset(mpc)
        return mpc
    mpc = tools.create_asset("MPC_FxFigures", "/Game/Fx", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    scalars, vectors = [], []
    for name, value in SCALARS:
        p = unreal.CollectionScalarParameter()
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", value)
        scalars.append(p)
    for kind in ("Seg", "Ring"):
        for i in range(MAX_FIGURES):
            p = unreal.CollectionVectorParameter()
            p.set_editor_property("parameter_name", "%s%d" % (kind, i))
            p.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 1))
            vectors.append(p)
    mpc.set_editor_property("scalar_parameters", scalars)
    mpc.set_editor_property("vector_parameters", vectors)
    eal.save_loaded_asset(mpc)
    return mpc


def noise():
    path = "/Game/Fx/T_FxNoiseFlow"
    if eal.does_asset_exist(path):
        return eal.load_asset(path)
    source = os.path.join(shaders, "T_FxNoiseFlow.png")
    if not os.path.exists(source):
        unreal.log_warning("CYBERLANE_FX noise picture missing (%s): the engine's default texture stands in" % source)
        return unreal.load_asset("/Engine/EngineResources/DefaultTexture")
    task = unreal.AssetImportTask()
    task.filename = source
    task.destination_path = "/Game/Fx"
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    texture = eal.load_asset(path)
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    eal.save_loaded_asset(texture)
    return texture


# The body of the material's one Custom node. FxPixel.ush declares the record; the pool's file its function.
GLUE = """
CyberlaneNoiseTexture = NoiseTex;
CyberlaneNoiseSampler = NoiseTexSampler;
FCyberlaneFxPixel P;
P.UV = UV;
P.Local = Local;
P.World = World;
P.T = T;
P.Team = Team;
P.Accent = Accent;
P.Intensity = Intensity;
P.Mode = Mode;
P.P1 = P1;
P.Extra = float4(Extra3, Extra4);
P.Size = Size;
P.Time = Time;
// Where this pixel is on the screen against the figures' capsules and rings (figureWindow.ts).
float2 here = float2(ScreenUV.x * 2.0 - 1.0, 1.0 - ScreenUV.y * 2.0);
float body = 1.0, ring = 1.0;
float4 seg[12] = {Seg0, Seg1, Seg2, Seg3, Seg4, Seg5, Seg6, Seg7, Seg8, Seg9, Seg10, Seg11};
float4 rng[12] = {Ring0, Ring1, Ring2, Ring3, Ring4, Ring5, Ring6, Ring7, Ring8, Ring9, Ring10, Ring11};
for (int i = 0; i < 12; i++) {
  if (i >= (int)Count) break;
  float2 a = float2(seg[i].x * Aspect, seg[i].y), b = float2(seg[i].z * Aspect, seg[i].w), p = float2(here.x * Aspect, here.y);
  float2 ab = b - a;
  float len2 = max(dot(ab, ab), 1e-6);
  float t = saturate(dot(p - a, ab) / len2);
  float rad = sqrt(len2) * 0.34;
  body = min(body, smoothstep(rad * 0.8, rad * 1.7, length(p - a - ab * t)));
  ring = min(ring, smoothstep(1.2, 1.55, length((here - rng[i].xy) / max(rng[i].zw, 1e-4))));
}
P.OverBody = 1.0 - body;
P.OverRing = 1.0 - ring;
P.Facing = abs(dot(normalize(Normal), normalize(ToCamera)));
return %s(P);
"""


def wishes(source):
    """The words of the shader file's `// material:` line."""
    words = set()
    with open(source, encoding="utf-8") as f:
        for line in f:
            if not line.startswith("//"):
                break
            if line.startswith("// material:"):
                words.update(line.split(":", 1)[1].replace(",", " ").split())
    unknown = words - {"soft", "front", "skinned"}
    if unknown:
        unreal.log_warning("CYBERLANE_FX %s: unknown material words %s" % (source, sorted(unknown)))
    return words


def build(kit, pool, source):
    wish = wishes(source)
    name = "M_%s%s" % (kit, pool)
    path = "/Game/Fx/" + name
    function = "Fx%s%s" % (kit, pool)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset(name, "/Game/Fx", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", "front" not in wish)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    # A material that is put on a copied body (a ghost's hologram, LUX's afterimage) is skinned.
    if "skinned" in wish or "%s/%s" % (kit, pool) in SKINNED:
        mat.set_editor_property("used_with_skeletal_mesh", True)
    y = [0]

    def node(cls, **props):
        e = mel.create_material_expression(mat, cls, -1200, y[0])
        y[0] += 90
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    # Where the mesh is not instanced (a socket trail's strip, a ghost's copied body: Fx.md 5.2, "sets the same values
    # as material parameters of its own"), the per-instance node answers with its default: a parameter of the same
    # name as the record's field (T, P1, Intensity, Mode, Extra, Team, Accent, Size).
    params = {}

    def param(name, vector):
        if name not in params:
            if vector:
                params[name] = node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(0.0, 0.0, 0.0, 0.0))
            else:
                params[name] = node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=0.0)
        return params[name]

    def data(index, name, output=""):
        e = node(unreal.MaterialExpressionPerInstanceCustomData, data_index=index, const_default_value=0.0)
        assert mel.connect_material_expressions(param(name, bool(output)), output, e, "DefaultValue"), name
        return e

    def data3(index, name):
        e = node(unreal.MaterialExpressionPerInstanceCustomData3Vector, data_index=index)
        assert mel.connect_material_expressions(param(name, True), "", e, "DefaultValue"), name
        return e

    def mpc_param(param):
        return node(unreal.MaterialExpressionCollectionParameter, collection=figures, parameter_name=param)

    world = node(unreal.MaterialExpressionWorldPosition)
    # The shape's own coordinates: the world position taken back into the instance's space, in the unit shape's units.
    local = node(unreal.MaterialExpressionTransformPosition)
    source = unreal.MaterialPositionTransformSource
    local.set_editor_property("transform_source_type", source.TRANSFORMPOSSOURCE_WORLD)
    local.set_editor_property("transform_type", getattr(source, "TRANSFORMPOSSOURCE_INSTANCE", source.TRANSFORMPOSSOURCE_LOCAL))
    assert mel.connect_material_expressions(world, "", local, "")
    sources = [
        ("UV", node(unreal.MaterialExpressionTextureCoordinate)), ("Local", local),
        ("World", world), ("Normal", node(unreal.MaterialExpressionPixelNormalWS)), ("ToCamera", node(unreal.MaterialExpressionCameraVectorWS)),
        ("Time", mpc_param("Time")), ("ScreenUV", node(unreal.MaterialExpressionScreenPosition)),
        ("T", data(0, "T")), ("P1", data(1, "P1")), ("Intensity", data(2, "Intensity")), ("Mode", data(3, "Mode")),
        ("Extra3", data3(4, "Extra")), ("Extra4", data(7, "Extra", "A")),
        ("Team", data3(8, "Team")), ("Accent", data3(11, "Accent")), ("Size", data3(14, "Size")),
        ("NoiseTex", node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Noise", texture=flow,
                          sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)),
        ("Count", mpc_param("Count")), ("Aspect", mpc_param("Aspect")),
    ]
    sources += [("Seg%d" % i, mpc_param("Seg%d" % i)) for i in range(MAX_FIGURES)]
    sources += [("Ring%d" % i, mpc_param("Ring%d" % i)) for i in range(MAX_FIGURES)]
    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -500, 0)
    custom.set_editor_property("code", GLUE % function)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    custom.set_editor_property("include_file_paths", ["/Project/CyberlaneFx/FxPixel.ush", "/Project/CyberlaneFx/%s/%s.ush" % (kit, pool)])
    inputs = []
    for n, _ in sources:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        inputs.append(i)
    custom.set_editor_property("inputs", inputs)
    for n, source_node in sources:
        assert mel.connect_material_expressions(source_node, "", custom, n), n
    rgb = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -200, 0)
    alpha = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -200, 150)
    for k, v in (("r", True), ("g", True), ("b", True), ("a", False)):
        rgb.set_editor_property(k, v)
    for k, v in (("r", False), ("g", False), ("b", False), ("a", True)):
        alpha.set_editor_property(k, v)
    assert mel.connect_material_expressions(custom, "", rgb, "")
    assert mel.connect_material_expressions(custom, "", alpha, "")
    if "soft" in wish:
        # Premultiplied: colour and alpha fade together.
        fade = mel.create_material_expression(mat, unreal.MaterialExpressionDepthFade, -200, 300)
        fade.set_editor_property("fade_distance_default", SOFT_CENTIMETRES)
        fade.set_editor_property("opacity_default", 1.0)
        soft_rgb = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -50, 0)
        soft_alpha = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -50, 150)
        for product, part in ((soft_rgb, rgb), (soft_alpha, alpha)):
            assert mel.connect_material_expressions(part, "", product, "A")
            assert mel.connect_material_expressions(fade, "", product, "B")
        rgb, alpha = soft_rgb, soft_alpha
    mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return path


figures = collection()
collection_disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + "Fx/MPC_FxFigures.uasset"
collection_made = os.path.getmtime(collection_disk) if os.path.exists(collection_disk) else 0.0
flow = noise()
done = 0
for source in sorted(glob.glob(os.path.join(shaders, "*", "*.ush"))):
    kit, pool = os.path.basename(os.path.dirname(source)), os.path.splitext(os.path.basename(source))[0]
    if only and "%s/%s" % (kit, pool) not in only:
        continue
    path = "/Game/Fx/M_%s%s" % (kit, pool)
    disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + "Fx/M_%s%s.uasset" % (kit, pool)
    newest = max(os.path.getmtime(source), os.path.getmtime(os.path.join(shaders, "FxPixel.ush")), os.path.getmtime(os.path.join(unreal.Paths.project_dir(), "Build", "make_fx_materials.py")), collection_made)
    fresh = os.path.exists(disk) and os.path.getmtime(disk) >= newest
    if fresh and not force:
        unreal.log("CYBERLANE_FX " + json.dumps({"shader": "%s/%s" % (kit, pool), "material": path, "built": False}))
        continue
    build(kit, pool, source)
    done += 1
    unreal.log("CYBERLANE_FX " + json.dumps({"shader": "%s/%s" % (kit, pool), "material": path, "built": True, "function": "Fx%s%s" % (kit, pool)}))
unreal.log("CYBERLANE_FX_DONE %d built" % done)
