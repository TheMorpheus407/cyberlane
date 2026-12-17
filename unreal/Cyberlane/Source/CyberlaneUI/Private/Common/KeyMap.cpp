// Keyboard position labels and binding codes from ui/tokens.md, section KeyMap.
// C/keybindings.ts:155-185 defines the labels and C/keybindings.ts:77-80 the refused keys.
#include "KeyMap.h"

#include "Containers/StringConv.h"
#include "Input/Events.h"

namespace CyberlaneKeyMap {
/** The second table of the sheet; null for a key without a code. */
const TCHAR* FindCode(const FKey& Key) {
  static const TMap<FKey, const TCHAR*> Codes = {
      {EKeys::A, TEXT("KeyA")},
      {EKeys::B, TEXT("KeyB")},
      {EKeys::C, TEXT("KeyC")},
      {EKeys::D, TEXT("KeyD")},
      {EKeys::E, TEXT("KeyE")},
      {EKeys::F, TEXT("KeyF")},
      {EKeys::G, TEXT("KeyG")},
      {EKeys::H, TEXT("KeyH")},
      {EKeys::I, TEXT("KeyI")},
      {EKeys::J, TEXT("KeyJ")},
      {EKeys::K, TEXT("KeyK")},
      {EKeys::L, TEXT("KeyL")},
      {EKeys::M, TEXT("KeyM")},
      {EKeys::N, TEXT("KeyN")},
      {EKeys::O, TEXT("KeyO")},
      {EKeys::P, TEXT("KeyP")},
      {EKeys::Q, TEXT("KeyQ")},
      {EKeys::R, TEXT("KeyR")},
      {EKeys::S, TEXT("KeyS")},
      {EKeys::T, TEXT("KeyT")},
      {EKeys::U, TEXT("KeyU")},
      {EKeys::V, TEXT("KeyV")},
      {EKeys::W, TEXT("KeyW")},
      {EKeys::X, TEXT("KeyX")},
      {EKeys::Y, TEXT("KeyY")},
      {EKeys::Z, TEXT("KeyZ")},
      {EKeys::Zero, TEXT("Digit0")},
      {EKeys::One, TEXT("Digit1")},
      {EKeys::Two, TEXT("Digit2")},
      {EKeys::Three, TEXT("Digit3")},
      {EKeys::Four, TEXT("Digit4")},
      {EKeys::Five, TEXT("Digit5")},
      {EKeys::Six, TEXT("Digit6")},
      {EKeys::Seven, TEXT("Digit7")},
      {EKeys::Eight, TEXT("Digit8")},
      {EKeys::Nine, TEXT("Digit9")},
      {EKeys::NumPadZero, TEXT("Numpad0")},
      {EKeys::NumPadOne, TEXT("Numpad1")},
      {EKeys::NumPadTwo, TEXT("Numpad2")},
      {EKeys::NumPadThree, TEXT("Numpad3")},
      {EKeys::NumPadFour, TEXT("Numpad4")},
      {EKeys::NumPadFive, TEXT("Numpad5")},
      {EKeys::NumPadSix, TEXT("Numpad6")},
      {EKeys::NumPadSeven, TEXT("Numpad7")},
      {EKeys::NumPadEight, TEXT("Numpad8")},
      {EKeys::NumPadNine, TEXT("Numpad9")},
      {EKeys::F1, TEXT("F1")},
      {EKeys::F2, TEXT("F2")},
      {EKeys::F3, TEXT("F3")},
      {EKeys::F4, TEXT("F4")},
      {EKeys::F5, TEXT("F5")},
      {EKeys::F6, TEXT("F6")},
      {EKeys::F7, TEXT("F7")},
      {EKeys::F8, TEXT("F8")},
      {EKeys::F9, TEXT("F9")},
      {EKeys::F10, TEXT("F10")},
      {EKeys::F11, TEXT("F11")},
      {EKeys::F12, TEXT("F12")},
      {EKeys::SpaceBar, TEXT("Space")},
      {EKeys::Tab, TEXT("Tab")},
      {EKeys::Escape, TEXT("Escape")},
      {EKeys::Enter, TEXT("Enter")},
      {EKeys::BackSpace, TEXT("Backspace")},
      {EKeys::Up, TEXT("ArrowUp")},
      {EKeys::Down, TEXT("ArrowDown")},
      {EKeys::Left, TEXT("ArrowLeft")},
      {EKeys::Right, TEXT("ArrowRight")},
      {EKeys::Comma, TEXT("Comma")},
      {EKeys::Period, TEXT("Period")},
      {EKeys::Slash, TEXT("Slash")},
      {EKeys::Semicolon, TEXT("Semicolon")},
      {EKeys::Apostrophe, TEXT("Quote")},
      {EKeys::LeftBracket, TEXT("BracketLeft")},
      {EKeys::RightBracket, TEXT("BracketRight")},
      {EKeys::Backslash, TEXT("Backslash")},
      {EKeys::Hyphen, TEXT("Minus")},
      {EKeys::Equals, TEXT("Equal")},
      {EKeys::Tilde, TEXT("Backquote")},
      {EKeys::Home, TEXT("Home")},
      {EKeys::End, TEXT("End")},
      {EKeys::PageUp, TEXT("PageUp")},
      {EKeys::PageDown, TEXT("PageDown")},
      {EKeys::Insert, TEXT("Insert")},
      {EKeys::Delete, TEXT("Delete")},
  };
  const TCHAR* const* Found = Codes.Find(Key);
  return Found ? *Found : nullptr;
}

FText Label(cl::view::Text Code, bool bShift) {
  if (Code.empty()) return FText::GetEmpty();

  if (Code == "Escape") {
    Code = "Esc";
  } else {
    for (cl::view::Text Prefix : {"Key", "Digit", "Arrow"}) {
      if (Code.starts_with(Prefix)) {
        Code.remove_prefix(Prefix.size());
        break;
      }
    }
  }

  FString Display = bShift ? TEXT("Shift+") : TEXT("");
  const FUTF8ToTCHAR Converted(Code.data(), static_cast<int32>(Code.size()));
  Display.AppendChars(Converted.Get(), Converted.Length());
  return FText::AsCultureInvariant(MoveTemp(Display));
}

FString CodeOf(const FKey& Key) {
  const TCHAR* Code = FindCode(Key);
  return Code ? FString(Code) : FString();
}

bool IsRefused(const FKey& Key) {
  // CapsLock and both sides of Shift, Control, Alt and Command have no binding code.
  // Held modifiers on another key are checked by the key list using the Slate event.
  return Key == EKeys::F11 || !FindCode(Key);
}
}  // namespace CyberlaneKeyMap
