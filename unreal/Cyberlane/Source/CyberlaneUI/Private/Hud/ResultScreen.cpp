// The result of the match: first the moment (the world dims, bars close in, the title strikes with the stinger),
// then the results in the menu's family, centred on the view: the title, the own figure's stage painting with the own
// score, the match's facts and both teams' tables, the way back. Design: docs/unreal/modules/ui/hud.md, section
// ResultScreen.cpp. Browser reference for the strings and the facts: game/hud/scoreboard.ts:72-95,
// ui/hud-dialogs.css:41-85.
//
// Everything is placed around the view's middle from the view's own width and height, so it is centred at every
// size and interface scale. The element keeps its own clock from the first frame the result shows: the client's
// sounds of the end run on the same moment (audio/sheet.md 5.8: the stinger 1.35 s after the winner is known, the
// announcer's call at 2.15 s, the own figure's line at 4.1 s), and the title strikes with the stinger.
#include "Common/UiBrushes.h"
#include "CyberlaneUILog.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HudDialog.h"
#include "Menu/MenuPieces.h"
#include "Rendering/SlateRenderer.h"
#include "Scoreboard.h"
#include "UObject/StrongObjectPtr.h"

namespace ResultScreen {

using namespace CyberlaneHudPaint;

// ---- The timeline, in seconds from the first frame the result shows ------------------------------------------------
constexpr float AnchorWait = 0.8f;         // without a stinger named, the clock starts this long after the result showed
constexpr float Strike = 1.35f;            // the stinger's start: the title strikes
constexpr float ResultsAt = 3.9f;          // the title leaves the middle and the results come
constexpr float ResultsLength = 0.7f;
constexpr float SkipAfter = 0.8f;          // a click brings the results from this long after the strike
constexpr float RevealAfter = 0.25f, RevealStep = 0.09f, RevealLength = 0.38f;
constexpr float DimLength = 1.2f, DimBefore = 0.5f, DimAfter = 0.66f;
constexpr float BarsLength = 0.8f, BarsVh = 8.f;
constexpr float BandOpen = 0.22f, StreakGrow = 0.18f, StreakFade = 0.6f;
constexpr float FlashLength = 0.45f, FlashDepth = 0.4f;
constexpr float SlamLength = 0.32f, SlamFrom = 1.5f, EchoLength = 0.55f, EchoTo = 1.3f;
constexpr float FallLength = 0.6f, FallVh = 5.f, GlitchLength = 0.75f, GlitchStep = 0.07f;
constexpr float SheenAt = 0.35f, SheenLength = 0.7f;
constexpr float SparkLife = 1.25f;
constexpr int32 SparkCount = 40;
constexpr float EmblemAt = 0.12f, EmblemLength = 0.35f;
constexpr float WinnerAt = 0.5f, WinnerLength = 0.3f;

// ---- Sizes; px unless said ------------------------------------------------------------------------------------------
constexpr float MomentAtVh = 47.f;         // the title's middle during the moment
constexpr float BigLeast = 64.f, BigVw = 11.5f, BigVh = 19.f, BigMost = 280.f;
constexpr float SmallLeast = 40.f, SmallVw = 4.8f, SmallVh = 8.f, SmallMost = 96.f;
constexpr float TitleTracking = -0.05f, BandAbove = 0.78f, BandBelow = 0.16f;   // the band: above the title's middle and below the winner line, of the title's size
constexpr float EmblemUnits = 35.f, EmblemBig = 1.45f, EmblemIcon = 0.7f, HeadGap = 8.f;
constexpr float WinnerPadX = 5.f, WinnerPadBottom = 3.f, WinnerLine = 2.f, WinnerBig = 1.7f;
constexpr float BlockVw = 90.f, BlockVh = 94.f, TablesMost = 1100.f;
constexpr float HeroLeast = 210.f, HeroVw = 17.f, HeroMost = 330.f, HeroLeastHeight = 280.f, HeroVh = 38.f, HeroMostHeight = 500.f;
constexpr float Gap = 14.f, SectionGapVh = 2.2f;
constexpr float FactPadVw = 0.7f, FactGap = 4.f, FactUnits = 17.f, FactLine = 1.2f;
constexpr float NotePadY = 8.f, NoteBar = 3.f;
constexpr float TablesPadUnits = 9.f, BoardHeadUnits = 24.f;
constexpr float FootPad = 14.f, ButtonUnits = 36.f, ButtonPadX = 22.f, ButtonTracking = 0.06f, KeyGap = 10.f;
constexpr float BodyLine = 1.4f, LabelLine = 1.2f;
constexpr float HeroPad = 12.f, HeroNameUnits = 30.f, HeroScoreUnits = 22.f;
constexpr float WheelStep = 48.f;
constexpr float Rise = 18.f;               // a section comes up by this much while it fades in
const FLinearColor Night = FLinearColor(FColor(0x05, 0x0e, 0x1d));
const FLinearColor Deck = FLinearColor(FColor(0x07, 0x13, 0x21));
constexpr float DeckFrom = 0.84f, DeckTo = 0.95f;   // the shade over the deck picture, middle and edges
const FLinearColor DefeatInk = FLinearColor(FColor(0xb9, 0xc4, 0xd8));

// ---- Easing ----------------------------------------------------------------------------------------------------------
float Share(float Now, float From, float Length) { return FMath::Clamp((Now - From) / Length, 0.f, 1.f); }
float OutCubic(float T) { return 1.f - FMath::Pow(1.f - T, 3.f); }
float OutExpo(float T) { return T >= 1.f ? 1.f : 1.f - FMath::Pow(2.f, -10.f * T); }
float InOut(float T) { return T * T * (3.f - 2.f * T); }
float OutBack(float T) {
  constexpr float C1 = 1.70158f, C3 = C1 + 1.f;
  return 1.f + C3 * FMath::Pow(T - 1.f, 3.f) + C1 * FMath::Pow(T - 1.f, 2.f);
}
/** A fixed number in 0..1 for a pair of indices: the sparks and the glitch are the same in every run. */
float Dice(int32 A, int32 B) { return FMath::Frac(FMath::Sin(A * 12.9898f + B * 78.233f) * 43758.5453f + 1.f); }
float Even(float Px, float Step = 2.f) { return FMath::Max(Step, FMath::RoundToFloat(Px / Step) * Step); }

/** The same surface with its colours' alpha multiplied; hand its layer back with Close. */
FSurface Faded(const FSurface& Surface, float Opacity) { return FSurface{Surface.Out, Surface.Layer, Surface.Geometry, Surface.Context, Surface.Opacity * Opacity}; }
void Close(const FSurface& Surface, const FSurface& Part) { Surface.Layer = FMath::Max(Surface.Layer, Part.Layer) + 1; }

/** A picture's part (corners in its 0..1) over the box, multiplied by the tint. */
void Picture(const FSurface& Surface, const FSlateRect& Box, const FSlateBrush& Brush, FVector2f From, FVector2f To, const FLinearColor& Tint) {
  if (!FSlateApplication::IsInitialized() || Box.Right <= Box.Left || Box.Bottom <= Box.Top) return;
  const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(Brush);
  const FSlateRenderTransform& Transform = Surface.Geometry.GetAccumulatedRenderTransform();
  FLinearColor Shown = Tint;
  Shown.A *= Surface.Opacity;
  const FColor Colour = Shown.ToFColorSRGB();
  TArray<FSlateVertex, TInlineAllocator<4>> Corners;
  Corners.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(Box.Left, Box.Top), From, Colour));
  Corners.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(Box.Right, Box.Top), FVector2f(To.X, From.Y), Colour));
  Corners.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(Box.Right, Box.Bottom), To, Colour));
  Corners.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(Box.Left, Box.Bottom), FVector2f(From.X, To.Y), Colour));
  const TArray<FSlateVertex> Vertices(Corners);
  const TArray<SlateIndex> Indices = {0, 1, 2, 0, 2, 3};
  FSlateDrawElement::MakeCustomVerts(Surface.Out, Surface.Layer, Handle, Vertices, Indices, nullptr, 0, 0);
}

