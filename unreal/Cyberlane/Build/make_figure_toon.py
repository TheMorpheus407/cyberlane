"""Runs inside the Unreal editor (headless): the drawn look of the figures, built in code.

    remote.sh py make_figure_toon.py

M_FigureToon is a post-process material (before depth of field, so before temporal upscaling and bloom) that
redraws every pixel a figure covers. A figure is whatever is drawn with the figures' own material parents
(M_Figure and its two instances, built here from the project's glTF parents). They carry the figure's mark in
the G-buffer's specular value, which the world's materials leave at 0.5 and which a figure does not need (its
highlights are drawn by this pass): the parameter RimStrength, 0.10 team A, 0.20 team B, 0.30 no team, 0.05 more
for a structure. Tried before and dropped: the engine's custom depth pass (the usual mark) took the
build machine's GPU down as soon as a skinned mesh was drawn into it (Xid 13 and 31); the subsurface shading
model as a mark drew the figures white; the clear-coat model's data cannot be wired from a script.

What it does, per figure pixel:
- Light in bands. The light that really reached the pixel (scene colour over base colour: every lamp, every
  shadow, the figure's own shadow on itself) is cut into a lit band, a shade band and a core shade with hard
  edges. The lit band keeps the light's hue; the shade is tinted (ShadeColour), never grey.
- Highlights as shapes: a Blinn lobe towards the key light, cut hard, on smooth surfaces only.
- A rim on the edges that face up and away from the camera, cut hard, in the team's colour.
- Ink: a line wherever a figure's surface stands in front of what is behind it (the outline, an arm before the
  chest), and a thinner one along sharp creases. Its width is a world width, clamped in pixels, so it holds at
  the match camera and in a close view.
Self-lit parts (eyes, lamps, screens) pass through as they are.
"""
import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

