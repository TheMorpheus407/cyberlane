# CyberlaneUI sheet: tokens and shared controls

Conventions: `../README.md` and `../UI.md`. This sheet holds every design token of the browser client and every
shared control with its states, mapped to the files of `Private/Common/` and to the two Public headers
`CyberlaneUiStyle.h` and `CyberlaneUiScale.h`. Reference paths: `C/` = `packages/client/src/`. Each file
follows its `## <File>` section and the token tables.

Conventions of this sheet:
- "px" is a CSS pixel of the browser at a device pixel ratio of 1; a Slate unit at DPI scale 1 is the same length.
- Colours are sRGB hex. `#rrggbbaa` and `rgba()` carry alpha; alpha is straight, not premultiplied.
- A "token" is a named member of `FCyberlaneUiStyle`. The Slate name is the CSS name without the dashes in
  PascalCase (`--c-ink-2` is `Style.CInk2`, `--hud-border-soft` is `Style.HudBorderSoft`).
- `mix(a p%, b)` is the sRGB mix `a·p + b·(1−p)` per channel (CSS `color-mix(in srgb, a p%, b)`).
- Font weights are CSS numbers; with the shipped files 400 = Regular, 500/550 = Medium, 600/650 = SemiBold,
  700/750 = Bold, 800 = ExtraBold, 900 = Black. Tracking in em is a fraction of the font size.

## 1. Colour tokens

### Surfaces, darkest to lightest (`C/ui/tokens.css:6-12`)

| Name | Value | Meaning |
|---|---|---|
| `--c-void` | `#05070d` | page background, text shadows, key cap fill, bar track |
| `--c-bg` | `#0a0e1a` | field background (inputs, checkbox) |
| `--c-panel` | `#10162a` | panel fill, tooltip fill, pressed button |
| `--c-raised` | `#182039` | button fill, hovered tab |
| `--c-hover` | `#212c4d` | hovered button |
| `--c-panel-glass` | `rgba(13, 18, 34, 0.9)` | panel fill over the match (frame variant) |

### Lines (`tokens.css:14-15`)

| Name | Value | Meaning |
|---|---|---|
| `--c-line` | `#2a3557` | hairlines, default borders |
| `--c-line-strong` | `#4a5a8c` | hovered borders, chip and key cap borders, scrollbar thumb |

### Ink (`tokens.css:17-19`)

| Name | Value | Meaning |
|---|---|---|
| `--c-ink` | `#eef1fb` | text |
| `--c-ink-2` | `#aab4d2` | secondary text |
| `--c-ink-3` | `#8390b5` | labels, disabled text, placeholders (readable at 10 px on the panel surface) |

### Accent (`tokens.css:21-24`)

| Name | Value | Meaning |
|---|---|---|
| `--c-accent` | `#a8dcff` | focus, selection, links, neutral objectives; never a team |
| `--c-accent-dim` | `#3b5f86` | quiet accent edges |
| `--c-accent-ink` | `#06101c` | text on an accent fill |
| `--c-accent-wash` | `rgba(168, 220, 255, 0.1)` | selection behind a row |
| (accent hover) | `#d2ecff` | hovered primary button and hovered slider fill (no CSS name; Slate name `CAccentHover`) |

### Meaning colours (`tokens.css:26-35`, `137-146`)

| Name | Value | Meaning |
|---|---|---|
| `--c-gold` | `#ffd34d` | Credits, prices |
| `--c-ok` | `#7be0a2` | good, healing, a toggled-on Program, a running script |
| `--c-warn` | `#ffb347` | warning, lock texts, a paused script |
| `--c-bad` | `#ff6b6b` | danger, damage taken, a halted script |
| `--c-bad-wash` | `rgba(255, 107, 107, 0.1)` | fill of a hovered danger button, alert fill |
| (bad line) | `rgba(255, 107, 107, 0.5)` | border of a danger button (alert border: alpha 0.45) |
| `--c-bw` | `#4f9dff` | Bandwidth |
| `--c-en` | `#b07cff` | Energy |
| (integrity) | `#51dfca` | Integrity meter of the own panel (`C/ui/hud.css:87`; Slate name `CIntegrity`) |
| `--c-kinetic` | `#ffe9c9` | kinetic damage |
| `--c-tech` | `#7fd4ff` | tech damage, shield |
| `--c-override` | `#c9a0ff` | override damage |
| `--c-attack-move` | `#ff9a3c` | attack-move cursor and ground marker |
| `--c-conceal` | `#a9bcff` | a figure hidden from the enemy |
| `--c-conceal-line` | `rgba(169, 188, 255, 0.6)` | dashed border of the concealment marks |

### Team colours (`tokens.css:37-40`, `C/game/colors.ts:3-6`)
Absolute: A is always magenta, B always lime. Which is "Allies" is a word the view decides.

| Name | Value | Meaning |
|---|---|---|
| `--c-team-a` | `#ff4f9a` | team A |
| `--c-team-b` | `#d8f53a` | team B |
| `--c-team-a-dim` | `#5a1f3b` | team A dim shade (fill of an open Core pip) |
| `--c-team-b-dim` | `#48531a` | team B dim shade |
| (neutral) | `#e9edf4` | neutral units in the world and on the minimap (`CSS_TEAM.N`) |
| (drone A / B / N) | `#b8396f` / `#9db52a` / `#c8ccd4` | darker shades of Drones in the world (Figures module; listed for reference) |
| (neutral hologram) | `#dcefff` | neutral objective labels, minimap ink |
| (name tag ink A / B / own) | `#ffd3e5` / `#f1fbb9` / `#ffffff` | name tag text |

Inside the HUD an element with team A or B sets two local values: `Team` = the team colour, `TeamDim` = the dim
shade (`hud.css:22-23`). "the team colour" in `hud.md` means this pair.

### HUD tokens (`tokens.css:91-101`)

| Name | Value | Meaning |
|---|---|---|
| `--hud-surface` | `#0c1421` | chip and status fills |
| `--hud-inset` | `#080f19` | sunken fills (empty slot, pips, cost strip) |
| `--hud-raised` | `#131f30` | tool buttons, portrait backing |
| `--hud-border` | `#34465c` | HUD borders |
| `--hud-border-soft` | `#26374b` | quiet HUD borders, dividers |
| `--hud-ink-soft` | `#aabbd0` | HUD secondary text |
| `--hud-track` | `#0b1320` | meter track |
| `--hud-shadow` | offset (0, 5), blur 18, `rgba(4, 8, 14, 0.34)` | drop shadow of HUD frames |
| `--hud-scrim` | `rgba(5, 10, 18, 0.78)` | scrim behind dialogs, backing of the charge countdown |

### Menu tokens (`tokens.css:104-110`)

| Name | Value | Meaning |
|---|---|---|
| `--menu-display` | "Arial Black", "Inter", "Segoe UI", system-ui, sans-serif | display family (Slate: Inter Black Italic, see section 3) |
| `--menu-paper` | `#f4f6ff` | light paper surfaces of the menu |
| `--menu-hero-ink` | `#060a14` | ink on the hero |
| `--menu-hero-shade` | `rgba(6, 10, 20, 0.9)` | shade over the hero image |
| `--menu-max-width` | 1680 px | widest menu content |

### Transient layout tokens (`tokens.css:131-135`)

| Name | Value | Meaning |
|---|---|---|
| `--transient-gap` | 6 px | gap between transient rows and stacks |
| `--transient-feed-width` | min(28 vw, 310 px); 310 at 1920 | widest kill feed row |
| `--hud-operative-units` | 288 | width of the own panel in HUD units |

## 2. Terminal materials (`tokens.css:113-128`)
The blue-hour metal of HUD panels, the shop and the lobby. Gradient angles are CSS angles: 0° points up, 90°
points right, 180° points down; the gradient line runs through the box centre and its length is
`|W·sin a| + |H·cos a|`. A stop below 0 % lies before the box edge.

| Name | Value | Meaning |
|---|---|---|
| `--alloy-edge` | `#527591` | top edge highlight of metal |
| `--alloy-glint` | `#94bfd3` | glint |
| `--terminal-blue` | `#73daf1` | terminal blue |
| `--terminal-seam` | `#294c68` | seams, borders of metal panels |
| `--terminal-metal` | linear gradient 155°: `#24394e` at −8 %, `#102338` at 15 %, `#071625` at 45 %, `#07121e` at 78 %, `#14273a` at 100 % | panel body |
| `--terminal-cell` | linear gradient 135°: `#142e47` at 0 %, `#0b2037` at 38 %, `#0b1a2d` at 86 %, `#132941` at 100 % | cells: Program slots, dialog heads, table heads |
| `--terminal-edge` | three inset lines: top 1 px `#6b91a7`; left 1 px `#314d67`; right 1 px and bottom 2 px `#030c16` | bevel of a metal panel |
| `--terminal-gold-well` | linear gradient 160°: `#4b493a` at 0 %, `#1d2c38` at 45 %, `#111e2b` at 78 %, `#443a25` at 100 % | price wells (shop) |
| `--terminal-buy-edge` | inset top 1 px `#ffecae65`; inset bottom 2 px `#050d16`; outer glow blur 5 `#ffca4838` | buy button edge (shop) |
| `--terminal-bezel` | border image: file `art/ui/gen/bezel.webp`, slice 45 (source pixels from each edge, the middle not filled), edges stretched; width rule below | bezel of a panel |
| `--credit-mark` | image `art/ui/gen/credit.webp` | the Credits mark |
| `--shell-cut` | clamp(10 px, 0.86 vw, 18 px); 16.51 at 1920 | cut of the octagon shell |
| `--shell-shape` | octagon, section 5 | shell of large dialogs |

