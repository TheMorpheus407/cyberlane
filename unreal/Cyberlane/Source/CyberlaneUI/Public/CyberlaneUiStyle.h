/**
 * Shared CyberlaneUI style tokens from docs/unreal/modules/UI.md section 3
 * and docs/unreal/modules/ui/tokens.md section UiStyle. These tokens replace C/ui/tokens.css:1-146.
 */
#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "client/view/types.h"

/** Drop shadow or glow. */
struct FCyberlaneUiShadow {
  /** Horizontal and vertical offsets in px. */
  FVector2D Offset;
  /** Blur radius in px. */
  float Blur;
  /** Linear shadow colour with straight alpha. */
  FLinearColor Colour;
};

/** One colour on the gradient line. */
struct FCyberlaneUiGradientStop {
  /** Fraction along the line, which can lie outside 0..1. */
  float At;
  /** Linear colour at this stop. */
  FLinearColor Colour;
};

/** Linear gradient through the box centre. */
struct FCyberlaneUiGradient {
  /** CSS angle in degrees clockwise from up. */
  float AngleDegrees;
  /** Ordered colours and their positions along the line. */
  TArray<FCyberlaneUiGradientStop> Stops;
};

/** Shared interface tokens, read-only after construction. */
struct CYBERLANEUI_API FCyberlaneUiStyle {
  /** The one instance, built at the first call. */
  static const FCyberlaneUiStyle& Get();
  /** Convert sRGB #rrggbb or #rrggbbaa with straight alpha to linear colour. */
  static FLinearColor Hex(const TCHAR* Text);
  /** Mix per channel in sRGB with fraction P of A in 0..1 and the remaining fraction of B. */
  static FLinearColor Mix(const FLinearColor& A, float P, const FLinearColor& B);
  /** Inter text at size Px in pixels, CSS Weight and TrackingEm in em. */
  FSlateFontInfo Text(float Px, int32 Weight = 400, float TrackingEm = 0.f) const;
  /** JetBrains Mono numbers and labels at size Px in pixels, CSS Weight and TrackingEm in em. */
  FSlateFontInfo Mono(float Px, int32 Weight = 400, float TrackingEm = 0.f) const;
  /** Inter Black Italic display at size Px in pixels and TrackingEm in em. */
  FSlateFontInfo Display(float Px, float TrackingEm = 0.f) const;
  /** Panel label in Inter at TMicro, weight 700 and TrackLabel tracking. */
  FSlateFontInfo Label() const;
  /** HUD label in JetBrains Mono at the scale's MicroPx in pixels, weight 650 and tracking 0.14 em. */
  FSlateFontInfo HudLabel(float MicroPx) const;
  /** Absolute team colour from CTeamA, CTeamB or Neutral. */
  FLinearColor TeamColour(cl::view::Team Team) const;
  /** Dim team shade from CTeamADim, CTeamBDim or Neutral. */
  FLinearColor TeamDim(cl::view::Team Team) const;
  /** CKinetic, CTech or COverride for kinetic, tech or override damage, and CInk for any other type. */
  FLinearColor DamageInk(cl::view::Text Type) const;
  /** Control transition easing, the cubic Bezier's y for x = T in 0..1. */
  float Ease(float T) const;

  /** Page background, text shadows, key cap fill, bar track (#05070d). */
  FLinearColor CVoid;
  /** Field background (#0a0e1a). */
  FLinearColor CBg;
  /** Panel fill, tooltip fill, pressed button (#10162a). */
  FLinearColor CPanel;
  /** Button fill, hovered tab (#182039). */
  FLinearColor CRaised;
  /** Hovered button (#212c4d). */
  FLinearColor CHover;
  /** Panel fill over the match (rgba(13, 18, 34, 0.9)). */
  FLinearColor CPanelGlass;

  /** Hairlines, default borders (#2a3557). */
  FLinearColor CLine;
  /** Hovered borders, chip and key cap borders, scrollbar thumb (#4a5a8c). */
  FLinearColor CLineStrong;