/** The picture covering the box (CSS object-fit: cover), the free room shared by Anchor. */
void Cover(const FSurface& Surface, const FSlateRect& Box, const FSlateBrush& Brush, FVector2f Anchor, const FLinearColor& Tint) {
  const FVector2f Area(Box.Right - Box.Left, Box.Bottom - Box.Top), Whole(Brush.ImageSize.X, Brush.ImageSize.Y);
  if (Whole.X <= 0.f || Whole.Y <= 0.f || Area.X <= 0.f || Area.Y <= 0.f) return;
  const float Grow = FMath::Max(Area.X / Whole.X, Area.Y / Whole.Y);
  const FVector2f Seen = Area / (Whole * Grow);
  const FVector2f From = (FVector2f(1.f, 1.f) - Seen) * Anchor;
  Picture(Surface, Box, Brush, From, From + Seen, Tint);
}

/** A picture of the interface, loaded once and kept while the element lives. */
struct FArt {
  TStrongObjectPtr<UTexture2D> Texture;
  FSlateBrush Brush;
  FString Path;

  void Show(const FString& InPath) {
    if (InPath == Path) return;
    Path = InPath;
    Texture.Reset(Path.IsEmpty() ? nullptr : LoadObject<UTexture2D>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
    Brush = FSlateBrush();
    if (Texture.IsValid()) {
      Brush.SetResourceObject(Texture.Get());
      Brush.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
    }
  }
  bool IsThere() const { return Texture.IsValid(); }
};

enum class EOutcome : uint8 { Victory, Defeat, Draw };

class SElement final : public SCyberlaneHudDialog {
public:
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext) {
    SCyberlaneHudDialog::Construct(InArgs, InContext);
    Core = CyberlaneIcon::Find(ECyberlaneIconFamily::Line, FStringView(TEXT("core")));
  }

  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    const cl::view::Result& Result = Frame.result;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const FCyberlaneUiScale& Scale = InContext.Scale;
    const float U = Scale.Unit;
    TakeViewport(InContext);

    // The clock: a result that was not shown in the last frames starts its moment anew. It runs from the frame the
    // sound of the end is asked for (the view's music names the stinger; the audio module plays it 1.35 s later):
    // the result itself shows a little earlier, as soon as the deciding view has arrived. A view that never names a
    // stinger (a recorded match) starts the clock after AnchorWait. The clock adds up the frames' own lengths, as
    // the audio module's does, so that the title and the stinger strike in the same frame on a machine that stalls.
    if (GFrameCounter - SeenAt > 3) {
      Waited = 0.f;
      Age = 0.f;
      bAnchored = false;
      Scroll = 0.f;
    } else if (bAnchored) {
      Age += static_cast<float>(Frame.delta);
    } else {
      Waited += static_cast<float>(Frame.delta);
    }
    SeenAt = GFrameCounter;
    if (!bAnchored && (!Frame.audio.music.stinger.empty() || Waited >= AnchorWait)) {
      bAnchored = true;
      UE_LOG(LogCyberlaneUI, Display, TEXT("CYBERLANE result: \"%s\" %.2f s after it showed: the title strikes in %.2f s, the results come in %.2f s"),
             *CyberlaneUiText::String(Result.title), Waited, Strike, ResultsAt);
    }

    Title.Set(Result.title, true);
    Winner.Set(Result.winnerLine);
    Takedowns.Set(Result.takedowns);
    MatchTime.Set(Result.matchTime);
    Tier.Set(Result.tierLine);
    Outcome = Result.winner == cl::view::Relation::Ally ? EOutcome::Victory : Result.winner == cl::view::Relation::Enemy ? EOutcome::Defeat : EOutcome::Draw;
    Tone = Result.winnerTeam == cl::view::Team::Neutral ? Style.CAccent : Style.TeamColour(Result.winnerTeam);
    OwnTone = Frame.self.team == cl::view::Team::Neutral ? Style.CAccent : Style.TeamColour(Frame.self.team);
    if (Figure.Set(Result.figure, true)) {
      Stage.Show(CyberlaneMenu::PicturePath(CyberlaneMenu::EPicture::Stage, Result.figure));
      Face = CyberlanePortrait::Find(Result.figure);
    }
    Backdrop.Show(CyberlaneMenu::PicturePath(CyberlaneMenu::EPicture::Deck));
    bOwnRow = false;
    for (const cl::view::ScoreRow& Row : Frame.hud.scoreboard.rows) {
      if (!Row.own) continue;
      bOwnRow = true;
      OwnName.Set(Row.name, true);
      const int32 Values[4] = {Row.kills, Row.deaths, Row.assists, Row.lastHits};
      for (int32 Index = 0; Index < 4; ++Index) {
        if (Values[Index] == OwnValues[Index]) continue;
        OwnValues[Index] = Values[Index];
        OwnScores[Index] = Values[Index] < 0 ? FString(TEXT("—")) : FString::FromInt(Values[Index]);
      }
    }

