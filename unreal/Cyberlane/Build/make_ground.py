"""Runs inside the Unreal editor (headless): the ground's material, built in code.

    remote.sh ground      bakes the maps (bake_ground_map.py), sends them and runs this script with their directory

M_Ground reads two baked maps of the map (distance to the kerb; markings, wear, water) and lays the walkable floor
out as a street: kerb stone, gutter, a paved border, an edge line, an asphalt middle with a broken centre line,
team-coloured light strips for the bases and the towers' ranges, repair patches, a trodden middle, water in the
gutters with rain rings. The delivered paving and road textures give the grain; their blue cast is taken out, so
that the street takes its colour from the lights. The deck, the promenade and the lower street use the same
material without the street layout.
"""
import json
import os
import sys

import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
registry = unreal.AssetRegistryHelpers.get_asset_registry()
maps_dir = sys.argv[1]
map_id = sys.argv[2] if len(sys.argv) > 2 else "district"

# Shared by the three outputs. m: metres on the map. kd: metres inside the kerb. pm: paint, team, wear, water.
COMMON = """
// A hash that holds at map coordinates (the sine hash repeats in blocks a few hundred metres from the origin).
struct Hs {
  float h(float2 p) { float3 q = frac(float3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
  // Smooth noise around 0.5 (about 0.1 to 0.9), one feature per unit. Gradient noise: noise of values at the
  // lattice's corners reads as soft squares as soon as a feature is larger than a few pixels.
  float gr(float2 i, float2 f) { float a = h(i) * 6.2831853; return dot(float2(cos(a), sin(a)), f); }
  float n(float2 p) {
    float2 i = floor(p), f = p - i, u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return 0.5 + 0.7 * lerp(lerp(gr(i, f), gr(i + float2(1, 0), f - float2(1, 0)), u.x), lerp(gr(i + float2(0, 1), f - float2(0, 1)), gr(i + float2(1, 1), f - float2(1, 1)), u.x), u.y);
  }
  // Where the rain hits: in every cell of four lattices (0.9 m down to 0.3 m) a drop lands, its ring runs out to a
  // third of the cell and dies, and the next drop lands. xy: the ring's slope, z: its height (crest +, trough -).
  float3 rings(float2 m, float time) {
    float3 sum = float3(0, 0, 0);
    for (int i = 0; i < 4; i++) {
      float2 g = m * (1.1 + i * 0.75) + i * 17.3;
      float2 cell = floor(g), f = g - cell;
      float r1 = h(cell + i * 3.1), r2 = frac(r1 * 57.31), r3 = frac(r1 * 113.7);
      float t = frac(time * (1.0 + 0.6 * r2) + r1);
      float2 p = f - (0.3 + 0.4 * float2(r2, r3));
      float r = length(p) + 1e-4, d = r - t * 0.3;
      float w = sin(d * 62.0) * exp(-d * d * 300.0) * (1.0 - t) * (1.0 - t);
      sum += float3((p / r) * w, w);
    }
    return sum;
  }
};
Hs hs;
float2 m = WP.xy / 100.0;
float2 uv = m / MapSize.xy;
float kd = (Texture2DSample(DistMap, DistMapSampler, uv).r - 0.5) * 16.0;
float4 pm = Texture2DSample(PaintMap, PaintMapSampler, uv);
float street = Layout;                                   // 1 on the walkable floor, 0 on deck and lower city
float h1 = hs.h(floor(m * 3.0));
float grain = hs.h(floor(m * 40.0));
// Zones across the street, from the kerb inwards.
// The bases are plazas: stone laid in rings around the Core instead of asphalt.
float2 toA = m - BaseA.xy, toB = m - BaseB.xy;
float2 toBase = dot(toA, toA) < dot(toB, toB) ? toA : toB;
float baseR = length(toBase), baseEdge = dot(toA, toA) < dot(toB, toB) ? BaseA.z : BaseB.z;
float plaza = street * (1.0 - smoothstep(baseEdge - 0.4, baseEdge + 0.4, baseR));
float ringStep = 1.3, ringAt = baseR / ringStep, ringIndex = floor(ringAt);
float spokes = max(6.0, floor(ringIndex * 4.6 + 6.0));
float around = (atan2(toBase.y, toBase.x) / 6.2831853 + 0.5) * spokes + ringIndex * 0.37;
float slabHash = hs.h(float2(ringIndex, floor(around)));
float plazaJoint = plaza * max(smoothstep(0.03, 0.012, abs(frac(ringAt) - 0.5) * ringStep - (ringStep * 0.5 - 0.03)) , smoothstep(0.035, 0.012, (0.5 - abs(frac(around) - 0.5)) * 6.2831853 * baseR / spokes));
float kerb = street * (1.0 - smoothstep(0.26, 0.30, kd));
float gutter = street * smoothstep(0.26, 0.30, kd) * (1.0 - smoothstep(0.50, 0.54, kd));
float border = street * smoothstep(0.50, 0.54, kd) * (1.0 - smoothstep(Border, Border + 0.04, kd));
float asphalt = street * smoothstep(Border, Border + 0.04, kd) * (1.0 - plaza);
float plazaStone = street * smoothstep(Border, Border + 0.04, kd) * plaza;
float edgeLine = street * smoothstep(0.055, 0.035, abs(kd - Border - 0.22));
float wearNoise = lerp(0.55, 1.0, h1);
float paint = smoothstep(0.47, 0.53, pm.r) * street;
float teamPaint = paint * step(0.5, pm.g);
// Worn paint: flakes of two to six centimetres are thin. (Drawn with the block hash they were squares of 2.5 cm,
// seen in every line at 3840 x 2560.)
float flake = smoothstep(0.36, 0.46, hs.n(m * 24.0) * 0.6 + hs.n(m.yx * 61.0 + 9.1) * 0.4);
float roadPaint = max(paint * (1.0 - step(0.5, pm.g)), edgeLine) * lerp(1.0, 0.35, pm.b) * (0.55 + 0.45 * flake);
// It rains hard: the whole street carries a film, and water stands wherever the surface dips. The map's water
// channel is a height (0.5 = the shoreline, bake_ground_map.py): the shore is drawn here, soft, and broken up by
// the asphalt's grain, which stands out of the shallow edge. Around every pool the ground is soaked (damp).
float wetAll = street * saturate(Wetness) * (1.0 - kerb);
float2 mr = float2(0.8 * m.x - 0.6 * m.y, 0.6 * m.x + 0.8 * m.y);
float shore = (pm.a - 0.5) * 2.0 + (hs.n(mr * 5.0) - 0.5) * 0.40 + (hs.n(mr.yx * 17.0 + 5.3) - 0.5) * 0.26 + (hs.n(m * 46.0) - 0.5) * 0.12;
float water = smoothstep(0.0, 0.32, shore) * wetAll;
float damp = smoothstep(-0.85, 0.08, shore) * wetAll;
// The film breaks up with the asphalt's own large-scale texture.
float film = saturate(dot(Texture2DSample(RoadTex, RoadTexSampler, m / (RoadTile * 2.3) + 0.61).rgb, float3(0.3, 0.5, 0.2)) * 5.0 - 0.15 + grain * 0.2);
// The film's ripples: long across the view, short towards it, in two sizes (45 x 7 cm and 18 x 3 cm), smooth, so
// that they bend a reflection without cutting it into dashes.
float ripple = (hs.n(float2(m.x * 2.2, m.y * 14.0)) - 0.5) * 0.65 + (hs.n(float2(m.x * 5.6 + 3.1, m.y * 34.0)) - 0.5) * 0.35;
// A pool leans further north than the film (PoolLean): at night it is dark water, and what makes it read is the
// neon, the fronts and the lamps in it, so its mirror reaches across the lane for them.
float lean = lerp(Lean, PoolLean, water);
float filmSlope = (ripple * Streak * lerp(1.0, 0.15, water) - lean) * wetAll;
// Repair patches: one rectangle in some cells of a 5 m grid. Joints: a seam across the asphalt every 6 m.
float2 pc = m / 5.0, ci = floor(pc), cf = pc - ci;
float ph = hs.h(ci), ph2 = frac(ph * 91.7), ph3 = frac(ph * 37.3), ph4 = frac(ph * 13.1);
float2 p0 = 0.08 + 0.4 * float2(ph2, ph3), p1 = p0 + 0.14 + 0.36 * float2(ph4, ph2);
float patch = step(0.58, ph) * step(p0.x, cf.x) * step(cf.x, p1.x) * step(p0.y, cf.y) * step(cf.y, p1.y) * asphalt;
float joint = smoothstep(0.03, 0.012, abs(frac(m.x / 14.0 + 0.2) - 0.5) * 14.0) * asphalt * 0.5;
// Manholes: a cast lid in some cells of a 13 m grid, only where the whole lid lies on the asphalt.
float2 gi = floor(m / 13.0);
float gh = hs.h(gi);
float2 lidAt = (gi + 0.2 + 0.6 * float2(frac(gh * 71.3), frac(gh * 29.7))) * 13.0;
float lidKerb = (Texture2DSample(DistMap, DistMapSampler, lidAt / MapSize.xy).r - 0.5) * 16.0;
float2 lidUv = (m - lidAt) / 0.9 + 0.5;
float lid = step(0.45, gh) * step(Border + 0.7, lidKerb) * step(length(m - lidAt), 0.43) * street;
"""