Bezel width rule: the default width of the drawn border is `clamp(19 px, 1.85 vw, 36 px)` (35.52 at 1920). The
HUD's fixed panels (own panel, top strip, tools, minimap frame, action bar) override it with `10 × Unit` (14 at
1920; `hud.css:19-21`). Dialogs of the HUD (`.hud-dialog`) use 16 px (`hud-dialogs.css:2`). The result panel uses
the default rule. The bezel is drawn over the element's own 1 px border area, inside the box.

The HUD frame (`.hud-frame`, `hud.css:15-18`), which every fixed HUD panel and every HUD chip wears: border 1 px
`--terminal-seam`, its top side `--alloy-edge`; fill `--terminal-metal`; shadows `--terminal-edge` then
`--hud-shadow`. Elements that also carry the bezel show the bezel in place of the plain border.

## 3. Type (`tokens.css:43-52`)

| Name | Value | Meaning |
|---|---|---|
| `--font` | "Inter", "Noto Sans", "Segoe UI", system-ui, sans-serif | text; Slate ships Inter |
| `--font-mono` | ui-monospace, "JetBrains Mono", "DejaVu Sans Mono", "Noto Sans Mono", monospace | numbers and HUD labels; Slate ships JetBrains Mono |
| `--menu-display` | see section 1 | display; Slate ships Inter Black Italic |
| cut-in display | "Chakra Petch", "Space Grotesk", system-ui, sans-serif | the cut-in's tag and title (`C/game/sudoFx/cutIn.ts:112, 119`); no such file ships, see `hud.md`, Not determinable |
| `--t-micro` | 10 px | labels, key caps |
| `--t-small` | 12 px | buttons, fields, tooltips |
| `--t-body` | 14 px | body text |
| `--t-lead` | 17 px | lead text |
| `--t-title` | 22 px | titles |
| `--t-display` | 40 px | display |
| `--track-label` | 0.14 em | tracking of labels |
| `--track-display` | 0.32 em | tracking of display lines |

Body default: `--font`, `--t-body`, line height 1.4, colour `--c-ink` (`components.css:8`). Two weights carry the
system (600 and 700/800); the HUD adds 550, 650 and 750 in the mono face. Numbers are tabular everywhere in the
HUD (`hud.css:11`). Text never selects.

## 4. Spacing (`tokens.css:55-60`)

| Name | Value |
|---|---|
| `--s-1` | 4 px |
| `--s-2` | 8 px |
| `--s-3` | 12 px |
| `--s-4` | 16 px |
| `--s-5` | 24 px |
| `--s-6` | 32 px |

## 5. Shape (`tokens.css:63-66`, `125-127`)

| Name | Value | Meaning |
|---|---|---|
| `--radius` | 2 px | the only corner radius of the system (guides, status glyph boxes) |
| `--cut` | 10 px | cut of panels |
| `--shell-cut` | clamp(10 px, 0.86 vw, 18 px) | cut of the octagon shell |

Polygons as point lists for a box of width W and height H, origin top left, y down, clockwise:
- `--cut-panel` (one cut corner, top right), c = 10: (0, 0), (W − c, 0), (W, c), (W, H), (0, H).
- `--cut-both` (top right and bottom left), c = 10: (0, 0), (W − c, 0), (W, c), (W, H), (c, H), (0, H − c).
- `--shell-shape` (octagon), c = `--shell-cut`: (c, 0), (W − c, 0), (W, c), (W, H − c), (W − c, H), (c, H),
  (0, H − c), (0, c).
- Name tag (`C/game/world.css:20`), c = 5 (not scaled): (0, 0), (W − 5, 0), (W, 5), (W, H), (0, H).
- Objective label (`C/game/objectiveLayer.ts:166`), c = 6 (not scaled): (0, 0), (W − 6, 0), (W, 6), (W, H), (0, H).
- Cut-in plate (`cutIn.ts:65`): (0, 0), (0.93 W, 0), (W, 0.18 H), (0.96 W, H), (0, H).

`--cut-line`: the 1 px line along a cut corner. It occupies the `--cut` × `--cut` square at the top right of the
border box and draws the diagonal from that square's top-left to its bottom-right corner as a band 1.3 px wide
on the inner (lower left) side, colour `--c-line`. The clip removes the corner; this line is the corner's edge.

## 6. Shadows and glows (`tokens.css:67, 74-75, 99`)

| Name | Value | Meaning |
|---|---|---|
| `--shadow-panel` | offset (0, 10), blur 40, `rgba(0, 0, 0, 0.55)` | floating panels of the menu |
| `--hud-shadow` | offset (0, 5), blur 18, `rgba(4, 8, 14, 0.34)` | HUD frames |
| `--glow-accent` | offset (0, 0), blur 14, `rgba(168, 220, 255, 0.55)` | the start of a match, a possible action |
| `--glow-gold` | offset (0, 0), blur 12, `rgba(255, 211, 77, 0.6)` | a purchase that is possible (shop button) |
| HUD text shadow | (0, 1) blur 2 `--c-void` plus (0, 0) blur 3 `--c-void` | meter values, slot overlays |

Glow is used only for what matters right now. No blur behind panels is required.

## 7. Eases and durations (`tokens.css:68-69`)

| Name | Value | Meaning |
|---|---|---|
| `--ease` | cubic-bezier(0.2, 0.8, 0.2, 1) | every control transition |
| `--fast` | 90 ms | every control transition (fill, border colour, text colour) |
| meter | 80 ms linear | width of a meter fill (`hud.css:84`) |
| tooltip delay | 650 ms | hover before a tooltip appears (`virtualPointer.ts:89`) |
| slot flash | 260 ms | a cast slot's flash (`C/game/actionbar.ts:81`) |

## 8. Control heights (`tokens.css:71-72`)

| Name | Value |
|---|---|
| `--h-control` | 30 px |
| `--h-control-sm` | 24 px |

## 9. Scaling rules
`vw` = 1 % of the viewport width, `vh` = 1 % of its height. `clamp(min, v, max)` = max(min, min(v, max)).

| Name | Rule | 1280 × 720 | 1920 × 1080 | 2560 × 1440 | 3440 × 1440 | Meaning |
|---|---|---|---|---|---|---|
| `--hud-unit` (`Unit`) | clamp(1 px, 0.076 vw, 1.4 px) | 1 (0.973 clamped) | 1.4 | 1.4 | 1.4 | the HUD's unit |
| `--hud-edge` (`Edge`) | clamp(12 px, 1.05 vw, 20 px) | 13.44 | 20 | 20 | 20 | distance of HUD panels from the viewport edge |
| `--hud-pad` | 8 × Unit | 8 | 11.2 | 11.2 | 11.2 | inner padding of HUD panels |
| `--hud-text` | 11 × Unit | 11 | 15.4 | 15.4 | 15.4 | HUD body text size |
| `--hud-micro` | 9 × Unit | 9 | 12.6 | 12.6 | 12.6 | HUD label size |
| `--hud-top-h` | 68 × Unit | 68 | 95.2 | 95.2 | 95.2 | least height of the top strip |
| `--edge` | 14 px | 14 | 14 | 14 | 14 | declared on `.hud`, used by no rule of the HUD sheets read |
| `--slot` | clamp(37 px, 3 vw, 54 px) | 38.4 | 54 | 54 | 54 | side of a Program slot |
| `--shell-cut` | clamp(10 px, 0.86 vw, 18 px) | 11.01 | 16.51 | 18 | 18 | octagon cut |
| bezel width | clamp(19 px, 1.85 vw, 36 px) | 23.68 | 35.52 | 36 | 36 | default bezel width |

`--ws` (`WorldScale`), for marks anchored in the world (`C/game/game.ts:2332-2338`):
`ws = clamp(0.7, 1.5, (24 / camera distance) × clamp(0.8, 1.5, viewport height / 900))`. 24 is the default zoom
distance (`CAMERA.zoomDefault`; zoom range 19 to 33). At the default zoom: 0.8 at 720, 1.2 at 1080, 1.5 at 1440.
The browser re-applied the value only when it moved by more than 0.01 and rounded it to two decimals; Slate may
use the exact value each frame.

## UiStyle
`Public/CyberlaneUiStyle.h` (the declaration) and `Private/Common/UiStyle.cpp` (the values): `FCyberlaneUiStyle`,
one instance, read-only after construction. The header is Public because `CyberlaneUiContext.h` includes it; it
includes `CoreMinimal.h`, `Fonts/SlateFontInfo.h` and `client/view/types.h` and nothing else.

