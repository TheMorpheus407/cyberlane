// The scoreboard's two tables, one per team: drawn by the scoreboard while its key is held and by the result
// screen's fold. Design: docs/unreal/modules/ui/hud.md, section Scoreboard.cpp ("Structure" 3, "States").
// Browser reference: game/hud/scoreboard.ts:7-44, ui/hud-dialogs.css:21-40.
#pragma once

#include "CoreMinimal.h"
#include "HudDialog.h"
#include "HudElement.h"

/** Both teams' tables as copied from the view and laid out for a width. */
class FCyberlaneScoreTables {
public:
  /** Copies Hud::scoreboard's rows and the teams' names and lays the tables out Width wide. */
  void Take(const FCyberlaneUiContext& Context, float Width, float PixelScale);
  /** The height of both tables with the gap between them. */
  float Height() const { return TotalHeight; }
  /** Paints the tables with their top left at the point. Uses the surface's layer and the two above. */
  void Draw(const CyberlaneHudPaint::FSurface& Surface, FVector2D TopLeft) const;
  /**
   * Keeps the element's tooltip (Common/STooltip.h) to what lies under the pointer: a Program's description, a name
   * that was cut. View is what the element shows of the tables, TopLeft where they are drawn. Called in every Take.
   */
  void FollowTip(SWidget& Element, const CyberlaneHudDialog::FPointer& Pointer, const FSlateRect& View, FVector2D TopLeft);

private:
  struct FProgram {
    FCyberlaneHudText Icon, Tint, Name, Tip;
    CyberlaneProgramIcon::FTile Tile;
    /** Its place inside the build cell, and how wide its icon and name are. */
    FVector2D At = FVector2D::ZeroVector;
    float Wide = 0.f;
  };
  struct FRow {
    FCyberlaneHudText Name, Figure, Credits, Price, Augments;
    /** The figure's name as the loading card shows it: its id in capitals. */
    FString FigureName;
    CyberlanePortrait::FArt Face;
    /** Kills, deaths, assists, last hits as shown, with the numbers they were made from. */
    FString Scores[4];
    int32 ScoreValues[4] = {MIN_int32, MIN_int32, MIN_int32, MIN_int32};
    TArray<FProgram> Programs;
    cl::view::Team Team = cl::view::Team::Neutral;
    bool bOwn = false;
    bool bSecondTeam = false;
    /** The name did not fit its column and is drawn cut: the pointer over it shows it whole. */
    bool bNameCut = false;
    /** The row's top from the tables' top, its height, and how far the build's lines stand below the cell's padding. */
    float Top = 0.f, Height = 0.f, BuildDown = 0.f;
  };

  /** What lies under the point, numbered from 1 (0: nothing with a tooltip), and its text. */
  int32 TipAt(FVector2D TopLeft, FVector2D Point, FString& OutText) const;

  TArray<FRow> Rows;
  FCyberlaneHudText TeamNames[2];
  cl::view::Team Teams[2] = {cl::view::Team::A, cl::view::Team::B};
  int32 RowCounts[2] = {0, 0};
  /** Left edges of the eight columns and the table's right edge, from the table's left. */
  float Columns[9] = {};
  float HeadHeight = 0.f, TotalHeight = 0.f, TableWidth = 0.f;
  /** The cells' padding and the build's line height as laid out (for the pointer). */
  float PadX = 0.f, PadY = 0.f, BuildLine = 0.f;
  /** The tooltip's target at the last FollowTip, and whether its text is still to be given: one frame without a
   *  text between two targets makes the shared tooltip hide and wait anew. */
  int32 TipTarget = 0;
  bool bTipDue = false;
};