COLOUR = COMMON + """
float3 pave = Texture2DSample(PaveTex, PaveTexSampler, m / PaveTile).rgb;
float3 road = Texture2DSample(RoadTex, RoadTexSampler, m / RoadTile).rgb;
float3 road2 = Texture2DSample(RoadTex, RoadTexSampler, m / (RoadTile * 3.7) + 0.37).rgb;
float lp = dot(pave, float3(0.3, 0.5, 0.2)), lr = dot(road, float3(0.3, 0.5, 0.2)) * (0.6 + 0.8 * dot(road2, float3(0.3, 0.5, 0.2)) * 4.0);
// Off the street (deck, promenade): the delivered texture, its cast reduced.
float3 plain = lerp(float3(lp, lp, lp), pave, Saturation) * PlainTint.rgb;
// On the street: grey stone and asphalt that take their colour from the lights.
float3 cKerb = float3(0.20, 0.20, 0.19) * (0.7 + 0.6 * lp * 4.0) * (0.85 + 0.3 * step(0.5, frac(dot(m, float2(0.5, 0.5)))));
float3 cGutter = float3(0.018, 0.018, 0.02);
float3 cBorder = float3(0.115, 0.108, 0.10) * (0.35 + lp * 7.0);
float3 cAsphalt = float3(0.066, 0.067, 0.070) * (0.45 + lr * 6.0) * (1.0 + 1.1 * pm.b * wearNoise) * (0.9 + 0.2 * grain);
float3 cPlaza = float3(0.15, 0.145, 0.14) * (0.4 + lp * 6.0) * (0.88 + 0.24 * slabHash) * (1.0 - 0.7 * plazaJoint);
float3 c = cKerb * kerb + cGutter * gutter + cBorder * border + cAsphalt * asphalt + cPlaza * plazaStone;
c *= lerp(1.0, 0.5 + 1.1 * ph3, patch);
c *= 1.0 - 0.7 * joint;
float3 lidCol = Texture2DSample(LidTex, LidTexSampler, lidUv).rgb;
float ll = dot(lidCol, float3(0.3, 0.5, 0.2));
c = lerp(c, lerp(float3(ll, ll, ll), lidCol, 0.3) * 1.6, lid);
c = lerp(c, float3(0.62, 0.60, 0.50), roadPaint * 0.85);
float3 teamCol = WP.x < MapSize.x * 50.0 ? TeamA.rgb : TeamB.rgb;
c = lerp(c, teamCol * 0.25, teamPaint);
c = lerp(plain, c, street);
float rough = lerp(PlainRoughness, kerb * 0.55 + gutter * 0.18 + border * (0.26 + 0.25 * lp * 4.0) + asphalt * (0.44 - 0.2 * pm.b * wearNoise + 0.08 * grain) + plazaStone * (0.30 + 0.07 * slabHash - 0.12 * plazaJoint), street);
rough = lerp(rough, 0.62 - 0.3 * ph2, patch);
rough = lerp(rough, 0.12, joint);
rough = lerp(rough, 0.32 + 0.3 * ll * 4.0, lid);
rough = lerp(rough, 0.5, roadPaint * 0.7);
// The film: wet asphalt and stone answer the lamps (roughness 0.13 to 0.32 instead of 0.3 to 0.5) and are darker.
float wetRough = lerp(0.07, 0.20, film) + 0.10 * kerb;
rough = lerp(rough, min(rough, wetRough), street * Wetness * (1.0 - 0.5 * roadPaint));
c = lerp(c, c * 0.80, street * Wetness);
// Soaked ground is darker. Ground under water keeps most of its tone (PoolDark) and is glossy, not a perfect
// mirror (PoolRough): rain keeps the surface moving, and a broad gloss is what takes up the colour of the lamps,
// the fronts and the neon around it; a perfect mirror at this camera shows the black above the roofs.
c *= lerp(1.0, lerp(DampDark, PoolDark, water), damp);
rough = lerp(rough, min(rough, 0.10), damp * 0.6);
rough = lerp(rough, PoolRough, water);
return float4(c, rough);
"""