```cpp
struct FCyberlaneUiShadow { FVector2D Offset; float Blur; FLinearColor Colour; };
struct FCyberlaneUiGradientStop { float At; FLinearColor Colour; };          // At: 0..1 along the gradient line, may lie outside
struct FCyberlaneUiGradient { float AngleDegrees; TArray<FCyberlaneUiGradientStop> Stops; };  // CSS angle (section 2)

struct CYBERLANEUI_API FCyberlaneUiStyle {
  /** The one instance, built at the first call. */
  static const FCyberlaneUiStyle& Get();
  /** sRGB hex (`#rrggbb` or `#rrggbbaa`, straight alpha) to linear. */
  static FLinearColor Hex(const TCHAR* Text);
  /** `mix(a p%, b)` of the conventions: per channel in sRGB, P in 0..1. */
  static FLinearColor Mix(const FLinearColor& A, float P, const FLinearColor& B);
  /** Fonts. Px is the size in px of this sheet, Weight a CSS weight, TrackingEm the tracking in em. */
  FSlateFontInfo Text(float Px, int32 Weight = 400, float TrackingEm = 0.f) const;
  FSlateFontInfo Mono(float Px, int32 Weight = 400, float TrackingEm = 0.f) const;
  FSlateFontInfo Display(float Px, float TrackingEm = 0.f) const;
  /** `Label` (section SPanel) and `HudLabel` (below); HudLabel takes the size `Micro` of the scale. */
  FSlateFontInfo Label() const;
  FSlateFontInfo HudLabel(float MicroPx) const;
  /** A: CTeamA, B: CTeamB, Neutral: Neutral. Dim: CTeamADim, CTeamBDim, Neutral. */
  FLinearColor TeamColour(cl::view::Team Team) const;
  FLinearColor TeamDim(cl::view::Team Team) const;
  /** "kinetic": CKinetic, "tech": CTech, "override": COverride, anything else: CInk. */
  FLinearColor DamageInk(cl::view::Text Type) const;
  /** `--ease` at T in 0..1 (the cubic bezier's y for x = T). */
  float Ease(float T) const;
  // The members, by the rules below.
};
```

Members:
- Every row of sections 1 to 8 that has a CSS name is a member under the Slate name of the conventions (`--c-ink-2`
  is `CInk2`, `--t-small` is `TSmall`, `--s-3` is `S3`, `--h-control-sm` is `HControlSm`). Types: a colour is an
  `FLinearColor` (built with `Hex`; an `rgba()` value with its alpha); a length in px, a tracking in em and a
  count are `float`; a duration is a `float` in seconds (`Fast` = 0.09); a shadow or glow is an
  `FCyberlaneUiShadow`; the three gradients `TerminalMetal`, `TerminalCell`, `TerminalGoldWell` are
  `FCyberlaneUiGradient` with their stops as fractions (−8 % = −0.08).
- Rows without a CSS name, or with more than one value, have these members:

| Row | Members |
|---|---|
| (accent hover) | `CAccentHover` |
| (bad line) | `CBadLine` (alpha 0.5), `CBadLineAlert` (alpha 0.45) |
| (integrity) | `CIntegrity` |
| (neutral) | `Neutral` |
| (drone A / B / N) | `DroneA`, `DroneB`, `DroneN` |
| (neutral hologram) | `NeutralHologram` |
| (name tag ink A / B / own) | `NameTagInkA`, `NameTagInkB`, `NameTagInkOwn` |
| `--transient-feed-width` | `TransientFeedWidthVw` = 28, `TransientFeedWidthMax` = 310 |
| `--terminal-edge` | `TerminalEdgeTop` `#6b91a7`, `TerminalEdgeLeft` `#314d67`, `TerminalEdgeDark` `#030c16` (right 1 px and bottom 2 px) |
| `--terminal-buy-edge` | `BuyEdgeTop` `#ffecae65`, `BuyEdgeBottom` `#050d16`, `BuyEdgeGlow` (offset (0, 0), blur 5, `#ffca4838`) |
| `--terminal-bezel` | `BezelSlice` = 45; the picture is `UiBrushes`' |
| HUD text shadow | `HudTextShadowNear` (offset (0, 1), blur 2, `--c-void`), `HudTextShadowFar` (offset (0, 0), blur 3, `--c-void`) |
| `--ease` | `EaseX1` = 0.2, `EaseY1` = 0.8, `EaseX2` = 0.2, `EaseY2` = 1 |
| meter | `MeterTime` = 0.08 |
| tooltip delay | `TooltipDelay` = 0.65 |
| slot flash | `SlotFlash` = 0.26 |
| (no row: the vignette, `hud.md`, section `Vignette.cpp`) | `VignetteInk` `#050710` |

- No member: `--menu-display`, `--font`, `--font-mono` and the cut-in display (the font functions answer for
  them), `--credit-mark`, `--shell-shape` (brushes), `--shell-cut` (the scale's `ShellCut`; the row of section 5
  is the same value), `--edge` (unused).
- Fonts: the files are read from `FPaths::ProjectContentDir() / "Data/art/ui/fonts"` (the staged copy of
  `art/ui/fonts/`), one file per cut: `Text` takes `inter/Inter-<Cut>.ttf`, `Mono` takes
  `jetbrains-mono/JetBrainsMono-<Cut>.ttf`, `Display` takes `inter/Inter-BlackItalic.ttf`. `<Cut>` by weight:
  below 450 `Regular`, 450 to 574 `Medium`, 575 to 674 `SemiBold`, 675 to 774 `Bold`, 775 to 849 `ExtraBold`,
  from 850 `Black` (JetBrains Mono has no Black: `ExtraBold`). The Slate size is `Px × 72 / 96`; the letter
  spacing is `TrackingEm × 1000` rounded (0.14 em = 140).
- `Label()` = `Text(TMicro, 700, TrackLabel)`; `HudLabel(MicroPx)` = `Mono(MicroPx, 650, 0.14)`. The rest of the
  two styles (upper case, line height 1.2, colours `--c-ink-3` and `--hud-ink-soft`; `hud.css:24-27`) is applied
  by the widget.
- No widget holds a colour or font number of its own; a value that appears in `hud.md` without a token name is
  added here under a name of the section that uses it.
Reference: `C/ui/tokens.css:1-146`.

## UiScale
`Public/CyberlaneUiScale.h` (the declaration) and `Private/Common/UiScale.cpp`: `FCyberlaneUiScale`, a value the
context holds; the host calls `Update` every frame. The header includes `CoreMinimal.h` only.

```cpp
struct CYBERLANEUI_API FCyberlaneUiScale {
  /** Sets every member below from the viewport (Slate units) and the camera's distance in metres. */
  void Update(FVector2D Viewport, double CameraDistance = 24.0);
  /** max(Min, min(Share, Max)). */
  static float Clamp(float Min, float Share, float Max);
  /** P percent of the viewport's width or height, in Slate units. */
  float Vw(float P) const;
  float Vh(float P) const;
  FVector2D Viewport = FVector2D(1920.0, 1080.0);
  float Unit = 1.4f;         // clamp(1, 0.076 vw, 1.4)
  float Edge = 20.f;         // clamp(12, 1.05 vw, 20)
  float Pad = 11.2f;         // 8 × Unit
  float Text = 15.4f;        // 11 × Unit
  float Micro = 12.6f;       // 9 × Unit
  float TopHeight = 95.2f;   // 68 × Unit
  float Slot = 54.f;         // clamp(37, 3 vw, 54)
  float ShellCut = 16.512f;  // clamp(10, 0.86 vw, 18)
  float BezelWidth = 35.52f; // clamp(19, 1.85 vw, 36)
  float WorldScale = 1.2f;   // the --ws rule of section 9, exact (not rounded)
};
```

- Tests (`Cyberlane.UI.UiScale`): the four columns of the table in section 9, and `WorldScale` 0.8, 1.2 and 1.5 at
  heights 720, 1080 and 1440 with distance 24.
Reference: `C/ui/hud.css:1-12`, `C/game/game.ts:2333-2338`.

## UiBrushes
`UiBrushes.{h,cpp}`: what panels and controls are painted with. Each is a function called from a widget's
`OnPaint`; nothing is cached (caching by size is free). The header includes `CoreMinimal.h`,
`Rendering/DrawElements.h`, `Layout/Geometry.h` and `CyberlaneUiStyle.h`.

