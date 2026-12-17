/** Wet neon night look from World.md section 5.1. Browser reference files: none. */
#pragma once

#include "CoreMinimal.h"
#include "Math/Color.h"
#include "Math/Vector.h"

/** Proof scene lighting, fog, post processing and emissive values. */
struct CYBERLANEWORLD_API FCyberlaneNight {
  /** Key light direction in three.js axes, dimensionless. */
  FVector MoonDirection = FVector(-0.5, -0.72, 0.38);
  /** Moon illuminance in lux. */
  float MoonLux = 1.6f;
  /** Moon colour in linear RGB. */
  FLinearColor MoonColor = FLinearColor(0.50f, 0.64f, 1.0f);
  /** Volumetric scattering intensity multiplier. */
  float MoonVolumetricScattering = 1.0f;
  /** Sky fill intensity multiplier. */
  float SkyIntensity = 1.5f;
  /** Sky fill colour in linear RGB. */
  FLinearColor SkyColor = FLinearColor(0.10f, 0.20f, 0.55f);
  /** Height of the fog in metres. */
  float FogHeightMeters = -2.0f;
  /** Height fog density in engine units. */
  float FogDensity = 0.03f;
  /** Height fog falloff in engine units. */
  float FogHeightFalloff = 0.12f;
  /** Fog inscattering colour in linear RGB. */
  FLinearColor FogInscattering = FLinearColor(0.02f, 0.05f, 0.12f);
  /** Volumetric fog scattering distribution, dimensionless. */
  float FogScatteringDistribution = 0.6f;
  /** Volumetric fog extinction multiplier. */
  float FogExtinctionScale = 1.0f;
  /** Volumetric fog view distance in metres. */
  float FogViewDistanceMeters = 200.0f;
  /** Volumetric fog albedo in linear RGB. */
  FLinearColor FogAlbedo = FLinearColor(0.85f, 0.9f, 1.0f);
  /** Manual exposure bias in stops. */
  float ExposureBias = -0.4f;
  /** Bloom intensity multiplier. */
  float BloomIntensity = 1.3f;
  /** Bloom luminance threshold in engine units (-1 admits all luminance). */
  float BloomThreshold = -1.0f;
  /** Vignette intensity, unitless. */
  float VignetteIntensity = 0.4f;
  /** Film tone curve slope, unitless. */
  float FilmSlope = 0.88f;
  /** Film tone curve toe, unitless. */
  float FilmToe = 0.55f;
  /** Global saturation multiplier. */
  float Saturation = 1.05f;
  /** Global contrast multiplier. */
  float Contrast = 1.05f;
  /** Ambient occlusion intensity, unitless. */
  float AmbientOcclusionIntensity = 0.6f;
  /** Lumen scene lighting quality scale. */
  float LumenSceneLightingQuality = 2.0f;
  /** Lumen scene detail scale. */
  float LumenSceneDetail = 4.0f;
  /** Lumen final gather quality scale. */
  float LumenFinalGatherQuality = 4.0f;
  /** Lumen reflection quality scale. */
  float LumenReflectionQuality = 4.0f;
  /** Maximum number of Lumen reflection bounces. */
  int32 LumenReflectionBounces = 2;
  /** Multiplier for delivered emissive maps before Placed::glow. */
  float EmissiveStrength = 5.0f;
  /** Width of a volumetric fog grid cell in screen pixels. */
  int32 VolumetricFogGridPixelSize = 6;
  /** Number of volumetric fog grid slices in depth. */
  int32 VolumetricFogGridSizeZ = 128;
  /** Maximum material roughness traced by Lumen reflections, unitless. */
  float LumenMaxRoughnessToTrace = 0.6f;
  /** Near black blue background colour in sRGB (0x06080d). */
  FColor BackgroundColor = FColor(0x06, 0x08, 0x0d);
  /** Mean emissive multiplier for signs. */
  float SignHumBase = 0.95f;
  /** Amplitude of the sign emissive multiplier. */
  float SignHumAmplitude = 0.05f;
  /** Angular frequency of the sign hum in radians per second. */
  float SignHumAngularFrequency = 2.4f;
  /** Mean emissive multiplier for other self-lit parts. */
  float SelfLitHumBase = 0.97f;
  /** Amplitude of the emissive multiplier for other self-lit parts. */
  float SelfLitHumAmplitude = 0.03f;
};

/** Shared night look from which Figures and Fx read the key light direction and exposure. */
CYBERLANEWORLD_API const FCyberlaneNight& CyberlaneNight();
