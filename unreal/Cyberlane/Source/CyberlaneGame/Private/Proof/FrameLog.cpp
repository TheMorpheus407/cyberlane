#include "FrameLog.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneFrameLog, Log, All);

namespace {
constexpr double kMatchSeconds = 10.0;
enum class EStretch : uint8 { Loading, Countdown, Match };
struct FNoted {
  double At = 0.0, Clock = 0.0, Ms = 0.0, Into = 0.0;
  EStretch Stretch = EStretch::Loading;
};
struct FState {
  FString File;
  TArray<FNoted> Frames;
  double Began = 0.0, Last = 0.0, MatchAt = 0.0, CountdownAt = 0.0;
  bool bAsked = false, bRunning = false, bWritten = false;
};
FState& State() {
  static FState Value;
  return Value;
}
const TCHAR* StretchName(EStretch Stretch) {
  return Stretch == EStretch::Loading ? TEXT("loading") : Stretch == EStretch::Countdown ? TEXT("countdown") : TEXT("match");
}

void Sum(const TCHAR* Title, const TArray<FNoted>& Frames, TFunctionRef<bool(const FNoted&)> Of) {
  TArray<double> Ms;
  for (const FNoted& F : Frames)
    if (Of(F)) Ms.Add(F.Ms);
  if (Ms.Num() == 0) return;
  double Total = 0.0;
  int32 Over33 = 0, Over50 = 0, Over100 = 0;
  for (double Value : Ms) {
    Total += Value;
    Over33 += Value > 33.3;
    Over50 += Value > 50.0;
    Over100 += Value > 100.0;
  }
  Ms.Sort();
  const auto Share = [&Ms](double Part) { return Ms[FMath::Min(Ms.Num() - 1, static_cast<int32>(Part * Ms.Num()))]; };
  UE_LOG(LogCyberlaneFrameLog, Display,
         TEXT("CYBERLANE frames %s: %d frames in %.2f s, ms mean %.2f, median %.2f, p95 %.2f, p99 %.2f, max %.2f; over 33 ms %d, over 50 ms %d, over 100 ms %d"), Title,
         Ms.Num(), Total / 1000.0, Total / Ms.Num(), Share(0.5), Share(0.95), Share(0.99), Ms.Last(), Over33, Over50, Over100);
}

void Write(FState& S) {
  S.bWritten = true;
  FString Text = TEXT("seconds,stretch,clock,ms\n");
  for (const FNoted& F : S.Frames) Text += FString::Printf(TEXT("%.4f,%s,%.3f,%.3f\n"), F.At, StretchName(F.Stretch), F.Clock, F.Ms);
  FFileHelper::SaveStringToFile(Text, *S.File);
  Sum(TEXT("loading"), S.Frames, [](const FNoted& F) { return F.Stretch == EStretch::Loading; });
  Sum(TEXT("countdown"), S.Frames, [](const FNoted& F) { return F.Stretch == EStretch::Countdown; });
  Sum(TEXT("countdown first second"), S.Frames, [](const FNoted& F) { return F.Stretch == EStretch::Countdown && F.Into < 1.0; });
  Sum(TEXT("match first second"), S.Frames, [](const FNoted& F) { return F.Stretch == EStretch::Match && F.Into < 1.0; });
  Sum(TEXT("match first ten seconds"), S.Frames, [](const FNoted& F) { return F.Stretch == EStretch::Match; });
  UE_LOG(LogCyberlaneFrameLog, Display, TEXT("CYBERLANE frames: %d written to %s"), S.Frames.Num(), *S.File);
}
}  // namespace

void CyberlaneFrameLog::Note(const cl::view::Frame& Frame) {
  FState& S = State();
  if (!S.bAsked) {
    S.bAsked = true;
    FParse::Value(FCommandLine::Get(), TEXT("CyberlaneFrameLog="), S.File);
  }
  if (S.File.IsEmpty() || S.bWritten) return;
  const double Now = FPlatformTime::Seconds();
  const bool bLoading = Frame.screen == cl::view::Screen::Loading, bMatch = Frame.screen == cl::view::Screen::Match;
  if (!S.bRunning) {
    if (!bLoading) return;
    S.bRunning = true;
    S.Began = S.Last = Now;
    S.MatchAt = S.CountdownAt = 0.0;
    S.Frames.Reset();
    return;
  }
  if (!bLoading && !bMatch) {
    Write(S);
    return;
  }
  FNoted Noted;
  Noted.Stretch = bMatch ? EStretch::Match : Frame.loading.phase == cl::view::LoadingPhase::Loading ? EStretch::Loading : EStretch::Countdown;
  if (Noted.Stretch == EStretch::Loading) S.CountdownAt = 0.0;
  if (Noted.Stretch == EStretch::Countdown && S.CountdownAt == 0.0) S.CountdownAt = S.Last;
  if (bMatch && S.MatchAt == 0.0) S.MatchAt = S.Last;
  Noted.At = Now - S.Began;
  Noted.Clock = Frame.now;
  Noted.Ms = (Now - S.Last) * 1000.0;
  // Seconds into the stretch at the frame's beginning: a frame that carries a stall belongs to the second it began in.
  Noted.Into = bMatch ? S.Last - S.MatchAt : Noted.Stretch == EStretch::Countdown ? S.Last - S.CountdownAt : 0.0;
  S.Last = Now;
  if (bMatch && Noted.Into >= kMatchSeconds) {
    Write(S);
    return;
  }
  S.Frames.Add(Noted);
}