```cpp
namespace CyberlaneUiBrushes {
/** Where a function paints: the element list, the layer, the widget's geometry (its box is 0,0 to the local size),
    and the widget's opacity, which multiplies every colour's alpha. */
struct FPaint {
  FSlateWindowElementList& Out;
  int32 Layer;
  const FGeometry& Geometry;
  float Opacity = 1.f;
};
// Each function paints into the whole box of Paint.Geometry and returns the highest layer it used.

/** A filled polygon, points in local Slate units, clockwise, convex or not (triangulated as a fan from its centroid). */
int32 Polygon(const FPaint& Paint, TConstArrayView<FVector2D> Points, const FLinearColor& Fill);
/** `--cut-line`: the 1.3 px band along the cut of the top-right corner, Cut px wide and high, in Colour. */
int32 CutLine(const FPaint& Paint, float Cut, const FLinearColor& Colour);
/** The cut panel: `--cut-panel` (or `--cut-both` with bBothCuts) filled with Fill, a 1 px border in Border along
    the straight sides, and CutLine(Cut = 10, Border). Used by SPanel's Panel and Frame. */
int32 CutPanel(const FPaint& Paint, const FLinearColor& Fill, const FLinearColor& Border, bool bBothCuts = false);
/** `--shell-shape` with the given cut, filled with `--terminal-metal`. */
int32 OctagonShell(const FPaint& Paint, float ShellCut);
/** A gradient of the style over the box (terminal metal, terminal cell, gold well), as vertex colours. */
int32 Gradient(const FPaint& Paint, const FCyberlaneUiGradient& Gradient);
/** The three inset lines of `--terminal-edge`: top 1 px, left 1 px, right 1 px and bottom 2 px. */
int32 TerminalEdge(const FPaint& Paint);
/** A shadow or glow of the style behind the box (painted outside it, the box itself left empty). */
int32 Shadow(const FPaint& Paint, const FCyberlaneUiShadow& Shadow);
/** The bezel: the nine-slice of `art/ui/gen/bezel.webp`, margin 45 source pixels, edges stretched, centre not
    drawn, at the drawn width Width (10 Unit, 16 px or the scale's BezelWidth). */
int32 Bezel(const FPaint& Paint, float Width);
/** The HUD frame of section 2: Shadow(HudShadow), Gradient(TerminalMetal), a 1 px border `--terminal-seam` whose
    top side is `--alloy-edge`, TerminalEdge; with BezelWidth > 0 the Bezel in place of the plain border. */
int32 HudFrame(const FPaint& Paint, float BezelWidth = 0.f);
/** The key cap's box (section SKeyCap): fill `--c-void`, border 1 px `--c-line-strong`. */
int32 KeyCap(const FPaint& Paint);
/** The primary button's fill: the box in Fill with its top-right corner cut by a 45° line whose legs are 8.5 px
    (6 px along the diagonal), with a 0.5 px soft edge. */
int32 PrimaryFill(const FPaint& Paint, const FLinearColor& Fill);
/** `art/ui/gen/credit.webp` contained in the box (centred, aspect kept). */
int32 CreditMark(const FPaint& Paint);
}
```

- The two pictures are the texture assets `/Game/UI/Gen/bezel` and `/Game/UI/Gen/credit` (imported from
  `art/ui/gen/bezel.webp` and `credit.webp`: sRGB, no mips, clamped, UI group), loaded once at first use and kept
  alive by a root reference; a missing asset paints nothing.
- Polygons of section 5 that are no function here (name tag, objective label, cut-in plate) are painted by their
  widgets with `Polygon`.
Reference: `C/ui/tokens.css:63-127`, `C/ui/components.css:17-29, 55-62`.

## ScreenHost
`ScreenHost.{h,cpp}`: which screens are up, in which layer, and the interface's own open states. Reference: the
browser built its layers in `C/game/game.ts:578-589` (canvas, vignette, overlay of world marks, HUD root) and
closed things on Escape in `C/game/game.ts:1978-1985`.

```cpp
class FCyberlaneScreenHost {
public:
  /** Makes every registered screen once (FCyberlaneScreenEntry::Make with the context), each in an SOverlay slot
      of one root SOverlay, slots sorted by Layer, then by id; adds the root to the world's game viewport
      (UGameViewportClient::AddViewportWidgetContent, z-order 0). A world without a game viewport gets no root. */
  void Start(UWorld& World);
  /** Removes the root from the viewport and drops the widgets. */
  void Stop();
  /** Per frame: sets Context.Frame, Viewport (the viewport widget's local size), Style; Scale.Update(Viewport,
      Context.CameraDistance()); corrects the open states (below); sets every screen's slot to
      SelfHitTestInvisible when its entry's Shown(Frame) is true and to Collapsed when not; calls the entry's Update
      (when set) for every shown screen with the widget its Make returned, never with a wrapper the host put
      around it (the screen casts it to its own class), and with the context; invalidates the root
      for painting; sets Context.Frame to null before it returns. */
  void Apply(const cl::view::Frame& Frame);
  /** Closes the help if it is open, else the script panel if it is open; true when it closed one. */
  bool CloseOnEscape();
  FCyberlaneUiContext& Context();
private:
  FCyberlaneUiContext Ctx;
  TSharedPtr<SOverlay> Root;
  TArray<TPair<FName, TSharedRef<SWidget>>> Screens;   // in slot order
  TWeakObjectPtr<UGameViewportClient> Viewport;
};
```

- **The subsystem.** `Public/CyberlaneUISubsystem.h` grows by a private `TUniquePtr<FCyberlaneScreenHost> Host`
  (forward-declared class) and these members, all defined in the existing `Private/CyberlaneUISubsystem.cpp`:
  `void Bind(FCyberlaneUiHooks Hooks)` (stores the hooks in `Context().Hooks`; CyberlaneGame calls it when its match
  subsystem starts), `FCyberlaneUiContext& Context()`, `bool IsMenuOpen() const` (`Context().Open.bMenu`),
  `void SetMenuOpen(bool bOpen)`, `bool CloseOnEscape()` (the host's) and `virtual void Deinitialize() override`
  (`Host->Stop()`). `ApplyFrame` makes the host and calls `Start` at its first call, then `Host->Apply(Frame)`.
  The header includes `CyberlaneUiContext.h`.
- **Which screens are up.** Only the entry's `Shown(Frame)` decides. A screen of the match answers with
  `Frame.screen == Screen::Match` (the result also with `Screen::Result`) and its own model's flag (`Shop::open`,
  `Hud::recap.shown`, `Hud::scoreboard.shown`, `Loading` by `Screen::Loading`, the menu's screens by
  `Screen::Home` and `Screen::Room`); the three screens with an open state of the interface read it from the
  context inside their widget and collapse themselves, since `Shown` sees the frame only.
- **Layers** are those of `UI.md` section 2; a layer number is the entry's `Layer`. Two screens of the same layer
  are stacked by id in alphabetical order.
- **Open states** (`FCyberlaneUiOpen`), corrected in `Apply` before the screens update: outside `Screen::Match`
  all three are false; while `Shop::open` is true `bHelp` is false (the shop covers it); `bMenu` and `bHelp` are
  never both true: opening one closes the other (the widget that opens does it).
- **Escape.** The key is CyberlaneGame's (`Game.md`, section 6.3), in the browser's order: shop, aim, queued
  cast, attack-move mode, help, script panel, damage recap, else the in-match menu. The interface's part: Game
  calls `CloseOnEscape()` at the step "help, script panel"; when it returns false and `Hud::recap.shown` is false
  Game calls `SetMenuOpen(!IsMenuOpen())`. While a text field of the interface has the keyboard focus Slate gives
  Escape to the field first (it leaves the field) and the cascade does not run.
- **Pointer.** The root takes no pointer events; a screen takes them only on its own controls (`hud.md`,
  conventions).
- **Pictures and tests.** A screen is made outside the host with
  `Entry.Make(Context)` on a context from `FCyberlaneUiContext::ForPicture(Frame, Viewport)`.

## KeyMap
`KeyMap.{h,cpp}`: the names of keys. The view names a key by its position on the keyboard with the browser's key
code (`view::Setting::key`, with `Setting::shift`); the interface shows a label for it and, in the key list,
turns a pressed key back into a code for `KeyBind{action, key, shift}`. Which action a key triggers is
CyberlaneGame's (`Game.md`, section 6). Reference: `C/keybindings.ts:155-185` (labels), `C/keybindings.ts:77-80`
(refused keys).

```cpp
namespace CyberlaneKeyMap {
/** The label of a key code; with bShift "Shift+" before it. An empty code gives an empty text. */
FText Label(cl::view::Text Code, bool bShift = false);
/** The code of a pressed key by the second table; empty for a key that has none. */
FString CodeOf(const FKey& Key);
/** A key the key list refuses while it waits: one without a code, a modifier alone, CapsLock, F11. */
bool IsRefused(const FKey& Key);
}
```

