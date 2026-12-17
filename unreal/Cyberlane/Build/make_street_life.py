"""Runs inside the Unreal editor (headless): the materials of the street's life, built in code (Fx.md 1: C++ and
material code, no Niagara).

    make_street_life.py <dir with T_Grate.png>

    M_Steam        wisps from the storm grates, the alley vents and the kitchen flues: cards that face the camera,
                   moved in the vertex stage, torn by a climbing noise, lit by the lights of the street
    M_Grate        the storm grate's cover on the road, from the delivered grate texture
    M_RainSplash   where drops land around the camera's focus: a spark and a ring on the road
    M_Traffic      the light streaks of the traffic below the deck and of the drones over the alley
    M_SignAura     the scanning glow before a freestanding sign

Everything lies below /Game/StreetLife. The layers that draw with them: CyberlaneWorld/Private/Layers/SteamLayer.cpp,
GratesLayer.cpp, RainSplashLayer.cpp, TrafficLayer.cpp, SignAurasLayer.cpp; they write the per-instance numbers
named at each material below. Reference: packages/client/src/game/world/atmosphere/*.ts, world/plates/steam.ts.
"""
import os
import sys

import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
ROOT = "/Game/StreetLife"
source_dir = sys.argv[1] if len(sys.argv) > 1 else ""
F1, F3, F4 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.CustomMaterialOutputType.CMOT_FLOAT4


class Builder:
    """One material: named sources, custom nodes that take the sources their code names, outputs."""

    def __init__(self, name, blend, lit=False, two_sided=True):
        path = ROOT + "/" + name
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        self.name = name
        self.mat = tools.create_asset(name, ROOT, unreal.Material, unreal.MaterialFactoryNew())
        self.mat.set_editor_property("used_with_instanced_static_meshes", True)
        self.mat.set_editor_property("blend_mode", blend)
        self.mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT if lit else unreal.MaterialShadingModel.MSM_UNLIT)
        self.mat.set_editor_property("two_sided", two_sided)
        self.y = 0
        offsets = unreal.WorldPositionIncludedOffsets
        excluded = [getattr(offsets, n) for n in dir(offsets) if "EXCLUDE" in n and "MATERIAL" not in n and "CAMERA" not in n][0]
        self.sources = {
            "Time": self.node(unreal.MaterialExpressionTime),
            "Origin": self.node(unreal.MaterialExpressionObjectPositionWS),
            "Cam": self.node(unreal.MaterialExpressionCameraPositionWS),
            "World": self.node(unreal.MaterialExpressionWorldPosition, world_position_shader_offset=excluded),
            "UV": self.node(unreal.MaterialExpressionTextureCoordinate),
            "Rand": self.node(unreal.MaterialExpressionPerInstanceRandom),
        }

    def node(self, cls, **props):
        e = mel.create_material_expression(self.mat, cls, -1200, self.y)
        self.y += 110
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def data(self, name, index):
        self.sources[name] = self.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=index, const_default_value=0.0)

    def data3(self, name, index):
        self.sources[name] = self.node(unreal.MaterialExpressionPerInstanceCustomData3Vector, data_index=index)

    def scalar(self, name, value):
        self.sources[name] = self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value)

    def vector(self, name, r, g, b, a=1.0):
        self.sources[name] = self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(r, g, b, a))

    def custom(self, code, out):
        c = mel.create_material_expression(self.mat, unreal.MaterialExpressionCustom, -500, self.y)
        self.y += 110
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", out)
        # A source is an input when the code names it as a word.
        import re
        used = [n for n in self.sources if re.search(r"\b%s\b" % n, code)]
        inputs = []
        for n in used:
            i = unreal.CustomInput()
            i.set_editor_property("input_name", n)
            inputs.append(i)
        c.set_editor_property("inputs", inputs)
        for n in used:
            assert mel.connect_material_expressions(self.sources[n], "", c, n), (self.name, n)
        return c

    def out(self, expression, prop):
        assert mel.connect_material_property(expression, "", prop), (self.name, prop)

    def done(self):
        mel.recompile_material(self.mat)
        eal.save_loaded_asset(self.mat)
        unreal.log("CYBERLANE_MATERIAL %s" % self.name)


