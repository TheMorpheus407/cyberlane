#pragma once
#include "CoreMinimal.h"
#include "Bindings.h"
#include "InputCoreTypes.h"
#include "client/view/frame.h"
#include "client/view/intents.h"

/** What is under the pointer on the map: asked of whoever draws the bodies (UCyberlaneFiguresSubsystem::Pick). */
struct FCyberlanePicked {
  cl::view::EntityId Id = cl::view::kNoEntity;
  cl::view::Relation Relation = cl::view::Relation::Neutral;
};

/**
 * Keys, buttons, wheel and pointer of the player become intents (Game.md, section 6). Raw input is queued as it
 * arrives (the player controller, or a script of inputs) and turned into intents once per frame, before the client
 * advances, in the order it happened. The meaning of an intent is the client's; this class only knows which key is
 * which action (from the frame's settings), what the pointer is over, and what is being held.
 * It also holds what the camera reads from the hands: pan direction, centre held, wheel notches.
 */
class CYBERLANEGAME_API FCyberlaneMatchInput {
public:
  using FSend = TFunctionRef<void(const cl::view::Intent&)>;
  /** Whether a body may be picked at all (Counts): the picker skips the bodies it refuses and takes the best of the rest. */
  using FCounts = TFunctionRef<bool(cl::view::EntityId)>;
  using FPick = TFunctionRef<FCyberlanePicked(const FVector2D& Pixel, const FVector2D& MapPoint, FCounts Counts)>;

  // ---- Raw input, any time.
  void Key(const FKey& InKey, bool bDown) { Queue.Add(FRaw{InKey, bDown}); }
  void Wheel(float Notches) { WheelNotches += Notches; }
  /** The pointer in pixels of a viewport of that size; `bInside` false when it left the window. */
  void Pointer(const FVector2D& Pixel, const FVector2D& ViewSize, bool bInside) { PointerPx = Pixel; View = ViewSize; bPointerInside = bInside; }
  /** The last pointer position handed in, in viewport pixels. */
  const FVector2D& PointerPixel() const { return PointerPx; }

  /**
   * Once per frame. `Last` is the frame of the previous advance (its screen, settings and shop decide what a key
   * means); `Ground` gives the map point under a pixel (false off the ground).
   */
  void Flush(const cl::view::Frame& Last, TFunctionRef<bool(const FVector2D& Pixel, FVector2D& OutMap)> Ground, FPick Pick, FSend Send);

  /**
   * game.ts pick's candidates: what the pointer may pick in this frame. Nothing while the own Operative is down;
   * never the own Operative, an inert body (the
   * Relay's mast, a placeholder) or a structure of the own team or one that is down; units of the own team only
   * while a Program is aimed (an ally-targeted Program takes them; the client says whether the aim counts them) and
   * an own Drone in attack-move mode (the deny). Everything else counts: enemies, and the neutrals of the camps,
   * the Wrecker and the Vending Mimic, so that one of the own team standing in front never takes the click.
   */
  bool Counts(const cl::view::Frame& Last, cl::view::EntityId Id) const;

  // ---- For the camera (valid after Flush).
  FVector2D Pan = FVector2D::ZeroVector;  // x east, y south, each -1..1
  bool bCentreHeld = false;
  /** Wheel notches since the last call (positive: away). */
  float TakeWheel() { const float N = WheelNotches; WheelNotches = 0.f; return N; }
  /** Menu open, shop open or match over: the camera neither pans nor follows, only menu and shop keys pass. */
  bool bSuspended = false;

  // ---- For the stand-in screens.
  /** The shop's stand-in: which of the rows one can act on has the cursor (FCyberlaneMatchInput::ShopRows). */
  int32 ShopCursor = 0;
  /** The rows of the open shop one can act on, in the order the stand-in lists them: Programs, the body, passives. */
  static void ShopRows(const cl::view::Frame& Frame, TArray<const cl::view::ShopRow*>& Out);
  bool bMenuOpen = false;
  /** A script leaves the match (what the interface's Leave button does, without a pointer). */
  bool bLeaveAsked = false;
  /**
   * Set when the screens of CyberlaneUI draw the match (Game.md 4.1): Escape with nothing else to close asks
   * `ScreenEscape` (it closes the help or the script panel, else opens or closes the interface's menu), and
   * `ScreenMenuOpen` suspends the input like the stand-in's menu did. Unset: the stand-in's menu of text.
   */
  TFunction<void()> ScreenEscape;
  TFunction<bool()> ScreenMenuOpen;
  bool bQuitAsked = false;
  /** Set when the player asked to close the game (the menu's quit, confirmed). */
  bool bQuit = false;
  int32 AimingSlot = -1;
  bool bAttackMoveArmed = false;
  FCyberlanePicked Hovered;
  FVector2D GroundPoint = FVector2D::ZeroVector;
  bool bOnMap = false;

  /** Arms an aim started outside MatchInput (e.g. clicking a Program slot on the action bar). */
  void BeginExternalAim(int32 Slot) {
    AimingSlot = Slot;
    AimingKey = EKeys::Invalid;
    bAimObserved = false;
    bAttackMoveArmed = false;
  }
  /** Clears any active aim tracking without sending an intent. */
  void ClearAim() {
    AimingSlot = -1;
    AimingKey = EKeys::Invalid;
    bAimObserved = false;
  }

  const FCyberlaneBindings& GetBindings() const { return Bindings; }

private:
  struct FRaw { FKey Key; bool bDown = false; };
  /** The shop's stand-in: a key walks the view's rows or takes a step on the row under the cursor; true when it was the shop's. */
  bool ShopStandInKey(const FKey& Key, const cl::view::Frame& Last, TFunctionRef<void(const cl::view::Intent&)> Send);
  void MatchKey(const FRaw& Raw, const cl::view::Frame& Last, FSend Send);

  FCyberlaneBindings Bindings;
  TArray<FRaw> Queue;
  TSet<FName> HeldActions;
  /** Keys held down for the script: key to its action, so that the release reaches the same action after Shift changed. */
  TMap<FKey, FString> ScriptHeld;
  FKey AimingKey;
  bool bAimObserved = false;
  FVector2D PointerPx = FVector2D::ZeroVector, View = FVector2D(1, 1);
  bool bPointerInside = false;
  float WheelNotches = 0.f;
  bool bShift = false, bRightHeld = false;
  FVector2D LastSentGround = FVector2D(-1e9, -1e9), LastHeldGround = FVector2D(-1e9, -1e9);
  cl::view::EntityId LastSentHovered = cl::view::kNoEntity;
  bool bLastSentOnMap = false;
};