  /** Text (#eef1fb). */
  FLinearColor CInk;
  /** Secondary text (#aab4d2). */
  FLinearColor CInk2;
  /** Labels, disabled text, placeholders (#8390b5). */
  FLinearColor CInk3;

  /** Focus, selection, links, neutral objectives (#a8dcff). */
  FLinearColor CAccent;
  /** Quiet accent edges (#3b5f86). */
  FLinearColor CAccentDim;
  /** Text on an accent fill (#06101c). */
  FLinearColor CAccentInk;
  /** Selection behind a row (rgba(168, 220, 255, 0.1)). */
  FLinearColor CAccentWash;
  /** Hovered primary button and hovered slider fill (#d2ecff). */
  FLinearColor CAccentHover;

  /** Credits, prices (#ffd34d). */
  FLinearColor CGold;
  /** Good, healing, a toggled-on Program, a running script (#7be0a2). */
  FLinearColor COk;
  /** Warning, lock texts, a paused script (#ffb347). */
  FLinearColor CWarn;
  /** Danger, damage taken, a halted script (#ff6b6b). */
  FLinearColor CBad;
  /** Fill of a hovered danger button, alert fill (rgba(255, 107, 107, 0.1)). */
  FLinearColor CBadWash;
  /** Bandwidth (#4f9dff). */
  FLinearColor CBw;
  /** Energy (#b07cff). */
  FLinearColor CEn;
  /** Integrity meter of the own panel (#51dfca). */
  FLinearColor CIntegrity;
  /** Kinetic damage (#ffe9c9). */
  FLinearColor CKinetic;
  /** Tech damage, shield (#7fd4ff). */
  FLinearColor CTech;
  /** Override damage (#c9a0ff). */
  FLinearColor COverride;
  /** Attack-move cursor and ground marker (#ff9a3c). */
  FLinearColor CAttackMove;
  /** A figure hidden from the enemy (#a9bcff). */
  FLinearColor CConceal;
  /** Dashed border of the concealment marks (rgba(169, 188, 255, 0.6)). */
  FLinearColor CConcealLine;

  /** Team A (#ff4f9a). */
  FLinearColor CTeamA;
  /** Team B (#d8f53a). */
  FLinearColor CTeamB;
  /** Team A dim shade (#5a1f3b). */
  FLinearColor CTeamADim;
  /** Team B dim shade (#48531a). */
  FLinearColor CTeamBDim;
  /** Neutral units in the world and on the minimap (#e9edf4). */
  FLinearColor Neutral;
  /** Neutral objective labels, minimap ink (#dcefff). */
  FLinearColor NeutralHologram;

  /** Chip and status fills (#0c1421). */
  FLinearColor HudSurface;
  /** Sunken fills (#080f19). */
  FLinearColor HudInset;
  /** Tool buttons, portrait backing (#131f30). */
  FLinearColor HudRaised;
  /** HUD borders (#34465c). */
  FLinearColor HudBorder;
  /** Quiet HUD borders, dividers (#26374b). */
  FLinearColor HudBorderSoft;
  /** HUD secondary text (#aabbd0). */
  FLinearColor HudInkSoft;
  /** Meter track (#0b1320). */
  FLinearColor HudTrack;
  /** Drop shadow of HUD frames, with offset and blur in px. */
  FCyberlaneUiShadow HudShadow;
  /** Scrim behind dialogs, backing of the charge countdown (rgba(5, 10, 18, 0.78)). */
  FLinearColor HudScrim;

  /** Light paper surfaces of the menu (#f4f6ff). */
  FLinearColor MenuPaper;
  /** Ink on the hero (#060a14). */
  FLinearColor MenuHeroInk;
  /** Shade over the hero image (rgba(6, 10, 20, 0.9)). */
  FLinearColor MenuHeroShade;
  /** Widest menu content in px. */
  float MenuMaxWidth;

  /** Gap between transient rows and stacks in px. */
  float TransientGap;
  /** Width of the own panel in HUD units. */
  float HudOperativeUnits;