# ---- steam ---------------------------------------------------------------------------------------------------------
# Per instance (the instance stands at the vent): 0 spread of the opening in metres, 1 rise in metres, 2 phase 0..1,
# 3 variation 0..1, 4..6 the tint of the light below, 7 angle of the grate's slots (radians, map axes), 8 size of
# the billows (1 = a storm grate's), 9 how far the wind carries a billow (1 = the street's).
STEAM_AGE = """
// Uncorrelated per-billow seeds: s1 (stratified by SteamLayer) spreads billows evenly along the grate slots, while
// s2..s4 vary lifetime, curl, size and drift independently so puffs never clump into bimodal knots.
float s1 = Vary;
float s2 = frac(Vary * 17.31 + Phase * 31.17);
float s3 = frac(Vary * 43.73 + Phase * 13.41);
float s4 = frac(Vary * 71.19 + Phase * 53.83);
// Calm, heavy lifetime (8.1 to 9.5 s) in a narrow speed band so overlapping billows rise together steadily.
float rate = 0.105 + 0.019 * s2;
float phaseTime = Time * rate + Phase;
float age = frac(phaseTime);
float cycle = fmod(floor(phaseTime), 23.0);
"""
STEAM_MOVE = STEAM_AGE + """
// One billow: leaves the grate slots slender, rises calmly, swells as it cools, and bends into a coherent slow night
// breeze shared across the plume (no nervous per-card wiggle and no velocity kink near the road).
float grow = age * (1.22 - 0.22 * age);
float radius = (0.16 + (0.48 + 0.24 * s3) * grow) * Size * 100.0;
float2 slot = float2(cos(Slots), sin(Slots)), across = float2(-slot.y, slot.x);
float3 c = Origin;
float along = (s1 * 2.0 - 1.0) * 0.85;
float side = (s4 * 2.0 - 1.0) * 0.22;
c.xy += (slot * along + across * side) * Spread * 100.0;
// Slow coherent breeze wave per vent (period ~15 s) travelling gently upward through the rising vapor.
float ventPhase = dot(Origin.xy * 0.0013, float2(1.7, 2.9));
float gustAcross = sin(fmod(Time * 0.42, 6.2831853) - age * 2.4 + ventPhase);
float gustAlong = cos(fmod(Time * 0.28, 6.2831853) - age * 1.7 + ventPhase * 1.7);
float2 windDir = float2(0.95, 0.22);
float2 windSide = float2(-0.22, 0.95);
float drift = age * age * (1.15 + 0.35 * s4) * Wind * 100.0;
c.xy += windDir * (drift + gustAlong * 12.0 * age * Wind);
c.xy += windSide * (gustAcross * 16.0 * age * Wind);
// Smooth buoyant climb with no kink: wells gently out of the slots and carries up to Rise metres.
float climb = age * (0.90 + 0.10 * age);
c.z = Origin.z + 10.0 * Size + Rise * 100.0 * climb;
float3 toCam = normalize(Cam - c);
float3 right = normalize(cross(float3(0.0, 0.0, 1.0), toCam));
float3 up = cross(toCam, right);
float2 corner = UV * 2.0 - 1.0;
return c + (right * corner.x + up * corner.y * 1.26) * radius - World;
"""
STEAM_LOOK = STEAM_AGE + """
// Soft billowing cloud driven strictly by bounded age in [0, 1] (never by rotating unbounded time), so its gentle
// unfurling speed stays identical from 10 s to 10,000 s with zero boiling, flicker or popping.
float2 p = UV * 2.0 - 1.0;
float rad2 = dot(p, p);
float seed = s4 * 37.0 + Phase * 11.0 + cycle * 5.73;
// Slow lazy curl around card centre (~31 deg over the ~8.8 s life), applied only to bounded card coordinates.
float roll = (s3 > 0.5 ? 1.0 : -1.0) * 0.55 * age;
float cs = cos(roll), sn = sin(roll);
float2 q = float2(p.x * cs - p.y * sn, p.x * sn + p.y * cs);
// Slow upward internal billow drift bounded by age so cloud folds unfurl calmly as the vapor climbs.
float2 w = (q * 1.15 + float2(0.18 * (s2 - 0.5), -0.95) * age) * 1.88 + float2(seed, seed * 0.67);
// Three smooth octaves of curved waves: medium-scale billowing folds with soft wispy tendrils, no lattice shards and
// no high-frequency static that clashes with temporal anti-aliasing.
float cloud = 0.0;
float amp = 0.56;
float ampSum = 0.0;
for (int o = 0; o < 3; o++) {
  float2 warp = 0.38 * float2(sin(w.y * 1.12 + seed * 0.5 + o * 2.1), cos(w.x * 1.04 - seed * 0.4 + o * 1.9));
  w += warp;
  cloud += amp * (0.5 + 0.5 * sin(w.x) * cos(w.y));
  ampSum += amp;
  w = float2(w.x * 0.8 - w.y * 0.6, w.x * 0.6 + w.y * 0.8) * 1.65 + float2(2.3, 1.7);
  amp *= 0.50;
}
cloud /= ampSum;
// Feather-soft radial envelope: genuinely see-through at the edges with no round blob halo or card silhouette.
float radial = saturate(1.0 - rad2);
float body = radial * radial;
// Soft organic billows near the grate that break gradually into airy wisps as they rise and cool in the wind.
float breakup = lerp(0.28, 0.64, smoothstep(0.05, 0.92, age));
float wisp = smoothstep(breakup - 0.20, breakup + 0.24, cloud * (0.52 + 0.60 * radial));
float density = body * wisp;
// Continuous zero-pop life envelope: smooth ~1.3 s ramp-in out of the slots, long airy dissolve downwind.
float fadeIn = smoothstep(0.0, 0.15, age);
float fadeOut = 1.0 - smoothstep(0.16, 1.0, age);
fadeOut = fadeOut * fadeOut;
float life = fadeIn * fadeOut;
// Lit gently from below by the drain tint, cooling to rainy-night slate as it climbs into the street lights.
float3 glow = lerp(Tint * 0.22 + float3(0.14, 0.17, 0.22), float3(0.18, 0.23, 0.31), smoothstep(0.12, 0.82, age));
return float4(glow * Glow, saturate(density * life * Opacity));
"""


