#include "MatchInput.h"

using namespace cl::view;

namespace {
const FName ActAttackMove("attackMove"), ActStop("stop"), ActShop("shop"), ActUplink("uplink"), ActPause("pauseScripts");
const FName ActScoreboard("scoreboard"), ActCentre("cameraCenter"), ActLock("cameraLock"), ActMenu("menu");
const FName ActPanUp("panUp"), ActPanDown("panDown"), ActPanLeft("panLeft"), ActPanRight("panRight");
const FName SetEdgePan("edgePan"), SetLocked("cameraLocked"), SetAttackMoveClick("attackMoveClick"), SetQuickCast("quickCast");
// pointer.ts: the band along the window's edge that pans, in pixels (a quarter of the side if that is smaller).
constexpr double kEdgePx = 10.0;

bool SlotHasProgram(const Frame& Last, int32 Slot) {
  if (Last.self.programs.empty()) return true;  // stand-in clients without Program slots
  for (const ProgramSlot& P : Last.self.programs) {
    if (!P.uplink && P.slot == Slot) return !P.id.empty();
  }
  return false;
}
}

void FCyberlaneMatchInput::Flush(const Frame& Last, TFunctionRef<bool(const FVector2D&, FVector2D&)> Ground, FPick Pick, FSend Send) {
  Bindings.Read(Last.settings);
  const bool bMatch = Last.screen == Screen::Match;
  if (bLeaveAsked) {
    bLeaveAsked = false;
    if (bMatch) Send(LeaveMatch{});
  }
  if (!bMatch) {
    bMenuOpen = false;
    ClearAim();
    bAttackMoveArmed = false;
    bRightHeld = false;
  } else if (AimingSlot >= 0) {
    if (Last.self.aim.shown && Last.self.aim.slot == AimingSlot) bAimObserved = true;
    else if (bAimObserved) ClearAim();
  }
  // Where the pointer is on the ground and what is under it, before the clicks of this frame are read.
  bOnMap = bMatch && bPointerInside && Ground(PointerPx, GroundPoint);
  Hovered = bOnMap ? Pick(PointerPx, GroundPoint, [this, &Last](EntityId Id) { return Counts(Last, Id); }) : FCyberlanePicked{};
  bSuspended = !bMatch || bMenuOpen || Last.shop.open || (ScreenMenuOpen && ScreenMenuOpen());

  const auto FlushPointer = [&]() {
    if (!bMatch) return;
    if (bOnMap != bLastSentOnMap || Hovered.Id != LastSentHovered || (bOnMap && FVector2D::Distance(GroundPoint, LastSentGround) > 0.02)) {
      bLastSentOnMap = bOnMap;
      LastSentHovered = Hovered.Id;
      LastSentGround = GroundPoint;
      Send(cl::view::Pointer{Vec2{static_cast<float>(GroundPoint.X), static_cast<float>(GroundPoint.Y)}, Hovered.Id, bOnMap});
    }
  };
  // When keys or clicks are queued in this frame, deliver the latest pointer first so flick-casts land at the cursor.
  if (bMatch && !Queue.IsEmpty()) FlushPointer();

  for (const FRaw& Raw : Queue) {
    if (Raw.Key == EKeys::LeftShift || Raw.Key == EKeys::RightShift) {
      if (bShift != Raw.bDown) {
        bShift = Raw.bDown;
        if (bMatch) Send(ShiftLayer{bShift});
      }
      continue;
    }
    switch (Last.screen) {
      case Screen::Home:
      case Screen::Room:
        // Enter plays: at home a quick match, in a room what its "Start match" does (only the host has it; a quick
        // match from there would leave the room, its setup and its players behind). Escape asks to quit.
        if (!Raw.bDown) break;
        if (bQuitAsked) {
          if (Raw.Key == EKeys::Enter) bQuit = true;
          if (Raw.Key == EKeys::Escape) bQuitAsked = false;
        } else if (Raw.Key == EKeys::Enter) {
          if (Last.screen == Screen::Home) Send(QuickPlay{});
          else if (Last.room.canStart) Send(RoomStart{});
        } else if (Raw.Key == EKeys::Escape) {
          bQuitAsked = true;
        }
        break;
      case Screen::Result:
        if (Raw.bDown && (Raw.Key == EKeys::Enter || Raw.Key == EKeys::Escape)) Send(LeaveMatch{});
        if (Bindings.ActionFor(Raw.Key, bShift) == ActScoreboard) Send(ScoreboardHeld{Raw.bDown});
        break;
      case Screen::Match:
        MatchKey(Raw, Last, Send);
        break;
      default:
        break;
    }
  }
  Queue.Reset();

  // Held keys of the camera, and the window's edge.
  Pan = FVector2D::ZeroVector;
  bCentreHeld = HeldActions.Contains(ActCentre) && bMatch;
  if (bMatch && !bSuspended) {
    const bool bLocked = Bindings.Toggle(SetLocked, false);
    if (bPointerInside && Bindings.Toggle(SetEdgePan, true) && !bLocked) {
      const double Mx = FMath::Min(kEdgePx, View.X / 4), My = FMath::Min(kEdgePx, View.Y / 4);
      Pan.X = PointerPx.X <= Mx ? -1 : PointerPx.X >= View.X - Mx ? 1 : 0;
      Pan.Y = PointerPx.Y <= My ? -1 : PointerPx.Y >= View.Y - My ? 1 : 0;
    }
    Pan.X = FMath::Clamp(Pan.X + (HeldActions.Contains(ActPanRight) ? 1 : 0) - (HeldActions.Contains(ActPanLeft) ? 1 : 0), -1.0, 1.0);
    Pan.Y = FMath::Clamp(Pan.Y + (HeldActions.Contains(ActPanDown) ? 1 : 0) - (HeldActions.Contains(ActPanUp) ? 1 : 0), -1.0, 1.0);
  }

  if (!bMatch) return;
  // The right button held keeps ordering moves as the ground point moves (the client throttles and sends).
  if (bRightHeld && bOnMap && !bSuspended && FVector2D::Distance(GroundPoint, LastHeldGround) > 0.05) {
    LastHeldGround = GroundPoint;
    Send(MoveTo{Vec2{static_cast<float>(GroundPoint.X), static_cast<float>(GroundPoint.Y)}, true});
  }
  // The pointer, last, when it changed (covers pointer-only frames and held-move drags).
  FlushPointer();
}

