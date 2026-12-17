"""Runs inside the Unreal editor (headless): the delivered decal atlases as textures, and one decal material per cell.

    remote.sh decals      sends art/world/gen/decals/ and runs this script with its directory

M_Decal is a deferred decal (colour, roughness, opacity) that shows one rectangle of an atlas. Each cell of
decals.json becomes the instance /Game/Decals/MI_<cell name>; the scene names it and the world's decal layer
projects it (Source/CyberlaneWorld/Private/Layers/SceneDecalsLayer.cpp). Roughness and strength per kind are the
table KINDS: an oil stain is a mirror, a poster is paper, a leak is wet.
The two seamless wear textures (wear_metal, wear_concrete) are imported for the world's wear node (make_wear.py).
"""
import json
import os
import sys

import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
src = sys.argv[1]
manifest = json.load(open(os.path.join(src, "decals.json")))

# kind: (roughness, opacity, brightness). Night light is weak: paint and paper are lifted a little, dirt is not.
KINDS = {
    "wall_leaks": (0.22, 0.85, 0.8), "wall_grime": (0.8, 0.9, 0.75), "ground_stains": (0.10, 0.85, 0.7), "ground_damage": (0.5, 0.95, 0.7),
    "graffiti": (0.55, 0.92, 1.0), "posters": (0.62, 1.0, 0.9), "stickers": (0.4, 1.0, 1.0), "litter": (0.5, 1.0, 0.9), "base_floor": (0.35, 1.0, 0.45),
}

CODE = """
// The engine hands a decal (its up, its right) as UV: the picture is laid with its right along the decal's right.
float2 uv = RectAt.xy + float2(UV.y, 1.0 - UV.x) * RectSize.xy;
float4 t = Texture2DSample(Atlas, AtlasSampler, uv);
return float4(t.rgb * Brightness, t.a * Opacity);
"""


def import_texture(name):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(src, name + ".png")
    task.destination_path = "/Game/Decals"
    task.destination_name = "T_" + name
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    texture = eal.load_asset("/Game/Decals/T_" + name)
    texture.set_editor_property("srgb", True)
    # An atlas of 4096 would be imported as a virtual texture (the project has them on); the decal samples a plain one.
    texture.set_editor_property("virtual_texture_streaming", False)
    unreal.log("CYBERLANE_MATERIAL texture %s %dx%d" % (name, texture.blueprint_get_size_x(), texture.blueprint_get_size_y()))
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    eal.save_loaded_asset(texture)
    return texture


def parent():
    path = "/Game/Decals/M_Decal"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset("M_Decal", "/Game/Decals", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    nodes = {
        "UV": mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0),
        "Atlas": mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -1000, 150),
        "RectAt": mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1000, 350),
        "RectSize": mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1000, 450),
        "Opacity": mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -1000, 550),
        "Brightness": mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -1000, 650),
    }
    nodes["Atlas"].set_editor_property("parameter_name", "Atlas")
    nodes["Atlas"].set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/DefaultTexture"))
    nodes["RectAt"].set_editor_property("parameter_name", "RectAt")
    nodes["RectAt"].set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 1))
    nodes["RectSize"].set_editor_property("parameter_name", "RectSize")
    nodes["RectSize"].set_editor_property("default_value", unreal.LinearColor(1, 1, 0, 1))
    for name, value in (("Opacity", 1.0), ("Brightness", 1.0)):
        nodes[name].set_editor_property("parameter_name", name)
        nodes[name].set_editor_property("default_value", value)
    code = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -500, 0)
    code.set_editor_property("code", CODE)
    code.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    inputs = []
    for name in nodes:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", name)
        inputs.append(i)
    code.set_editor_property("inputs", inputs)
    for name, node in nodes.items():
        assert mel.connect_material_expressions(node, "", code, name), name
    rgb = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -250, 0)
    alpha = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -250, 150)
    for k, v in (("r", True), ("g", True), ("b", True), ("a", False)):
        rgb.set_editor_property(k, v)
    for k, v in (("r", False), ("g", False), ("b", False), ("a", True)):
        alpha.set_editor_property(k, v)
    assert mel.connect_material_expressions(code, "", rgb, "")
    assert mel.connect_material_expressions(code, "", alpha, "")
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -250, 300)
    rough.set_editor_property("parameter_name", "Roughness")
    rough.set_editor_property("default_value", 0.5)
    assert mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)
    assert mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
    assert mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


mat = parent()
count = 0
for atlas, entry in manifest.items():
    texture = import_texture(atlas)
    width, height = entry["size"]
    for cell in entry.get("cells", []):
        name = "MI_" + cell["name"]
        path = "/Game/Decals/" + name
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        mi = tools.create_asset(name, "/Game/Decals", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, mat)
        mel.set_material_instance_texture_parameter_value(mi, "Atlas", texture)
        mel.set_material_instance_vector_parameter_value(mi, "RectAt", unreal.LinearColor(cell["x"] / width, cell["y"] / height, 0, 1))
        mel.set_material_instance_vector_parameter_value(mi, "RectSize", unreal.LinearColor(cell["w"] / width, cell["h"] / height, 0, 1))
        roughness, opacity, brightness = KINDS.get(cell["kind"], (0.5, 1.0, 1.0))
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", roughness)
        mel.set_material_instance_scalar_parameter_value(mi, "Opacity", opacity)
        mel.set_material_instance_scalar_parameter_value(mi, "Brightness", brightness)
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        count += 1
    unreal.log("CYBERLANE_MATERIAL atlas %s: %d cells" % (atlas, len(entry.get("cells", []))))
unreal.log("CYBERLANE_MATERIAL M_Decal and %d instances" % count)