Label of a code, first rule that matches (the browser's `codeLabel`; the game shows position labels and does not
ask the system for the layout's letter):

| Code | Label | Examples |
|---|---|---|
| starts with `Key` | the rest | `KeyQ` → "Q", `KeyY` → "Y" |
| starts with `Digit` | the rest | `Digit1` → "1" |
| starts with `Arrow` | the rest | `ArrowUp` → "Up", `ArrowLeft` → "Left" |
| `Escape` | "Esc" | |
| anything else | the code as it is | `Space` → "Space", `Tab` → "Tab", `Numpad4` → "Numpad4", `F5` → "F5", `Comma` → "Comma" |

Code of a pressed key (`CodeOf`; the reverse of `FCyberlaneBindings::KeyOfCode` in CyberlaneGame, which must
agree with it):

| `FKey` | Code |
|---|---|
| `EKeys::A` … `EKeys::Z` | `KeyA` … `KeyZ` |
| `EKeys::Zero` … `EKeys::Nine` | `Digit0` … `Digit9` |
| `EKeys::NumPadZero` … `EKeys::NumPadNine` | `Numpad0` … `Numpad9` |
| `EKeys::F1` … `EKeys::F12` | `F1` … `F12` |
| `EKeys::SpaceBar`, `Tab`, `Escape`, `Enter`, `BackSpace` | `Space`, `Tab`, `Escape`, `Enter`, `Backspace` |
| `EKeys::Up`, `Down`, `Left`, `Right` | `ArrowUp`, `ArrowDown`, `ArrowLeft`, `ArrowRight` |
| `EKeys::Comma`, `Period`, `Slash`, `Semicolon`, `Apostrophe` | `Comma`, `Period`, `Slash`, `Semicolon`, `Quote` |
| `EKeys::LeftBracket`, `RightBracket`, `Backslash`, `Hyphen`, `Equals`, `Tilde` | `BracketLeft`, `BracketRight`, `Backslash`, `Minus`, `Equal`, `Backquote` |
| `EKeys::Home`, `End`, `PageUp`, `PageDown`, `Insert`, `Delete` | `Home`, `End`, `PageUp`, `PageDown`, `Insert`, `Delete` |
| any other key | empty |

`IsRefused`: true when `CodeOf` is empty, for `EKeys::F11`, `EKeys::CapsLock`, and for `LeftShift`, `RightShift`,
`LeftControl`, `RightControl`, `LeftAlt`, `RightAlt`, `LeftCommand`, `RightCommand`. The key list also refuses a
press while Ctrl, Alt or the system key is held (`settings/sheet.md`, section 8.3).

Where labels are used: `SKeyCap`, the action bar's slots (the label without "Shift+": `Label(code, false)`), the
key list, the Keys tile's head. A text the view words with a key inside it ("Settings (Esc)", "Pause (X)") is the
view's and is not built here.

## The rule of the shared controls (`CyberlaneUI/Private/Common/S*.{h,cpp}`)

Second form; it replaces an earlier one. Every control's header and body are held to it; a screen is written against the
headers. Names: a control's class is `SCyberlane<Control>` in the global namespace (file names stay `SButton.h`);
enums are `ECyberlane<Control><What>`, delegates `FOnCyberlane<Control><What>`, both at file scope in the control's
header; helpers of a file stand in a namespace named after it (`CyberlanePanel`, `CyberlaneIcon`). Every colour, size
and brush comes from `FCyberlaneUiStyle` and `UiBrushes.h` through the context handed at construction
(`SLATE_ARGUMENT(const FCyberlaneUiContext*, Context)`: it outlives every widget; a control keeps the pointer). A
control loads no asset and allocates nothing in `Tick` or `OnPaint`.

**States follow the browser's cascade.** Where a control's table below and `ui/components.css` differ, the style
sheet as the browser resolves it (specificity, then order) holds.

1. **How a control is made.** `SNew(SCyberlane<Control>).Context(&Context)` and its arguments. The class begins with
   its `SLATE_BEGIN_ARGS` block (Slate's order, so `Construct` needs no forward declaration); that block and the
   public setters and getters under it are the control's whole interface. Every argument is a `SLATE_ARGUMENT`
   (a value), a `SLATE_EVENT` or a slot; no control has a `SLATE_ATTRIBUTE`, because nothing is polled.
   Disabled is Slate's own: `.IsEnabled(false)` and `SetEnabled`.
2. **How its state is set.** Whatever a caller may change after construction has a setter named after its argument
   (`SetText`, `SetIsChecked`, `SetIsCurrent`, `SetValue`, `SetSelectedIndex`, `SetOptions`, `SetIsOpen`). A setter
   compares and returns when nothing changed, so a screen calls it in every update without cost; it never fires the
   control's event. What cannot change says "fixed at construction" (`SCyberlanePanel::Kind`, a key cap's variant).
3. **How it is read.** Where the browser's callers read the element, a getter of the same name (`IsChecked()`,
   `IsOpen()`, `GetValue()`, `GetSelectedIndex()`, `GetText()`, `GetScrollOffset()`).
4. **How it is observed.** One event per control for what the player did, typed as plainly as the sheet allows:
   `OnClicked` (`FSimpleDelegate`), `OnCheckChanged(bool)`, `OnValueChanged(float)`, `OnSelectionChanged(int32)`,
   `OnTextChanged(const FText&)` and `OnTextCommitted`, `OnUserScrolled(float)`. They fire for the player's act only.
   The one exception is the fold: `OnOpenChanged(bool)` also fires for `SetIsOpen`, as the browser's `toggle` event
   did (the scripts tile loads on open, whoever opened it).
5. **How it takes and gives up focus.** Every control a pointer or key acts on derives from `SCyberlaneControl`
   (`SControl.h`), which owns the behaviour once: hover is `IsHovered()`; a press with the left button captures the
   pointer and activates on release over the control; Enter and Space activate a focused control on release; a
   focusable control takes the keyboard focus on a press as the browser's did and shows no ring for it; the ring (the
   style's accent, 2 px at 1 px; the slider's 1 px at 2 px) shows when the focus came by `EFocusCause::Navigation` or
   `SetDirectly` and is restored after a window change; `GetFocusBrush()` is null. `IsFocusable(false)` makes a
   control that never holds the focus (every control over the match: a click must leave the game's keys with the
   game; this is the HUD switch that "gives up the focus at once"). `TakeFocus()` gives a control the focus from
   code. `SCyberlaneField` is built on the engine's editable text and follows the same rule by its own code: while it
   has the focus every key event ends in it, Escape leaves it, Tab moves on.
6. **How it is told the frame.** It is not. A control never reads `Context.Frame`; the screen that holds it calls
   setters in its `Update`. A view text that a screen shows goes through `CyberlaneUiText::FKept` (`UiText.h`), which
   converts only when the bytes changed.
7. **State colours.** A control answers `ToneOf(state)` (fill, line, ink) from its sheet's table; the base moves
   between two enabled states over the style's `Fast` with its ease by an active timer that stops when it arrived
   (no `Tick`, no volatile widget). Where two states touch one property, the later rule of the browser's style sheet
   wins and `ToneOf` says so in a comment.
