"""The menus' pictures as assets below /Game/UI/Menu, and the material they are drawn through.

Two steps, the same file (the pictures live in the repository, the editor on the build machine), in the form of
make_ui_art.py:

    python3 make_menu_art.py --stage <dir>      on the workstation: the delivered pictures as PNG files in <dir> with
                                                a manifest of their content hashes; needs Pillow
    make_menu_art.py <dir on the build machine> [--force]     inside the headless editor: import and build

What it makes (docs/unreal/modules/ui/menus.md, section 0.3; CyberlaneUI/Private/Menu/MenuPieces.cpp asks for
exactly these paths, `CyberlaneMenu::PicturePath`):
    /Game/UI/Menu/keyart                art/ui/gen/keyart.webp (2200 x 921), the home screen's hero
    /Game/UI/Menu/deck                  art/ui/gen/deck.webp (1920 x 1080), behind the room
    /Game/UI/Menu/Stages/<figure>       art/ui/gen/stages/<figure>.webp (1920 x 1080), the featured figure, the result
    /Game/UI/Menu/Loading/<map>         art/ui/gen/loading/<map>.webp (2560 x 1440), the loading screen
    /Game/UI/Menu/Portraits/<figure>    art/ui/gen/portraits/<figure>.webp (1536 x 2048), stretched to 1024 x 1024 so
                                        that it has mips: a figure tile, a loading card and a seat's 22 px picture
                                        draw it far below its size. The widget knows its true proportions (3 : 4).
    /Game/UI/Materials/M_Picture        a picture through saturation and brightness, as a CSS filter gives them

The large pictures are drawn near their size: sRGB, no mips, not compressed, clamped, UI group, never streamed.

M_Picture (UI domain, translucent): texture parameter `Picture`, scalar parameters `Saturation` and `Brightness`
(both 1: the picture as it is). The colour is filtered on sRGB-encoded values, as the browser's `filter:
saturate() brightness()` does, and decoded again. The vertex colour's alpha is the opacity (Slate does not multiply
a vertex colour into a custom mesh's material, so the material reads it). The loading card's portrait of a player
who still loads is saturation 0.35, brightness 0.62; the loading screen's key image fades in by the alpha.

An asset is made again when its staged file's hash changed, the material when its code changed, or with --force.
One line "CYBERLANE_MENU_ART {json}" per asset; the last line is CYBERLANE_MENU_ART_DONE.
"""
import hashlib
import json
import os
import sys

PORTRAIT_SIDE = 1024
SINGLE = ("keyart", "deck")
FOLDERS = (("stages", "Stages", False), ("loading", "Loading", False), ("portraits", "Portraits", True))


# ---- on the workstation: stage -------------------------------------------------------------------------------------
def stage(out):
    from PIL import Image
    repo = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
    gen = os.path.join(repo, "art/ui/gen")
    files = {}

    def keep(name, image):
        path = os.path.join(out, name + ".png")
        os.makedirs(os.path.dirname(path), exist_ok=True)
        image.save(path)
        files[name] = hashlib.sha1(image.tobytes() + repr((image.size, image.mode)).encode()).hexdigest()

    for name in SINGLE:
        keep(name, Image.open(os.path.join(gen, name + ".webp")).convert("RGB"))
    for source, folder, square in FOLDERS:
        for file in sorted(os.listdir(os.path.join(gen, source))):
            if not file.endswith(".webp"):
                continue
            image = Image.open(os.path.join(gen, source, file)).convert("RGB")
            if square:
                assert image.size[0] * 4 == image.size[1] * 3, (file, image.size)   # the splash's 1536 : 2048
                image = image.resize((PORTRAIT_SIDE, PORTRAIT_SIDE), Image.LANCZOS)
            keep(folder + "/" + file[:-5], image)
    json.dump({"files": files}, open(os.path.join(out, "manifest.json"), "w"), indent=1, sort_keys=True)
    print("staged %d pictures in %s" % (len(files), out))


if "--stage" in sys.argv:
    stage(sys.argv[sys.argv.index("--stage") + 1])
    sys.exit(0)


