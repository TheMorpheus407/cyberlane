"""Runs inside the Unreal editor (headless): wear on every delivered surface of the world, built in code.

    remote.sh py make_wear.py

The delivered models come clean from the generator. This script puts one code node into the project's copy of
the glTF parent material (/Game/Materials/M_Default), between what the model delivers and what the renderer gets,
so that every wall, kerb, kit part and building of the world carries the city's wear without a texture being
repainted:
- dirt by height: a splash zone above each floor level (lane, deck, promenade, lower street),
- water runs: dark and rusty streaks down walls, in columns that start and stop,
- wetness from above: surfaces that face the rain are darker and glossier in blotches, puddled where they are flat,
- a film of soot in large blotches, and brightness that varies from metre to metre,
- rust on metal where water runs and stands,
- roughness that breaks up, so that no panel reflects as one clean sheet.
Self-lit texels (windows, signs, lamps) stay clean. Parameters: Wear (0 = as delivered, 1 = the look's default),
Wet (the same for the wetness). The figures and Holdfast structures have their own parent (/Game/Materials/M_Figure,
built and stripped of CyberlaneWear by make_figure_toon.py) and are not touched.
`make_wear.py off` takes the node out again (for measuring what it costs). Run make_figure_materials.py before (it adds the rim parameters) and make_figure_toon.py before this script (or after: it strips CyberlaneWear from M_Figure).
"""
import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

CODE = """
struct Fn {
  float hash(float3 q) { q = frac(q * float3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yxz + 33.33); return frac((q.x + q.y) * q.z); }
  float noise(float3 x) {
    float3 i = floor(x), f = frac(x); f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(lerp(hash(i), hash(i + float3(1, 0, 0)), f.x), lerp(hash(i + float3(0, 1, 0)), hash(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(hash(i + float3(0, 0, 1)), hash(i + float3(1, 0, 1)), f.x), lerp(hash(i + float3(0, 1, 1)), hash(i + float3(1, 1, 1)), f.x), f.y), f.z);
  }
  float fbm(float3 x) { return noise(x) * 0.5 + noise(x * 2.03 + 7.1) * 0.25 + noise(x * 4.1 + 13.7) * 0.125 + noise(x * 8.3 + 3.3) * 0.125; }
};
Fn fn;
float3 p = WP / 100.0;                                  // metres
float3 n = normalize(VN);
float up = saturate(n.z);
float wall = 1.0 - saturate(abs(n.z) * 1.7);
float3 col = Base.rgb;
float rough = Rough;
float lit = saturate(dot(Glow.rgb, float3(0.3, 0.5, 0.2)) * 3.0);      // self-lit texels stay clean
float wear = Wear * (1.0 - lit);
float big = fn.fbm(p * 0.33);
float mid = fn.fbm(p * 1.9 + 11.0);
float fine = fn.noise(p * 17.0);
// Height above the floor level below: lane 0, deck 0.9, promenade -4.2, lower street -12.
float h = min(min(p.z > -0.06 ? p.z : 99.0, p.z > 0.84 ? p.z - 0.9 : 99.0), min(p.z > -4.26 ? p.z + 4.2 : 99.0, p.z + 12.0));
float splash = exp(-max(h, 0.0) / 0.32) * wall * (0.45 + 0.75 * mid);
// Water runs: columns along the wall that start below something and thin out downwards.
float u = abs(n.x) > abs(n.y) ? p.y : p.x;
float column = fn.noise(float3(u * 6.5, 1.7, 0.3)) * 0.55 + fn.noise(float3(u * 21.0, 5.1, 0.9)) * 0.45;
float reach = fn.noise(float3(u * 2.3, p.z * 0.45, 9.0));
float runs = smoothstep(0.56, 0.74, column) * smoothstep(0.38, 0.62, reach) * wall;
float rusty = step(0.55, fn.noise(float3(u * 1.1, 3.3, 7.7)));
// Soot and dust: large blotches, denser low on walls and in what faces down.
float soot = saturate(big * 1.5 - 0.42) * (0.55 + 0.45 * mid) + saturate(-n.z) * 0.35;
float grime = saturate(soot * 0.62 + splash * 0.75) * wear;
float3 dirt = float3(0.030, 0.027, 0.026) * (0.7 + 0.6 * fine);
col *= lerp(1.0, 0.74 + 0.38 * mid, wear * 0.8);                     // no panel is one clean sheet
col = lerp(col, dirt, grime * 0.72);
col *= 1.0 - runs * wear * (0.30 + 0.25 * fine) * (1.0 - 0.5 * rusty);
col = lerp(col, float3(0.23, 0.085, 0.03) * (0.5 + 0.9 * fine), runs * rusty * wear * 0.55);
// Rust where water stands on metal.
float rust = Metal * smoothstep(0.60, 0.80, mid * 0.55 + fine * 0.2 + splash * 0.5 + runs * 0.3) * wear;
col = lerp(col, float3(0.20, 0.075, 0.028) * (0.5 + 0.9 * fine), rust * 0.8);
// Wet from above.
float wetMask = up * smoothstep(0.30, 0.62, big * 0.55 + mid * 0.45) * Wet * (1.0 - lit);
float film = up * 0.5 * Wet * (1.0 - lit);
col *= 1.0 - 0.30 * wetMask - 0.10 * film;
rough = saturate(rough + (mid - 0.5) * 0.30 * wear);
rough = lerp(rough, 0.86, saturate(grime * wall * 0.7 + rust * 0.8));
rough = lerp(rough, rough * 0.72, film);
rough = lerp(rough, 0.10, wetMask * 0.85);
rough = lerp(rough, rough * 0.6, runs * wear * 0.6);                 // a run is wet
return float4(col, rough);
"""
PINS = {"Base": unreal.MaterialProperty.MP_BASE_COLOR, "Rough": unreal.MaterialProperty.MP_ROUGHNESS,
        "Metal": unreal.MaterialProperty.MP_METALLIC, "Glow": unreal.MaterialProperty.MP_EMISSIVE_COLOR}