NORMAL = COMMON + """
// Paving joints as relief from the texture's own brightness (only where the slabs lie), rain rings where water stands.
float e = 0.012;
float2 pu = m / PaveTile;
float a0 = dot(Texture2DSample(PaveTex, PaveTexSampler, pu).rgb, float3(0.33, 0.33, 0.33));
float ax = dot(Texture2DSample(PaveTex, PaveTexSampler, pu + float2(e, 0)).rgb, float3(0.33, 0.33, 0.33));
float ay = dot(Texture2DSample(PaveTex, PaveTexSampler, pu + float2(0, e)).rgb, float3(0.33, 0.33, 0.33));
float2 slope = float2(ax - a0, ay - a0) * 9.0 * (border + (1.0 - street));
float2 rip = hs.rings(m, Time).xy;
// The asphalt's grain breaks a lamp's reflection into a glitter; standing water lies flat.
float2 gq = m * 55.0;
float2 grit = float2(hs.h(floor(gq)) - 0.5, hs.h(floor(gq) + 17.0) - 0.5);
slope += grit * 0.10 * asphalt * (1.0 - water);
// What makes a wet road read from above. The match camera always looks north and down, so a mirror in the road
// would show the black sky above the roofs. Two things a painter of wet streets does, done in the normal:
// - Streak: the film's fine ripples run across the view (east to west), so every lamp, sign and ring is drawn out
//   towards the camera into a streak instead of a dot.
// - Lean: film and pools lean a few degrees to the north, so that they mirror the lit fronts instead of the sky
//   and the masts' lamps land as streaks in the middle of the lane (0.10: a 6 m mast at the kerb mirrors 7 m out).
slope.y += filmSlope;
slope += rip * RainRings * lerp(0.12 + 0.23 * street, 1.0, water);
return normalize(float3(-slope, 1.0));
"""