    // ---- The results' block, laid out around the view's middle.
    const float W = static_cast<float>(InContext.Viewport.X), H = static_cast<float>(InContext.Viewport.Y);
    Big = Even(FCyberlaneUiScale::Clamp(BigLeast, FMath::Min(Scale.Vw(BigVw), Scale.Vh(BigVh)), BigMost));
    Small = Even(FCyberlaneUiScale::Clamp(SmallLeast, FMath::Min(Scale.Vw(SmallVw), Scale.Vh(SmallVh)), SmallMost));
    const float HeroWidth = FCyberlaneUiScale::Clamp(HeroLeast, Scale.Vw(HeroVw), HeroMost);
    const float TablesWidth = FMath::Min(Scale.Vw(BlockVw) - HeroWidth - Gap, TablesMost);
    const float BlockWidth = HeroWidth + Gap + TablesWidth;
    const float SectionGap = Scale.Vh(SectionGapVh);
    const float WinnerHeight = Winner.IsEmpty() ? 0.f : HeadGap + Scale.Text * BodyLine + WinnerPadBottom + WinnerLine;
    HeadHeight = EmblemUnits * U + HeadGap + Small + WinnerHeight;
    FactsHeight = Scale.Vw(FactPadVw) * 2.f + Scale.Micro * LabelLine + FactGap + FactUnits * U * FactLine + 2.f;
    const float NoteHeight = Tier.IsEmpty() ? 0.f : NotePadY * 2.f + Scale.Text * BodyLine + Gap;
    const float Foot = FootPad + ButtonUnits * U;
    Tables.Take(InContext, TablesWidth - 2.f - TablesPadUnits * U * 2.f, PaintedScale());
    const float TablesContent = BoardHeadUnits * U + Tables.Height() + TablesPadUnits * U * 2.f + 2.f;
    const float Fixed = HeadHeight + SectionGap + NoteHeight + SectionGap + Foot;
    const float Wanted = FMath::Max(FCyberlaneUiScale::Clamp(HeroLeastHeight, Scale.Vh(HeroVh), HeroMostHeight), FactsHeight + Gap + TablesContent);
    const float MainHeight = FMath::Max(FactsHeight + Gap + 80.f, FMath::Min(Wanted, Scale.Vh(BlockVh) - Fixed));
    const float Left = FMath::RoundToFloat((W - BlockWidth) * 0.5f);
    const float Top = FMath::RoundToFloat((H - Fixed - MainHeight) * 0.5f);
    HeadTop = Top;
    float Y = Top + HeadHeight + SectionGap;
    Note = FSlateRect(Left, Y, Left + BlockWidth, Y + (Tier.IsEmpty() ? 0.f : NoteHeight - Gap));
    Y += NoteHeight;
    Hero = FSlateRect(Left, Y, Left + HeroWidth, Y + MainHeight);
    Facts = FSlateRect(Hero.Right + Gap, Y, Left + BlockWidth, Y + FactsHeight);
    Board = FSlateRect(Facts.Left, Facts.Bottom + Gap, Facts.Right, Y + MainHeight);
    TablesHeight = TablesContent;
    Scroll = FMath::Clamp(Scroll, 0.f, FMath::Max(0.f, TablesContent - (Board.Bottom - Board.Top)));
    {
      // The boxes Draw makes once the tables have come in, for the tooltip of what the pointer rests on in them
      // (a Program's description, a name that was cut).
      const FSlateRect Inside = Board.InsetBy(1.f);
      const float BoardHead = BoardHeadUnits * U;
      const FSlateRect TablesView(Inside.Left, Inside.Top + BoardHead, Inside.Right, Inside.Bottom);
      const float Free = FMath::Max(0.f, (TablesView.Bottom - TablesView.Top) - (TablesHeight - BoardHead - 2.f));
      Tables.FollowTip(*this, Pointer, TablesView, FVector2D(TablesView.Left + TablesPadUnits * U, TablesView.Top + TablesPadUnits * U + Free * 0.5f - Scroll));
    }
    Y += MainHeight + SectionGap;
    // "Back to lobby" is the widget's own (hud.md marks it); a primary button shows its text in capitals.
    static const FString Back(TEXT("BACK TO LOBBY")), Enter(TEXT("Enter"));
    const float ButtonWidth = Measure(Style.Text(Style.TSmall, 800, ButtonTracking), Back, PaintedScale()).X + ButtonPadX * 2.f;
    const float KeyWidth = CyberlaneHudDialog::KeyCapWidth(InContext, Enter, PaintedScale());
    const float ButtonLeft = (W - ButtonWidth) * 0.5f;
    Button = FSlateRect(ButtonLeft, Y + FootPad, ButtonLeft + ButtonWidth, Y + FootPad + ButtonUnits * U);
    KeyAt = FVector2D(Button.Right + KeyGap, (Button.Top + Button.Bottom) * 0.5f);
    (void)KeyWidth;
  }