def steam():
    b = Builder("M_Steam", unreal.BlendMode.BLEND_TRANSLUCENT, lit=True)
    # The lights of the street reach the steam through the translucency volume: a billow beside a neon mast takes its colour.
    b.mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    for name, index in (("Spread", 0), ("Rise", 1), ("Phase", 2), ("Vary", 3), ("Slots", 7), ("Size", 8), ("Wind", 9)):
        b.data(name, index)
    b.data3("Tint", 4)
    b.scalar("Opacity", 0.26)
    b.scalar("Glow", 0.16)
    b.vector("Body", 0.52, 0.56, 0.62)
    b.out(b.custom(STEAM_MOVE, F3), unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    look = b.custom(STEAM_LOOK, F4)
    rgb = b.node(unreal.MaterialExpressionComponentMask, r=True, g=True, b=True, a=False)
    alpha = b.node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=False, a=True)
    assert mel.connect_material_expressions(look, "", rgb, "") and mel.connect_material_expressions(look, "", alpha, "")
    # No card cuts a seam into a wall or the road: it fades out softly over the last 40 cm before what stands behind it.
    fade = b.node(unreal.MaterialExpressionDepthFade, fade_distance_default=40.0)
    assert mel.connect_material_expressions(alpha, "", fade, "Opacity")
    b.out(b.sources["Body"], unreal.MaterialProperty.MP_BASE_COLOR)
    b.out(rgb, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    b.out(fade, unreal.MaterialProperty.MP_OPACITY)
    rough = b.node(unreal.MaterialExpressionConstant, r=1.0)
    b.out(rough, unreal.MaterialProperty.MP_ROUGHNESS)
    b.done()


# ---- the storm grate's cover ----------------------------------------------------------------------------------------
# Projected flush onto the road as a deferred decal (GratesLayer.cpp) so it shares the wet road's rain-rippled normal
# and sits embedded in the asphalt rather than floating as a bright card above it. World-space grime, rust and wet
# variation break up the iron so every lid reads as quiet wet street furniture, never as something to click.
# Note: MP_SPECULAR MUST stay unconnected (world default 0.5): M_FigureToon marks figures/structures in (0.06, 0.40).
GRATE_COMMON = """
struct Fn {
  float h(float2 p) { float3 q = frac(float3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
  float n(float2 x) {
    float2 i = floor(x), f = frac(x); f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(h(i), h(i + float2(1, 0)), f.x), lerp(h(i + float2(0, 1)), h(i + float2(1, 1)), f.x), f.y);
  }
};
Fn fn;
// Deferred decals map UV.y along decal +Y (grate width) and 1 - UV.x along decal +Z (grate depth).
float2 u = float2(UV.y, 1.0 - UV.x);
float2 m = World.xy / 100.0;
float big = fn.n(m * 0.85);
float mid = fn.n(m * 4.3 + 7.1);
float fine = fn.n(m * 23.0 + 19.3);
float3 tex = Texture2DSample(GrateTex, GrateTexSampler, u).rgb;
float lum = dot(tex, float3(0.30, 0.50, 0.20));
float ridge = smoothstep(0.008, 0.085, lum);
float grime = saturate(big * 0.65 + mid * 0.55 - 0.22);
float rust = smoothstep(0.62, 0.84, mid * 0.7 + fine * 0.3) * ridge;
// Keep the cast-iron frame straight while feathering the recessed seam softly into the wet road.
float2 edgeD = min(u, 1.0 - u);
float edgeMask = smoothstep(0.0, 0.025, edgeD.x) * smoothstep(0.0, 0.055, edgeD.y);
float rimSeam = smoothstep(0.0, 0.065, edgeD.x) * smoothstep(0.0, 0.12, edgeD.y);
"""

GRATE_COLOUR = GRATE_COMMON + """
// Strip the texture's cool blue cast and compress its baked edge highlights so the wet cast iron stays darker than the
// lit border stone and blends into the asphalt's neutral palette (same treatment as M_Ground's manhole lids).
float3 neutral = lerp(float3(lum, lum, lum), tex, 0.16);
float3 iron = neutral / (1.0 + lum * 11.0);
float3 bar = iron * 0.46 * (0.80 + 0.34 * fine);
bar = lerp(bar, float3(0.012, 0.012, 0.013), grime * 0.52);
bar = lerp(bar, float3(0.036, 0.018, 0.010) * (0.75 + 0.45 * fine), rust * 0.44);
bar *= lerp(0.55, 1.0, rimSeam);
float3 slot = float3(0.004, 0.004, 0.005);
float3 col = lerp(slot, bar, ridge);
// Subtle grit/dust creeping over the outer frame so the seam looks worn into the asphalt.
float dust = (1.0 - rimSeam) * saturate(mid * 0.65 + fine * 0.35 - 0.35) * 0.45;
float op = lerp(0.92, 0.85, ridge) * edgeMask * (1.0 - dust);
return float4(col, op);
"""

GRATE_SURFACE = GRATE_COMMON + """
// x: roughness, y: metallic. Wet dirty cast iron under a rain film is mostly dielectric with damp sheen matching the
// surrounding road while avoiding bright glare under shop spotlights; open drain slots stay matte.
float puddle = smoothstep(0.35, 0.68, big * 0.6 + mid * 0.4);
float barRough = lerp(0.34, 0.20, puddle);
barRough = lerp(barRough, 0.54, saturate(grime * 0.55 + rust * 0.65));
float rough = lerp(0.94, barRough, ridge);
float metal = ridge * 0.06 * (1.0 - grime * 0.65) * (1.0 - rust);
return float3(rough, metal, 0.0);
"""


def grate(texture):
    path = ROOT + "/M_Grate"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset("M_Grate", ROOT, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    # Normal and Specular stay unconnected: Normal preserves M_Ground's rain ripples and streaks; Specular stays at the
    # world default 0.5 so M_FigureToon never mistakes a grate pixel for a figure or structure.
    sources = {
        "UV": mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1200, 0),
        "World": mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1200, 120),
        "GrateTex": mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -1200, 260),
    }
    sources["GrateTex"].set_editor_property("parameter_name", "GrateTexture")
    sources["GrateTex"].set_editor_property("texture", texture)
    sources["GrateTex"].set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    def custom(code, out, y):
        c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -650, y)
        c.set_editor_property("code", code)
        c.set_editor_property("output_type", out)
        inputs = []
        for n in ("UV", "World", "GrateTex"):
            i = unreal.CustomInput()
            i.set_editor_property("input_name", n)
            inputs.append(i)
        c.set_editor_property("inputs", inputs)
        for n in ("UV", "World", "GrateTex"):
            assert mel.connect_material_expressions(sources[n], "", c, n), ("M_Grate", n)
        return c

    def mask(src, y, r=False, g=False, b=False, a=False):
        m = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -300, y)
        m.set_editor_property("r", r)
        m.set_editor_property("g", g)
        m.set_editor_property("b", b)
        m.set_editor_property("a", a)
        assert mel.connect_material_expressions(src, "", m, "")
        return m

    col_op = custom(GRATE_COLOUR, F4, 0)
    surf = custom(GRATE_SURFACE, F3, 240)
    assert mel.connect_material_property(mask(col_op, 0, r=True, g=True, b=True), "", unreal.MaterialProperty.MP_BASE_COLOR)
    assert mel.connect_material_property(mask(col_op, 110, a=True), "", unreal.MaterialProperty.MP_OPACITY)
    assert mel.connect_material_property(mask(surf, 220, r=True), "", unreal.MaterialProperty.MP_ROUGHNESS)
    assert mel.connect_material_property(mask(surf, 330, g=True), "", unreal.MaterialProperty.MP_METALLIC)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    unreal.log("CYBERLANE_MATERIAL M_Grate")