EMISSIVE = COMMON + """
float3 teamCol = WP.x < MapSize.x * 50.0 ? TeamA.rgb : TeamB.rgb;
float3 glow = teamCol * teamPaint * TeamGlow * (0.75 + 0.25 * flake);
// The sky over a city at night is not black: low cloud, lit from below by the signs, warm over one block and cool
// over the next. The wet road mirrors it wherever no lamp and no front lies in the mirror, so the whole lane reads
// wet and the lit places still stand out. The cloud is a layer 60 m up, fixed over the map; the film's ripples
// and lean bend the mirror as they bend every other reflection; pools mirror it clearly, the film dimly.
// The cloud's picture comes from the mirror as it leans; the ripples and the rain's rings only shift it a little
// (a sky is soft), and a ring's crest catches a little more of it than its trough.
float3 ring = hs.rings(m, Time) * RainRings * lerp(0.25, 1.0, water);
float3 nrm = normalize(float3(0.0, lean * wetAll, 1.0));
float3 toEye = normalize(Cam);
float3 mirror = reflect(-toEye, nrm);
float2 over = m + mirror.xy / max(mirror.z, 0.2) * 60.0 + ripple * float2(1.0, 6.0) * lerp(1.0, 0.15, water) + ring.xy * 5.0;
float2 c1 = over / 21.0, ci1 = floor(c1), cf1 = c1 - ci1; cf1 = cf1 * cf1 * (3.0 - 2.0 * cf1);
float2 c2 = over / 6.5 + 7.3, ci2 = floor(c2), cf2 = c2 - ci2; cf2 = cf2 * cf2 * (3.0 - 2.0 * cf2);
float big = lerp(lerp(hs.h(ci1), hs.h(ci1 + float2(1, 0)), cf1.x), lerp(hs.h(ci1 + float2(0, 1)), hs.h(ci1 + float2(1, 1)), cf1.x), cf1.y);
float small = lerp(lerp(hs.h(ci2), hs.h(ci2 + float2(1, 0)), cf2.x), lerp(hs.h(ci2 + float2(0, 1)), hs.h(ci2 + float2(1, 1)), cf2.x), cf2.y);
float cloud = 0.30 + 0.95 * big * (0.35 + 0.65 * small);
// A pool is a mirror and shows the cloud's own build, lit patches and dark gaps of one to three metres: without
// them a pool is one flat colour and reads as spilt paint.
float wisp = hs.n(over / 2.6 + 11.7) * 0.6 + hs.n(over.yx / 1.1 + 3.9) * 0.4;
cloud *= lerp(1.0, 0.40 + 1.0 * smoothstep(0.30, 0.75, wisp), water);
// A pool leans to the cool side of the sky: a warm pool on a road lit blue reads as mud.
float3 cloudCol = lerp(SkyWarm.rgb, SkyCool.rgb, max(smoothstep(0.25, 0.75, big * 0.6 + small * 0.4), 0.6 * water)) * cloud;
float fresnel = 0.04 + 0.96 * pow(1.0 - saturate(dot(nrm, toEye)), 5.0);
float clear = lerp(FilmSky * (1.0 - film * 0.5), PoolSky, water);     // how clearly this spot mirrors: the film dimly, a pool as a mirror
float crest = max(0.0, 1.0 + ring.z * RingGlint + ripple * RippleSky * (1.0 - water));
// On dark water a ring cannot be a brighter piece of sky: its crest catches the street's light as a thin cool line.
float3 spark = SkyCool.rgb * max(0.0, ring.z) * RingSpark * water;
return glow + (cloudCol * SkyGlow * fresnel * clear * crest + spark * 0.04) * wetAll * (1.0 - roadPaint);
"""


