"""Runs inside the Unreal editor (headless): what makes a figure read on the street, built in code.

    remote.sh py make_figure_materials.py

1. A rim term on the project's copies of the glTF parent materials (/Game/Materials): emissive gains
   Fresnel x RimColour x RimStrength. RimStrength is 0 by default, so the world is drawn as before; the Figures
   module sets both per figure (its team's colour), which outlines a figure against the dark road from the match
   camera, where no light from behind can reach the edge the camera sees.
2. M_FxRing: the team ring under a figure, with a soft dark disc inside it that seats the figure on the road.
"""
import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
registry = unreal.AssetRegistryHelpers.get_asset_registry()

RIM_EXPONENT = 5.0   # a thin edge: seen from above most of a figure is at a grazing angle, a low exponent tints all of it
OWN = ("M_Ground", "M_WetGround", "M_Rain", "M_FxSpark", "M_FxRing", "M_FigureToon", "M_Figure", "M_Decal", "M_Steam")


def add_rim(mat):
    if "RimStrength" in [str(n) for n in mel.get_scalar_parameter_names(mat)]:
        # Already there: walk from the emissive input to the Fresnel node and set its exponent.
        todo, seen = [mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)], 0
        while todo and seen < 40:
            node = todo.pop()
            seen += 1
            if isinstance(node, unreal.MaterialExpressionFresnel):
                if abs(node.get_editor_property("exponent") - RIM_EXPONENT) > 1e-3:
                    node.set_editor_property("exponent", RIM_EXPONENT)
                    mel.recompile_material(mat)
                    eal.save_loaded_asset(mat)
                    return True
                return False
            if isinstance(node, (unreal.MaterialExpressionAdd, unreal.MaterialExpressionMultiply)):
                todo.extend(n for n in mel.get_inputs_for_material_expression(mat, node) if n)
        return False
    fresnel = mel.create_material_expression(mat, unreal.MaterialExpressionFresnel, 600, 900)
    fresnel.set_editor_property("exponent", RIM_EXPONENT)
    fresnel.set_editor_property("base_reflect_fraction", 0.0)
    colour = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, 600, 1050)
    colour.set_editor_property("parameter_name", "RimColour")
    colour.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    strength = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, 600, 1250)
    strength.set_editor_property("parameter_name", "RimStrength")
    strength.set_editor_property("default_value", 0.0)
    tinted = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, 800, 1000)
    assert mel.connect_material_expressions(fresnel, "", tinted, "A")
    assert mel.connect_material_expressions(colour, "", tinted, "B")
    rim = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, 950, 1000)
    assert mel.connect_material_expressions(tinted, "", rim, "A")
    assert mel.connect_material_expressions(strength, "", rim, "B")
    old = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if old:
        name = mel.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        total = mel.create_material_expression(mat, unreal.MaterialExpressionAdd, 1100, 900)
        assert mel.connect_material_expressions(old, str(name), total, "A")
        assert mel.connect_material_expressions(rim, "", total, "B")
        rim = total
    assert mel.connect_material_property(rim, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return True


changed = []
for data in registry.get_assets_by_path("/Game/Materials", recursive=False):
    asset = data.get_asset()
    if isinstance(asset, unreal.Material) and str(asset.get_name()) not in OWN:
        if add_rim(asset):
            changed.append(str(asset.get_name()))
unreal.log("CYBERLANE_MATERIAL rim added to %s" % changed)

RING = """
// Span: how much wider than the team ring the quad is (the own figure's 1.25 holds its outer arcs).
float2 p = (UV - 0.5) * 2.0 * Span;
float r = length(p);
// The own figure's line is a third wider (teamRing.ts: 0.06 against 0.045) and its wash fainter (x 0.6).
float w = 0.0133 * Own;
float ring = smoothstep(0.86 - w, 0.89 - w, r) * (1.0 - smoothstep(0.94 + w, 0.97 + w, r));
float inner = smoothstep(0.45, 0.88, r) * (1.0 - smoothstep(0.86, 0.89, r)) * lerp(0.10, 0.06, Own);
float shade = (1.0 - smoothstep(0.10, 0.70, r)) * 0.7;
// The ring's light on the wet road around it: a soft halo, so that the film catches it.
float halo = exp(-pow((r - 0.915) / 0.06, 2.0)) * 0.20 * (1.0 - smoothstep(0.97, 1.0, r));
float3 colour = Colour.rgb * (ring + inner + halo) * Glow;
float alpha = max(max(max(ring, inner) * 0.95, shade), halo * 0.8);
// The own accent (teamRing.ts): a ring at 0.98 / 0.80 of the line's radius, 0.054 / 0.80 of it to each side, cut
// into four arcs where |cos 2a| < 0.3 (the gaps on the diagonals), in (0.25, 1.0, 0.91), as bright against the line
// as in the browser (there the line x 1.75, the arcs x 1; here the line x Glow). Soft edges where the browser cut.
float aa = max(fwidth(r), 1e-4);
float arcs = 1.0 - smoothstep(0.0618 - aa, 0.0618 + aa, abs(r - 1.121));
float c = abs(cos(2.0 * atan2(p.y, p.x)));
float ca = max(fwidth(c), 1e-4);
arcs *= smoothstep(0.30 - ca, 0.30 + ca, c) * Own;
colour = lerp(colour, float3(0.25, 1.0, 0.91) * Glow / 1.75, arcs * (1.0 - ring));
alpha = max(alpha, arcs);
return float4(colour, alpha);
"""


def ring():
    path = "/Game/Materials/M_FxRing"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset("M_FxRing", "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    colour = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, 150)
    colour.set_editor_property("parameter_name", "RingColour")
    colour.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    glow = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, 350)
    glow.set_editor_property("parameter_name", "Glow")
    glow.set_editor_property("default_value", 2.4)
    # The own Operative's ring (Bodies/Body.cpp SetOwn): 1 draws the own accent; its quad is Span times as wide.
    own = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, 500)
    own.set_editor_property("parameter_name", "Own")
    own.set_editor_property("default_value", 0.0)
    span = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, 650)
    span.set_editor_property("parameter_name", "Span")
    span.set_editor_property("default_value", 1.0)
    code = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -500, 0)
    code.set_editor_property("code", RING)
    code.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    inputs = []
    for n in ("UV", "Colour", "Glow", "Own", "Span"):
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        inputs.append(i)
    code.set_editor_property("inputs", inputs)
    assert mel.connect_material_expressions(uv, "", code, "UV")
    assert mel.connect_material_expressions(colour, "", code, "Colour")
    assert mel.connect_material_expressions(glow, "", code, "Glow")
    assert mel.connect_material_expressions(own, "", code, "Own")
    assert mel.connect_material_expressions(span, "", code, "Span")
    rgb = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -250, 0)
    alpha = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -250, 150)
    for k, v in (("r", True), ("g", True), ("b", True), ("a", False)):
        rgb.set_editor_property(k, v)
    for k, v in (("r", False), ("g", False), ("b", False), ("a", True)):
        alpha.set_editor_property(k, v)
    assert mel.connect_material_expressions(code, "", rgb, "")
    assert mel.connect_material_expressions(code, "", alpha, "")
    mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log("CYBERLANE_MATERIAL M_FxRing")


ring()