# ---- rain splashes ---------------------------------------------------------------------------------------------------
# No per-instance numbers: every quad draws its place from its instance's random number. Parameter SplashFocus:
# the point on the road the camera looks at (cm), set each frame by the layer's actor.
SPLASH_CLOCK = """
float s1 = frac(Rand * 7.13 + 0.31), s2 = frac(Rand * 91.7 + 0.17);
// Every drop lands, lives for a third of a second and lands again somewhere else (atmosphere/rain.ts).
float clock = Time * (2.6 + s1) + s2 * 17.0;
float landing = floor(clock), age = frac(clock);
"""
SPLASH_MOVE = SPLASH_CLOCK + """
struct Rnd { float At(float2 p) { p = frac(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return frac(p.x * p.y); } };
Rnd R;
float2 box = float2(4600.0, 3200.0);
float2 at = float2(R.At(float2(s1 * 91.0, landing)), R.At(float2(landing, s2 * 57.0))) * box;
float2 centre = SplashFocus.xy + (frac((at - SplashFocus.xy) / box) - 0.5) * box;
float2 corner = UV * 2.0 - 1.0;
return float3(centre + corner * 25.0, 3.0) - World;
"""
SPLASH_LOOK = SPLASH_CLOCK + """
// A spark for the first 30 % of its life, then a ring that grows to 0.23 m and thins out.
float r = length(UV * 2.0 - 1.0);
float spark = exp(-r * r * 90.0) * (1.0 - smoothstep(0.0, 0.3, age));
float off = r - (0.12 + 0.8 * age);
float ring = exp(-off * off * 420.0) * (1.0 - age) * (1.0 - age);
return SplashColour.rgb * (spark * 0.9 + ring * 0.5) * (0.55 + 0.9 * s1);
"""