private:
  /** How far the results have come: 0 during the moment, 1 once the title has reached its place above them. */
  float Settled() const { return InOut(Share(Age, ResultsAt, ResultsLength)); }
  /** How far the section with this index has come in (they follow each other). */
  float Revealed(int32 Index) const { return Share(Age, ResultsAt + RevealAfter + RevealStep * Index, RevealLength); }
  bool CanLeave() const { return Age >= ResultsAt + ResultsLength; }

  virtual void Draw(const FSurface& Surface) const override {
    const FCyberlaneUiStyle& Style = Surface.Style();
    const FCyberlaneUiScale& Scale = Surface.Scale();
    const float U = Scale.Unit;
    const float W = Box.Right - Box.Left, H = Box.Bottom - Box.Top;
    const float Centre = W * 0.5f;
    const float Struck = Age - Strike;          // seconds since the title struck; negative before
    const float M = Settled();
    const bool bWon = Outcome == EOutcome::Victory;
    const float MomentY = Scale.Vh(MomentAtVh);

    // ---- The world dims; the results' backdrop (the menu's deck under its shade) comes over it.
    {
      const float Dim = FMath::Lerp(DimBefore * InOut(Share(Age, 0.f, DimLength)), DimAfter, Share(Struck, 0.f, 0.3f));
      Fill(Surface, FSlateRect(0.f, 0.f, W, H), Night.CopyWithNewOpacity(FMath::Lerp(Dim, Backdrop.IsThere() ? Dim : 0.94f, M)));
      Surface.Lift();
      // The winner's light from the middle: it flares when the title strikes and stays as a glow behind it.
      if (Struck > 0.f) {
        const float Flare = FMath::Lerp(bWon ? 0.5f : 0.3f, bWon ? 0.2f : 0.12f, OutCubic(Share(Struck, 0.f, 0.8f))) * (1.f - M);
        Halo(Surface, FVector2D(Centre, MomentY), FVector2D(W * 0.55f, H * 0.42f), Tone.CopyWithNewOpacity(Flare));
        Surface.Lift();
      }
      if (M > 0.f) {
        const FSurface Back = Faded(Surface, M);
        if (Backdrop.IsThere()) {
          // The shade's colour first and the picture over it at what the shade lets through, so that the backdrop
          // comes in as dark as it stays (a picture faded in under a shade that fades in is bright half-way).
          Fill(Back, FSlateRect(0.f, 0.f, W, H), Deck);
          Back.Lift();
          Cover(Back, FSlateRect(0.f, 0.f, W, H), Backdrop.Brush, FVector2f(0.5f, 0.5f), FLinearColor(1.f, 1.f, 1.f, 1.f - DeckFrom));
          Back.Lift();
          FMesh Mesh(Back);
          const float Edge = (DeckTo - DeckFrom) / (1.f - DeckFrom);
          Mesh.BlendQuad(FSlateRect(0.f, 0.f, Centre, H), Deck.CopyWithNewOpacity(Edge), Deck.CopyWithNewOpacity(0.f), false);
          Mesh.BlendQuad(FSlateRect(Centre, 0.f, W, H), Deck.CopyWithNewOpacity(0.f), Deck.CopyWithNewOpacity(Edge), false);
          Mesh.Draw();
          Back.Lift();
        }
        // The winner's glow behind the head of the block.
        Halo(Back, FVector2D(Centre, HeadTop + HeadHeight * 0.5f), FVector2D(W * 0.36f, HeadHeight * 1.6f), Tone.CopyWithNewOpacity(bWon ? 0.2f : 0.11f));
        Close(Surface, Back);
      }
    }

    // ---- The moment: bars, the band behind the title, the streak, the sparks, the flash.
    // The band reaches from the emblem's middle (the emblem sits on its upper edge) to under the winner line.
    const float BandUp = Big * BandAbove;
    const float BandDown = Big * 0.5f + (Winner.IsEmpty() ? 0.f : HeadGap + Big * 0.1f + FMath::RoundToFloat(Scale.Text * WinnerBig) * BodyLine + WinnerPadBottom + WinnerLine) + Big * BandBelow;
    const float BandHeight = BandUp + BandDown;
    if (M < 1.f) {
      const FSurface Moment = Faded(Surface, 1.f - M);
      const float Bar = Scale.Vh(BarsVh) * OutCubic(Share(Age, 0.f, BarsLength));
      Fill(Moment, FSlateRect(0.f, 0.f, W, Bar), Style.CVoid.CopyWithNewOpacity(0.94f));
      Fill(Moment, FSlateRect(0.f, H - Bar, W, H), Style.CVoid.CopyWithNewOpacity(0.94f));
      Fill(Moment, FSlateRect(0.f, Bar, W, Bar + Moment.Hair()), Tone.CopyWithNewOpacity(0.5f * Share(Age, 0.2f, 0.8f)));
      Fill(Moment, FSlateRect(0.f, H - Bar - Moment.Hair(), W, H - Bar), Tone.CopyWithNewOpacity(0.5f * Share(Age, 0.2f, 0.8f)));
      Moment.Lift();
      if (Struck > 0.f) {
        // The band opens from a line.
        const float Open = OutExpo(Share(Struck, 0.f, BandOpen));
        const float Grown = FMath::Max(1.f / BandHeight, Open);
        const FSlateRect Band(0.f, MomentY - BandUp * Grown, W, MomentY + BandDown * Grown);
        {
          FMesh Mesh(Moment);
          const FLinearColor Body = FCyberlaneUiStyle::Mix(Tone, 0.07f, Night);
          Mesh.BlendQuad(FSlateRect(0.f, Band.Top, Centre, Band.Bottom), Body.CopyWithNewOpacity(0.8f), Body.CopyWithNewOpacity(0.96f), false);
          Mesh.BlendQuad(FSlateRect(Centre, Band.Top, W, Band.Bottom), Body.CopyWithNewOpacity(0.96f), Body.CopyWithNewOpacity(0.8f), false);
          Mesh.Draw();
          Moment.Lift();
          // Its two edges: the winner's colour, strongest in the middle.
          const float Edge = FMath::Max(2.f, Big * 0.014f);
          const FLinearColor Lit = FCyberlaneUiStyle::Mix(FLinearColor::White, bWon ? 0.35f : 0.f, Tone).CopyWithNewOpacity(bWon ? 1.f : 0.7f), Clear = Tone.CopyWithNewOpacity(0.f);
          for (const float At : {Band.Top - Edge, Band.Bottom}) {
            Mesh.BlendQuad(FSlateRect(W * 0.04f, At, Centre, At + Edge), Clear, Lit, false);
            Mesh.BlendQuad(FSlateRect(Centre, At, W * 0.96f, At + Edge), Lit, Clear, false);
          }
          Mesh.Draw();
          Moment.Lift();
        }
        // The streak: a line of light that runs out from the middle and fades.
        {
          const float Reach = Centre * OutExpo(Share(Struck, 0.f, StreakGrow));
          const float Seen = 1.f - Share(Struck, StreakGrow, StreakFade);
          const float Thick = FMath::Max(2.f, Big * 0.03f) * (0.4f + 0.6f * Seen);
          const FLinearColor Lit = FCyberlaneUiStyle::Mix(FLinearColor::White, bWon ? 0.7f : 0.2f, Tone).CopyWithNewOpacity(Seen * (bWon ? 0.95f : 0.6f));
          FMesh Mesh(Moment);
          Mesh.BlendQuad(FSlateRect(Centre - Reach, MomentY - Thick * 0.5f, Centre, MomentY + Thick * 0.5f), Lit.CopyWithNewOpacity(0.f), Lit, false);
          Mesh.BlendQuad(FSlateRect(Centre, MomentY - Thick * 0.5f, Centre + Reach, MomentY + Thick * 0.5f), Lit, Lit.CopyWithNewOpacity(0.f), false);
          Mesh.Draw();
          Moment.Lift();
        }
        if (bWon) {
          // Sparks thrown out along the band, slanted as the title's letters.
          if (Struck < SparkLife) {
            FMesh Mesh(Moment);
            const float Life = Struck / SparkLife;
            for (int32 Index = 0; Index < SparkCount; ++Index) {
              const float Side = Index % 2 == 0 ? 1.f : -1.f;
              const float Speed = FMath::Lerp(0.18f, 0.62f, Dice(Index, 1)) * W;
              const float Far = Big * 0.6f + Speed * (1.f - FMath::Exp(-3.2f * Struck)) / 1.6f;
              const float Height = (Dice(Index, 2) - 0.5f) * BandHeight * 1.5f;
              const float Long = FMath::Lerp(0.1f, 0.5f, Dice(Index, 3)) * Big * (1.f - Life * 0.6f);
              const float Thick = FMath::Lerp(1.5f, 4.f, Dice(Index, 4));
              const float Seen = FMath::Square(1.f - Life) * FMath::Lerp(0.35f, 0.95f, Dice(Index, 5));
              const FVector2D From(Centre + Side * Far, MomentY + Height);
              const FLinearColor Colour = FCyberlaneUiStyle::Mix(FLinearColor::White, Dice(Index, 6) * 0.8f, Tone).CopyWithNewOpacity(Seen);
              Mesh.Stroke(From, From + FVector2D(Side * Long, -Side * Long * 0.21f), Thick, Colour);
            }
            Mesh.Draw();
            Moment.Lift();
          }
          // The sheen: one bar of light across the band.
          const float Run = Share(Struck, SheenAt, SheenLength);
          if (Run > 0.f && Run < 1.f) {
            const CyberlaneHudDialog::FClip Clip(Moment, Band);
            const float Wide = W * 0.09f, Lean = BandHeight * 0.3f;
            const float X = FMath::Lerp(-Wide * 2.f, W + Wide, InOut(Run));
            FMesh Mesh(Moment);
            const FLinearColor Lit = FLinearColor(1.f, 1.f, 1.f, 0.2f), Clear = FLinearColor(1.f, 1.f, 1.f, 0.f);
            const SlateIndex A = Mesh.Corner(FVector2D(X + Lean, Band.Top), Clear), B = Mesh.Corner(FVector2D(X + Lean + Wide * 0.5f, Band.Top), Lit),
                             C = Mesh.Corner(FVector2D(X + Lean + Wide, Band.Top), Clear), D = Mesh.Corner(FVector2D(X - Lean, Band.Bottom), Clear),
                             E = Mesh.Corner(FVector2D(X - Lean + Wide * 0.5f, Band.Bottom), Lit), F = Mesh.Corner(FVector2D(X - Lean + Wide, Band.Bottom), Clear);
            Mesh.Triangle(A, B, E);
            Mesh.Triangle(A, E, D);
            Mesh.Triangle(B, C, F);
            Mesh.Triangle(B, F, E);
            Mesh.Draw();
            Moment.Lift();
          }
        }
      }
      Close(Surface, Moment);
    }

    // ---- The head: emblem, title, winner line. It strikes in the view's middle and settles above the results.
    if (Struck > 0.f) {
      const float TitleSize = FMath::Lerp(Big, Small, M);
      const float Emblem = EmblemUnits * U * FMath::Lerp(EmblemBig, 1.f, M);
      const float TitleMiddle = FMath::Lerp(MomentY, HeadTop + EmblemUnits * U + HeadGap + Small * 0.5f, M);
      const float EmblemMiddle = TitleMiddle - TitleSize * 0.5f - FMath::Lerp(HeadGap + Big * 0.12f, HeadGap, M) - Emblem * 0.5f;
      const float WinnerTop = TitleMiddle + TitleSize * 0.5f + FMath::Lerp(HeadGap + Big * 0.1f, HeadGap, M);

      // The emblem: a square on its corner in the winner's colour, holding the Core.
      {
        const float Grown = OutBack(Share(Struck, EmblemAt, EmblemLength));
        if (Struck > EmblemAt) {
          const float Half = Emblem * 0.5f * Grown;
          const FVector2D Middle(Centre, EmblemMiddle);
          const float Reach = Half * UE_SQRT_2;
          const FVector2D Outer[] = {Middle + FVector2D(0, -Reach), Middle + FVector2D(Reach, 0), Middle + FVector2D(0, Reach), Middle + FVector2D(-Reach, 0)};
          const float Inset = Reach - FMath::Max(Surface.Hair(), Emblem * 0.035f) * UE_SQRT_2;
          const FVector2D Inner[] = {Middle + FVector2D(0, -Inset), Middle + FVector2D(Inset, 0), Middle + FVector2D(0, Inset), Middle + FVector2D(-Inset, 0)};
          Halo(Surface, Middle, FVector2D(Reach * 3.2f, Reach * 3.2f), Tone.CopyWithNewOpacity(0.2f));
          Surface.Lift();
          FMesh Mesh(Surface);
          Mesh.Convex(Outer, Tone);
          Mesh.Draw();
          Surface.Lift();
          FMesh Ground(Surface);
          Ground.Convex(Inner, Style.HudInset);
          Ground.Draw();
          Surface.Lift();
          const float IconHalf = Half * EmblemIcon;
          Icon(Surface, FSlateRect(Middle.X - IconHalf, Middle.Y - IconHalf, Middle.X + IconHalf, Middle.Y + IconHalf), Core, Tone);
          Surface.Lift();
        }
      }

      // The title.
      {
        const FLinearColor InkColour = Outcome == EOutcome::Defeat ? DefeatInk : Style.CInk;
        float Size = TitleSize, Tracking = TitleTracking, Lift = 0.f, Seen = 1.f;
        if (bWon) {
          const float Slam = OutExpo(Share(Struck, 0.f, SlamLength));
          Size *= FMath::Lerp(SlamFrom, 1.f, Slam);
          Tracking = FMath::Lerp(0.1f, TitleTracking, Slam);
          Seen = Share(Struck, 0.f, 0.07f);
        } else {
          // A lost match: the title comes down heavily and its letters close up slowly.
          const float Fall = OutCubic(Share(Struck, 0.f, FallLength));
          Lift = -Scale.Vh(FallVh) * (1.f - Fall);
          Tracking = FMath::Lerp(0.16f, TitleTracking, OutCubic(Share(Struck, 0.f, 1.6f)));
          Seen = Share(Struck, 0.f, 0.3f);
        }
        Size = Even(Size);
        Tracking = FMath::RoundToFloat(Tracking * 100.f) / 100.f;
        const FVector2D At(Centre, TitleMiddle + Lift);
        const FSlateFontInfo Font = Style.Display(Size, Tracking);
        const FSurface Shown = Faded(Surface, Seen);
        // The echo: the struck title once more, growing and fading.
        if (bWon && Struck < EchoLength && M <= 0.f) {
          const float Gone = Share(Struck, 0.f, EchoLength);
          Text(Shown, At, *Title, FInk(Style.Display(Even(TitleSize * FMath::Lerp(1.f, EchoTo, OutCubic(Gone)), 4.f), TitleTracking), Tone.CopyWithNewOpacity(0.4f * (1.f - Gone))),
               EAlign::Centre, EAlign::Centre);
          Shown.Lift();
        }
        // The glow: the title in the winner's colour around itself.
        const float Glow = Size * 0.03f;
        const FInk Soft(Font, Tone.CopyWithNewOpacity(bWon ? 0.17f : 0.1f));
        for (int32 Step = 0; Step < 8; ++Step) {
          const float Angle = UE_TWO_PI * Step / 8.f;
          Text(Shown, At + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Glow, *Title, Soft, EAlign::Centre, EAlign::Centre);
        }
        Shown.Lift();
        FInk Ink(Font, InkColour);
        Ink.Drop = FVector2D(0.0, FMath::Max(2.0, Size * 0.03));
        Ink.DropColour = Style.CVoid.CopyWithNewOpacity(0.85f);
        const FSlateRect Words = Text(Shown, At, *Title, Ink, EAlign::Centre, EAlign::Centre);
        Shown.Layer += 2;
        // The glitch of a lost match: slices of the title jump aside for a few frames.
        if (Outcome == EOutcome::Defeat && Struck < GlitchLength) {
          const int32 Beat = FMath::FloorToInt32(Struck / GlitchStep);
          const float Strength = 1.f - Struck / GlitchLength;
          for (int32 Slice = 0; Slice < 3; ++Slice) {
            const float Top = Words.Top + Dice(Beat, Slice) * (Words.Bottom - Words.Top) * 0.85f;
            const float High = (0.06f + 0.14f * Dice(Beat, Slice + 7)) * (Words.Bottom - Words.Top);
            const float Aside = (Dice(Beat, Slice + 13) - 0.5f) * Size * 0.22f * Strength;
            const CyberlaneHudDialog::FClip Clip(Shown, FSlateRect(0.f, Top, W, Top + High));
            Text(Shown, At + FVector2D(Aside, 0.0), *Title, FInk(Font, FCyberlaneUiStyle::Mix(Tone, 0.6f, InkColour)), EAlign::Centre, EAlign::Centre);
          }
          Shown.Lift();
        }
        Close(Surface, Shown);
      }

      // The winner line over its rule in the winner's colour.
      if (!Winner.IsEmpty() && Struck > WinnerAt) {
        const float Seen = Share(Struck, WinnerAt, WinnerLength);
        const FSurface Shown = Faded(Surface, Seen);
        const float Size = FMath::RoundToFloat(Scale.Text * FMath::Lerp(WinnerBig, 1.f, M));
        const float Line = Size * BodyLine;
        const FSlateRect Words = Text(Shown, FVector2D(Centre, WinnerTop + Line * 0.5f), *Winner, FInk(Style.Text(Size, 500, 0.02f), Style.CInk), EAlign::Centre, EAlign::Centre);
        const float Half = ((Words.Right - Words.Left) * 0.5f + WinnerPadX) * OutCubic(Seen);
        Fill(Shown, FSlateRect(Centre - Half, WinnerTop + Line + WinnerPadBottom, Centre + Half, WinnerTop + Line + WinnerPadBottom + WinnerLine), Tone);
        Close(Surface, Shown);
      }
    }

    // ---- The results.
    if (M > 0.f) {
      static const FString TakedownsLabel(TEXT("TAKEDOWNS · ALLIES / RIVALS")), TimeLabel(TEXT("MATCH TIME")), Back(TEXT("BACK TO LOBBY")), Enter(TEXT("Enter")),
          Yours(TEXT("YOUR OPERATIVE")), BoardLabel(TEXT("MATCH SCOREBOARD")), ScoreLabel(TEXT("K / D / A")), HitsLabel(TEXT("LAST HITS"));
      const FInk Label(Style.HudLabel(Scale.Micro), Style.HudInkSoft);

      // The note of a queue match: what the match did to the rating.
      if (!Tier.IsEmpty()) {
        const float In = Revealed(0);
        const FSurface Part = Faded(Surface, In);
        const FSlateRect Place = Note.OffsetBy(FVector2f(0.f, Rise * (1.f - OutCubic(In))));
        const float Wide = FMath::Min(Place.Right - Place.Left, static_cast<float>(Measure(Style.Text(Scale.Text, 700), *Tier, Part.PixelScale()).X) + 40.f);
        const FSlateRect Plate(Centre - Wide * 0.5f, Place.Top, Centre + Wide * 0.5f, Place.Bottom);
        Fill(Part, Plate, Style.CPanel);
        Border(Part, Plate, Style.CLineStrong);
        Part.Lift();
        Fill(Part, FSlateRect(Plate.Left + 1.f, Plate.Top + 1.f, Plate.Left + 1.f + NoteBar, Plate.Bottom - 1.f), Style.CAccent);
        TextIn(Part, Plate.InsetBy(FMargin(14.f, 0.f)), *Tier, FInk(Style.Text(Scale.Text, 700), Style.CInk), EAlign::Centre);
        Close(Surface, Part);
      }

      // The own figure: its stage painting, and over the painting's foot the name and the own score.
      {
        const float In = Revealed(1);
        const FSurface Part = Faded(Surface, In);
        const FSlateRect Card = Hero.OffsetBy(FVector2f(0.f, Rise * (1.f - OutCubic(In))));
        Fill(Part, Card, Style.HudInset);
        Part.Lift();
        const FSlateRect Inside = Card.InsetBy(1.f);
        if (Stage.IsThere()) {
          // The paintings hold their figure in the left third; the card shows that part.
          Cover(Part, Inside, Stage.Brush, FVector2f(0.f, 0.3f), FLinearColor::White);
        } else {
          Portrait(Part, Inside, Face, false);
        }
        Part.Lift();
        const float NameSize = HeroNameUnits * U, ScoreSize = HeroScoreUnits * U;
        const float CopyHeight = HeroPad * 2.f + Scale.Micro * LabelLine + NameSize + (bOwnRow ? 10.f + ScoreSize * 1.15f + Scale.Micro * LabelLine + 4.f : 0.f);
        {
          FMesh Mesh(Part);
          const float Soft = CopyHeight * 0.6f;
          Mesh.BlendQuad(FSlateRect(Inside.Left, Inside.Bottom - CopyHeight - Soft, Inside.Right, Inside.Bottom - CopyHeight), Night.CopyWithNewOpacity(0.f), Night.CopyWithNewOpacity(0.88f), true);
          Mesh.Quad(FSlateRect(Inside.Left, Inside.Bottom - CopyHeight, Inside.Right, Inside.Bottom), Night.CopyWithNewOpacity(0.88f), false);
          Mesh.Draw();
        }
        Part.Lift();
        float Y = Inside.Bottom - CopyHeight + HeroPad;
        const float X = Inside.Left + HeroPad, Right = Inside.Right - HeroPad;
        Text(Part, FVector2D(X, Y), bOwnRow && !OwnName.IsEmpty() ? FStringView(*OwnName) : FStringView(Yours), FInk(Style.HudLabel(Scale.Micro), Style.CAccent));
        Y += Scale.Micro * LabelLine;
        {
          FInk Name(Style.Display(NameSize, -0.03f), Style.CInk);
          Name.Drop = FVector2D(0.0, 2.0);
          Name.DropColour = Style.CVoid.CopyWithNewOpacity(0.8f);
          TextIn(Part, FSlateRect(X, Y, Right, Y + NameSize), *Figure, Name);
          Y += NameSize + 10.f;
        }
        if (bOwnRow) {
          Fill(Part, FSlateRect(X, Y - 5.f, Right, Y - 5.f + Part.Hair()), Style.HudBorder);
          const FString Score = OwnScores[0] + TEXT(" / ") + OwnScores[1] + TEXT(" / ") + OwnScores[2];
          const FInk Value(Style.Mono(ScoreSize, 700), Style.CInk);
          Text(Part, FVector2D(X, Y + ScoreSize * 0.575f), Score, Value, EAlign::Start, EAlign::Centre);
          Text(Part, FVector2D(Right, Y + ScoreSize * 0.575f), OwnScores[3], Value, EAlign::End, EAlign::Centre);
          Y += ScoreSize * 1.15f + 4.f;
          Text(Part, FVector2D(X, Y), ScoreLabel, Label);
          Text(Part, FVector2D(Right, Y), HitsLabel, Label, EAlign::End);
        }
        Part.Lift();
        // The card's line in the own team's colour, brightest along the top.
        Border(Part, Card, FSides(OwnTone, OwnTone.CopyWithNewOpacity(0.45f), OwnTone.CopyWithNewOpacity(0.45f), OwnTone.CopyWithNewOpacity(0.45f)));
        Fill(Part, FSlateRect(Card.Left, Card.Top, Card.Right, Card.Top + 3.f), OwnTone);
        Close(Surface, Part);
      }

      // The facts: two equal cells.
      {
        const float In = Revealed(2);
        const FSurface Part = Faded(Surface, In);
        const FSlateRect Place = Facts.OffsetBy(FVector2f(0.f, Rise * (1.f - OutCubic(In))));
        Frame(Part, Place);
        Gradient(Part, Place.InsetBy(1.f), Style.TerminalCell);
        Part.Lift();
        const float Middle = (Place.Left + Place.Right) * 0.5f;
        Fill(Part, FSlateRect(Middle, Place.Top + 1.f, Middle + 1.f, Place.Bottom - 1.f), Style.HudBorder);
        const FInk Value(Style.Mono(FactUnits * U, 700), Style.CInk);
        const float LabelY = Place.Top + 1.f + Scale.Vw(FactPadVw) + Scale.Micro * LabelLine * 0.5f;
        const float ValueY = LabelY + Scale.Micro * LabelLine * 0.5f + FactGap + FactUnits * U * FactLine * 0.5f;
        const float Cells[] = {(Place.Left + Middle) * 0.5f, (Middle + Place.Right) * 0.5f};
        Text(Part, FVector2D(Cells[0], LabelY), TakedownsLabel, Label, EAlign::Centre, EAlign::Centre);
        Text(Part, FVector2D(Cells[0], ValueY), *Takedowns, Value, EAlign::Centre, EAlign::Centre);
        Text(Part, FVector2D(Cells[1], LabelY), TimeLabel, Label, EAlign::Centre, EAlign::Centre);
        Text(Part, FVector2D(Cells[1], ValueY), *MatchTime, Value, EAlign::Centre, EAlign::Centre);
        Close(Surface, Part);
      }

      // Both teams' tables.
      {
        const float In = Revealed(3);
        const FSurface Part = Faded(Surface, In);
        const FSlateRect Place = Board.OffsetBy(FVector2f(0.f, Rise * (1.f - OutCubic(In))));
        Frame(Part, Place);
        const FSlateRect Inside = Place.InsetBy(1.f);
        const float Head = BoardHeadUnits * U;
        Gradient(Part, FSlateRect(Inside.Left, Inside.Top, Inside.Right, Inside.Top + Head), Style.TerminalCell);
        Part.Lift();
        Fill(Part, FSlateRect(Inside.Left, Inside.Top + Head - 1.f, Inside.Right, Inside.Top + Head), Style.HudBorder);
        Text(Part, FVector2D(Inside.Left + TablesPadUnits * U, Inside.Top + Head * 0.5f), BoardLabel, Label, EAlign::Start, EAlign::Centre);
        const FSlateRect View(Inside.Left, Inside.Top + Head, Inside.Right, Inside.Bottom);
        // What the view holds: the tables with their padding. TablesHeight also counts the head and the frame's two
        // hairlines, which the view leaves out; counted in, the content was 2 units higher than the view and a thumb
        // stood over the tables' whole height although nothing scrolled.
        const float InView = TablesHeight - Head - 2.f;
        const float Free = FMath::Max(0.f, (View.Bottom - View.Top) - InView);
        {
          const CyberlaneHudDialog::FClip Clip(Part, View);
          Tables.Draw(Part, FVector2D(View.Left + TablesPadUnits * U, View.Top + TablesPadUnits * U + Free * 0.5f - Scroll));
        }
        Part.Layer += 3;
        CyberlaneHudDialog::DrawScrollThumb(Part, View, InView, Scroll);
        Close(Surface, Part);
      }

      // The way back: the one primary button (tokens.md, SButton, Primary) and its key.
      {
        const float In = Revealed(4);
        const FSurface Part = Faded(Surface, In);
        const bool bHeld = Pointer.Holds(Button);
        const FSlateRect Shown = (bHeld ? Button.OffsetBy(FVector2f(0.f, 1.f)) : Button).OffsetBy(FVector2f(0.f, Rise * (1.f - OutCubic(In))));
        const FGeometry Child = Part.Geometry.MakeChild(FVector2f(Shown.Right - Shown.Left, Shown.Bottom - Shown.Top), FSlateLayoutTransform(FVector2f(Shown.Left, Shown.Top)));
        CyberlaneUiBrushes::PrimaryFill({Part.Out, Part.Layer, Child, Part.Opacity}, Pointer.Over(Button) && !bHeld ? Style.CAccentHover : Style.CAccent);
        Part.Lift();
        TextIn(Part, Shown, Back, FInk(Style.Text(Style.TSmall, 800, ButtonTracking), Style.CAccentInk), EAlign::Centre, false);
        CyberlaneHudDialog::DrawKeyCap(Part, KeyAt, Enter);
        Close(Surface, Part);
      }
    }

    // ---- The flash of a won match, over everything.
    if (bWon && Struck > 0.f && Struck < FlashLength) {
      const float Lit = FlashDepth * FMath::Square(1.f - Struck / FlashLength);
      Fill(Surface, FSlateRect(0.f, 0.f, W, H), FCyberlaneUiStyle::Mix(FLinearColor::White, 0.75f, Tone).CopyWithNewOpacity(Lit));
      Surface.Lift();
    }
  }

  /** A soft light: the colour at the middle, clear at the radii. */
  static void Halo(const FSurface& Surface, FVector2D Middle, FVector2D Radii, const FLinearColor& Colour) {
    FMesh Mesh(Surface);
    constexpr int32 Steps = 40;
    const FLinearColor Clear = Colour.CopyWithNewOpacity(0.f);
    const SlateIndex Hub = Mesh.Corner(Middle, Colour);
    SlateIndex Previous = 0;
    for (int32 Step = 0; Step <= Steps; ++Step) {
      const float Angle = UE_TWO_PI * Step / Steps;
      const SlateIndex Next = Mesh.Corner(Middle + FVector2D(FMath::Cos(Angle) * Radii.X, FMath::Sin(Angle) * Radii.Y), Clear);
      if (Step > 0) Mesh.Triangle(Hub, Previous, Next);
      Previous = Next;
    }
    Mesh.Draw();
  }

  virtual void OnClick() override {
    if (!CanLeave()) {
      // A click during the moment brings the results at once, but only once the title has struck and stood for a
      // breath: the clicks of the fight's last second are still on their way when the match ends.
      if (Age >= Strike + SkipAfter) Age = ResultsAt + ResultsLength + RevealAfter + RevealStep * 4.f + RevealLength;
    } else if (Pointer.Clicked(Button)) {
      Context->Send(cl::view::LeaveMatch{});
    }
  }

  virtual void OnWheel(float Notches) override { Scroll -= Notches * WheelStep; }

  FCyberlaneHudText Title, Winner, Takedowns, MatchTime, Tier, Figure, OwnName;
  FCyberlaneScoreTables Tables;
  CyberlaneIcon::FGlyph Core;
  CyberlanePortrait::FArt Face;
  FArt Stage, Backdrop;
  FLinearColor Tone = FLinearColor::White, OwnTone = FLinearColor::White;
  EOutcome Outcome = EOutcome::Draw;
  FString OwnScores[4];
  int32 OwnValues[4] = {MIN_int32, MIN_int32, MIN_int32, MIN_int32};
  bool bOwnRow = false;
  /** The clock: the frame the result was last taken in, whether the end's sound was asked for, the seconds before and since. */
  uint64 SeenAt = 0;
  bool bAnchored = false;
  float Waited = 0.f, Age = 0.f;
  /** The results' parts on the viewport (the element fills it). */
  FSlateRect Note = FSlateRect(0.f, 0.f, 0.f, 0.f), Hero = FSlateRect(0.f, 0.f, 0.f, 0.f), Facts = FSlateRect(0.f, 0.f, 0.f, 0.f), Board = FSlateRect(0.f, 0.f, 0.f, 0.f),
             Button = FSlateRect(0.f, 0.f, 0.f, 0.f);
  FVector2D KeyAt = FVector2D::ZeroVector;
  float Big = 0.f, Small = 0.f, HeadTop = 0.f, HeadHeight = 0.f, FactsHeight = 0.f, TablesHeight = 0.f, Scroll = 0.f;
};

bool Shown(const cl::view::Frame& Frame) {
  return (Frame.screen == cl::view::Screen::Match || Frame.screen == cl::view::Screen::Result) && Frame.result.shown;
}

}  // namespace ResultScreen

CYBERLANE_REGISTER(Screen, ResultScreen) {
  Registry.Add(TEXT("ResultScreen"), CyberlaneHud::Entry<ResultScreen::SElement>(30, &ResultScreen::Shown));
}