void FCyberlaneMatchInput::MatchKey(const FRaw& Raw, const Frame& Last, FSend Send) {
  const Vec2 At{static_cast<float>(GroundPoint.X), static_cast<float>(GroundPoint.Y)};

  // ---- The stand-in menu over the match (the interface's settings menu takes its place).
  if (bMenuOpen) {
    if (!Raw.bDown) return;
    if (bQuitAsked) {
      if (Raw.Key == EKeys::Enter) bQuit = true;
      if (Raw.Key == EKeys::Escape) bQuitAsked = false;
    } else if (Raw.Key == EKeys::Escape || Bindings.ActionFor(Raw.Key, bShift) == ActMenu) {
      bMenuOpen = false;
    } else if (Raw.Key == EKeys::L) {
      bMenuOpen = false;
      Send(LeaveMatch{});
    } else if (Raw.Key == EKeys::Q) {
      bQuitAsked = true;
    }
    return;
  }

  // ---- Mouse buttons (fixed, never rebound).
  if (Raw.Key == EKeys::LeftMouseButton) {
    if (!Raw.bDown || Last.shop.open) return;
    if (AimingSlot >= 0) {
      const int32 Slot = AimingSlot;
      ClearAim();
      Send(ProgramUp{Slot});
    } else if (bAttackMoveArmed && bOnMap) {
      bAttackMoveArmed = false;
      Send(AttackMoveTo{At, Hovered.Id});
    }
    return;
  }
  if (Raw.Key == EKeys::RightMouseButton) {
    if (!Raw.bDown) {
      bRightHeld = false;
      return;
    }
    if (Last.shop.open) return;
    if (AimingSlot >= 0) {
      ClearAim();
      Send(CancelAim{});
    } else if (!bOnMap) {
      return;
    } else if (bShift && Bindings.Toggle(SetAttackMoveClick, true)) {
      bAttackMoveArmed = false;
      Send(AttackMoveTo{At, Hovered.Id});
    } else if (Hovered.Id != kNoEntity && Hovered.Relation != Relation::Ally && Hovered.Relation != Relation::Self) {
      // game.ts pointerDown: a body of another team is attacked, the camps' neutrals as much as enemies; the client
      // decides what counts (an invulnerable structure is walked to with "Target is invulnerable").
      bAttackMoveArmed = false;
      Send(AttackUnit{Hovered.Id, At});
    } else {
      bAttackMoveArmed = false;  // game.ts pointerDown: a right click's order ends the armed attack-move
      bRightHeld = true;
      LastHeldGround = GroundPoint;
      Send(MoveTo{At, false});
    }
    return;
  }

  // ---- The shop's stand-in (until the shop of UI.md stands): the keyboard walks the view's rows.
  if (!ScreenEscape && Last.shop.open && Raw.bDown && ShopStandInKey(Raw.Key, Last, Send)) return;

  // ---- Keys, by the settings' bindings.
  // A key of the script's actions: its press and its release go to the script (input.ts scriptKeyDown, scriptKeyUp).
  if (!Raw.bDown) {
    if (const FString* Held = ScriptHeld.Find(Raw.Key)) {
      Send(ScriptKey{TCHAR_TO_UTF8(**Held), false});
      ScriptHeld.Remove(Raw.Key);
      return;
    }
    // Releasing the physical key that began an aim resolves by key, not Shift state (handles releasing Shift first).
    if (AimingSlot >= 0 && AimingKey.IsValid() && Raw.Key == AimingKey) {
      const int32 Slot = AimingSlot;
      if (Bindings.Toggle(SetQuickCast, true)) {
        ClearAim();
        Send(ProgramUp{Slot});
      } else {
        // Normal cast: keep ground targeting active until left click confirms or right click / Escape cancels.
        AimingKey = EKeys::Invalid;
      }
      return;
    }
  }
  const FName Action = Bindings.ActionFor(Raw.Key, bShift);
  if (Action.IsNone()) return;
  if (FCyberlaneBindings::IsScriptAction(Action)) {
    if (Raw.bDown && !Last.shop.open && !ScriptHeld.Contains(Raw.Key)) {
      const FString Id = Action.ToString().RightChop(7);
      ScriptHeld.Add(Raw.Key, Id);
      Send(ScriptKey{TCHAR_TO_UTF8(*Id), true});
    }
    return;
  }
  if (FCyberlaneBindings::IsHeldAction(Action)) {
    if (Raw.bDown) HeldActions.Add(Action); else HeldActions.Remove(Action);
    if (Action == ActScoreboard) Send(ScoreboardHeld{Raw.bDown});
    return;
  }
  if (Action == ActMenu) {
    if (!Raw.bDown) return;
    // Escape closes one thing, the first that applies; else it opens the menu.
    if (Last.shop.open) Send(ShopToggle{false});
    else if (AimingSlot >= 0) { ClearAim(); Send(CancelAim{}); }
    else if (bAttackMoveArmed) { bAttackMoveArmed = false; Send(AttackMoveMode{false}); }
    else if (Last.hud.recap.shown) Send(RecapClose{});
    else if (ScreenEscape) ScreenEscape();
    else bMenuOpen = true;
    return;
  }
  if (Action == ActShop) {
    if (Raw.bDown) {
      if (!Last.shop.open && AimingSlot >= 0) { ClearAim(); Send(CancelAim{}); }
      Send(ShopToggle{!Last.shop.open});
    }
    return;
  }
  if (Last.shop.open) return;  // suspended: only menu and shop pass
  const int32 Slot = FCyberlaneBindings::ProgramSlot(Action);
  if (Slot >= 0) {
    if (Raw.bDown) {
      if (!SlotHasProgram(Last, Slot)) {
        Send(ProgramDown{Slot});
      } else if (AimingSlot != Slot) {
        AimingSlot = Slot;
        AimingKey = Raw.Key;
        bAimObserved = false;
        bAttackMoveArmed = false;
        Send(ProgramDown{Slot});
      }
    } else if (AimingSlot == Slot) {
      if (Bindings.Toggle(SetQuickCast, true)) {
        ClearAim();
        Send(ProgramUp{Slot});
      } else {
        AimingKey = EKeys::Invalid;
      }
    }
    return;
  }
  if (!Raw.bDown) return;
  if (Action == ActAttackMove) {
    if (AimingSlot >= 0) { ClearAim(); Send(CancelAim{}); }
    bAttackMoveArmed = true;
    Send(AttackMoveMode{true});
  } else if (Action == ActStop) Send(Stop{});
  else if (Action == ActUplink) {
    if (AimingSlot >= 0) { ClearAim(); Send(CancelAim{}); }
    Send(UplinkKey{});
  } else if (Action == ActPause) Send(ScriptsPause{});
  else if (Action == ActLock) {
    SettingSet Set;
    Set.id = "cameraLocked";
    Set.on = !Bindings.Toggle(SetLocked, false);
    Send(Set);
    // Until the client's settings reflect it, the lock is kept here.
    if (!Bindings.Lists(SetLocked)) Bindings.SetLocal(SetLocked, Set.on);
  }
}