  /** Top edge highlight of metal (#527591). */
  FLinearColor AlloyEdge;
  /** Glint (#94bfd3). */
  FLinearColor AlloyGlint;
  /** Terminal blue (#73daf1). */
  FLinearColor TerminalBlue;
  /** Seams, borders of metal panels (#294c68). */
  FLinearColor TerminalSeam;
  /** Panel body gradient. */
  FCyberlaneUiGradient TerminalMetal;
  /** Cell gradient for Program slots, dialog heads and table heads. */
  FCyberlaneUiGradient TerminalCell;
  /** Price wells gradient. */
  FCyberlaneUiGradient TerminalGoldWell;

  /** Labels, key caps in px. */
  float TMicro;
  /** Buttons, fields, tooltips in px. */
  float TSmall;
  /** Body text in px. */
  float TBody;
  /** Lead text in px. */
  float TLead;
  /** Titles in px. */
  float TTitle;
  /** Display in px. */
  float TDisplay;
  /** Tracking of labels in em. */
  float TrackLabel;
  /** Tracking of display lines in em. */
  float TrackDisplay;

  /** Spacing in px. */
  float S1;
  /** Spacing in px. */
  float S2;
  /** Spacing in px. */
  float S3;
  /** Spacing in px. */
  float S4;
  /** Spacing in px. */
  float S5;
  /** Spacing in px. */
  float S6;

  /** The only corner radius of the system in px. */
  float Radius;
  /** Cut of panels in px. */
  float Cut;

  /** Floating panels of the menu, with offset and blur in px. */
  FCyberlaneUiShadow ShadowPanel;
  /** The start of a match, a possible action, with offset and blur in px. */
  FCyberlaneUiShadow GlowAccent;
  /** A purchase that is possible, with offset and blur in px. */
  FCyberlaneUiShadow GlowGold;

  /** Minimum control height in px. */
  float HControl;
  /** Minimum height of a small control (--h-control-sm) in px. */
  float HControlSm;
  /** Danger button border with alpha 0.5. */
  FLinearColor CBadLine;
  /** Alert border with alpha 0.45. */
  FLinearColor CBadLineAlert;
  /** Team A Drone colour. */
  FLinearColor DroneA;
  /** Team B Drone colour. */
  FLinearColor DroneB;
  /** Neutral Drone colour. */
  FLinearColor DroneN;
  /** Team A name tag text. */
  FLinearColor NameTagInkA;
  /** Team B name tag text. */
  FLinearColor NameTagInkB;
  /** Own name tag text. */
  FLinearColor NameTagInkOwn;
  /** Vignette ink (#050710). */
  FLinearColor VignetteInk;
  /** Top inset line of a metal panel. */
  FLinearColor TerminalEdgeTop;
  /** Left inset line of a metal panel. */
  FLinearColor TerminalEdgeLeft;
  /** Right and bottom inset lines of a metal panel. */
  FLinearColor TerminalEdgeDark;
  /** Top inset line of a buy button. */
  FLinearColor BuyEdgeTop;
  /** Bottom inset line of a buy button. */
  FLinearColor BuyEdgeBottom;
  /** Outer glow of a buy button. */
  FCyberlaneUiShadow BuyEdgeGlow;
  /** Near shadow of meter values and slot overlays. */
  FCyberlaneUiShadow HudTextShadowNear;
  /** Far shadow of meter values and slot overlays. */
  FCyberlaneUiShadow HudTextShadowFar;
  /** Kill feed row width as a percentage of viewport width. */
  float TransientFeedWidthVw;
  /** Maximum kill feed row width in px. */
  float TransientFeedWidthMax;
  /** Bezel slice from each edge in source pixels. */
  float BezelSlice;
  /** First control point's normalized x coordinate. */
  float EaseX1;
  /** First control point's normalized y coordinate. */
  float EaseY1;
  /** Second control point's normalized x coordinate. */
  float EaseX2;
  /** Second control point's normalized y coordinate. */
  float EaseY2;
  /** Control transition duration in seconds. */
  float Fast;
  /** Meter fill transition duration in seconds. */
  float MeterTime;
  /** Hover delay before a tooltip appears in seconds. */
  float TooltipDelay;
  /** Cast slot flash duration in seconds. */
  float SlotFlash;
};
