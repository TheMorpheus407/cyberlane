"""Runs inside the Unreal editor (headless): the rain's and the sparks' materials, built in code.

M_Rain: instanced quads become falling streaks in the vertex stage. M_FxSpark: the effect pool's quads.
The ground is Build/make_ground.py, the figures' rim and ring Build/make_figure_materials.py.
"""
import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
registry = unreal.AssetRegistryHelpers.get_asset_registry()


RAIN_CODE = """
// One streak: where it is now and how the quad lies. All of the rain's motion is here; the CPU sets Center only.
float r1 = frac(R * 7.13 + 0.31), r2 = frac(R * 91.7 + 0.17), r3 = frac(R * 33.3 + 0.73), r4 = frac(R * 57.9 + 0.11);
float3 dir = normalize(float3(0.15, 0.04, -1.0));           // three.js (0.15, -1, 0.04) in Unreal's axes
float speed = 1550.0 * (0.72 + 0.56 * r4);                  // 15.5 m/s x 0.72..1.28
float3 box = float3(4600.0, 3200.0, 1800.0);                // 46 x 32 x 18 m around the focus
float3 p = float3(r1, r2, r3) * box + dir * speed * Time;
float3 centre = Center.xyz + (frac((p - Center.xyz) / box) - 0.5) * box;
// The browser drew streaks of 0.95..1.65 m; at the match camera they read as scratches across the frame. Here a
// streak is 0.30..0.55 m and thins out towards the camera, so that the rain is many fine near and far strokes.
float away = length(Cam - centre);
float len = (30.0 + 25.0 * r1) * lerp(0.6, 1.0, saturate(away / 3000.0));
float wid = (0.7 + 0.5 * r2) * smoothstep(350.0, 1200.0, away) * lerp(1.0, 1.7, saturate(away / 3500.0));
float3 side = normalize(cross(dir, normalize(Cam - centre)));
float3 wp = centre + dir * (Local.y / 100.0) * len + side * (Local.x / 100.0) * wid;
return wp - World;
"""


