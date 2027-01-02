// The view's texts in the interface: UTF-8 views of a frame become engine texts, once per change.
// Design: docs/unreal/modules/UI.md, section 1 ("Whose a text is": the view words everything of the game).
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneWords.h"
#include "client/view/types.h"

#include <string>

namespace CyberlaneUiText {
/** The view's text as an engine string (a copy: a view into the frame does not outlive ApplyFrame). */
inline FString String(cl::view::Text Utf8) {
  return FString(FUTF8ToTCHAR(Utf8.data(), static_cast<int32>(Utf8.size())));
}
/** The view's text as an engine text. */
inline FText Text(cl::view::Text Utf8) {
  return FText::FromString(String(Utf8));
}
/**
 * A CSS `line-height` as the engine's line height percentage. The page's running text has 1.4 (components.css:8);
 * a face's own line height is 1.21 em for Inter and 1.32 em for JetBrains Mono. Buttons, tabs and key caps set
 * `line-height: 1` and stand centred in a fixed height, so they need none.
 */
inline float LineHeight(float Css = 1.4f, bool bMono = false) {
  return Css / (bMono ? 1.32f : 1.21f);
}
/** The upper case of a text (`text-transform: uppercase`), as the language shown writes it. */
inline FText Upper(const FText& In) {
  return CyberlaneWords::Upper(In);
}
inline FString Upper(const FString& In) {
  return CyberlaneWords::Upper(In);
}

/**
 * A text of the view that a widget shows and keeps across frames. `Set` compares the bytes and answers true only when
 * they changed, so that a screen's update converts and lays out a text when it is new and does nothing otherwise:
 *   if (Name.Set(Model.name)) { NameBlock->SetText(Name.Get()); }
 */
class FKept {
public:
  bool Set(cl::view::Text Utf8) {
    if (bSet && Bytes == Utf8) {
      return false;
    }
    Bytes.assign(Utf8);
    Shown = Text(Utf8);
    bSet = true;
    return true;
  }
  const FText& Get() const { return Shown; }

private:
  std::string Bytes;
  FText Shown;
  bool bSet = false;
};
}  // namespace CyberlaneUiText