8. **Three widgets also exist as paint functions** for a widget that draws many of them itself (the HUD's needs):
   `CyberlaneIcon::Find` / `Paint`, `CyberlanePortrait::Find` / `Paint`, `CyberlaneProgramIcon::Find` / `Paint`. `Find`
   resolves a name once to a small value the caller keeps; `Paint` takes a `CyberlaneUiBrushes::FPaint`.
9. **`UiBrushes.h` grows** by what every control drew for itself: `White`, `Fill`, `FillRect` (snapped to device
   pixels, never thinner than one), `Outline` with sides, `FocusOutline`, `Text`, `TextSize`, `Inset`.

## SPanel
Four pieces (`components.css:10-37`).
- **Label** (`.ui-label`): `--font`, size `--t-micro`, weight 700, tracking `--track-label`, upper case, colour
  `--c-ink-3`. Section heads, column heads, field names.
- **Panel** (`.ui-panel`): border 1 px `--c-line`; fill `--c-panel` with the `--cut-line` over it; clipped to
  `--cut-panel`. Nothing of its content stands outside the box.
- **Frame** (`.ui-frame`): the same drawing behind free-standing children, with fill `--c-panel-glass`; children
  may stand outside (used over the match).
- **Panel head** (`.ui-panel-head`): a row, least height 28 px, horizontal padding 12 px, gap 8 px, items centred
  vertically, bottom border 1 px `--c-line`; text size `--t-micro`, weight 700, tracking `--track-label`, upper
  case, colour `--c-ink-2`; before the text a 6 × 6 px square in `--c-accent`.
- **Panel body** (`.ui-panel-body`): padding 12 px.
- Helpers: `.ui-num` tabular numbers; `.ui-dim` colour `--c-ink-2`; `.ui-gold` colour `--c-gold`.
- **Row** (`.ui-row`, `components.css:134-136`): least height 32 px, horizontal padding 8 px, gap 8 px, top border
  1 px `--c-line` (none on the first row); the own or chosen row has fill `--c-accent-wash` and a 2 px accent bar
  inside its left edge.
- **Card** (`.ui-card`): fill `--c-panel`, border 1 px `--c-line-strong`, padding 12 px, text `--t-small`.
- **Bar** (`.ui-bar`, `components.css:142-145`): height 14 px, fill `--c-void`, border 1 px `--c-line`, clipped;
  the fill part starts at the left and spans the full height in a colour the caller gives; the text is centred,
  size `--t-micro`, weight 700, tabular, tracking 0.04 em, colour `#ffffff`, shadows (0, 0) blur 2 and (0, 1)
  blur 0 in `--c-void`.
- **Note** (`.ui-note`): text `--t-small`, colour `--c-ink-2`, left border 2 px `--c-line-strong`, left padding
  8 px. **Alert** (`.ui-alert`): text `--t-small`, weight 600, colour `--c-bad`, fill `--c-bad-wash`, border 1 px
  `rgba(255, 107, 107, 0.45)`, padding 8 px 12 px.
No states. Show and hide instant.

## SButton
(`components.css:40-67`.) Text `--font`, size `--t-small`, weight 600, line height 1, tracking 0.02 em, one line.
Least height `--h-control` (30 px), horizontal padding 12 px, no corner radius.

| State | Text | Fill | Border (1 px) | Other |
|---|---|---|---|---|
| normal | `--c-ink` | `--c-raised` | `--c-line` | |
| hover (enabled) | `--c-ink` | `--c-hover` | `--c-line-strong` | |
| pressed (enabled) | `--c-ink` | `--c-panel` | as hover | the whole button moves down 1 px |
| disabled | `--c-ink-3` | transparent | `--c-line` | no pointer reaction |
| keyboard focus | | | | outline 2 px `--c-accent` at 1 px distance outside the border |

Transition between states: fill, border colour and text colour over `--fast` with `--ease`; the 1 px press shift
is instant.

Variants:
- **Primary** (the one action of a surface): no border; fill is the primary fill brush (cut top-right corner) in
  `--c-accent`; text `--c-accent-ink`, weight 800, tracking 0.06 em, upper case. Hover: fill `#d2ecff`. Pressed:
  fill `--c-accent`, shifted down 1 px. Disabled: fill `--c-raised`, text `--c-ink-3`.
- **Danger**: text `--c-bad`, border `rgba(255, 107, 107, 0.5)`, fill transparent. Hover: fill `--c-bad-wash`,
  border `--c-bad`. Pressed: fill `--c-panel`, shifted 1 px. Disabled: as the base disabled state.
- **Ghost**: fill transparent, border transparent, text `--c-ink-2`. Hover: fill `--c-raised`, border `--c-line`,
  text `--c-ink`. Pressed: fill `--c-panel`, shifted 1 px.
- **Small**: least height `--h-control-sm` (24 px), horizontal padding 8 px, text 11 px. Combines with the others.
A button under the game's cursor shows the hover state (`C/ui/menu.css:208`). Click fires on release over the
button that was pressed.

## SField
Text input and text area (`components.css:70-78`). Text `--font`, size `--t-small`, colour `--c-ink`; fill
`--c-bg`; border 1 px `--c-line`; no radius; least height 30 px; horizontal padding 8 px.

| State | Change |
|---|---|
| hover (enabled) | border `--c-line-strong` |
| focus | border `--c-accent`; no outline while the pointer gave the focus; keyboard focus adds the outline 2 px `--c-accent` at 1 px distance |
| placeholder | colour `--c-ink-3` |
| disabled | text `--c-ink-2`, fill transparent |

Border colour moves over `--fast` with `--ease`. Game keys are ignored while a field has the focus.

## SSelect
A drop-down (`components.css:79-84`). The closed box is an SField with right padding 26 px and a pointer
reaction. Its arrow is a filled triangle in `--c-ink-2`, 10 px wide and 5 px high, pointing down, centred
vertically, its right corner 8 px from the box's right inner edge (points: (R − 18, y), (R − 8, y), (R − 13,
y + 5) with R the right edge and y = centre − 2.5). States as SField. The open list: rows on fill `--c-panel`
with text `--c-ink`; the browser drew the list with the system's own look, so row height, hover colour and the
list's border are not settled by the style (use: row height 30 px, hover fill `--c-hover`, border 1 px
`--c-line-strong`; free).

## SCheck
A checkbox (`components.css:87-92`). Box 14 × 14 px, no radius, fill `--c-bg`, border 1 px `--c-line-strong`;
inside a line of text its lower edge lies 2 px below the baseline.

| State | Look |
|---|---|
| off | as above |
| on | border `--c-accent`; inside it a 2 px ring in `--c-bg`; the remaining 8 × 8 px centre in `--c-accent` |
| disabled | border `--c-line`; no pointer reaction (an on box keeps its accent centre) |
| keyboard focus | outline 2 px `--c-accent` at 1 px distance |
| hover | border `--c-line-strong` (unchanged when off; the field hover rule) |

A label beside it: gap 8 px, items centred (`menu.css:138`, `hud-dialogs.css:138`); a click on the label toggles.
Instant.

## SSlider
A range (`components.css:96-111`). Height 16 px, no padding, no border, clipped to its box.
- Track: a line 2 px high, centred vertically, over the full width; left of the handle in the fill colour, right
  of it in the track colour.
- Handle: 8 × 16 px, no radius, in the fill colour.

| State | Fill colour | Track colour | Other |
|---|---|---|---|
| normal | `--c-accent` | `--c-line-strong` | |
| hover (enabled) | `#d2ecff` | `--c-line-strong` | |
| disabled | `--c-ink-3` | `--c-line` | no pointer reaction |
| keyboard focus | | | outline 1 px `--c-accent` at 2 px distance |

Drag anywhere on the track; arrow keys step by the slider's step. Instant.

## STab
A tab of a row (`components.css:115-120`). Least height 30 px, horizontal padding 12 px, fill transparent, no
border except a 2 px bottom line; text `--t-small`, weight 700, tracking 0.08 em, upper case.

| State | Text | Fill | Bottom line |
|---|---|---|---|
| normal | `--c-ink-2` | transparent | transparent |
| hover (enabled) | `--c-ink` | `--c-raised` | `--c-line-strong` |
| current | `--c-ink` | transparent | `--c-accent` |
| current and hover | `--c-ink` | `--c-raised` | `--c-accent` |
| disabled, pressed, focus | as SButton (text `--c-ink-3`; fill `--c-panel` and 1 px shift; outline) | | |

Transitions as SButton.

## SChip
(`components.css:123-126`.) An inline box, height 18 px, horizontal padding 6 px, border 1 px `--c-line-strong`,
no fill, content centred vertically with a gap of 4 px; text 11 px, weight 700, tracking 0.04 em, colour
`--c-ink-2`, one line; raised 1 px against the surrounding text line. No states.

## SKeyCap
(`components.css:127-131`.) An inline box, height 16 px, least width 16 px, horizontal padding 3 px, content
centred; fill `--c-void`, border 1 px `--c-line-strong`; text `--c-ink`, size `--t-micro`, weight 800, line
height 1. The text is the key's label from `CyberlaneKeyMap::Label` (section KeyMap): letter keys their
upper-case letter, digits the digit, arrows "Up", "Down", "Left", "Right", Escape "Esc", any other key its code
name ("Tab", "Space"); a binding with Shift is prefixed "Shift+" (`C/keybindings.ts:155-185`). No states of its
own.
Variants used by other sheets: inside a first-cast guide (height and least width 1.4 em, border and text in
`--c-accent-dim` / `--c-accent`, text 0.85 em); as a key binding button (`C/ui/keys.css:10-12`: least width
64 px, height 24 px, horizontal padding 8 px; hover and keyboard focus border `--c-accent`; waiting for a key:
border and text `--c-accent`, text "Press a key").

## SFold
A fold with a summary row (`components.css:148-156`). The summary is a row with a gap of 8 px, items centred,
pointer reaction, no list marker. At its right end a chevron: a 7 × 7 px square showing only its right and bottom
sides, 2 px, `--c-ink-2`.

| State | Chevron |
|---|---|
| closed | rotated 45° (points down), shifted up 2 px |
| open | rotated 225° (points up), shifted down 2 px |
| summary hovered | chevron colour `--c-ink` |
| keyboard focus on the summary | outline 2 px `--c-accent` at 1 px distance |

Click or Enter/Space on the summary toggles. Opening and closing are instant.

## SScroll
(`components.css:159`.) A thin scrollbar: thumb `--c-line-strong`, track transparent, no arrows. The browser's
"thin" width is the platform's (about 6 to 8 px); use 6 px (free). Scrolling a panel never scrolls what lies
under it (`overscroll-behavior: contain` on HUD lists).

## SIcon
`SIcon.{h,cpp}`: vector icons drawn in code.

### The 16 line icons (`C/game/hud/icons.ts:1-34`)
View box 0 0 12 12. One path each, no fill, stroke in the current text colour, stroke width 1.15, round caps,
round joins. Path data verbatim:

| Name | Path data |
|---|---|
| `damage` | `m2 10 6-6m-3 7-3 1 1-3m3-3 5-5 0 3-3 3` |
| `speed` | `M1 8h4m-3 2h4m1-8-4 5h4l-1 4 5-6H7z` |
| `range` | `M4 1H1v3m7-3h3v3m0 4v3H8m-4 0H1V8m5-4v4M4 6h4` |
| `move` | `m1 3 3 3-3 3m4-6 3 3-3 3m4-6 3 3-3 3` |
| `plating` | `m6 1 4.5 2v3c0 2.2-2 3.8-4.5 5C3.5 9.8 1.5 8.2 1.5 6V3zM4 5h4M4 7h4` |
| `firewall` | `M1.5 2.5h9v7h-9zm0 3.5h9M4 2.5V6m4 0v3.5` |
| `shop` | `M2 4h8l1 7H1zm2 0V3a2 2 0 0 1 4 0v1` |
| `menu` | `M1.5 3h9m-9 3h9m-9 3h9` |
| `map` | `M6 1v3m0 4v3M1 6h3m4 0h3M3 3h6v6H3z` |
| `node` | `m2 10 2-2V5l2-3 2 3v3l2 2z` |
| `gate` | `M1.5 10V3h9v7m-6 0V5.5h3V10` |
| `core` | `m6 1 4 3v4l-4 3-4-3V4zm0 2.5 2 2.5-2 2.5L4 6z` |
| `lock` | `M3 5h6v5H3zm1 0V3.5a2 2 0 0 1 4 0V5` |
| `flag` | `M2 11V1m0 1h8L8 5l2 3H2` |
| `script` | `m4 3-3 3 3 3m4-6 3 3-3 3m-1-8L5 11` |
| `close` | `m3 3 6 6m0-6-6 6` |