CODE = """
struct Fn {
  float hash(float3 q) {
    q = frac(q * float3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yxz + 33.33);
    return frac((q.x + q.y) * q.z);
  }
  float noise(float3 x) {
    float3 i = floor(x), f = frac(x);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(lerp(hash(i), hash(i + float3(1, 0, 0)), f.x), lerp(hash(i + float3(0, 1, 0)), hash(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(hash(i + float3(0, 0, 1)), hash(i + float3(1, 0, 1)), f.x), lerp(hash(i + float3(0, 1, 1)), hash(i + float3(1, 1, 1)), f.x), f.y), f.z);
  }
  float fbm3(float3 x) {
    return noise(x) * 0.54 + noise(x * 2.13 + 7.1) * 0.30 + noise(x * 4.37 + 13.7) * 0.16;
  }
};
Fn fn;

float2 uv = GetDefaultSceneTextureUV(Parameters, PPI_PostProcessInput0);
float2 px = View.BufferSizeAndInvSize.zw;
// Every read of a neighbour stays inside the view. The G-buffer is fetched by pixel, and a fetch outside the
// buffer is undefined on Vulkan: it took the graphics card down now and then (NVIDIA Xid 31, 2026-11-24).
float2 uvMin = (View.ViewRectMin.xy + 1.5) * px, uvMax = (View.ViewRectMin.xy + View.ViewSizeAndInvSize.xy - 1.5) * px;
#define INSIDE(v) clamp(v, uvMin, uvMax)
uv = INSIDE(uv);
float4 src = SceneTextureLookup(uv, PPI_PostProcessInput0, false);
float sd = SceneTextureLookup(uv, PPI_SceneDepth, false).r;
float mark = abs(SceneTextureLookup(uv, PPI_ShadingModelID, false).r - 1.0) < 0.5 ? SceneTextureLookup(uv, PPI_Specular, false).r : 0.0;
bool fig = mark > 0.06 && mark < 0.40;
float3 N = normalize(SceneTextureLookup(uv, PPI_WorldNormal, false).xyz);
float3 V = normalize(Parameters.CameraVector);
// Screen-plane world basis (Unreal Z-up: +uv.x is right, +uv.y is down) for geometric edge and crevice curvature.
float3 camRight = normalize(cross(V, float3(0.0, 0.0, 1.0)) + float3(1e-5, 0.0, 0.0));
float3 camDown = normalize(cross(V, camRight));
float pre = 1.0;   // Key is in the units of the pass's input (the look's exposure is manual and fixed)

// ---- ink & geometric curvature ------------------------------------------------------------------------------
float pixelsPerCm = View.ViewToClip[1][1] * View.ViewSizeAndInvSize.y * 0.5 / max(sd, 1.0);
float scale = View.ViewSizeAndInvSize.y / 1440.0;
float w = clamp(InkWidth * pixelsPerCm, InkMinPx * scale, InkMaxPx * scale);
float lateral = w / pixelsPerCm;
float thr = max(4.0, lateral * 5.0);
float ink = 0.0, crease = 0.0, curvSum = 0.0;
float inkMark = mark;
for (int i = 0; i < 8; i++) {
  float a = i * 0.7853982;
  float ca = cos(a), sa = sin(a);
  float2 o = float2(ca, sa) * w * px;
  float nmark = abs(SceneTextureLookup(INSIDE(uv + o), PPI_ShadingModelID, false).r - 1.0) < 0.5 ? SceneTextureLookup(INSIDE(uv + o), PPI_Specular, false).r : 0.0;
  if (nmark > 0.06 && nmark < 0.40) {
    float nd = SceneTextureLookup(INSIDE(uv + o), PPI_SceneDepth, false).r;
    float edge = smoothstep(thr, thr * 1.6, sd - nd);
    if (edge > ink) { ink = edge; inkMark = nmark; }
    if (fig) {
      float3 Nn = normalize(SceneTextureLookup(INSIDE(uv + o * 0.6), PPI_WorldNormal, false).xyz);
      crease = max(crease, 1.0 - dot(N, Nn));
      if (abs(nd - sd) < thr * 2.0) {
        float3 d = camRight * ca + camDown * sa;
        curvSum += dot(Nn - N, d);
      }
    }
  }
}
crease = fig ? smoothstep(CreaseFrom, CreaseFrom + 0.25, crease) * CreaseStrength : 0.0;
float convex = saturate(curvSum * 0.125);
float concave = saturate(-curvSum * 0.125);

float3 result = src.rgb;
float3 inkBase = InkColour.rgb;
if (fig) {
  float3 base = SceneTextureLookup(uv, PPI_BaseColor, false).rgb;
  float rough = SceneTextureLookup(uv, PPI_Roughness, false).r;
  float metal = SceneTextureLookup(uv, PPI_Metallic, false).r;
  float3 S = src.rgb / pre;
  // Metal has no diffuse answer; its base colour is drawn as paint would be.
  float3 paint = max(base, 0.03) * lerp(1.0, MetalLift, metal);
  float markHere = mark;
  float3 teamHere = markHere < 0.175 ? TeamA.rgb : markHere < 0.275 ? TeamB.rgb : Neutral.rgb;
  bool built = frac(markHere * 10.0 + 0.25) > 0.5;
  float3 wp = WP / 100.0;
  float detail = fn.fbm3(wp * 4.5 + float3(3.1, 7.4, 1.9));
  float grain = fn.noise(wp * 22.0 + float3(5.3, 1.7, 9.2));
  float micro = fn.noise(wp * 54.0);
  float structGloss = 0.0, structMetal = 0.0, structWet = 0.0, structEdge = 0.0, structWhite = 0.0;
  if (built) {
    // Holdfast structure (Core, Gate, Node): crisp machined gunmetal, painted ivory ceramic armour plates,
    // safety-orange hazard markings and dark joints. Weathering belongs where water and service wear actually
    // hit — convex edges, recessed seams, anchor feet and rain-slick upper surfaces — never a smear over the hull.
    float mx = max(paint.r, max(paint.g, paint.b));
    float mn = min(paint.r, min(paint.g, paint.b));
    float chroma = mx - mn;
    float lum = dot(paint, float3(0.3, 0.5, 0.2));
    // Holdfast safety-orange chevrons and warm bronze guards stay authentic rather than being smeared over.
    float hazard = smoothstep(0.10, 0.26, chroma) * smoothstep(0.14, 0.34, paint.r);
    float whitePlate = smoothstep(0.24, 0.44, lum) * (1.0 - hazard);
    float recess = (1.0 - smoothstep(0.025, 0.055, mx)) * (1.0 - hazard);
    float gunmetal = saturate(1.0 - whitePlate - recess - hazard);

    // Keep white ceramic plates crisp ivory in night lighting, give gunmetal a cool industrial steel cast.
    paint = lerp(paint, paint * (StructureWhite / max(lum, 0.01)) * float3(0.97, 0.985, 1.00), smoothstep(StructureWhite, StructureWhite + 0.25, lum) * whitePlate);
    paint *= lerp(float3(1.0, 1.0, 1.0), float3(0.88, 0.95, 1.08), gunmetal * 0.65);
    paint *= lerp(1.0, 0.88, hazard);

    // 1. Edges: crisp chipped paint and brushed bare steel along convex armour bevels and corners.
    float chipMask = smoothstep(0.24, 0.64, detail * 0.50 + grain * 0.34 + micro * 0.16);
    float edgeWear = smoothstep(0.040, 0.175, convex) * chipMask * StructureWear;
    float3 steelEdge = float3(0.42, 0.47, 0.55) * (0.85 + 0.30 * micro);
    float3 chipPrimer = float3(0.11, 0.13, 0.17) * (0.85 + 0.30 * grain);
    paint = lerp(paint, steelEdge, edgeWear * gunmetal * 0.62);
    paint = lerp(paint, chipPrimer, edgeWear * whitePlate * 0.46);
    paint = lerp(paint, chipPrimer, edgeWear * hazard * 0.22);
    // Subtle crisp enamel grain keeps broad ivory plates tactile without ever muddying them.
    paint *= 1.0 - (0.045 * (1.0 - detail) + 0.035 * (1.0 - grain)) * whitePlate * StructureWear;

    // 2. Crevices and overhangs: cool oily soot tucked cleanly inside inner seams and undersides.
    float crevice = smoothstep(0.030, 0.165, concave) * (0.65 + 0.35 * grain);
    float overhang = smoothstep(0.06, 0.62, -N.z) * (0.55 + 0.45 * detail);
    float seamGrime = saturate(crevice * 0.78 + overhang * 0.42) * StructureWear;
    paint = lerp(paint, float3(0.018, 0.022, 0.032), seamGrime * 0.68);

    // 3. Feet: crisp two-zone road-splash grounding at the anchor base and tight oxide only inside low foot joints.
    float footBreak = smoothstep(0.24, 0.68, grain * 0.55 + detail * 0.45);
    float footLow = exp(-max(wp.z, 0.0) / 0.28) * (0.42 + 0.58 * footBreak);
    float footMist = exp(-max(wp.z, 0.0) / 0.72) * (0.35 + 0.65 * footBreak) * 0.36;
    float footGrime = saturate(footLow + footMist) * StructureWear;
    paint = lerp(paint, float3(0.022, 0.026, 0.033), footGrime * 0.62);
    float footRust = exp(-max(wp.z, 0.0) / 0.26) * (0.25 + 0.75 * crevice) * smoothstep(0.58, 0.78, detail * 0.50 + grain * 0.50) * (1.0 - hazard) * StructureWear;
    paint = lerp(paint, float3(0.14, 0.052, 0.020) * (0.8 + 0.4 * micro), footRust * 0.42);

    // 4. Under the rain: wet sheen on upward surfaces and crisp triplanar rainwater streaks down side walls.
    float rainUp = smoothstep(0.15, 0.85, N.z);
    float wetSheen = rainUp * (0.55 + 0.45 * smoothstep(0.30, 0.68, detail));
    float2 wBlend = N.xy * N.xy;
    wBlend /= max(wBlend.x + wBlend.y, 1e-4);
    float streakX = fn.noise(float3(wp.y * 16.0, wp.z * 1.1, 2.3)) * 0.58 + fn.noise(float3(wp.y * 38.0, wp.z * 2.5, 5.1)) * 0.42;
    float streakY = fn.noise(float3(wp.x * 16.0, wp.z * 1.1, 8.7)) * 0.58 + fn.noise(float3(wp.x * 38.0, wp.z * 2.5, 1.3)) * 0.42;
    float streak = streakX * wBlend.x + streakY * wBlend.y;
    float sideWall = 1.0 - saturate(abs(N.z) * 1.35);
    float rainTrail = smoothstep(0.60, 0.78, streak) * smoothstep(0.32, 0.72, detail * 0.60 + grain * 0.40) * sideWall * StructureWear;
    paint *= 1.0 - wetSheen * 0.15 - rainTrail * 0.20;

    structMetal = saturate(gunmetal * 0.85 + edgeWear * 0.6);
    structWet = saturate(wetSheen + rainTrail * 0.95);
    structEdge = edgeWear;
    structWhite = whitePlate;
    structGloss = saturate(gunmetal * 0.56 + whitePlate * 0.38 + hazard * 0.45 + structWet * 0.40 + edgeWear * 0.36 - seamGrime * 0.48 - footGrime * 0.38);
  } else {
    // A figure has walked the wet street: its feet and hems are dull with it.
    float mud = exp(-max(wp.z, 0.0) / 0.22) * (0.45 + 0.55 * detail) * FigureDirt;
    paint = lerp(paint, float3(0.05, 0.047, 0.045), saturate(mud));
  }
  float3 E = S / max(base, 0.015);
  float El = dot(E, float3(0.3, 0.5, 0.2));
  float t = lerp(El, El * 0.6 + Key * 0.4, metal) / Key;
  // A pale paint needs more shade to keep its form: its edge between light and shade lies further into the light.
  float pale = smoothstep(0.35, 0.85, dot(paint, float3(0.3, 0.5, 0.2)));
  float lit = smoothstep(Edge + PaleEdge * pale - Soft, Edge + PaleEdge * pale + Soft, t);
  float core = smoothstep(CoreEdge - Soft, CoreEdge + Soft, t);
  float tintAmt = built ? LightTint * lerp(1.0, 0.68, structWhite) : LightTint;
  float3 hue = min(lerp(float3(1, 1, 1), E / max(El, 1e-4), tintAmt), 2.2);
  float3 shadeTint = ShadeColour.rgb * lerp(float3(1, 1, 1), hue, 0.35);
  float level = lerp(lerp(CoreLevel, ShadeLevel, core) * lerp(1.0, PaleShade, pale), LitLevel * lerp(1.0, PaleLit, pale), lit);
  shadeTint = lerp(shadeTint, shadeTint * float3(0.80, 0.86, 1.08), pale);
  // Machined gunmetal falls into a cool steel-blue shade rather than flat grey.
  if (built) shadeTint = lerp(shadeTint, shadeTint * float3(0.76, 0.86, 1.14), structMetal * 0.55);
  float3 tint = lerp(shadeTint, hue, lit);
  // The shade keeps its saturation: the base colour is pushed away from grey there.
  float bl = dot(paint, float3(0.3, 0.5, 0.2));
  float3 shadePaint = max(lerp(float3(bl, bl, bl), paint, ShadeSaturation), 0.0);
  float3 toon = lerp(shadePaint, paint, lit) * tint * level * Key * lerp(1.0, clamp(t, 0.6, 1.6), Follow);
  // Highlight: a hard shape towards the key light on smooth surfaces.
  float3 H = normalize(normalize(KeyDir.xyz) + V);
  // The delivered figures are matte throughout (roughness 1), so the shape's size is the look's, sharper on smooth parts.
  // Structures derive crisp specular response from painted ceramic, machined gunmetal, bare edges and rain wetness.
  float effRough = built ? saturate(1.0 - structGloss * 0.82) : saturate(rough);
  float lobe = pow(saturate(dot(N, H)), HighlightPower * lerp(3.0, 1.0, effRough));
  float shine = smoothstep(0.46, 0.54, lobe) * lit;
  float3 specCol = lerp(float3(1, 1, 1), paint / max(bl, 0.02), 0.35);
  if (built) {
    float wetLobe = pow(saturate(dot(N, H)), HighlightPower * 2.2);
    float wetGlint = smoothstep(0.36, 0.52, wetLobe) * (0.28 + 0.72 * lit) * structWet * 0.42;
    float edgeGlint = structEdge * (0.35 + 0.65 * lit) * 0.32;
    // Subtle cool night-sky reflection band on rain-slicked upward gunmetal/plates (materialGloss).
    float reflUp = reflect(-V, N).z;
    float skyBand = smoothstep(0.28, 0.42, reflUp) * (0.10 + 0.14 * smoothstep(0.55, 0.72, reflUp)) * structWet * (0.45 + 0.55 * structMetal);
    toon += (shine * Highlight * (0.55 + 0.75 * structGloss) + wetGlint + edgeGlint) * Key * lerp(specCol, float3(0.84, 0.92, 1.0), 0.55);
    toon += float3(0.14, 0.22, 0.40) * skyBand * Key;
  } else {
    toon += shine * Highlight * Key * specCol;
  }
  // Rim: the edge that faces up and away from the camera.
  float3 team = mark < 0.175 ? TeamA.rgb : mark < 0.275 ? TeamB.rgb : Neutral.rgb;
  bool structure = frac(mark * 10.0 + 0.25) > 0.5;
  float fres = 1.0 - saturate(dot(N, V));
  float3 away = normalize(float3(-V.x, -V.y, 0.0) * 0.55 + float3(0, 0, 0.85));
  float rim = smoothstep(RimEdge - 0.03, RimEdge + 0.03, fres * saturate(0.25 + 0.95 * dot(N, away)));
  // At the match camera a figure is some fifty pixels tall and a rim of the surface's angle is a hair. There the
  // rim is a band of pixels along the figure's upper left edge, the side of its key light: wherever the picture,
  // a few pixels up and to the left, is no longer this figure.
  float rw = clamp(RimWidth * pixelsPerCm, RimPx * scale, RimPx * scale * 2.2);
  float2 ro = normalize(float2(-0.55, -1.0)) * rw * px;
  float edgeRim = 0.0;
  for (int k = 1; k <= 2; k++) {
    float2 at = INSIDE(uv + ro * (k * 0.5));
    float om = abs(SceneTextureLookup(at, PPI_ShadingModelID, false).r - 1.0) < 0.5 ? SceneTextureLookup(at, PPI_Specular, false).r : 0.0;
    float od = SceneTextureLookup(at, PPI_SceneDepth, false).r;
    if (!(om > 0.06 && om < 0.40) || od > sd + thr * 2.0) edgeRim = 1.0;
  }
  rim = max(rim, edgeRim * (1.0 - ink));
  toon += rim * RimStrength * Key * lerp(team, float3(1, 1, 1), RimWhite) * (structure ? StructureRim : 1.0);
  // Self-lit parts pass.
  float expected = max(dot(paint, float3(0.3, 0.5, 0.2)), 0.04) * Key * LitLevel;
  // A lamp of its own is far brighter than any light on it; a bright shop front beside the figure is not a lamp:
  // only truly burning texels pass, and never above GlowCap times the lit band.
  toon *= Out / Key;
  // Metal mirrors the signs around it; that is no lamp.
  float glow, sPeak = 0.0;
  if (built) {
    // Structure LED housings sit on dark base texels (< 0.22) and emit strong R (status/core) or G/B (level).
    // Gating by dark base prevents a close point light on white armour plate from falsely triggering LED bloom.
    float baseLum = dot(base, float3(0.3, 0.5, 0.2));
    sPeak = max(dot(S, float3(0.3, 0.5, 0.2)), max(S.r, max(S.g, S.b)) * 0.58);
    float ledRatio = sPeak / max(max(baseLum, 0.035) * Key * LitLevel, 0.04);
    float darkHousing = smoothstep(0.28, 0.14, baseLum);
    glow = smoothstep(GlowFrom * 0.55, GlowFrom * 1.15, ledRatio) * darkHousing * (1.0 - metal);
  } else {
    glow = smoothstep(GlowFrom, GlowFrom * 2.0, dot(S, float3(0.3, 0.5, 0.2)) / expected) * (1.0 - metal);
  }
  S = min(S, max(paint, 0.25) * Out * LitLevel * GlowCap);
  // A structure's lamps burn in its team's colour as backlit recessed armoured glass under the rain (never a
  // flat colour field): bezel proximity shadowing around rims/cutouts, rain-film patina and wet glass reflections.
  float3 lamp = S;
  if (built && glow > 0.02) {
    float ledMag = max(dot(S, float3(0.3, 0.5, 0.2)), max(S.r, max(S.g, S.b)) * 0.55);
    float bezelShade = 1.0 - 0.44 * saturate(concave * 3.0 + crease * 0.72);
    float flatLens = smoothstep(0.65, 0.92, N.z);
    float bezelNear = 0.0, bezelFar = 0.0;
    if (flatLens > 0.05) {
      // Probe 8 directions at ~10 cm and ~24 cm in world space to find the surrounding metal bezel and inner cutout.
      float rNear = clamp(10.0 * pixelsPerCm, 2.0 * scale, 22.0 * scale);
      float rFar = clamp(24.0 * pixelsPerCm, 5.0 * scale, 52.0 * scale);
      for (int b = 0; b < 8; b++) {
        float ba = b * 0.7853982;
        float2 bdir = float2(cos(ba), sin(ba));
        float2 uvN = INSIDE(uv + bdir * rNear * px);
        float3 sN = SceneTextureLookup(uvN, PPI_PostProcessInput0, false).rgb / pre;
        float spN = max(dot(sN, float3(0.3, 0.5, 0.2)), max(sN.r, max(sN.g, sN.b)) * 0.58);
        float ndN = SceneTextureLookup(uvN, PPI_SceneDepth, false).r;
        if (abs(ndN - sd) > 15.0 || spN < sPeak * 0.45) bezelNear += 0.125;
        float2 uvF = INSIDE(uv + bdir * rFar * px);
        float3 sF = SceneTextureLookup(uvF, PPI_PostProcessInput0, false).rgb / pre;
        float spF = max(dot(sF, float3(0.3, 0.5, 0.2)), max(sF.r, max(sF.g, sF.b)) * 0.58);
        float ndF = SceneTextureLookup(uvF, PPI_SceneDepth, false).r;
        if (abs(ndF - sd) > 15.0 || spF < sPeak * 0.45) bezelFar += 0.125;
      }
    }
    float lensFacing = 0.76 + 0.20 * saturate(dot(N, normalize(KeyDir.xyz))) + 0.22 * pow(saturate(dot(N, V)), 1.4);
    float rainLens = 0.88 + 0.16 * detail + 0.08 * (grain - 0.5);
    float glassPuddle = fn.fbm3(wp * 2.4 + float3(1.4, 9.2, 4.7));
    float glassMicro = fn.fbm3(wp * 9.5 + float3(6.2, 2.8, 3.5));
    float glassGrime = saturate(bezelNear * 0.90 + bezelFar * 0.42 * smoothstep(0.28, 0.72, glassPuddle) + smoothstep(0.54, 0.80, glassMicro * 0.65 + grain * 0.35) * 0.42) * StructureWear;
    float bezelRecess = (1.0 - bezelNear * 0.70) * (1.0 - bezelFar * 0.30) * bezelShade;
    float diffuserMod = bezelRecess * (1.0 - glassGrime * 0.52) * (0.84 + 0.32 * glassMicro) * (0.91 + 0.18 * grain);
    float centerHot = saturate((1.0 - bezelFar * 1.15) * (1.0 - glassGrime)) * pow(saturate(dot(N, V)), 1.6);
    float3 ledCoreTint = lerp(teamHere, float3(1.0, 1.0, 1.0), lerp(0.16 * pow(saturate(dot(N, V)), 2.2) * bezelShade, 0.12 * centerHot, flatLens));
    float glowGain = StructureGlow * lerp(1.0, 0.58, flatLens);
    float wetPool = smoothstep(0.30, 0.68, glassPuddle * 0.65 + detail * 0.35);
    float glassSpec = pow(saturate(dot(N, H)), lerp(38.0, 26.0, flatLens)) * smoothstep(0.1, 0.8, N.z) * lerp(0.35, 0.30 + 0.65 * wetPool, flatLens);
    float3 skyGlaze = float3(0.20, 0.32, 0.56) * (0.14 + 0.42 * fres) * wetPool * flatLens * (0.55 + 0.45 * bezelNear) * Out;
    lamp = lerp(S, ledCoreTint * ledMag, TeamLamps) * glowGain * lerp(bezelShade * lensFacing * rainLens, diffuserMod * (0.86 + 0.24 * saturate(dot(N, V))), flatLens);
    lamp += float3(0.86, 0.93, 1.0) * glassSpec * Out + skyGlaze;
  }
  toon = lerp(toon, max(lamp, toon), glow);
  result = lerp(src.rgb, toon * pre, Amount);
  inkBase = InkColour.rgb + paint * InkBody;
  // Debug 1: the light that reached the pixel, in steps (blue below 0.5, cyan 1, green 2, yellow 4, orange 8, red above).
  if (Debug > 0.5) result = Debug > 1.5 ? base : El < 0.5 ? float3(0, 0, 1) : El < 1.0 ? float3(0, 1, 1) : El < 2.0 ? float3(0, 1, 0) : El < 4.0 ? float3(1, 1, 0) : El < 8.0 ? float3(1, 0.4, 0) : float3(1, 0, 0);
}
float inkLine = max(ink, crease) * InkOpacity * Amount * (frac(inkMark * 10.0 + 0.25) > 0.5 ? StructureInk : 1.0);
result = lerp(result, inkBase * Out * pre, inkLine);
return result;
"""

