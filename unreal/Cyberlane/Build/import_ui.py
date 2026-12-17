"""Runs inside the Unreal editor (headless): the interface's pictures and the Program tile's material.

    remote.sh ui [--force]
    UnrealEditor-Cmd Cyberlane.uproject -ExecutePythonScript="import_ui.py <dir> [--force]" -RenderOffscreen -unattended

<dir> mirrors the content tree: every `<dir>/<folders>/<name>.png` becomes the texture `/Game/<folders>/<name>`.
remote.sh fills it from the repository (docs/unreal/modules/ui/tokens.md), every picture as delivered, WebP repacked
as PNG because the engine does not import WebP:

    UI/Gen/bezel.png, credit.png        art/ui/gen/{bezel,credit}.webp           UiBrushes.cpp
    UI/Gen/Portraits/<figure>.png       art/ui/gen/portraits/<figure>.webp       SPortrait.cpp (the splash, face crop)
    UI/Portraits/<figure>.png           packages/client/portraits/<figure>.png   SPortrait.cpp
    Icons/round16/tiles/<set>/<NN>.png  art/icons/round16/tiles/<set>/<NN>.png   SProgramIcon.cpp

Every texture is an interface picture: sRGB, no mips, clamped, TEXTUREGROUP_UI, never streamed, stored uncompressed
(UserInterface2D) so that the pixels on screen are the delivered ones. A texture is imported when its asset is
missing, when the picture is newer than the asset, or with --force.

`/Game/UI/Materials/M_ProgramIcon` (UI domain, translucent) is the tile's material. Parameters, as SProgramIcon.cpp
sets them: texture `Tile`, vectors `Tint` and `BaseColour` (the colour the tiles are drawn in, #62c9e5). A pixel is
read as "so much of the base colour, plus grey": s is the least-squares share of BaseColour in the pixel once every
grey (black to white) is taken out. The result is pixel + s * (Tint - BaseColour): a pixel of the base colour
becomes the tint, a darker shade of it the same shade of the tint, and black, white and every grey stay as they
are. With Tint equal to BaseColour the tile is drawn unchanged. The widget's own colour and opacity (Slate's vertex
colour) multiply the result. The material is rebuilt when it is missing, when this script is newer, or with --force.

One line "CYBERLANE_UI {json}" per folder (imported, kept, total) and one for the material; the last line is
"CYBERLANE_UI_DONE <imported> imported, <total> textures, <missing> missing".
"""
import json
import os
import sys

import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

args = sys.argv[1:]
src = os.path.abspath(args[0])
force = "--force" in args
content = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())

MATERIAL_DIR = "/Game/UI/Materials"
MATERIAL_NAME = "M_ProgramIcon"
FALLBACK_TILE = "/Game/Icons/round16/tiles/utility/15"
BASE_COLOUR = unreal.Color(r=0x62, g=0xC9, b=0xE5, a=0xFF)

# Inputs: Pixel (the tile, linear), Tint, Base, Vertex (the widget's colour).
TINT = """
const float3 one = float3(1.0, 1.0, 1.0);
float bb = dot(Base, Base);
float b1 = dot(Base, one);
float den = 3.0 * bb - b1 * b1;
float s = den > 1e-5 ? max((3.0 * dot(Pixel, Base) - b1 * dot(Pixel, one)) / den, 0.0) : 0.0;
return saturate(Pixel + s * (Tint - Base)) * Vertex;
"""


def disk_path(folder, name):
    return os.path.join(content, folder[len("/Game/"):], name + ".uasset")


def import_texture(source, folder, name):
    task = unreal.AssetImportTask()
    task.filename = source
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    path = folder + "/" + name
    texture = eal.load_asset(path) if eal.does_asset_exist(path) else None
    if not isinstance(texture, unreal.Texture2D):
        unreal.log_error("CYBERLANE_UI no texture from %s" % source)
        return False
    # One call: every change of a property rebuilds the texture.
    texture.set_editor_properties({
        "srgb": True,
        "compression_settings": unreal.TextureCompressionSettings.TC_EDITOR_ICON,
        "mip_gen_settings": unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS,
        "lod_group": unreal.TextureGroup.TEXTUREGROUP_UI,
        "address_x": unreal.TextureAddress.TA_CLAMP,
        "address_y": unreal.TextureAddress.TA_CLAMP,
        "never_stream": True,
    })
    return eal.save_loaded_asset(texture, only_if_is_dirty=False)