### Status glyphs (`C/game/statusMarks.ts:6-33, 40-227`)
View box 0 0 12 12. Each glyph is a list of SVG parts drawn in order. Two paint styles: **S** = no fill, stroke
in the current colour, stroke width 1.5, round caps, round joins; **F** = filled in the current colour, no
stroke. A part may override an attribute (given in brackets). "Hostile: yes" puts the glyph on the red backing
(`hud.md`, StatusRows). A kind with no glyph shows its first letter in upper case.

| Kind | Hostile | Parts |
|---|---|---|
| `slow` | yes | path S `M3 2.5 6 5.2 9 2.5M3 6.8 6 9.5 9 6.8` |
| `haste` | no | path S `M2.5 3 5.5 6 2.5 9M6.5 3 9.5 6 6.5 9` |
| `stun` | yes | path F `M6 0.8 7.2 4.8 11.2 6 7.2 7.2 6 11.2 4.8 7.2 0.8 6 4.8 4.8Z` (the glyph turns: one full turn per 1.1 s, linear, endless) |
| `root` | yes | rect S x 1.2 y 4.2 width 6 height 3.6 rx 1.8, rotated −35° about (4.2, 6); rect S x 4.8 y 4.2 width 6 height 3.6 rx 1.8, rotated −35° about (7.8, 6) |
| `airborne` | yes | path S `M6 8.2V1.8M3.2 4.5 6 1.8 8.8 4.5`; path S `M2.5 10.6H9.5` [dash 1.6 1.2] |
| `silence` | yes | circle S cx 6 cy 6 r 4.2; path S `M3.1 8.9 8.9 3.1` |
| `vulnerable` | yes | path S `M6 1.3 10 2.8V6C10 8.4 8.2 9.9 6 10.9 3.8 9.9 2 8.4 2 6V2.8Z`; path S `M6.8 2.6 5 5.4 7 6.4 5.4 9.4` |
| `buff` | no | path F `M6 1.8 10.4 9.6H1.6Z` |
| `debuff` | yes | path F `M6 10.2 10.4 2.4H1.6Z` |
| `shield` | no | path S `M6 1.3 10 2.8V6C10 8.4 8.2 9.9 6 10.9 3.8 9.9 2 8.4 2 6V2.8Z` (never shown in a status row: a shield is the bubble around the body) |
| `dot` | yes | path F `M6 1.2C7.9 4 9.3 5.7 9.3 7.6A3.3 3.3 0 0 1 2.7 7.6C2.7 5.7 4.1 4 6 1.2Z` |
| `hot` | no | path S `M6 2V10M2 6H10` [stroke width 2.2, butt caps] |
| `stack` | no | path S `M2.5 3.2H9.5M2.5 6H9.5M2.5 8.8H9.5` |
| `reveal` | yes | path S `M1.2 6C2.6 3.6 4.2 2.6 6 2.6S9.4 3.6 10.8 6C9.4 8.4 7.8 9.4 6 9.4S2.6 8.4 1.2 6Z`; circle F cx 6 cy 6 r 1.5 |
| `empower` | no | path F `M7.2 0.8 2.6 6.8H5.8L4.8 11.2 9.4 5.2H6.2Z` |
| `spell_shield` | no | circle S cx 6 cy 6 r 4.4; path S `M6 3.1 8.4 4.2V6.3C8.4 7.8 7.3 8.8 6 9.3 4.7 8.8 3.6 7.8 3.6 6.3V4.2Z` |
| `stasis` | no | rect S x 2.2 y 2.2 width 7.6 height 7.6 rx 1; path S `M4.5 4.5H7.5M4.5 7.5H7.5M6 4.5V7.5` |
| `invulnerable` | no | path F `M6 1.1 10.2 2.7V6C10.2 8.6 8.3 10.2 6 11.2 3.7 10.2 1.8 8.6 1.8 6V2.7Z` |
| `untargetable` | no | circle S cx 6 cy 6 r 4.1 [dash 2 1.5] |
| `damage_reduction` | no | path S `M6 1.6 9.8 3V6.1C9.8 8.3 8.1 9.7 6 10.6 3.9 9.7 2.2 8.3 2.2 6.1V3Z`; path S `M4 6H8` |
| `health_floor` | no | path S `M2 9.6H10`; path S `M6 2.2V7.6M3.8 5.4 6 7.6 8.2 5.4` |
| `evasion` | no | path S `M2.5 9.2 6 2.6 9.5 9.2`; path S `M3.8 6.8H8.2` |
| `cc_immune` | no | circle S cx 6 cy 6 r 4.2; path S `M3.8 6 5.4 7.7 8.4 4.4` |
| `taunt` | yes | circle S cx 6 cy 6 r 4; path S `M6 1.5V3.5M6 8.5V10.5M1.5 6H3.5M8.5 6H10.5` |
| `forced_attack` | yes | path S `M2.5 9.5 9.5 2.5M5.5 2.5H9.5V6.5`; circle S cx 3.4 cy 8.6 r 1.6 |
| `commandeer` | yes | path S `M2.2 8.5 3.6 3.5 6 6.2 8.4 3.5 9.8 8.5Z` |
| `fear` | yes | path S `M6 2.2V7.2`; circle F cx 6 cy 9.5 r 1 |
| `charm` | yes | path F `M6 9.8C3.2 7.6 1.8 6 1.8 4.4A2.2 2.2 0 0 1 6 3.5A2.2 2.2 0 0 1 10.2 4.4C10.2 6 8.8 7.6 6 9.8Z` |
| `blind` | yes | path S `M1.5 6C2.8 3.9 4.3 3 6 3S9.2 3.9 10.5 6`; path S `M2.5 9.5 9.5 2.5` |
| `disarm` | yes | path S `M3 9 9 3M7 3H9V5M2.5 2.5 9.5 9.5` |
| `sleep` | yes | path S `M3 3.2H7.2L3 7.5H7.2M7.8 6.5H10.2L7.8 9.2H10.2` |
| `suppress` | yes | rect S x 2 y 2 width 8 height 8; path S `M2.5 2.5 9.5 9.5M9.5 2.5 2.5 9.5` |
| `ground` | yes | path S `M6 1.8V8.2M3.4 5.8 6 8.2 8.6 5.8M2 10.4H10` |
| `tether` | yes | circle S cx 3.2 cy 6 r 1.8; circle S cx 8.8 cy 6 r 1.8; path S `M5 6H7` |
| `polymorph` | yes | path S `M6 1.8 10 6 6 10.2 2 6Z`; circle F cx 6 cy 6 r 1.2 |
| `break` | yes | path S `M3 2.5 6 5.5 4.2 7.2 8.5 10`; path S `M8.8 2.5 7 4.3` |
| `heal_reduction` | yes | path S `M6 2.2V9.8M2.2 6H9.8`; path S `M2.2 9.8 9.8 2.2` |
| `echo` | yes | circle S cx 6 cy 6 r 4.3 [dash 2 1.4]; circle F cx 6 cy 6 r 1.6 |
| `stick` | yes | circle F cx 6 cy 6.6 r 3.1; path S `M6 3.5V1.6M7.6 2.2 9.2 1.4` |
| `hidden` | no | path S `M1.2 6C2.6 3.6 4.2 2.6 6 2.6S9.4 3.6 10.8 6` [dash 1.6 1.2]; path S `M1.2 6C2.6 8.4 4.2 9.4 6 9.4S9.4 8.4 10.8 6`; path S `M2.4 10.2 9.6 1.8` (concealment, drawn in `--c-conceal` on a dashed box) |
| `stealth` | no | path S `M3 9.5C3 5.5 4.2 2.5 6 2.5S9 5.5 9 9.5` [dash 1.6 1.4] |
| `camouflage` | no | circle S cx 6 cy 6 r 4 [dash 2 1.8]; circle S cx 6 cy 6 r 1.6 |
| `true_sight` | no | path S `M1.2 6C2.6 3.4 4.2 2.4 6 2.4S9.4 3.4 10.8 6C9.4 8.6 7.8 9.6 6 9.6S2.6 8.6 1.2 6Z`; circle S cx 6 cy 6 r 1.8 |
| `disguise` | no | rect S x 2.2 y 3 width 7.6 height 6 rx 1.5; circle F cx 4.5 cy 6 r 0.9; circle F cx 7.5 cy 6 r 0.9 |
| `terrain_pass` | no | path S `M6 1.5V10.5` [dash 1.6 1.2]; path S `M2.5 6H9.5M7 3.8 9.5 6 7 8.2` |
| `return_anchor` | no | path S `M9.5 6A3.5 3.5 0 1 1 6 2.5`; path S `M4.4 1.3 6 2.5 4.6 4` |
| `revive` | no | circle S cx 6 cy 6 r 4.2; path S `M6 3.2V8.8M3.4 6H8.6` |
| `reviving` | no | circle S cx 6 cy 6 r 4.4 [dash 2 1.2]; path F `M6 2.5 8.5 8.8H3.5Z` |
| `time_stop` | yes | circle S cx 6 cy 6 r 4.4; path S `M6 3V6.2L8.4 7.5` |