SCALARS = {"Wear": 1.0, "Wet": 1.0}
TAG = "CyberlaneWear"


def find_wear(mat):
    """The wear node of an earlier run, found from the base colour pin."""
    mask = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
    if isinstance(mask, unreal.MaterialExpressionComponentMask):
        inputs = mel.get_inputs_for_material_expression(mat, mask)
        if inputs and isinstance(inputs[0], unreal.MaterialExpressionCustom) and inputs[0].get_editor_property("description") == TAG:
            return inputs[0]
    return None


def wear(path="/Game/Materials/M_Default", off=False):
    mat = eal.load_asset(path)
    node = find_wear(mat)
    if off:
        # Out again (make_wear.py off): the delivered base colour and roughness go straight to the renderer.
        if node:
            sources = mel.get_inputs_for_material_expression(mat, node)
            for source, pin in ((sources[0], unreal.MaterialProperty.MP_BASE_COLOR), (sources[1], unreal.MaterialProperty.MP_ROUGHNESS)):
                assert mel.connect_material_property(source, str(mel.get_input_node_output_name_for_material_expression(node, source)), pin)
            mel.recompile_material(mat)
            eal.save_loaded_asset(mat)
        unreal.log("CYBERLANE_MATERIAL wear taken out of %s" % path)
        return
    if node:
        node.set_editor_property("code", CODE)
        mel.recompile_material(mat)
        eal.save_loaded_asset(mat)
        unreal.log("CYBERLANE_MATERIAL wear updated in %s" % path)
        return
    sources = {}
    for name, pin in PINS.items():
        source = mel.get_material_property_input_node(mat, pin)
        assert source, "%s has nothing on %s" % (path, name)
        sources[name] = (source, str(mel.get_material_property_input_node_output_name(mat, pin)))
    sources["WP"] = (mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, 1500, 300), "")
    sources["VN"] = (mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, 1500, 420), "")
    y = 540
    for name, value in SCALARS.items():
        parameter = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, 1500, y)
        parameter.set_editor_property("parameter_name", name)
        parameter.set_editor_property("default_value", value)
        sources[name] = (parameter, "")
        y += 100
    node = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, 1800, 300)
    node.set_editor_property("description", TAG)
    node.set_editor_property("code", CODE)
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    inputs = []
    for name in sources:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", name)
        inputs.append(i)
    node.set_editor_property("inputs", inputs)
    for name, (source, output) in sources.items():
        assert mel.connect_material_expressions(source, output, node, name), name
    rgb = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 2100, 250)
    alpha = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 2100, 400)
    for k, v in (("r", True), ("g", True), ("b", True), ("a", False)):
        rgb.set_editor_property(k, v)
    for k, v in (("r", False), ("g", False), ("b", False), ("a", True)):
        alpha.set_editor_property(k, v)
    assert mel.connect_material_expressions(node, "", rgb, "")
    assert mel.connect_material_expressions(node, "", alpha, "")
    assert mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)
    assert mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log("CYBERLANE_MATERIAL wear added to %s" % path)


import sys
wear(off="off" in sys.argv[1:])