SCALARS = {
    "Amount": 1.0,          # 0 = the frame as rendered
    "Key": 1.6,             # the light that counts as lit, in the units of the pass's input (set per look)
    "Out": 1.15,            # the brightness the lit band is drawn at: a white figure keeps its form beside a bright front
    "Edge": 0.52, "CoreEdge": 0.20, "Soft": 0.03,
    "LitLevel": 1.10, "ShadeLevel": 0.68, "CoreLevel": 0.44,
    "ShadeSaturation": 1.3, "LightTint": 0.28, "Follow": 0.15, "MetalLift": 1.0,
    "Highlight": 0.42, "HighlightPower": 46.0,
    "RimEdge": 0.40, "RimStrength": 0.95, "RimWhite": 0.40, "StructureRim": 0.5,
    "GlowFrom": 5.0, "GlowCap": 4.0, "StructureGlow": 2.2, "TeamLamps": 0.85, "TeamAccent": 0.9, "StructureWear": 1.0, "FigureDirt": 0.6, "PaleShade": 0.70, "PaleLit": 0.80, "PaleEdge": 0.16, "StructureWhite": 0.54,
    "InkWidth": 1.5, "InkMinPx": 1.75, "InkMaxPx": 3.6, "RimPx": 2.6, "RimWidth": 3.2, "InkOpacity": 0.92, "InkBody": 0.06, "StructureInk": 0.8,
    "CreaseFrom": 0.55, "CreaseStrength": 0.55,
    "Debug": 0.0,
}
VECTORS = {
    "ShadeColour": (0.60, 0.63, 0.92), "InkColour": (0.012, 0.010, 0.026),
    "TeamA": (1.0, 0.078, 0.323), "TeamB": (0.686, 0.913, 0.042), "Neutral": (0.75, 0.9, 1.0),
    "KeyDir": (-0.68, 0.45, 0.58),    # towards the key light, Unreal axes: the browser client's key (toon.ts), from the left and the camera's side
}
SCENE = ("POST_PROCESS_INPUT0", "SCENE_DEPTH", "BASE_COLOR", "WORLD_NORMAL", "ROUGHNESS", "METALLIC", "SHADING_MODEL_ID", "SPECULAR")
EXTRA = {"WP": unreal.MaterialExpressionWorldPosition}


