#pragma once
#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "client/view/screens.h"

/**
 * The key table of this frame, read from the client's settings (Frame::settings, kind Key: action id, key by its
 * physical position, Shift). The client owns the bindings (keybindings.ts) and a rebind is the intent KeyBind.
 * Also the handful of settings the engine side acts on.
 * Stand-in until the client's settings list is complete: an action the view names no
 * key for takes the browser's default key, and a toggle the view does not list is kept here (`SetLocal`). What
 * the view does list always wins.
 */
class CYBERLANEGAME_API FCyberlaneBindings {
public:
  /** Takes the settings of a frame; rebuilds only when they changed. */
  void Read(const cl::view::Settings& Settings);

  /**
   * The action a key press means, or NAME_None. Actions held down (camera, panning, scoreboard) match with or
   * without Shift; every other action matches its own Shift state exactly (the second layer of the Programs).
   */
  FName ActionFor(const FKey& Key, bool bShiftHeld) const;
  /** The key of an action; nullptr when the settings name none. */
  const FKey* KeyOf(FName Action, bool* bOutShift = nullptr) const;
  int32 Num() const { return Keys.Num(); }

  bool Toggle(FName Id, bool bDefault) const;
  /** Keeps a toggle the view does not list (the camera's lock while the client does not reflect SettingSet). */
  void SetLocal(FName Id, bool bOn) { Local.Add(Id, bOn); }
  /** Whether the view lists this toggle. */
  bool Lists(FName Id) const { return Toggles.Contains(Id); }
  float Value(FName Id, float Default) const;

  /** A browser key code ("KeyQ", "Digit1", "ArrowUp", "Space") as the engine's key; an invalid key when unknown. */
  static FKey KeyOfCode(cl::view::Text Code);
  /** 0-based Program slot of an action id ("program7" is 6), or -1. */
  static int32 ProgramSlot(FName Action);
  static bool IsHeldAction(FName Action);
  /** An action of the match's script package ("script:<action id>"): its key goes to the script (ScriptKey). */
  static bool IsScriptAction(FName Action);

private:
  struct FBound { FName Action; FKey Key; bool bShift = false; };
  TArray<FBound> Keys;
  TMap<FName, bool> Toggles;
  TMap<FName, bool> Local;
  TMap<FName, float> Values;
  uint32 Stamp = 0;
};