def rain_splash():
    b = Builder("M_RainSplash", unreal.BlendMode.BLEND_ADDITIVE)
    b.vector("SplashFocus", 0, 0, 0, 0)
    b.vector("SplashColour", 0.56 * 0.5, 0.78 * 0.5, 1.0 * 0.5)
    b.out(b.custom(SPLASH_MOVE, F3), unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    b.out(b.custom(SPLASH_LOOK, F3), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    b.done()


# ---- traffic below ---------------------------------------------------------------------------------------------------
# Per instance (the instance stands at the west end of its run): 0 span in metres, 1 speed m/s, 2 direction (+1 east,
# -1 west), 3 length of the streak in metres, 4 phase 0..1, 5..7 colour.
TRAFFIC_MOVE = """
float t = frac(Phase + Time * (Speed / max(Span, 1.0)) * Dir);
float2 corner = UV * 2.0 - 1.0;
return Origin + float3((t * Span + corner.x * 0.5 * Length) * 100.0, corner.y * Width * 50.0, 0.0) - World;
"""
TRAFFIC_LOOK = """
// A head light with a tail behind it (atmosphere/distantTraffic.ts).
float u = Dir > 0.0 ? UV.x : 1.0 - UV.x;
float ahead = (u - 0.88) * 10.0, off = UV.y - 0.5;
float head = exp(-ahead * ahead) * exp(-off * off * 20.25);
float tail = smoothstep(0.0, 0.88, u) * (1.0 - smoothstep(0.88, 1.0, u)) * exp(-off * off * 27.04);
float a = head * 1.15 + tail * 0.55;
return lerp(Colour, float3(1.0, 0.98, 0.94), head * 0.65) * a * 1.4 * Strength;
"""


def traffic():
    b = Builder("M_Traffic", unreal.BlendMode.BLEND_ADDITIVE)
    for name, index in (("Span", 0), ("Speed", 1), ("Dir", 2), ("Length", 3), ("Phase", 4)):
        b.data(name, index)
    b.data3("Colour", 5)
    b.scalar("Strength", 3.0)
    b.scalar("Width", 0.34)
    b.out(b.custom(TRAFFIC_MOVE, F3), unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    b.out(b.custom(TRAFFIC_LOOK, F3), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    b.done()


# ---- sign auras ------------------------------------------------------------------------------------------------------
# Per instance (the instance stands at the card's middle): 0 width in metres, 1 height in metres, 2 the sign's yaw
# (radians, browser), 3 seed 0..1, 4..6 colour.
AURA_MOVE = """
float2 corner = UV * 2.0 - 1.0;
float3 right = float3(cos(Yaw), -sin(Yaw), 0.0);
return Origin + (right * corner.x * Wide + float3(0.0, 0.0, 1.0) * corner.y * Tall) * 50.0 - World;
"""
AURA_LOOK = """
// Scan lines that climb the sign and a slow pulse (atmosphere/holoAuras.ts); it hums, it never flickers.
float2 p = (UV * 2.0 - 1.0) * float2(1.25, 1.15);
float glow = exp(-dot(p, p) * 2.6);
float scan = 0.88 + 0.12 * sin(UV.y * 36.0 - Time * 5.2 + Seed * 10.0);
float pulse = 0.92 + 0.08 * sin(Time * 2.1 + Seed * 6.283);
return Colour * glow * scan * pulse * 0.15 * Strength;
"""


def sign_aura():
    b = Builder("M_SignAura", unreal.BlendMode.BLEND_ADDITIVE)
    for name, index in (("Wide", 0), ("Tall", 1), ("Yaw", 2), ("Seed", 3)):
        b.data(name, index)
    b.data3("Colour", 4)
    b.scalar("Strength", 1.0)
    b.out(b.custom(AURA_MOVE, F3), unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    b.out(b.custom(AURA_LOOK, F3), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    b.done()


def import_texture(name):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(source_dir, name + ".png")
    task.destination_path = ROOT
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    texture = eal.load_asset(ROOT + "/" + name)
    texture.set_editor_property("srgb", True)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    eal.save_loaded_asset(texture)
    unreal.log("CYBERLANE_MATERIAL texture %s %dx%d" % (name, texture.blueprint_get_size_x(), texture.blueprint_get_size_y()))
    return texture


steam()
rain_splash()
traffic()
sign_aura()
if source_dir and os.path.exists(os.path.join(source_dir, "T_Grate.png")):
    grate(import_texture("T_Grate"))
else:
    unreal.log_warning("CYBERLANE_MATERIAL M_Grate skipped: no T_Grate.png in '%s'" % source_dir)
unreal.log("CYBERLANE_STREET_LIFE_DONE")