# ---- inside the editor -----------------------------------------------------------------------------------------------
import unreal  # noqa: E402

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
args = [a for a in sys.argv[1:] if not a.startswith("--")]
force = "--force" in sys.argv
source_dir = args[0] if args else ""
manifest = json.load(open(os.path.join(source_dir, "manifest.json")))
stamp_path = os.path.join(unreal.Paths.project_saved_dir(), "make_menu_art.json")
stamp = json.load(open(stamp_path)) if os.path.exists(stamp_path) else {}
ROOT = "/Game/UI/Menu"


def say(asset, what, **more):
    unreal.log("CYBERLANE_MENU_ART %s" % json.dumps(dict(asset=asset, result=what, **more), sort_keys=True))


def up_to_date(asset, key):
    return not force and stamp.get(asset) == key and eal.does_asset_exist(asset)


def done(asset, key):
    stamp[asset] = key
    json.dump(stamp, open(stamp_path, "w"), indent=1, sort_keys=True)


def texture(staged, mips):
    folder, _, name = (ROOT + "/" + staged).rpartition("/")
    asset = folder + "/" + name
    key = manifest["files"][staged] + repr(mips)
    if up_to_date(asset, key):
        say(asset, "kept")
        return eal.load_asset(asset)
    task = unreal.AssetImportTask()
    task.filename = os.path.join(source_dir, staged + ".png")
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    tex = eal.load_asset(asset)
    assert tex, asset
    # One call: every change of a property rebuilds the texture.
    tex.set_editor_properties({
        "srgb": True,
        "lod_group": unreal.TextureGroup.TEXTUREGROUP_UI,
        "mip_gen_settings": unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE if mips else unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS,
        "compression_settings": unreal.TextureCompressionSettings.TC_BC7 if mips else unreal.TextureCompressionSettings.TC_EDITOR_ICON,
        "address_x": unreal.TextureAddress.TA_CLAMP,
        "address_y": unreal.TextureAddress.TA_CLAMP,
        "never_stream": True,
    })
    eal.save_loaded_asset(tex)
    done(asset, key)
    say(asset, "imported", size=[tex.blueprint_get_size_x(), tex.blueprint_get_size_y()])
    return tex


# Inputs: Picture (the sample, linear), Saturation, Brightness. CSS filters work on sRGB-encoded values.
PICTURE_CODE = """
float3 lin = saturate(Picture);
float3 c = lerp(lin * 12.92, 1.055 * pow(max(lin, 1e-6), 1.0 / 2.4) - 0.055, step(0.0031308, lin));
float grey = dot(c, float3(0.2126, 0.7152, 0.0722));
c = saturate(saturate(lerp(float3(grey, grey, grey), c, Saturation)) * Brightness);
return lerp(c / 12.92, pow((c + 0.055) / 1.055, 2.4), step(0.04045, c));
"""


def picture_material(default_picture):
    name, folder = "M_Picture", "/Game/UI/Materials"
    asset = folder + "/" + name
    key = hashlib.sha1((PICTURE_CODE + default_picture.get_path_name()).encode()).hexdigest()
    if up_to_date(asset, key):
        say(asset, "kept")
        return
    if eal.does_asset_exist(asset):
        eal.delete_asset(asset)
    mat = tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    sample = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, 0)
    sample.set_editor_property("parameter_name", "Picture")
    # A sampler needs a texture; the widget sets each picture's own.
    sample.set_editor_property("texture", default_picture)
    scalars = {}
    for row, parameter in enumerate(("Saturation", "Brightness")):
        scalars[parameter] = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, 260 + 120 * row)
        scalars[parameter].set_editor_property("parameter_name", parameter)
        scalars[parameter].set_editor_property("default_value", 1.0)
    vertex = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -900, 560)
    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -400, 0)
    custom.set_editor_property("code", PICTURE_CODE)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = []
    for n in ("Picture", "Saturation", "Brightness"):
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        inputs.append(i)
    custom.set_editor_property("inputs", inputs)
    assert mel.connect_material_expressions(sample, "RGB", custom, "Picture")
    assert mel.connect_material_expressions(scalars["Saturation"], "", custom, "Saturation")
    assert mel.connect_material_expressions(scalars["Brightness"], "", custom, "Brightness")
    assert mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert mel.connect_material_property(vertex, "A", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    done(asset, key)
    say(asset, "built")


first = None
for staged in sorted(manifest["files"]):
    made = texture(staged, mips=staged.startswith("Portraits/"))
    first = first or made
picture_material(first)
unreal.log("CYBERLANE_MENU_ART_DONE %d pictures" % len(manifest["files"]))