def toon():
    path = "/Game/Materials/M_FigureToon"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = tools.create_asset("M_FigureToon", "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_BEFORE_DOF)
    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -400, 0)
    custom.set_editor_property("code", CODE)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    nodes, y = {}, 0
    ids = {n: getattr(unreal.SceneTextureId, "PPI_" + n) for n in SCENE}
    for name, value in ids.items():
        node = mel.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, -1300, y)
        node.set_editor_property("scene_texture_id", value)
        nodes["Tex" + name.title().replace("_", "")] = node
        y += 120
    for name, cls in EXTRA.items():
        nodes[name] = mel.create_material_expression(mat, cls, -1300, y)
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
    unreal.log("CYBERLANE_MATERIAL M_FigureToon")


# A hit lifts the figure for 0.155 s. The lift is small on purpose: the pass draws it as light on the figure, so
# the figure keeps its bands, its ink and its colour while it flashes (a white-out read as a white figure).
FLASH = (0.42, 0.36, 0.44)


def strip_wear(mat):
    """M_Default carries CyberlaneWear for world architecture; figures and structures never inherit building grime."""
    mask = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
    if not isinstance(mask, unreal.MaterialExpressionComponentMask):
        return False
    inputs = mel.get_inputs_for_material_expression(mat, mask)
    if not (inputs and isinstance(inputs[0], unreal.MaterialExpressionCustom) and inputs[0].get_editor_property("description") == "CyberlaneWear"):
        return False
    node = inputs[0]
    sources = mel.get_inputs_for_material_expression(mat, node)
    for source, pin in ((sources[0], unreal.MaterialProperty.MP_BASE_COLOR), (sources[1], unreal.MaterialProperty.MP_ROUGHNESS)):
        assert mel.connect_material_property(source, str(mel.get_input_node_output_name_for_material_expression(node, source)), pin)
    unreal.log("CYBERLANE_MATERIAL stripped CyberlaneWear from %s" % mat.get_path_name())
    return True


