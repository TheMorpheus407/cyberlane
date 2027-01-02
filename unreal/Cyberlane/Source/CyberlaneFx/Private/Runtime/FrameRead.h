// Reading the view for effects: the few conversions every file of the runtime and of Private/Shared needs between
// cl::view (map metres, string views, sides) and what an effect is made of (centimetres, names, linear colours).
// One place, so that a team colour or a height is not written out again per file.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneCoords.h"
#include "client/view/frame.h"

namespace CyberlaneFxRead {

/** A map point at a height in metres as an Unreal position. */
inline FVector Point(cl::view::Vec2 Map, double HeightMetres = 0.0) {
  return CyberlaneCoords::MapToWorld(Map.x, Map.y, HeightMetres);
}

/** A map direction as an Unreal direction on the ground (not normalised: the view's facing already is). */
inline FVector Direction(cl::view::Vec2 Map) {
  return FVector(Map.x, Map.y, 0.0);
}

/** A sheet's metres as centimetres. */
inline constexpr double Metres(double Value) {
  return Value * 100.0;
}

inline FName Name(cl::view::Text Id) {
  if (Id.empty()) return NAME_None;
  const FUTF8ToTCHAR Converted(Id.data(), static_cast<int32>(Id.size()));
  return FName(Converted.Length(), Converted.Get());
}

/** A side's colour (colors.ts:3): A #ff4f9a, B #d8f53a, neutral #e9edf4, linear. */
inline FLinearColor TeamColour(cl::view::Team Side) {
  static const FLinearColor A = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ff4f9a")));
  static const FLinearColor B = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("d8f53a")));
  static const FLinearColor Neutral = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("e9edf4")));
  return Side == cl::view::Team::A ? A : Side == cl::view::Team::B ? B : Neutral;
}

/** A sheet's "#rrggbb" as a linear colour. */
inline FLinearColor Hex(const TCHAR* Rgb) {
  return FLinearColor::FromSRGBColor(FColor::FromHex(Rgb));
}

/** A toggle of the settings by its id; Default when the frame does not list it. */
inline bool Toggle(const cl::view::Frame& Frame, cl::view::Text Id, bool Default) {
  for (const cl::view::Setting& S : Frame.settings.settings) {
    if (S.id == Id && S.kind == cl::view::SettingKind::Toggle) return S.on;
  }
  return Default;
}

/** The system's reduced-motion preference or the setting `reducedMotion` (the sheets' "reduced"). */
inline bool ReducedMotion(const cl::view::Frame& Frame) {
  return Toggle(Frame, "reducedMotion", false);
}

inline const cl::view::Structure* FindStructure(const cl::view::Frame& Frame, cl::view::EntityId Id) {
  for (const cl::view::Structure& S : Frame.structures) {
    if (S.id == Id) return &S;
  }
  return nullptr;
}

/** Whether a unit holds a camp buff, by its id ("BITE", "ESCORT", "OVERCLOCK"). */
inline bool HasBuff(const cl::view::Entity& Unit, cl::view::Text Buff) {
  for (const cl::view::CampBuff& B : Unit.buffs) {
    if (B.id == Buff) return true;
  }
  return false;
}

}  // namespace CyberlaneFxRead
