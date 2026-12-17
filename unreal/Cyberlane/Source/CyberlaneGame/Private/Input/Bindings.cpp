#include "Bindings.h"
#include <string>

namespace {
FString Wide(cl::view::Text Value) { return FString(UTF8_TO_TCHAR(std::string(Value).c_str())); }
}

FKey FCyberlaneBindings::KeyOfCode(cl::view::Text CodeText) {
  const FString Code = Wide(CodeText);
  if (Code.StartsWith(TEXT("Key")) && Code.Len() == 4) return FKey(FName(*Code.Mid(3)));
  if (Code.StartsWith(TEXT("Digit")) && Code.Len() == 6) {
    static const TCHAR* Names[] = {TEXT("Zero"), TEXT("One"), TEXT("Two"), TEXT("Three"), TEXT("Four"), TEXT("Five"), TEXT("Six"), TEXT("Seven"), TEXT("Eight"), TEXT("Nine")};
    const int32 Digit = Code[5] - TEXT('0');
    return Digit >= 0 && Digit <= 9 ? FKey(Names[Digit]) : FKey();
  }
  if (Code.StartsWith(TEXT("F")) && Code.Len() <= 3 && Code.Mid(1).IsNumeric()) return FKey(FName(*Code));
  if (Code.StartsWith(TEXT("Numpad")) && Code.Len() == 7) {
    static const TCHAR* Names[] = {TEXT("NumPadZero"), TEXT("NumPadOne"), TEXT("NumPadTwo"), TEXT("NumPadThree"), TEXT("NumPadFour"), TEXT("NumPadFive"), TEXT("NumPadSix"), TEXT("NumPadSeven"), TEXT("NumPadEight"), TEXT("NumPadNine")};
    const int32 Digit = Code[6] - TEXT('0');
    return Digit >= 0 && Digit <= 9 ? FKey(Names[Digit]) : FKey();
  }
  static const TMap<FString, FKey> Named = {
    {TEXT("Space"), EKeys::SpaceBar}, {TEXT("Tab"), EKeys::Tab}, {TEXT("Escape"), EKeys::Escape}, {TEXT("Enter"), EKeys::Enter},
    {TEXT("Backspace"), EKeys::BackSpace}, {TEXT("ArrowUp"), EKeys::Up}, {TEXT("ArrowDown"), EKeys::Down}, {TEXT("ArrowLeft"), EKeys::Left},
    {TEXT("ArrowRight"), EKeys::Right}, {TEXT("Comma"), EKeys::Comma}, {TEXT("Period"), EKeys::Period}, {TEXT("Slash"), EKeys::Slash},
    {TEXT("Semicolon"), EKeys::Semicolon}, {TEXT("Quote"), EKeys::Apostrophe}, {TEXT("BracketLeft"), EKeys::LeftBracket},
    {TEXT("BracketRight"), EKeys::RightBracket}, {TEXT("Backslash"), EKeys::Backslash}, {TEXT("Minus"), EKeys::Hyphen}, {TEXT("Equal"), EKeys::Equals},
    {TEXT("Backquote"), EKeys::Tilde}, {TEXT("Home"), EKeys::Home}, {TEXT("End"), EKeys::End}, {TEXT("PageUp"), EKeys::PageUp},
    {TEXT("PageDown"), EKeys::PageDown}, {TEXT("Insert"), EKeys::Insert}, {TEXT("Delete"), EKeys::Delete},
  };
  const FKey* Found = Named.Find(Code);
  return Found ? *Found : FKey();
}

int32 FCyberlaneBindings::ProgramSlot(FName Action) {
  const FString Text = Action.ToString();
  return Text.StartsWith(TEXT("program")) && Text.Mid(7).IsNumeric() ? FCString::Atoi(*Text.Mid(7)) - 1 : -1;
}

bool FCyberlaneBindings::IsHeldAction(FName Action) {
  static const TSet<FName> Held = {TEXT("cameraCenter"), TEXT("scoreboard"), TEXT("panUp"), TEXT("panDown"), TEXT("panLeft"), TEXT("panRight")};
  return Held.Contains(Action);
}

bool FCyberlaneBindings::IsScriptAction(FName Action) {
  return Action.ToString().StartsWith(TEXT("script:"), ESearchCase::CaseSensitive);
}

