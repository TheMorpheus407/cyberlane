"""Runs inside the Unreal editor (headless): the fog of war in the world, built in code (World.md 5.7).

    remote.sh fog            (= remote.sh py make_fog_of_war.py)

M_FogOfWar (/Game/FogOfWar) is a post-process material before depth of field, after the figures' drawn look
(blendable priority 10): it runs at render resolution before temporal upscaling and bloom, so what it veils blooms
less, and translucent effects are drawn over it as they are. It reads the field the team sees (Frame::fog, one byte
per 1 m cell, closed ground filled in from the streets around it) from T_FogField, a 256 x 256 texture of one
channel that this script makes and that the material names itself; FogOfWarLayer.cpp writes the cells into it and
sets the grid as `MapSize` (columns, rows, metres per cell). The texture is an asset and no parameter on purpose:
a texture handed to an instance of this material at run time lost the graphics device in half of the packaged
game's starts.

Per pixel, from the world position the depth gives:
- `seen` is the field under the pixel through a cubic B-spline over the metre grid (four bilinear reads): a soft
  edge about two metres wide with no trace of the cells. Along the edge only, a slow drifting noise moves the
  boundary by a fraction of a cell, so that it reads as fog and not as a mask. Where the field is 1 the pixel is
  returned untouched: seen ground looks exactly as without the pass.
- The veil is the browser's (packages/client/src/game/world/shaderCommon.ts): part of the colour over its grey,
  times a night blue, plus a floor of that blue, blended in by smoothstep(0.04, 0.96, seen). The browser's numbers
  (26 %, (0.39, 0.44, 0.56), floor (0.003, 0.005, 0.010)) were tried first and read as a light shade on this
  game's lit streets; the numbers below are a step deeper. On top, close
  to the ground, a thin mist drifts through unseen streets.
- What stays a landmark keeps part of its colour, as the browser kept it (kitShader.ts, buildings/mesh.ts,
  plates/material.ts): light sources by their brightness (signs, windows, lamps), walls and roofs by their height
  above the street, and everything beyond the map's edge and below the deck, where nothing is seen or unseen.
"""
import os
import struct
import tempfile
import zlib

import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
ROOT = "/Game/FogOfWar"
FIELD = 256   # texels along each side of T_FogField; FogOfWarLayer.cpp reads the size from the asset