def import_textures():
    folders = {}
    for root, _, names in sorted(os.walk(src)):
        for file in sorted(names):
            if not file.lower().endswith(".png"):
                continue
            rel = os.path.relpath(root, src).replace(os.sep, "/")
            folder = "/Game/" + rel
            name = os.path.splitext(file)[0]
            source = os.path.join(root, file)
            count = folders.setdefault(folder, {"folder": folder, "imported": 0, "kept": 0, "total": 0, "missing": []})
            count["total"] += 1
            disk = disk_path(folder, name)
            fresh = eal.does_asset_exist(folder + "/" + name) and os.path.exists(disk) and os.path.getmtime(disk) >= os.path.getmtime(source)
            if fresh and not force:
                count["kept"] += 1
            elif import_texture(source, folder, name):
                count["imported"] += 1
            if not eal.does_asset_exist(folder + "/" + name):
                count["missing"].append(name)
    return [folders[k] for k in sorted(folders)]


def build_material():
    path = MATERIAL_DIR + "/" + MATERIAL_NAME
    disk = disk_path(MATERIAL_DIR, MATERIAL_NAME)
    fresh = eal.does_asset_exist(path) and os.path.exists(disk) and os.path.getmtime(disk) >= os.path.getmtime(os.path.abspath(__file__))
    if fresh and not force:
        return False
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset(MATERIAL_NAME, MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    def node(cls, x, y, **props):
        e = mel.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    base = BASE_COLOUR.to_linear_color() if hasattr(BASE_COLOUR, "to_linear_color") else unreal.LinearColor(0.1221, 0.5841, 0.7830, 1.0)
    tile = node(unreal.MaterialExpressionTextureSampleParameter2D, -900, 0, parameter_name="Tile",
                sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    if eal.does_asset_exist(FALLBACK_TILE):
        tile.set_editor_property("texture", eal.load_asset(FALLBACK_TILE))
    tint = node(unreal.MaterialExpressionVectorParameter, -900, 260, parameter_name="Tint", default_value=base)
    colour = node(unreal.MaterialExpressionVectorParameter, -900, 460, parameter_name="BaseColour", default_value=base)
    vertex = node(unreal.MaterialExpressionVertexColor, -900, 660)

    custom = node(unreal.MaterialExpressionCustom, -450, 0, code=TINT, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    sources = [("Pixel", tile, "RGB"), ("Tint", tint, ""), ("Base", colour, ""), ("Vertex", vertex, "")]
    inputs = []
    for name, _, _ in sources:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", name)
        inputs.append(i)
    custom.set_editor_property("inputs", inputs)
    for name, source, output in sources:
        assert mel.connect_material_expressions(source, output, custom, name), name
    opacity = node(unreal.MaterialExpressionMultiply, -450, 400)
    assert mel.connect_material_expressions(tile, "A", opacity, "A")
    assert mel.connect_material_expressions(vertex, "A", opacity, "B")
    assert mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert mel.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return True


imported = total = missing = 0
for count in import_textures():
    imported += count["imported"]
    total += count["total"]
    missing += len(count["missing"])
    unreal.log("CYBERLANE_UI " + json.dumps(count))
built = build_material()
exists = eal.does_asset_exist(MATERIAL_DIR + "/" + MATERIAL_NAME)
missing += 0 if exists else 1
unreal.log("CYBERLANE_UI " + json.dumps({
    "material": MATERIAL_DIR + "/" + MATERIAL_NAME, "built": built, "exists": exists,
    "parameters": {"texture": [str(n) for n in mel.get_texture_parameter_names(eal.load_asset(MATERIAL_DIR + "/" + MATERIAL_NAME))],
                   "vector": [str(n) for n in mel.get_vector_parameter_names(eal.load_asset(MATERIAL_DIR + "/" + MATERIAL_NAME))]} if exists else {},
}))
unreal.log("CYBERLANE_UI_DONE %d imported, %d textures, %d missing" % (imported, total, missing))