def rain():
    """M_Rain: instanced quads become falling streaks by world position offset; additive, unlit."""
    path = "/Game/Materials/M_Rain"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset("M_Rain", "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -400, 0)
    custom.set_editor_property("code", RAIN_CODE)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    names = ["R", "Time", "Center", "Cam", "Local", "World"]
    inputs = []
    for n in names:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        inputs.append(i)
    custom.set_editor_property("inputs", inputs)
    sources = {
        "R": mel.create_material_expression(mat, unreal.MaterialExpressionPerInstanceRandom, -900, -200),
        "Time": mel.create_material_expression(mat, unreal.MaterialExpressionTime, -900, -100),
        "Center": mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, 0),
        "Cam": mel.create_material_expression(mat, unreal.MaterialExpressionCameraPositionWS, -900, 200),
        "Local": mel.create_material_expression(mat, unreal.MaterialExpressionPreSkinnedPosition, -900, 300),
        "World": mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -900, 400),
    }
    sources["Center"].set_editor_property("parameter_name", "RainCenter")
    offsets = unreal.WorldPositionIncludedOffsets
    excluded = [getattr(offsets, n) for n in dir(offsets) if "EXCLUDE" in n and "MATERIAL" not in n and "CAMERA" not in n]
    assert len(excluded) == 1, [n for n in dir(offsets) if not n.startswith("_")]
    sources["World"].set_editor_property("world_position_shader_offset", excluded[0])
    for n in names:
        assert mel.connect_material_expressions(sources[n], "", custom, n), n
    mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    colour = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -400, 400)
    colour.set_editor_property("parameter_name", "RainColour")
    colour.set_editor_property("default_value", unreal.LinearColor(0.56 * 0.35, 0.78 * 0.35, 1.0 * 0.35, 1.0))
    # Each streak has its own brightness and fades towards its tail.
    weight = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -400, 600)
    weight.set_editor_property("code", "return (0.25 + 0.75 * frac(R * 13.7 + 0.2)) * saturate(UV.y * 1.4);")
    weight.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    wi = []
    for n in ("R", "UV"):
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        wi.append(i)
    weight.set_editor_property("inputs", wi)
    assert mel.connect_material_expressions(sources["R"], "", weight, "R")
    assert mel.connect_material_expressions(mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -900, 600), "", weight, "UV")
    lit = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 400)
    assert mel.connect_material_expressions(colour, "", lit, "A")
    assert mel.connect_material_expressions(weight, "", lit, "B")
    mel.connect_material_property(lit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log("CYBERLANE_MATERIAL M_Rain")


SPARK_CODE = """
// One spark of the effect runtime (ACyberlaneFxSparks): ballistic flight with drag, a quad that faces the camera
// and lies along the velocity. Returns the world position offset; Fade (alpha by age and kind) goes out through A.
float age = Time - Birth;
float t = saturate(age / max(Life, 0.001));
float k = Drag > 0.001 ? (1.0 - exp(-Drag * age)) / Drag : age;          // integral of exp(-drag * age)
float3 centre = Origin + Vel * k + float3(0.0, 0.0, -0.5 * Gravity * age * age);
float3 v = Vel * exp(-Drag * age) + float3(0.0, 0.0, -Gravity * age);
float3 toCam = normalize(Cam - centre);
float3 along = length(v) > 1.0 ? normalize(v) : float3(0.0, 0.0, 1.0);
float3 side = normalize(cross(along, toCam));
float size = Size;
float len = Size;
if (Kind < 0.5) { len = Size * Stretch; size = Size * (1.0 - 0.45 * t); }                    // streak
else if (Kind < 1.5) { along = normalize(cross(toCam, float3(0.0, 0.0, 1.0)) + float3(0.0, 0.0, 1.0)); side = normalize(cross(along, toCam)); size = len = Size * (1.0 - 0.45 * t); }  // diamond: a square on its corner
else if (Kind < 2.5) { along = float3(0.0, 0.0, 1.0); side = normalize(cross(along, toCam)); size = len = Size * (0.45 + 0.95 * sin(min(1.0, 2.2 * t) * 1.5708)) * (1.0 - 0.35 * t); }   // star flare
else { along = float3(0.0, 0.0, 1.0); side = normalize(cross(along, toCam)); size = len = Size * (0.6 + 0.4 * sin(3.14159 * t)); }                                                  // ember
float alive = step(0.0, age) * step(age, Life);
float3 wp = centre + (along * (Local.y / 50.0) * len + side * (Local.x / 50.0) * size) * alive;
return wp - World;
"""

SPARK_COLOUR = """
// The pixel of a spark: a soft streak with a white core, a diamond, a four-point flare or a round ember.
float age = Time - Birth;
float t = saturate(age / max(Life, 0.001));
float2 p = UV * 2.0 - 1.0;
float shape;
if (Kind < 0.5) shape = saturate(1.0 - abs(p.x)) * saturate(1.0 - p.y * p.y);                 // streak, tapered at both ends
else if (Kind < 1.5) shape = step(abs(p.x) + abs(p.y), 0.95) * (0.55 + 0.45 * step(0.6, abs(p.x) + abs(p.y)));
else if (Kind < 2.5) shape = saturate(0.08 / (abs(p.x) + 0.02) - 0.08) * saturate(1.0 - abs(p.y)) + saturate(0.08 / (abs(p.y) + 0.02) - 0.08) * saturate(1.0 - abs(p.x));
else shape = exp(-5.0 * dot(p, p));
float fade = Kind > 2.5 ? sin(3.14159 * t) : 1.0 - smoothstep(0.42, 1.0, t);
float core = Kind < 0.5 ? saturate(1.0 - abs(p.x) * 3.0) * 0.7 : 0.0;
float alive = step(0.0, age) * step(age, Life);
return (Colour + core) * shape * fade * alive;
"""


def fx_spark():
    """M_FxSpark: the spark pool's quads; motion in the vertex stage, look in the pixel stage, additive."""
    path = "/Game/Materials/M_FxSpark"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset("M_FxSpark", "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    def expression(cls, y, **props):
        e = mel.create_material_expression(mat, cls, -1200, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def data(index, y):
        return expression(unreal.MaterialExpressionPerInstanceCustomData, y, data_index=index, const_default_value=0.0)

    def data3(index, y):
        return expression(unreal.MaterialExpressionPerInstanceCustomData3Vector, y, data_index=index)

    offsets = unreal.WorldPositionIncludedOffsets
    excluded = [getattr(offsets, n) for n in dir(offsets) if "EXCLUDE" in n and "MATERIAL" not in n and "CAMERA" not in n][0]
    sources = {
        "Time": expression(unreal.MaterialExpressionTime, 0),
        "Origin": expression(unreal.MaterialExpressionObjectPositionWS, 100),
        "Vel": data3(0, 200), "Birth": data(3, 300), "Life": data(4, 400), "Size": data(5, 500),
        "Gravity": data(6, 600), "Drag": data(7, 700), "Stretch": data(8, 800), "Colour": data3(9, 900), "Kind": data(12, 1000),
        "Cam": expression(unreal.MaterialExpressionCameraPositionWS, 1100),
        "Local": expression(unreal.MaterialExpressionPreSkinnedPosition, 1200),
        "World": expression(unreal.MaterialExpressionWorldPosition, 1300, world_position_shader_offset=excluded),
        "UV": expression(unreal.MaterialExpressionTextureCoordinate, 1400),
    }

    def custom(code, names, x, out):
        c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, 0)
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", out)
        inputs = []
        for n in names:
            i = unreal.CustomInput()
            i.set_editor_property("input_name", n)
            inputs.append(i)
        c.set_editor_property("inputs", inputs)
        for n in names:
            assert mel.connect_material_expressions(sources[n], "", c, n), n
        return c

    move = custom(SPARK_CODE, ["Time", "Origin", "Vel", "Birth", "Life", "Size", "Gravity", "Drag", "Stretch", "Kind", "Cam", "Local", "World"], -500, unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    look = custom(SPARK_COLOUR, ["Time", "Birth", "Life", "Colour", "Kind", "UV"], -500, unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    mel.connect_material_property(move, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    mel.connect_material_property(look, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log("CYBERLANE_MATERIAL M_FxSpark")

rain()
fx_spark()