CODE = """
struct Fn {
  float hash(float2 q) {
    float3 p = frac(float3(q.xyx) * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yzx + 33.33);
    return frac((p.x + p.y) * p.z);
  }
  float noise(float2 x) {
    float2 i = floor(x), f = frac(x);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(hash(i), hash(i + float2(1, 0)), f.x), lerp(hash(i + float2(0, 1)), hash(i + float2(1, 1)), f.x), f.y);
  }
  float fbm(float2 x) {
    return noise(x) * 0.54 + noise(x * 2.13 + 7.1) * 0.30 + noise(x * 4.37 + 13.7) * 0.16;
  }
};
Fn fn;

float2 uv = GetDefaultSceneTextureUV(Parameters, PPI_PostProcessInput0);
float3 src = SceneTextureLookup(uv, PPI_PostProcessInput0, false).rgb;
if (Amount <= 0.0) return src;

// Where nothing is drawn (the sky; a frame before the world is there, as the loading's first one) the depth is the
// far plane and the position behind it is not a number: no ground to veil there, and the field must never be read
// at such a place (a read with coordinates that are not numbers took the graphics device down in every second or
// third start of the packaged game, always in the first frame the world was drawn in).
float sd = SceneTextureLookup(uv, PPI_SceneDepth, false).r;
if (!(sd > 1.0 && sd < 1.0e7)) return src;
float3 wp = WP;
if (!(dot(wp, wp) < 1.0e15)) return src;
// Map metres (CyberlaneCoords::MapToWorld: x east, y south, height up; 100 units per metre).
float2 m = clamp(wp.xy * 0.01, -4096.0, 8192.0);
float h = clamp(wp.z * 0.01, -4096.0, 8192.0);
float2 cells = MapSize.xy;
float cell = max(MapSize.z, 0.01);

// Cubic B-spline over the cell grid from four bilinear reads; outside the map the edge cells continue (clamped).
float2 st = m / cell - 0.5;
float2 i = floor(st), f = st - i;
float2 w0 = (1.0 - f) * (1.0 - f) * (1.0 - f) / 6.0;
float2 w1 = (3.0 * f * f * f - 6.0 * f * f + 4.0) / 6.0;
float2 w3 = f * f * f / 6.0;
float2 w2 = 1.0 - w0 - w1 - w3;
float2 g0 = w0 + w1, g1 = w2 + w3;
// The field lies in the texture's top left corner; the layer continues its edge cells to the texture's edge.
float2 t0 = clamp((i + w1 / g0 - 0.5) / FieldSize, 0.0, 1.0), t1 = clamp((i + w3 / g1 + 1.5) / FieldSize, 0.0, 1.0);
float seen = g0.y * (g0.x * Texture2DSampleLevel(FogMap, FogMapSampler, float2(t0.x, t0.y), 0).r + g1.x * Texture2DSampleLevel(FogMap, FogMapSampler, float2(t1.x, t0.y), 0).r)
           + g1.y * (g0.x * Texture2DSampleLevel(FogMap, FogMapSampler, float2(t0.x, t1.y), 0).r + g1.x * Texture2DSampleLevel(FogMap, FogMapSampler, float2(t1.x, t1.y), 0).r);
if (Debug > 0.5) return lerp(float3(0.5, 0.0, 0.0), float3(0.0, 0.5, 0.0), seen) + src * 0.5;
// Wholly seen: the pixel as it is.
if (seen >= 0.999) return src;

// The edge drifts a little; the midpoint of the boundary stays the field's.
float2 drift = float2(0.23, -0.17) * Time;
float wisp = fn.fbm(m * WispScale + drift * WispSpeed);
float edge = 4.0 * seen * (1.0 - seen);
float fog = 1.0 - smoothstep(0.04, 0.96, saturate(seen + (wisp - 0.5) * EdgeWisp * edge));

// The veil (applyFog of the browser's world shaders), in the units of the pass's input.
float grey = dot(src, float3(0.2126, 0.7152, 0.0722));
float3 shade = lerp(float3(grey, grey, grey), src, VeilColour) * VeilTint.rgb + VeilFloor.rgb;
// Mist close to the ground: two layers that cross slowly.
float low = 1.0 - smoothstep(MistTop * 0.25, MistTop, h);
float mist = fn.fbm(m * MistScale + drift * MistSpeed) * fn.noise(m * MistScale * 0.37 - drift * MistSpeed * 0.6 + 4.7);
shade += MistColour.rgb * (mist * low * MistAmount);

// What keeps its colour. Light sources: the brightest channel against the street's level.
float lum = max(src.r, max(src.g, src.b));
float keep = lerp(0.0, GlowKeep, smoothstep(GlowFrom, GlowTo, lum));
// Walls and roofs rise out of it.
keep = max(keep, HeightKeep * smoothstep(HeightFrom, HeightTo, h));
// Below the deck and beyond the map's edge nothing is seen or unseen.
keep = max(keep, BelowKeep * smoothstep(-0.6, -3.0, h));
float2 size = cells * cell;
float2 out2 = max(max(-m, m - size), 0.0);
keep = max(keep, OutsideKeep * smoothstep(0.0, OutsideFade, max(out2.x, out2.y)));

return lerp(src, lerp(shade, src, saturate(keep)), fog * saturate(Amount));
"""