def import_map(name, compression, colour=False):
    """The baked PNG as a linear texture (no sRGB curve; the numbers are distances and masks), or a colour picture."""
    task = unreal.AssetImportTask()
    task.filename = os.path.join(maps_dir, name + ".png")
    task.destination_path = "/Game/Materials/Ground"
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    texture = eal.load_asset("/Game/Materials/Ground/" + name)
    texture.set_editor_property("srgb", colour)
    texture.set_editor_property("compression_settings", compression)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    texture.set_editor_property("never_stream", True)
    eal.save_loaded_asset(texture)
    unreal.log("CYBERLANE_MATERIAL map %s %dx%d" % (name, texture.blueprint_get_size_x(), texture.blueprint_get_size_y()))
    return texture


def ground(dist_map, paint_map, lid_map, width, height, bases):
    path = "/Game/Materials/M_Ground"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset("M_Ground", "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    for flag in ("used_with_nanite", "used_with_instanced_static_meshes"):
        mat.set_editor_property(flag, True)
    mat.set_editor_property("tangent_space_normal", False)
    default_texture = unreal.load_asset("/Engine/EngineResources/DefaultTexture")
    y = [0]

    def source(cls, **props):
        e = mel.create_material_expression(mat, cls, -1400, y[0])
        y[0] += 110
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def scalar(name, value):
        return source(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value)

    def vector(name, r, g, b):
        return source(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(r, g, b, 1))

    def texture(name, asset, sampler):
        return source(unreal.MaterialExpressionTextureObjectParameter, parameter_name=name, texture=asset, sampler_type=sampler)

    colour_sampler, linear_sampler, mask_sampler = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    sources = {
        "WP": source(unreal.MaterialExpressionWorldPosition),
        "Time": source(unreal.MaterialExpressionTime),
        "DistMap": texture("DistMap", dist_map, linear_sampler),
        "PaintMap": texture("PaintMap", paint_map, mask_sampler),
        "PaveTex": texture("BaseColorTexture", default_texture, colour_sampler),
        "RoadTex": texture("RoadTexture", default_texture, colour_sampler),
        "LidTex": texture("LidTexture", lid_map, colour_sampler),
        "MapSize": vector("MapSize", width, height, 0),
        "TeamA": vector("TeamA", 1.0, 0.078, 0.323),      # ff4f9a, linear
        "TeamB": vector("TeamB", 0.686, 0.913, 0.042),    # d8f53a, linear
        "PlainTint": vector("PlainTint", 0.75, 0.78, 0.8),
        "Layout": scalar("Layout", 1.0),
        "Border": scalar("Border", 1.9),
        "PaveTile": scalar("PaveTile", 2.6),
        "RoadTile": scalar("RoadTile", 3.2),
        "Saturation": scalar("Saturation", 0.35),
        "PlainRoughness": scalar("PlainRoughness", 0.42),
        "RainRings": scalar("RainRings", 0.8),
        "Wetness": scalar("Wetness", 1.0),
        "Streak": scalar("Streak", 0.34),
        "RingGlint": scalar("RingGlint", 3.0),
        "RingSpark": scalar("RingSpark", 7.0),
        "PoolLean": scalar("PoolLean", 0.14),
        "RippleSky": scalar("RippleSky", 0.9),
        "FilmSky": scalar("FilmSky", 0.55),
        "PoolSky": scalar("PoolSky", 0.8),
        "DampDark": scalar("DampDark", 0.68),
        "PoolDark": scalar("PoolDark", 0.60),
        "PoolRough": scalar("PoolRough", 0.15),
        "Lean": scalar("Lean", 0.10),
        "SkyGlow": scalar("SkyGlow", 2.2),
        "SkyWarm": vector("SkyWarm", 0.74, 0.62, 0.56),
        "SkyCool": vector("SkyCool", 0.42, 0.55, 0.85),
        "Cam": source(unreal.MaterialExpressionCameraVectorWS),
        "TeamGlow": scalar("TeamGlow", 0.55),
        "BaseA": vector("BaseA", bases[0][0], bases[0][1], bases[0][2]),
        "BaseB": vector("BaseB", bases[1][0], bases[1][1], bases[1][2]),
    }

    def custom(code, x, out):
        c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, 0)
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", out)
        used = [n for n in sources if n in code]
        inputs = []
        for n in used:
            i = unreal.CustomInput()
            i.set_editor_property("input_name", n)
            inputs.append(i)
        c.set_editor_property("inputs", inputs)
        for n in used:
            assert mel.connect_material_expressions(sources[n], "", c, n), n
        return c

    surface = custom(COLOUR, -600, unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    rgb = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -300, 0)
    for k, v in (("r", True), ("g", True), ("b", True), ("a", False)):
        rgb.set_editor_property(k, v)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -300, 150)
    for k, v in (("r", False), ("g", False), ("b", False), ("a", True)):
        rough.set_editor_property(k, v)
    assert mel.connect_material_expressions(surface, "", rgb, "")
    assert mel.connect_material_expressions(surface, "", rough, "")
    mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(custom(NORMAL, -600, unreal.CustomMaterialOutputType.CMOT_FLOAT3), "", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(custom(EMISSIVE, -600, unreal.CustomMaterialOutputType.CMOT_FLOAT3), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log("CYBERLANE_MATERIAL M_Ground")
    return mat


def texture_of(mesh_key):
    mesh = found = None
    for data in registry.get_assets_by_path("/Game/World/" + mesh_key, recursive=True):
        asset = data.get_asset()
        if isinstance(asset, unreal.StaticMesh):
            mesh = asset
        if isinstance(asset, unreal.Texture2D):
            found = asset
    return mesh, found


def instance(name, parent, mesh_key, scalars, road_key=None, maps=None):
    """An instance of M_Ground with the texture the mesh was imported with, assigned to that mesh. `maps` gives
    another map than the parent's its own baked maps, size and bases."""
    path = "/Game/Materials/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = tools.create_asset(name, "/Game/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    mesh, own = texture_of(mesh_key)
    if own:
        mel.set_material_instance_texture_parameter_value(mi, "BaseColorTexture", own)
    if road_key:
        road = texture_of(road_key)[1]
        if road:
            mel.set_material_instance_texture_parameter_value(mi, "RoadTexture", road)
    for k, v in scalars.items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    if maps:
        mel.set_material_instance_texture_parameter_value(mi, "DistMap", maps["dist"])
        mel.set_material_instance_texture_parameter_value(mi, "PaintMap", maps["paint"])
        mel.set_material_instance_vector_parameter_value(mi, "MapSize", unreal.LinearColor(maps["width"], maps["height"], 0, 1))
        for key, base in zip(("BaseA", "BaseB"), maps["bases"]):
            mel.set_material_instance_vector_parameter_value(mi, key, unreal.LinearColor(base[0], base[1], base[2], 1))
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    if mesh:
        mesh.set_material(0, mi)
        eal.save_loaded_asset(mesh)
    unreal.log("CYBERLANE_MATERIAL %s on %s, texture %s" % (name, mesh.get_name() if mesh else None, own.get_name() if own else None))


dist = import_map("T_GroundDist_" + map_id, unreal.TextureCompressionSettings.TC_GRAYSCALE)
# Uncompressed: block compression turns the markings' distance field into steps.
paint = import_map("T_GroundPaint_" + map_id, unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
lid = import_map("T_Manhole", unreal.TextureCompressionSettings.TC_DEFAULT, colour=True)
facts = json.load(open(os.path.join(maps_dir, "ground_%s.json" % map_id)))
bases = (facts["bases"] + [[-1000, -1000, 0], [-1000, -1000, 0]])[:2]
if map_id == "district":
    # District's meshes carry no suffix and its maps are the parent's defaults.
    parent, suffix, maps = ground(dist, paint, lid, facts["width"], facts["height"], bases), "", None
else:
    # Another map (remote.sh ground <map>, after District's): the same material, instances with that map's baked maps
    # on that map's ground meshes (ground_floor_<map>, ...).
    parent = eal.load_asset("/Game/Materials/M_Ground")
    assert parent, "build District's ground first (remote.sh ground): it makes M_Ground"
    suffix, maps = "_" + map_id, {"dist": dist, "paint": paint, "width": facts["width"], "height": facts["height"], "bases": bases}
instance("MI_GroundFloor" + suffix, parent, "ground_floor" + suffix, {"Layout": 1.0}, road_key="ground_street" + suffix, maps=maps)
instance("MI_GroundDeck" + suffix, parent, "ground_deck" + suffix, {"Layout": 0.0, "PaveTile": 6.0, "Saturation": 0.45, "PlainRoughness": 0.5}, maps=maps)
instance("MI_GroundLower" + suffix, parent, "ground_lower" + suffix, {"Layout": 0.0, "PaveTile": 2.6, "Saturation": 0.25, "PlainRoughness": 0.3}, maps=maps)
instance("MI_GroundStreet" + suffix, parent, "ground_street" + suffix, {"Layout": 0.0, "PaveTile": 4.0, "Saturation": 0.25, "PlainRoughness": 0.3}, maps=maps)
