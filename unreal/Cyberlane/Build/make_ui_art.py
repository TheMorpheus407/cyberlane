"""The interface's pictures as assets below /Game/UI, and the two materials that draw tinted ones.

Two steps, the same file (the pictures live in the repository, the editor on the build machine):

    python3 make_ui_art.py --stage <dir>          on the workstation: the delivered pictures as PNG files in <dir>, with
                                                a manifest (content hashes, the tint numbers); needs Pillow
    make_ui_art.py <dir on the build machine> [--force]      inside the headless editor (remote.sh py): import and build

What it makes (docs/unreal/modules/ui/tokens.md, sections UiBrushes, SPortrait, SProgramIcon):
    /Game/UI/Gen/bezel, /Game/UI/Gen/credit     art/ui/gen/bezel.webp, credit.webp: sRGB, no mips, clamped, UI group,
                                                not compressed (UiBrushes.cpp: Bezel, CreditMark)
    /Game/UI/Icons/Tiles                        the 48 Program tiles art/icons/round16/tiles/<set>/<NN>.png in ONE atlas
                                                with mips (layout below; SProgramIcon.cpp holds the same numbers)
    /Game/UI/Art/Portraits/<figure>                 the splash art/ui/gen/portraits/<figure>.webp (768 x 1024, half the
                                                1536 x 2048 original the face boxes are measured in), stretched to
                                                1024 x 1024 so that it has mips; SPortrait.cpp addresses it in
                                                fractions of the picture, so the stretch is not seen
    /Game/UI/Art/Portraits/<figure>_bust            the picker's portrait packages/client/portraits/<figure>.png (256 x 256,
                                                with alpha), with mips
    /Game/UI/Minimaps/<map>                     baked top-down minimap ground art/ui/gen/minimaps/<map>.webp, stretched to
                                                power-of-two height (1024 x 1024 or 1024 x 512) for smooth mips
    /Game/UI/Materials/M_ProgramTile            the atlas through the browser's tint filter
    /Game/UI/Materials/M_Portrait               a portrait (texture parameter `Picture`) through the offline and unknown
                                                treatments

The atlas: 2048 x 2048, cells of 256 x 256 in 8 columns, filled row by row; a tile is drawn 224 x 224 in the middle
of its cell and its edge pixels are repeated through the 16 px around it, so that no mip level mixes two tiles.
    index = set * 16 + (NN - 1), set: attack 0, control 1, utility 2;  column = index % 8, row = index // 8

Both materials are of the UI domain and are drawn with FSlateDrawElement::MakeCustomVerts, where Slate does not
multiply the vertex colour into the result (SlateElementPixelShader.usf, ST_Custom). So the vertex colour carries
which treatment a quad gets, as 0 or 1 per channel (exact through the 8 bit and the sRGB decoding of the vertex
stage), and its alpha is the opacity. One material serves every tint and every look in one batch:
    M_ProgramTile   R kinetic, G tech, B override; all 0: the tile as drawn
    M_Portrait      R offline in the top strip, G offline in the own panel, B unknown; all 0: the picture as it is

An asset is made again when its staged file's hash changed, a material when its code changed, or with --force.
One line "CYBERLANE_UI {json}" per asset says what happened; the last line is CYBERLANE_UI_DONE.
"""
import colorsys
import hashlib
import json
import math
import os
import sys

SETS = ("attack", "control", "utility")
TILES_PER_SET = 16
ATLAS_SIDE, CELL, TILE, GUTTER, COLUMNS = 2048, 256, 224, 16, 8
FACE_SIDE = 1024
FIGURES_FROM = "art/ui/gen/portraits"
BUSTS_FROM = "packages/client/portraits"
TILES_FROM = "art/icons/round16/tiles"
MINIMAPS_FROM = "art/ui/gen/minimaps"
MINIMAP_WIDTH = 1024