# Every number is a parameter: a scene file may set them ("fogOfWar": {"scalars": {...}, "colors": {...}}).
SCALARS = {
    "Amount": 1.0,          # 0 leaves every pixel as it is
    "Debug": 0.0,           # 1 paints the field (red unseen, green seen) over the picture
    "FieldSize": float(FIELD),
    "VeilColour": 0.22,     # how much of the colour stays over its grey (browser: 0.26)
    "EdgeWisp": 0.55,       # how far the drifting noise moves the boundary, in units of the field
    "WispScale": 0.21,      # noise cells per metre along the edge
    "WispSpeed": 0.55,
    "MistAmount": 2.2,
    "MistScale": 0.085,
    "MistSpeed": 0.42,
    "MistTop": 3.0,         # metres above the street where the mist has ended
    "GlowKeep": 0.85,       # signs and self-lit parts keep up to this much (browser: 0.38 to 0.92)
    "GlowFrom": 0.8,        # brightest channel of the pass's input from which a pixel counts as a light
    "GlowTo": 3.0,
    "HeightKeep": 0.35,     # walls and roofs keep this much at HeightTo (browser: buildings 0.72, kit walls 0)
    "HeightFrom": 1.2,
    "HeightTo": 9.0,
    "BelowKeep": 0.9,       # the lower city (browser: 0.9 beyond the map)
    "OutsideKeep": 0.9,
    "OutsideFade": 14.0,    # metres beyond the map's edge over which the veil ends
}
VECTORS = {
    "VeilTint": (0.30, 0.36, 0.50),     # browser: (0.39, 0.44, 0.56); deeper here, on this game's lit streets
    "VeilFloor": (0.004, 0.007, 0.014),
    "MistColour": (0.020, 0.032, 0.058),
    # Columns, rows, metres per cell; the layer sets it with the texture.
    "MapSize": (240.0, 150.0, 1.0),
}
SCENE = ("POST_PROCESS_INPUT0", "SCENE_DEPTH")


def png(path, size, value):
    """A grey picture of one value, written by hand (the editor's Python has no imaging library)."""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    rows = (b"\x00" + bytes([value]) * size) * size
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 0, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def field_texture():
    """T_FogField: one byte per cell, no compression, no mips, never streamed, read smoothed and clamped."""
    source = os.path.join(tempfile.mkdtemp(), "T_FogField.png")
    png(source, FIELD, 255)
    task = unreal.AssetImportTask()
    task.filename = source
    task.destination_path = ROOT
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    texture = eal.load_asset(ROOT + "/T_FogField")
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("never_stream", True)
    texture.set_editor_property("filter", unreal.TextureFilter.TF_BILINEAR)
    texture.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    eal.save_loaded_asset(texture)
    unreal.log("CYBERLANE_MATERIAL texture T_FogField %dx%d" % (texture.blueprint_get_size_x(), texture.blueprint_get_size_y()))
    return texture


def fog_of_war(texture):
    path = ROOT + "/M_FogOfWar"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset("M_FogOfWar", ROOT, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_BEFORE_DOF)
    # After M_FigureToon (priority 0): a structure remembered in unseen ground is drawn first and veiled then.
    mat.set_editor_property("blendable_priority", 10)
    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -400, 0)
    custom.set_editor_property("code", CODE)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    nodes, y = {}, 0
    for name in SCENE:
        node = mel.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, -1300, y)
        node.set_editor_property("scene_texture_id", getattr(unreal.SceneTextureId, "PPI_" + name))
        nodes["Tex" + name.title().replace("_", "")] = node
        y += 120
    nodes["WP"] = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1300, y)
    y += 120
    nodes["Time"] = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -1300, y)
    y += 120
    # The field: the material's own texture (white, everything seen, until the layer writes a match's cells).
    field = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObject, -1300, y)
    field.set_editor_property("texture", texture)
    nodes["FogMap"] = field
    y += 120
    for name, value in SCALARS.items():
        node = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, y)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", value)
        nodes[name] = node
        y += 90
    for name, (r, g, b) in VECTORS.items():
        node = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -900, y)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", unreal.LinearColor(r, g, b, 1))
        nodes[name] = node
        y += 90
    inputs = []
    for name in nodes:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", name)
        inputs.append(i)
    custom.set_editor_property("inputs", inputs)
    for name, node in nodes.items():
        out = "Color" if name.startswith("Tex") else ""
        assert mel.connect_material_expressions(node, out, custom, name), name
    assert mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log("CYBERLANE_MATERIAL M_FogOfWar")


fog_of_war(field_texture())
unreal.log("CYBERLANE_FOG_OF_WAR_DONE")
