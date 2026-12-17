// The script side of one match in the native client: the locked package's runtime, the hand's standing order next
// to it, the keys of its actions and what it draws. What packages/client/src/scripts/session.ts is; the match calls
// in at the places game.ts called it (MatchScriptSide in client/match/match.h), the session at the keys, the chip's
// pause and switches, and once per frame for the HUD's chip, panel and overlay.
#pragma once

#include <string>

#include "base/base.h"
#include "client/match/match.h"
#include "client/scripts/handOrder.h"
#include "client/scripts/library.h"
#include "client/scripts/overlayModel.h"
#include "client/scripts/runtime.h"
#include "client/scripts/scriptKeys.h"
#include "protocol/messages.h"

namespace cl::client {

/** What the match offers the script side (session.ts GameHooks). */
struct ScriptGameHooks {
  /** Sends a command of the script the way a hand's command goes. Returns its number, or null. */
  base::Fn<base::Null<double>(sim::Command command)> submit;
  /** Gives the hand's own earlier order again (after a script's shot). */
  base::Fn<void(sim::Command command)> resume;
  base::Fn<void(std::string text)> toast;
  base::Fn<void(std::string text)> halted;
};

class MatchScripts : public MatchScriptSide {
 public:
  const protocol::AutomationLevelName roomLevel;
  /** The locked package (name, level, hash), or null: no script in this match. */
  const base::Null<base::Ref<LockedSelection>> selection;
  /** Why the chosen package is not in this match (it could not be locked). */
  const base::Null<std::string> problem;
  /** The running script, or null without a package. */
  base::Null<base::Ref<ScriptRuntime>> runtime = base::none;
  /** The keys of the locked package's actions: they belong to the script for the whole match, running or not. */
  const base::Null<base::Ref<ScriptKeys>> keys;
  /** What the script drew, for this player's eyes only; empty whenever the script does not run. */
  ScriptOverlay overlay;

  MatchScripts(base::Ref<protocol::MatchStart> match, protocol::AutomationLevelName roomLevel, base::Null<base::Ref<LockedSelection>> selection,
               base::Null<std::string> problem, base::Null<base::Ref<ScriptKeys>> keys, base::Ref<ScriptGameHooks> hooks, std::string pauseKey);

  // ---- The match (MatchScriptSide).
  void afterView(base::Ref<sim::PlayerView> view) override;
  void window(base::Ref<sim::PlayerView> view) override;
  void manual(sim::Command command) override;
  void escaped() override;
  void onAck(double n, double w) override;
  void onRefused(double n) override;

  // ---- The player.
  /** A key of the package's actions went down or up (the drawing side names the action; ScriptKeys maps keys to actions). */
  void key(std::string action, bool down);
  /** The pause key or the chip's button. */
  void togglePause();
  void setSwitch(script::SwitchDomain domain, bool on);

  /**
   * The HUD's part of the frame: `overlay` (running, paused, the chip's words, the ground's shapes and the texts at
   * `tick`) and `panel` (the chip's panel), in the seam's shape (view/hud.h ScriptOverlay and ScriptPanel). `body`
   * finds a unit where the frame draws it.
   */
  base::Json hud(double tick, base::Fn<base::Null<base::Ref<OverlayBody>>(double handle)> body);

  /** The match is over or was left: the script ends. */
  void dispose();

 private:
  const base::Ref<protocol::MatchStart> match;
  const base::Ref<ScriptGameHooks> hooks;
  const std::string pauseKey;
  bool haltReported = false;
  base::Null<base::Ref<HandOrder>> handOrder = base::none;
  base::Null<base::Ref<sim::PlayerView>> latest = base::none;
  bool disposed = false;
  /** The match has a winner. */
  bool over = false;
};

/** The automation level of a match that starts (session.ts: the start's own level, else the mode's). */
protocol::AutomationLevelName matchLevel(base::Ref<protocol::MatchStart> match);

}  // namespace cl::client
