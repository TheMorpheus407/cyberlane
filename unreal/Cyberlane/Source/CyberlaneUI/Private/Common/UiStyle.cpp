// Shared Slate style from docs/unreal/modules/ui/tokens.md, sections 1–8 and UiStyle.
// Browser reference: packages/client/src/ui/tokens.css.
#include "CyberlaneUiStyle.h"

#include "CyberlaneUILog.h"
#include "ColorManagement/TransferFunctions.h"
#include "Fonts/CompositeFont.h"
#include "HAL/FileManager.h"
#include "Logging/LogMacros.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"

namespace UiStyle {
namespace {

FLinearColor Rgba(uint8 R, uint8 G, uint8 B, float Alpha) {
  return FLinearColor(FColor(R, G, B)).CopyWithNewOpacity(Alpha);
}

FCyberlaneUiGradientStop Stop(float Percent, const TCHAR* Colour) {
  constexpr float PercentPerUnit = 100.f;
  return {Percent / PercentPerUnit, FCyberlaneUiStyle::Hex(Colour)};
}

struct FFontCut {
  const TCHAR* Name;
  int32 MinWeight;
  int32 MaxWeight;
  bool bAvailableInMono;
  bool bItalic = false;
};

constexpr FFontCut ExtraBoldCut{TEXT("ExtraBold"), 775, 849, true};
constexpr FFontCut DisplayCut{TEXT("BlackItalic"), 850, MAX_int32, false, true};
constexpr FFontCut FontCuts[] = {
    {TEXT("Regular"), MIN_int32, 449, true},
    {TEXT("Medium"), 450, 574, true},
    {TEXT("SemiBold"), 575, 674, true},
    {TEXT("Bold"), 675, 774, true},
    ExtraBoldCut,
    {TEXT("Black"), 850, MAX_int32, false},
    DisplayCut,
};

constexpr const FFontCut& FontCut(int32 Weight, bool bMono) {
  if (bMono) Weight = FMath::Min(Weight, ExtraBoldCut.MaxWeight);
  for (const FFontCut& Cut : FontCuts) {
    if (!Cut.bItalic && Weight >= Cut.MinWeight && Weight <= Cut.MaxWeight) return Cut;
  }
  return FontCuts[0];
}

static_assert(FontCut(550, true).MinWeight == 450 && FontCut(650, true).MinWeight == 575 && FontCut(750, true).MinWeight == 675);

TSharedRef<const FCompositeFont> FontFamily(const TCHAR* Prefix, bool bMono) {
  const FString Root = FPaths::ProjectContentDir() / TEXT("Data/art/ui/fonts") / Prefix;
  auto Family = MakeShared<FCompositeFont>();
  for (const FFontCut& Cut : FontCuts) {
    if (bMono && !Cut.bAvailableInMono) continue;
    const FString File = Root + Cut.Name + TEXT(".ttf");
    if (IFileManager::Get().FileExists(*File)) {
      Family->DefaultTypeface.Fonts.Emplace(FName(Cut.Name), File, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    } else {
      UE_LOG(LogCyberlaneUI, Warning, TEXT("Missing UI font %s, using the available default face."), *File);
    }
  }
  if (Family->DefaultTypeface.Fonts.IsEmpty()) return FCoreStyle::GetDefaultFont();
  return Family;
}

FSlateFontInfo Font(const TSharedRef<const FCompositeFont>& Family, FName Cut, float Px, float TrackingEm) {
  constexpr float PointsPerPixel = 72.f / 96.f;
  constexpr float LetterSpacingPerEm = 1000.f;
  const float Points = Px * PointsPerPixel;
  FSlateFontInfo Info(Family, Points, Cut);
  // The engine turns the spacing into pixels as spacing x size in points / 1000 and cuts the fraction off
  // (SlateTextShaper.cpp): a tab's 0.08 em of 12 px, 0.96 px in the browser, would be 0. So the tracking is rounded to
  // whole pixels of this size here, and the spacing is the least value that the engine's cut leaves at that many.
  const int32 Pixels = FMath::RoundToInt(TrackingEm * Px);
  Info.LetterSpacing = Pixels == 0 ? 0 : FMath::CeilToInt(float(Pixels) * LetterSpacingPerEm / Points + (Pixels > 0 ? 0.01f : -0.01f));
  return Info;
}

const TSharedRef<const FCompositeFont>& Inter() {
  static const auto Family = FontFamily(TEXT("inter/Inter-"), false);
  return Family;
}

float Bezier(float U, float First, float Second) {
  const float V = 1.f - U;
  return U * (3.f * V * (V * First + U * Second) + U * U);
}
}  // namespace
}  // namespace UiStyle

FLinearColor FCyberlaneUiStyle::Hex(const TCHAR* Text) {
  if (Text && Text[0] == TEXT('#')) {
    const int32 Length = FCString::Strlen(Text + 1);
    if (Length == 6 || Length == 8) {
      int32 I = 1;
      while (I <= Length && FChar::IsHexDigit(Text[I])) ++I;
      if (I > Length) return FLinearColor(FColor::FromHex(Text));
    }
  }
  static const FLinearColor InvalidColour = [] {
    using namespace UiStyle;
    UE_LOG(LogCyberlaneUI, Warning, TEXT("Invalid UI hex colour, using transparent."));
    return FLinearColor::Transparent;
  }();
  return InvalidColour;
}

FLinearColor FCyberlaneUiStyle::Mix(const FLinearColor& A, float P, const FLinearColor& B) {
  P = FMath::Clamp(P, 0.f, 1.f);
  if (P == 0.f) return B;
  if (P == 1.f) return A;
  const auto Channel = [P](float Left, float Right) {
    constexpr auto Encoding = UE::Color::EEncoding::sRGB;
    const float Start = UE::Color::Encode(Encoding, Right);
    const float End = UE::Color::Encode(Encoding, Left);
    return UE::Color::Decode(Encoding, FMath::Lerp(Start, End, P));
  };
  return {Channel(A.R, B.R), Channel(A.G, B.G), Channel(A.B, B.B), FMath::Lerp(B.A, A.A, P)};
}

const FCyberlaneUiStyle& FCyberlaneUiStyle::Get() {
  using UiStyle::Rgba;
  using UiStyle::Stop;
  static const FCyberlaneUiStyle Instance = [] {
    FCyberlaneUiStyle S{};
    S.CVoid = Hex(TEXT("#05070d"));
    S.CBg = Hex(TEXT("#0a0e1a"));
    S.CPanel = Hex(TEXT("#10162a"));
    S.CRaised = Hex(TEXT("#182039"));
    S.CHover = Hex(TEXT("#212c4d"));
    S.CPanelGlass = Rgba(13, 18, 34, 0.9f);

    S.CLine = Hex(TEXT("#2a3557"));
    S.CLineStrong = Hex(TEXT("#4a5a8c"));
    S.CInk = Hex(TEXT("#eef1fb"));
    S.CInk2 = Hex(TEXT("#aab4d2"));
    S.CInk3 = Hex(TEXT("#8390b5"));

    S.CAccent = Hex(TEXT("#a8dcff"));
    S.CAccentDim = Hex(TEXT("#3b5f86"));
    S.CAccentInk = Hex(TEXT("#06101c"));
    S.CAccentWash = Rgba(168, 220, 255, 0.1f);
    S.CAccentHover = Hex(TEXT("#d2ecff"));

    S.CGold = Hex(TEXT("#ffd34d"));
    S.COk = Hex(TEXT("#7be0a2"));
    S.CWarn = Hex(TEXT("#ffb347"));
    S.CBad = Hex(TEXT("#ff6b6b"));
    S.CBadWash = Rgba(255, 107, 107, 0.1f);
    S.CBadLine = S.CBad.CopyWithNewOpacity(0.5f);
    S.CBadLineAlert = S.CBad.CopyWithNewOpacity(0.45f);
    S.CBw = Hex(TEXT("#4f9dff"));
    S.CEn = Hex(TEXT("#b07cff"));
    S.CIntegrity = Hex(TEXT("#51dfca"));
    S.CKinetic = Hex(TEXT("#ffe9c9"));
    S.CTech = Hex(TEXT("#7fd4ff"));
    S.COverride = Hex(TEXT("#c9a0ff"));
    S.CAttackMove = Hex(TEXT("#ff9a3c"));
    S.CConceal = Hex(TEXT("#a9bcff"));
    S.CConcealLine = Rgba(169, 188, 255, 0.6f);

    S.CTeamA = Hex(TEXT("#ff4f9a"));
    S.CTeamB = Hex(TEXT("#d8f53a"));
    S.CTeamADim = Hex(TEXT("#5a1f3b"));
    S.CTeamBDim = Hex(TEXT("#48531a"));
    S.Neutral = Hex(TEXT("#e9edf4"));
    S.DroneA = Hex(TEXT("#b8396f"));
    S.DroneB = Hex(TEXT("#9db52a"));
    S.DroneN = Hex(TEXT("#c8ccd4"));
    S.NeutralHologram = Hex(TEXT("#dcefff"));
    S.NameTagInkA = Hex(TEXT("#ffd3e5"));
    S.NameTagInkB = Hex(TEXT("#f1fbb9"));
    S.NameTagInkOwn = Hex(TEXT("#ffffff"));

    S.HudSurface = Hex(TEXT("#0c1421"));
    S.HudInset = Hex(TEXT("#080f19"));
    S.HudRaised = Hex(TEXT("#131f30"));
    S.HudBorder = Hex(TEXT("#34465c"));
    S.HudBorderSoft = Hex(TEXT("#26374b"));
    S.HudInkSoft = Hex(TEXT("#aabbd0"));
    S.HudTrack = Hex(TEXT("#0b1320"));
    S.HudShadow = {{0, 5}, 18, Rgba(4, 8, 14, 0.34f)};
    S.HudScrim = Rgba(5, 10, 18, 0.78f);
    S.VignetteInk = Hex(TEXT("#050710"));

    S.MenuPaper = Hex(TEXT("#f4f6ff"));
    S.MenuHeroInk = Hex(TEXT("#060a14"));
    S.MenuHeroShade = Rgba(6, 10, 20, 0.9f);
    S.MenuMaxWidth = 1680;
    S.TransientGap = 6;
    S.TransientFeedWidthVw = 28;
    S.TransientFeedWidthMax = 310;
    S.HudOperativeUnits = 288;

    S.AlloyEdge = Hex(TEXT("#527591"));
    S.AlloyGlint = Hex(TEXT("#94bfd3"));
    S.TerminalBlue = Hex(TEXT("#73daf1"));
    S.TerminalSeam = Hex(TEXT("#294c68"));
    S.TerminalMetal = {
        155,
        {Stop(-8, TEXT("#24394e")), Stop(15, TEXT("#102338")), Stop(45, TEXT("#071625")), Stop(78, TEXT("#07121e")), Stop(100, TEXT("#14273a"))}};
    S.TerminalCell = {135, {Stop(0, TEXT("#142e47")), Stop(38, TEXT("#0b2037")), Stop(86, TEXT("#0b1a2d")), Stop(100, TEXT("#132941"))}};
    S.TerminalEdgeTop = Hex(TEXT("#6b91a7"));
    S.TerminalEdgeLeft = Hex(TEXT("#314d67"));
    S.TerminalEdgeDark = Hex(TEXT("#030c16"));
    S.TerminalGoldWell = {160, {Stop(0, TEXT("#4b493a")), Stop(45, TEXT("#1d2c38")), Stop(78, TEXT("#111e2b")), Stop(100, TEXT("#443a25"))}};
    S.BuyEdgeTop = Hex(TEXT("#ffecae65"));
    S.BuyEdgeBottom = Hex(TEXT("#050d16"));
    S.BuyEdgeGlow = {{0, 0}, 5, Hex(TEXT("#ffca4838"))};
    S.BezelSlice = 45;

    S.TMicro = 10;
    S.TSmall = 12;
    S.TBody = 14;
    S.TLead = 17;
    S.TTitle = 22;
    S.TDisplay = 40;
    S.TrackLabel = 0.14f;
    S.TrackDisplay = 0.32f;

    S.S1 = 4;
    S.S2 = 8;
    S.S3 = 12;
    S.S4 = 16;
    S.S5 = 24;
    S.S6 = 32;
    S.Radius = 2;
    S.Cut = 10;

    S.ShadowPanel = {{0, 10}, 40, Rgba(0, 0, 0, 0.55f)};
    S.GlowAccent = {{0, 0}, 14, Rgba(168, 220, 255, 0.55f)};
    S.GlowGold = {{0, 0}, 12, Rgba(255, 211, 77, 0.6f)};
    S.HudTextShadowNear = {{0, 1}, 2, S.CVoid};
    S.HudTextShadowFar = {{0, 0}, 3, S.CVoid};

    S.EaseX1 = 0.2f;
    S.EaseY1 = 0.8f;
    S.EaseX2 = 0.2f;
    S.EaseY2 = 1;
    constexpr float SecondsPerMillisecond = 1.f / 1000.f;
    S.Fast = 90 * SecondsPerMillisecond;
    S.MeterTime = 80 * SecondsPerMillisecond;
    S.TooltipDelay = 650 * SecondsPerMillisecond;
    S.SlotFlash = 260 * SecondsPerMillisecond;

    S.HControl = 30;
    S.HControlSm = 24;
    return S;
  }();
  return Instance;
}

FSlateFontInfo FCyberlaneUiStyle::Text(float Px, int32 Weight, float TrackingEm) const {
  return UiStyle::Font(UiStyle::Inter(), UiStyle::FontCut(Weight, false).Name, Px, TrackingEm);
}

FSlateFontInfo FCyberlaneUiStyle::Mono(float Px, int32 Weight, float TrackingEm) const {
  static const auto Family = UiStyle::FontFamily(TEXT("jetbrains-mono/JetBrainsMono-"), true);
  return UiStyle::Font(Family, UiStyle::FontCut(Weight, true).Name, Px, TrackingEm);
}

FSlateFontInfo FCyberlaneUiStyle::Display(float Px, float TrackingEm) const {
  return UiStyle::Font(UiStyle::Inter(), UiStyle::DisplayCut.Name, Px, TrackingEm);
}

FSlateFontInfo FCyberlaneUiStyle::Label() const {
  return Text(TMicro, 700, TrackLabel);
}

FSlateFontInfo FCyberlaneUiStyle::HudLabel(float MicroPx) const {
  constexpr float HudLabelTrackingEm = 0.14f;
  return Mono(MicroPx, 650, HudLabelTrackingEm);
}

// “Allies” is supplied by the view. In the HUD, “the team colour” means this absolute colour and its dim shade.
FLinearColor FCyberlaneUiStyle::TeamColour(cl::view::Team Team) const {
  if (Team == cl::view::Team::A) return CTeamA;
  if (Team == cl::view::Team::B) return CTeamB;
  return Neutral;
}

FLinearColor FCyberlaneUiStyle::TeamDim(cl::view::Team Team) const {
  if (Team == cl::view::Team::A) return CTeamADim;
  if (Team == cl::view::Team::B) return CTeamBDim;
  return Neutral;
}

FLinearColor FCyberlaneUiStyle::DamageInk(cl::view::Text Type) const {
  if (Type == "kinetic") return CKinetic;
  if (Type == "tech") return CTech;
  if (Type == "override") return COverride;
  return CInk;
}

float FCyberlaneUiStyle::Ease(float T) const {
  if (T <= 0.f) return 0.f;
  if (T >= 1.f) return 1.f;
  // Invert the monotonic x coordinate before sampling y at the same parameter.
  constexpr int32 BisectionSteps = 24;
  float Low = 0.f;
  float High = 1.f;
  for (int32 Step = 0; Step < BisectionSteps; ++Step) {
    const float Mid = (Low + High) * 0.5f;
    if (UiStyle::Bezier(Mid, EaseX1, EaseX2) < T)
      Low = Mid;
    else
      High = Mid;
  }
  return UiStyle::Bezier((Low + High) * 0.5f, EaseY1, EaseY2);
}