The hostile set of the browser also names `silence`, `vulnerable`, `taunt` and the other kinds of the table that
have no value in `view::StatusKind`; whether a status is hostile comes from `view::Status::hostile` at run time,
and the column above is the reference for stills. The table has 49 status glyphs; with the three buff glyphs
below that is 52 (`UI.md` says 50).

### Camp buff glyphs (`statusMarks.ts:369-386`)
Cool white, never a team colour. View box 0 0 12 12. An unknown buff name shows its first letter.

| Name | Parts |
|---|---|
| `ESCORT` | circle S cx 6 cy 6 r 4.1 [stroke width 0.9, dash 1.3 1.5]; circle F cx 6 cy 6 r 1.15; circle F cx 2.6 cy 3.6 r 1.7; circle F cx 9.4 cy 8.4 r 1.7 |
| `BITE` | path F `M1.4 2H10.6L9.2 6.2 7.7 3.4 6 6.9 4.3 3.4 2.8 6.2Z`; path F `M2.3 10.4H9.7L8.6 7.6 7.3 9.2 6 7.3 4.7 9.2 3.4 7.6Z` |
| `OVERCLOCK` | path S `M2 9A4.4 4.4 0 1 1 10 9`; path S `M6 7.6 9.3 3.7` [stroke width 1.7]; circle F cx 6 cy 7.6 r 1.2; path S `M8.9 1.6 10.4 3.1` [stroke width 1.1] |

Buff colours of objective labels and pickups (`C/game/objectiveLayer.ts:27-31`): BITE `#ff7340`, ESCORT `#4beaff`,
OVERCLOCK `#6eabff`, any other `#dcefff`.

Interface: `SNew(SCyberlaneIcon).Icon(name).Size(px)` and a colour attribute; `StatusGlyph(kind)`,
`BuffGlyph(name)`. Strokes scale with the icon (a 12-unit box mapped to the given size).

## SPortrait
`SPortrait.{h,cpp}` (`C/menu/art.ts:12-33`, `C/game/hud/portrait.ts`, `C/ui/hud.css:29-35`).
A figure's picture inside a clipping box. Two sources:
- **Face crop**: the splash `art/ui/gen/portraits/<figure>.webp` (original 1536 × 2048) cropped by the square
  face box of `art/characters/splash/faces.json`, `[x0, y0, x1, y1]` in pixels of the original:

| Figure | x0 | y0 | x1 | y1 |
|---|---|---|---|---|
| lux | 414 | 220 | 854 | 660 |
| hush | 479 | 68 | 879 | 468 |
| magpie | 623 | 133 | 963 | 473 |
| halo | 476 | 150 | 816 | 490 |
| afk | 650 | 200 | 990 | 540 |
| oma | 463 | 260 | 823 | 620 |
| opal | 524 | 215 | 912 | 603 |
| volty | 478 | 322 | 1298 | 1142 |
| mvp | 486 | 310 | 866 | 690 |
| sudo | 325 | 220 | 765 | 660 |

  Crop rule for a box of width w and height h: `side = max(w, h)`; the image is drawn with width
  `side × 1536 / (x1 − x0)` and height `width × 2048 / 1536`; it is placed so that the centre of the face box,
  ((x0 + x1) / 2, (y0 + y1) / 2) in original pixels, lies on the centre of the box. The face box then fills the
  longer side of the box; the rest is clipped.
- **Bust** (no crop asked, the figure has no face box, or the splash is missing): the picker's portrait
  (`portraits/<figure>.png`), scaled to cover the box, anchored top centre.

States (applied by the caller, drawn here as a colour treatment of the image):
- own: the caller's border turns `--c-accent` (no change of the image);
- offline: grey scale, brightness 0.36 in the top strip (0.65 for the whole face of the own panel);
- unknown: saturation 0.45, brightness 0.7.
The image never drags and has no tooltip of its own.

## SProgramIcon
`SProgramIcon.{h,cpp}` (`C/programs/iconUrls.ts`, `content/program-icons.json`).
A Program's tile: `art/icons/round16/tiles/<set>/<NN>.png` (NN two digits) by the icon id of the view
(`ProgramSlot::icon`, `ScoreRow::programs`); an unknown tile shows the fallback tile `utility/15`. Tiles are drawn
in the base colour `#62c9e5` and tinted by damage type:

| Damage type | Tint | Browser filter (reference) |
|---|---|---|
| kinetic | `#f0dfb8` | hue −151°, saturation × 0.91, brightness × 1.3 |
| tech | `#4aa8ff` | hue +16°, saturation × 1.4, brightness × 1.01 |
| override | `#a77bff` | hue +67°, saturation × 1.4, brightness × 1.16 |
| none ("neutral") | `#62c9e5` | none |

The filter values come from the rule of the browser: hue turn = target hue − base hue in HSL (wrapped to
−180…180), saturation = target S / base S clamped to 0…3, brightness = target L / base L clamped to 0.8…1.3.
In Slate the tint is a parameter of the tile's material that moves the base colour to the tint and leaves the
dark and white parts of the tile as they are. A tile covers its box (cropped, not stretched).
**Missing in the view:** the damage type that decides the tint is not on `ProgramSlot` or `ScoreRow` (the
browser read it from the Program's visual: `visual.icon.filter`).

## STooltip
`STooltip.{h,cpp}` (`C/game/virtualPointer.ts:80-90`, `C/ui/menu.css:193-207`).
One tooltip for the whole match interface, attached to the cursor.
- Appears 650 ms after the pointer came to rest over an element that has tooltip text (the nearest ancestor with
  text counts); moving to another such element restarts the wait; leaving hides at once. An empty text shows
  nothing. The text is taken when the wait ends.
- Box: fill `--c-panel`, border 1 px `--c-line-strong`, padding 4 px 8 px, text `--c-ink`, size `--t-small`,
  line breaks of the text kept and long lines wrapped; width by content, at most min(240 px, 36 vw).
- Place, with (x, y) the pointer: the box's top-left corner at (x + 15, y + 23). While the pointer is in the
  right half of the viewport the box sits to the left, its right edge at x − 5. While the pointer is in the lower
  half the box sits above, its bottom edge at y − 3. (CSS: `left: 15px; top: 23px`, mirrored as `right: 24px`
  and `bottom: 27px` inside the cursor's 19 × 24 px box.)
- Show and hide instant. Layer: with the cursor (100).
The Program tooltip of the action bar is a different element (`hud.md`, ProgramTip).

## SCursor
`SCursor.{h,cpp}` (`C/ui/menu.css:157-191`, `C/game/virtualPointer.ts:92-111`, `C/game/game.ts:2827-2830`).
The game's own cursor, drawn at the pointer while the match holds the mouse. Layer 100. It takes no pointer
events. Two soft dark shadows keep it readable: (1, 1) blur 1 and (−1, 0) blur 1, both `--c-void`.
Modes (from `Hud::cursor`; `Aim` has no shape of its own in the browser and shows the pointer):

| Mode | Shape | Colour | Hot spot |
|---|---|---|---|
| pointer (`None`) | polygon in a 19 × 24 px box, points in percent of the box: (0, 0), (90, 63), (55, 66), (69, 94), (53, 100), (38, 72), (18, 96) | `--c-ink`; `--c-accent` while over a control (a button, a Program slot, the minimap, a fold summary, a link, a field, a label) | the box's top-left corner (the arrow's tip) |
| attack (`Attack`) | a plus sign in the same 19 × 24 px box, points in percent: (42, 0), (58, 0), (58, 36), (100, 36), (100, 49), (58, 49), (58, 84), (42, 84), (42, 49), (0, 49), (0, 36), (42, 36) | `--c-bad` | the box is shifted by (−9, −10) px, so the crossing lies on the pointer |
| attack-move (`AttackMove`) | a ring of 22 px outer diameter with a 2 px line, and a centred cross made of a 2 × 8 px and an 8 × 2 px bar | `--c-attack-move` | the ring's centre (the box is shifted by (−11, −11) px) |

- The attack and attack-move shapes show only while the pointer is over the open field (not over a HUD element
  and not during a minimap drag); elsewhere the pointer shape shows.
- Without the mouse held by the match the browser used system cursors: default; a crosshair for attack; for
  attack-move a 24 × 24 px ring sight (circle radius 9 at the centre with a black 4 px line under a `#ff9a3c`
  2 px line, and a cross of two 8 px lines, 2 px, `#ff9a3c`), hot spot (12, 12). Slate draws its own cursor in
  both cases.
- The cursor hides when the match gives the mouse back (focus lost, menu key).
- The hint that the mouse can be captured is a file of its own: `hud.md`, section `CaptureHint.cpp`.