bool FCyberlaneMatchInput::Counts(const Frame& Last, EntityId Id) const {
  if (!Last.self.alive) return false;
  if (const Entity* Body = Last.find(Id)) {
    if (Body->inert || Body->relation == Relation::Self) return false;
    if (Body->relation == Relation::Ally) return AimingSlot >= 0 || (bAttackMoveArmed && Body->kind == EntityKind::Drone);
    return true;
  }
  for (const Structure& Building : Last.structures)
    if (Building.id == Id) return Building.relation != Relation::Ally && Building.status == StructureStatus::Up;
  return false;
}

void FCyberlaneMatchInput::ShopRows(const cl::view::Frame& Frame, TArray<const cl::view::ShopRow*>& Out) {
  Out.Reset();
  const auto Take = [&Out](const cl::view::List<cl::view::ShopRow>& Rows) {
    for (const cl::view::ShopRow& Row : Rows)
      if (Row.up.exists || Row.down.exists || Row.expandable) Out.Add(&Row);
  };
  Take(Frame.shop.programs);
  Take(Frame.shop.body);
  Take(Frame.shop.passives);
}

bool FCyberlaneMatchInput::ShopStandInKey(const FKey& Key, const cl::view::Frame& Last, TFunctionRef<void(const cl::view::Intent&)> Send) {
  TArray<const cl::view::ShopRow*> Rows;
  ShopRows(Last, Rows);
  if (Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::PageUp || Key == EKeys::PageDown) {
    const int32 By = Key == EKeys::Up ? -1 : Key == EKeys::Down ? 1 : Key == EKeys::PageUp ? -10 : 10;
    ShopCursor = Rows.Num() ? FMath::Clamp(ShopCursor + By, 0, Rows.Num() - 1) : 0;
    return true;
  }
  const bool bMore = Key == EKeys::Right || Key == EKeys::Enter || Key == EKeys::Add || Key == EKeys::Equals;
  const bool bLess = Key == EKeys::Left || Key == EKeys::Subtract || Key == EKeys::Hyphen || Key == EKeys::BackSpace;
  if (!bMore && !bLess) return false;
  if (!Rows.IsValidIndex(ShopCursor)) return true;
  const cl::view::ShopRow& Row = *Rows[ShopCursor];
  const std::string Name(Row.key);
  if (bMore) {
    if (Row.expandable && !Row.expanded) Send(cl::view::ShopRowToggle{Name});
    else if (Row.up.exists) Send(cl::view::ShopStep{Name, true, false});
  } else {
    if (Row.down.exists) Send(cl::view::ShopStep{Name, false, false});
    else if (Row.expandable && Row.expanded) Send(cl::view::ShopRowToggle{Name});
  }
  return true;
}