void FCyberlaneBindings::Read(const cl::view::Settings& Settings) {
  uint32 Hash = Settings.settings.size();
  for (const cl::view::Setting& S : Settings.settings) {
    Hash = HashCombine(Hash, GetTypeHash(Wide(S.id)));
    Hash = HashCombine(Hash, GetTypeHash(Wide(S.key)));
    Hash = HashCombine(Hash, GetTypeHash(S.shift));
    Hash = HashCombine(Hash, GetTypeHash(S.on));
    Hash = HashCombine(Hash, GetTypeHash(S.value));
  }
  if (Hash == Stamp && (Keys.Num() || Toggles.Num())) return;
  Stamp = Hash;
  Keys.Reset();
  Toggles.Reset();
  Values.Reset();
  for (const cl::view::Setting& S : Settings.settings) {
    const FName Id(*Wide(S.id));
    switch (S.kind) {
      case cl::view::SettingKind::Key: {
        const FKey Key = KeyOfCode(S.key);
        if (Key.IsValid()) Keys.Add(FBound{Id, Key, S.shift});
        break;
      }
      case cl::view::SettingKind::Toggle: Toggles.Add(Id, S.on); break;
      case cl::view::SettingKind::Slider: Values.Add(Id, S.value); break;
      default: break;
    }
  }
  // The browser's default keys for every action the view names no key for (keybindings.ts DEFAULTS).
  struct FDefault { const TCHAR* Action; const char* Code; bool bShift; };
  static const FDefault Defaults[] = {
    {TEXT("attackMove"), "KeyA", false}, {TEXT("stop"), "KeyS", false}, {TEXT("shop"), "KeyP", false}, {TEXT("uplink"), "KeyB", false},
    {TEXT("pauseScripts"), "KeyX", false}, {TEXT("scoreboard"), "Tab", false}, {TEXT("cameraCenter"), "Space", false},
    {TEXT("cameraLock"), "KeyY", false}, {TEXT("panUp"), "ArrowUp", false}, {TEXT("panDown"), "ArrowDown", false},
    {TEXT("panLeft"), "ArrowLeft", false}, {TEXT("panRight"), "ArrowRight", false}, {TEXT("menu"), "Escape", false},
  };
  const auto Bound = [this](FName Action) { return Keys.ContainsByPredicate([Action](const FBound& B) { return B.Action == Action; }); };
  for (const FDefault& D : Defaults)
    if (!Bound(FName(D.Action))) Keys.Add(FBound{FName(D.Action), KeyOfCode(D.Code), D.bShift});
  static const char* Row1[] = {"KeyQ", "KeyW", "KeyE", "KeyR", "KeyD", "KeyF"};
  static const char* Row2[] = {"Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6"};
  for (int32 Layer = 0; Layer < 2; ++Layer) {
    for (int32 I = 0; I < 12; ++I) {
      const FName Action(*FString::Printf(TEXT("program%d"), Layer * 12 + I + 1));
      if (!Bound(Action)) Keys.Add(FBound{Action, KeyOfCode(I < 6 ? Row1[I] : Row2[I - 6]), Layer == 1});
    }
  }
}

FName FCyberlaneBindings::ActionFor(const FKey& Key, bool bShiftHeld) const {
  // The keys of the match's script package ("script:<action>", scripts/scriptKeys.ts) come before the game's own: a
  // key that both name belongs to the script in a match with it. Escape always stays the game's.
  if (Key != EKeys::Escape)
    for (const FBound& B : Keys)
      if (B.Key == Key && B.bShift == bShiftHeld && IsScriptAction(B.Action)) return B.Action;
  for (const FBound& B : Keys)
    if (B.Key == Key && (IsHeldAction(B.Action) || B.bShift == bShiftHeld)) return B.Action;
  return NAME_None;
}

const FKey* FCyberlaneBindings::KeyOf(FName Action, bool* bOutShift) const {
  for (const FBound& B : Keys) {
    if (B.Action == Action) {
      if (bOutShift) *bOutShift = B.bShift;
      return &B.Key;
    }
  }
  return nullptr;
}

bool FCyberlaneBindings::Toggle(FName Id, bool bDefault) const {
  if (const bool* Found = Toggles.Find(Id)) return *Found;
  const bool* Kept = Local.Find(Id);
  return Kept ? *Kept : bDefault;
}

float FCyberlaneBindings::Value(FName Id, float Default) const {
  const float* Found = Values.Find(Id);
  return Found ? *Found : Default;
}