# ---- on the workstation: stage -------------------------------------------------------------------------------------
def css_filter(base, target):
    """The browser's rule (packages/client/src/programs/iconUrls.ts, iconTintFilter): hue turn in whole degrees,
    saturation and brightness ratios rounded to two decimals, clamped to 0..3 and 0.8..1.3."""
    def hsl(colour):
        v = int(colour[1:], 16)
        h, l, s = colorsys.rgb_to_hls(((v >> 16) & 255) / 255, ((v >> 8) & 255) / 255, (v & 255) / 255)
        return h * 360, s, l
    (h0, s0, l0), (h1, s1, l1) = hsl(base), hsl(target)
    turn = h1 - h0
    if turn > 180:
        turn -= 360
    if turn <= -180:
        turn += 360
    js_round = lambda v: math.floor(v + 0.5)
    saturate = min(3, max(0, s1 / s0)) if s0 > 0 else 1
    brightness = min(1.3, max(0.8, l1 / l0)) if l0 > 0 else 1
    return {"hue": js_round(turn), "saturate": js_round(saturate * 100) / 100, "brightness": js_round(brightness * 100) / 100}


def stage(out):
    from PIL import Image
    repo = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
    os.makedirs(out, exist_ok=True)
    files = {}

    def keep(name, image):
        path = os.path.join(out, name + ".png")
        image.save(path)
        files[name] = hashlib.sha1(image.tobytes() + repr((image.size, image.mode)).encode()).hexdigest()

    for name in ("bezel", "credit"):
        keep(name, Image.open(os.path.join(repo, "art/ui/gen", name + ".webp")).convert("RGBA"))

    atlas = Image.new("RGB", (ATLAS_SIDE, ATLAS_SIDE))
    count = 0
    for s, set_name in enumerate(SETS):
        for n in range(1, TILES_PER_SET + 1):
            source = Image.open(os.path.join(repo, TILES_FROM, set_name, "%02d.png" % n)).convert("RGB")
            assert source.size == (256, 256), (set_name, n, source.size)
            tile = source.resize((TILE, TILE), Image.LANCZOS)
            # The edge pixels repeated through the gutter: the tile blown up to the cell from a one pixel frame.
            cell = Image.new("RGB", (CELL, CELL))
            cell.paste(tile.resize((CELL, TILE), Image.NEAREST, box=(0, 0, 1, TILE)).crop((0, 0, GUTTER, TILE)), (0, GUTTER))
            cell.paste(tile.resize((CELL, TILE), Image.NEAREST, box=(TILE - 1, 0, TILE, TILE)).crop((0, 0, GUTTER, TILE)), (GUTTER + TILE, GUTTER))
            cell.paste(tile, (GUTTER, GUTTER))
            top = cell.crop((0, GUTTER, CELL, GUTTER + 1)).resize((CELL, GUTTER), Image.NEAREST)
            bottom = cell.crop((0, GUTTER + TILE - 1, CELL, GUTTER + TILE)).resize((CELL, GUTTER), Image.NEAREST)
            cell.paste(top, (0, 0))
            cell.paste(bottom, (0, GUTTER + TILE))
            index = s * TILES_PER_SET + (n - 1)
            atlas.paste(cell, ((index % COLUMNS) * CELL, (index // COLUMNS) * CELL))
            count += 1
    assert count == len(SETS) * TILES_PER_SET == 48
    keep("Tiles", atlas)

    figures = sorted(f[:-5] for f in os.listdir(os.path.join(repo, FIGURES_FROM)) if f.endswith(".webp"))
    for figure in figures:
        face = Image.open(os.path.join(repo, FIGURES_FROM, figure + ".webp")).convert("RGB")
        assert face.size[0] * 4 == face.size[1] * 3, (figure, face.size)   # the original's 1536 : 2048
        keep(figure, face.resize((FACE_SIDE, FACE_SIDE), Image.LANCZOS))
        bust = os.path.join(repo, BUSTS_FROM, figure + ".png")
        if os.path.exists(bust):
            image = Image.open(bust).convert("RGBA")
            assert image.size == (256, 256), (figure, image.size)
            keep(figure + "_bust", image)

    minimaps_dir = os.path.join(repo, MINIMAPS_FROM)
    minimaps = sorted(f[:-5] for f in os.listdir(minimaps_dir) if f.endswith(".webp")) if os.path.isdir(minimaps_dir) else []
    for map_id in minimaps:
        raw = Image.open(os.path.join(minimaps_dir, map_id + ".webp")).convert("RGB")
        # Power-of-two height so Unreal generates smooth mipmaps; Minimap.cpp maps UV 0..1 across the map's aspect.
        pow2_h = 1024 if raw.size[1] > 512 else 512
        keep("minimap_" + map_id, raw.resize((MINIMAP_WIDTH, pow2_h), Image.LANCZOS))

    icons = json.load(open(os.path.join(repo, "content/program-icons.json")))
    tints = {name: css_filter(icons["base"], icons["tints"][name]) for name in ("kinetic", "tech", "override")}
    assert icons["fallback"] == "utility/15", icons["fallback"]   # SProgramIcon.cpp: FallbackIndex
    json.dump({"files": files, "figures": figures, "minimaps": minimaps, "tints": tints}, open(os.path.join(out, "manifest.json"), "w"), indent=1, sort_keys=True)
    print("staged %d pictures in %s; tints %s" % (len(files), out, json.dumps(tints, sort_keys=True)))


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
stamp_path = os.path.join(unreal.Paths.project_saved_dir(), "make_ui_art.json")
stamp = json.load(open(stamp_path)) if os.path.exists(stamp_path) else {}
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3


def say(asset, what, **more):
    unreal.log("CYBERLANE_UI %s" % json.dumps(dict(asset=asset, result=what, **more), sort_keys=True))


def up_to_date(asset, key):
    return not force and stamp.get(asset) == key and eal.does_asset_exist(asset)


def done(asset, key):
    stamp[asset] = key
    json.dump(stamp, open(stamp_path, "w"), indent=1, sort_keys=True)


def texture(staged, folder, name, mips, compressed):
    asset = folder + "/" + name
    key = manifest["files"][staged]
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
    tex.set_editor_property("srgb", True)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE if mips else unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7 if compressed else unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("never_stream", True)
    eal.save_loaded_asset(tex)
    done(asset, key)
    say(asset, "imported", size=[tex.blueprint_get_size_x(), tex.blueprint_get_size_y()])
    return tex


# CSS filters work on sRGB-encoded values; a texture sample is linear. Both materials encode, filter, decode.
TO_SRGB = """
float3 lin = saturate(Picture.rgb);
float3 c = lerp(lin * 12.92, 1.055 * pow(max(lin, 1e-6), 1.0 / 2.4) - 0.055, step(0.0031308, lin));
"""
TO_LINEAR = """
return lerp(c / 12.92, pow((c + 0.055) / 1.055, 2.4), step(0.04045, c));
"""


def hue_rows(degrees):
    """The matrix of CSS hue-rotate (Filter Effects 1), as three float3 rows."""
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    return ((0.213 + c * 0.787 - s * 0.213, 0.715 - c * 0.715 - s * 0.715, 0.072 - c * 0.072 + s * 0.928),
            (0.213 - c * 0.213 + s * 0.143, 0.715 + c * 0.285 + s * 0.140, 0.072 - c * 0.072 - s * 0.283),
            (0.213 - c * 0.213 - s * 0.787, 0.715 - c * 0.715 + s * 0.715, 0.072 + c * 0.928 + s * 0.072))


def saturate_rows(s):
    """The matrix of CSS saturate."""
    return ((0.213 + 0.787 * s, 0.715 - 0.715 * s, 0.072 - 0.072 * s),
            (0.213 - 0.213 * s, 0.715 + 0.285 * s, 0.072 - 0.072 * s),
            (0.213 - 0.213 * s, 0.715 - 0.715 * s, 0.072 + 0.928 * s))


def apply_rows(rows, value):
    return "saturate(float3(%s))" % ", ".join("dot(float3(%.6f, %.6f, %.6f), %s)" % (r[0], r[1], r[2], value) for r in rows)


def tile_code():
    # hue-rotate, then saturate, then brightness, each clamped as a filter's result is.
    lines = [TO_SRGB, "float3 mixed = c * (1.0 - saturate(Flags.r + Flags.g + Flags.b));"]
    for channel, name in (("r", "kinetic"), ("g", "tech"), ("b", "override")):
        t = manifest["tints"][name]
        lines.append("float3 %s = %s;" % (name + "H", apply_rows(hue_rows(t["hue"]), "c")))
        lines.append("float3 %s = %s;" % (name + "S", apply_rows(saturate_rows(t["saturate"]), name + "H")))
        lines.append("mixed += Flags.%s * saturate(%s * %.4f);" % (channel, name + "S", t["brightness"]))
    lines.append("c = mixed;")
    lines.append(TO_LINEAR)
    return "\n".join(lines)


# The portrait's treatments (ui/hud.css:55, 133 and tokens.md, SPortrait): offline in the top strip grayscale(1)
# brightness(0.36), offline in the own panel grayscale(1) brightness(0.65), unknown saturate(0.45) brightness(0.7).
PORTRAIT_CODE = TO_SRGB + """
float keep = 1.0 - Flags.r - Flags.g - 0.55 * Flags.b;
float bright = 1.0 - 0.64 * Flags.r - 0.35 * Flags.g - 0.3 * Flags.b;
float grey = dot(c, float3(0.2126, 0.7152, 0.0722));
c = saturate(saturate(lerp(float3(grey, grey, grey), c, keep)) * bright);
""" + TO_LINEAR


def material(name, code, picture, picture_alpha):
    """A UI material: emissive = code(Picture sample, vertex colour as Flags); opacity = vertex alpha (times the
    picture's alpha when it has one)."""
    folder = "/Game/UI/Materials"
    asset = folder + "/" + name
    key = hashlib.sha1((code + repr(picture_alpha) + (picture.get_path_name() if picture else "")).encode()).hexdigest()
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
    if picture:
        sample.set_editor_property("texture", picture)
    colour = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -900, 300)
    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -400, 0)
    custom.set_editor_property("code", code)
    custom.set_editor_property("output_type", F3)
    inputs = []
    for n in ("Picture", "Flags"):
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        inputs.append(i)
    custom.set_editor_property("inputs", inputs)
    assert mel.connect_material_expressions(sample, "RGB", custom, "Picture"), name
    assert mel.connect_material_expressions(colour, "", custom, "Flags"), name
    assert mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR), name
    if picture_alpha:
        opacity = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, 300)
        assert mel.connect_material_expressions(sample, "A", opacity, "A"), name
        assert mel.connect_material_expressions(colour, "A", opacity, "B"), name
        assert mel.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY), name
    else:
        assert mel.connect_material_property(colour, "A", unreal.MaterialProperty.MP_OPACITY), name
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    done(asset, key)
    say(asset, "built")


texture("bezel", "/Game/UI/Gen", "bezel", mips=False, compressed=False)
texture("credit", "/Game/UI/Gen", "credit", mips=False, compressed=False)
tiles = texture("Tiles", "/Game/UI/Icons", "Tiles", mips=True, compressed=True)
first = None
for figure in manifest["figures"]:
    face = texture(figure, "/Game/UI/Art/Portraits", figure, mips=True, compressed=True)
    first = first or face
    if figure + "_bust" in manifest["files"]:
        texture(figure + "_bust", "/Game/UI/Art/Portraits", figure + "_bust", mips=True, compressed=True)
for map_id in manifest.get("minimaps", []):
    texture("minimap_" + map_id, "/Game/UI/Minimaps", map_id, mips=True, compressed=False)
material("M_ProgramTile", tile_code(), tiles, picture_alpha=False)
# The parameter's default is one of the portraits (a sampler needs a texture); SPortrait.cpp sets each figure's.
material("M_Portrait", PORTRAIT_CODE, first, picture_alpha=True)
unreal.log("CYBERLANE_UI_DONE")