def figure_parents():
    """M_Figure and its instances: the glTF parents again, as the figures' own, marked for the pass."""
    def copy_of(name, new):
        # Never deleted once figures hang below it: a copy that exists is brought up to date in place.
        path = "/Game/Materials/" + new
        return eal.load_asset(path) if eal.does_asset_exist(path) else eal.duplicate_asset("/Game/Materials/" + name, path)

    mat = copy_of("M_Default", "M_Figure")
    strip_wear(mat)
    done = "HitFlash" in [str(n) for n in mel.get_scalar_parameter_names(mat)]   # a copy of an earlier run, complete
    if done:
        # The flash's colour is the look's: brought up to date in a copy that has it.
        todo = [mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)]
        while todo:
            node = todo.pop()
            if isinstance(node, unreal.MaterialExpressionConstant3Vector):
                node.set_editor_property("constant", unreal.LinearColor(*FLASH, 1))
            elif isinstance(node, (unreal.MaterialExpressionAdd, unreal.MaterialExpressionMultiply)):
                todo.extend(n for n in mel.get_inputs_for_material_expression(mat, node) if n)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("used_with_skeletal_mesh", True)
    if not done:
        # The rim that make_figure_materials.py adds to the emissive is the pass's job for a figure: take it out again.
        total = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        colour = strength = None
        if isinstance(total, unreal.MaterialExpressionAdd):
            delivered = mel.get_inputs_for_material_expression(mat, total)[0]
            name = mel.get_input_node_output_name_for_material_expression(total, delivered)
            unreal.log("CYBERLANE_MATERIAL delivered emissive comes from %s output '%s'" % (delivered.get_class().get_name(), name))
            assert mel.connect_material_property(delivered, str(name), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        if not isinstance(total, unreal.MaterialExpressionAdd):   # a copy of an earlier run: the mark is wired already
            total = None
            strength = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_SPECULAR)
        for data in ([total] + list(mel.get_inputs_for_material_expression(mat, total)) if total else []):
            todo = [data]
            while todo:
                node = todo.pop()
                if isinstance(node, unreal.MaterialExpressionVectorParameter) and str(node.get_editor_property("parameter_name")) == "RimColour":
                    colour = node
                elif isinstance(node, unreal.MaterialExpressionScalarParameter) and str(node.get_editor_property("parameter_name")) == "RimStrength":
                    strength = node
                elif isinstance(node, unreal.MaterialExpressionMultiply):
                    todo.extend(n for n in mel.get_inputs_for_material_expression(mat, node) if n)
        assert isinstance(strength, unreal.MaterialExpressionScalarParameter), "M_Default carries no rim parameters: run make_figure_materials.py first"
        assert mel.connect_material_property(strength, "", unreal.MaterialProperty.MP_SPECULAR)   # the mark
        # A hit flares the figure white for a moment (the live bodies set HitFlash, Bodies/Body.cpp).
        if "HitFlash" not in [str(n) for n in mel.get_scalar_parameter_names(mat)]:
            flash = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, 600, 1700)
            flash.set_editor_property("parameter_name", "HitFlash")
            flash.set_editor_property("default_value", 0.0)
            white = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, 600, 1800)
            white.set_editor_property("constant", unreal.LinearColor(*FLASH, 1))
            flare = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, 800, 1750)
            assert mel.connect_material_expressions(flash, "", flare, "A")
            assert mel.connect_material_expressions(white, "", flare, "B")
            lit = mel.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
            name = mel.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
            both = mel.create_material_expression(mat, unreal.MaterialExpressionAdd, 1000, 1700)
            assert mel.connect_material_expressions(lit, str(name), both, "A")
            assert mel.connect_material_expressions(flare, "", both, "B")
            assert mel.connect_material_property(both, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    instances = {}
    for name in ("MI_Default_Opaque", "MI_Default_Opaque_DS"):
        if not eal.does_asset_exist("/Game/Materials/" + name):
            continue
        mi = copy_of(name, name.replace("Default", "Figure"))
        mel.set_material_instance_parent(mi, mat)
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        instances[name] = mi
    moved = 0
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    for data in registry.get_assets_by_path("/Game/Figures", recursive=True):
        asset = data.get_asset()
        if isinstance(asset, unreal.MaterialInstanceConstant) and asset.parent:
            parent = asset.parent.get_name()
            target = instances.get(parent) or instances.get(parent.replace("Figure", "Default")) or (mat if parent in ("M_Default", "M_Figure") else None)
            if target:
                # The copy's switches are new expressions: an instance's switch values are set again by name, or it
                # falls back to the parent's (no texture: a white figure).
                switches = {n: mel.get_material_instance_static_switch_parameter_value(asset, n) for n in mel.get_static_switch_parameter_names(asset)}
                mel.set_material_instance_parent(asset, target)
                for n, value in switches.items():
                    mel.set_material_instance_static_switch_parameter_value(asset, n, value)
                mel.update_material_instance(asset)
                eal.save_loaded_asset(asset)
                moved += 1
    unreal.log("CYBERLANE_MATERIAL M_Figure and %d instances; %d figure materials hang below them" % (len(instances), moved))


toon()
figure_parents()
