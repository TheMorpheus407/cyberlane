// The lookup for the texts that stand in the widgets themselves. The language and its texts are the client's
// (native/client/view/words.h: the same object, given to both), so a language is one folder below content/locales and
// nothing here knows which there are. A text is written in English in the call, as UTF-8 and with named places in
// braces; tools/words-check collects it from there:
//
//   Say("Camera pan speed")                              a whole text
//   SayIn("acknowledgements", "Credits")                 one that other languages word differently in this place
//   SayFormat("Join {server}", {{"server", Name}})       a pattern: whole sentences, never glued from parts
//   SayCount(N, 0, "{n} seat", "{n} seats")              a pattern with a number of things
//
// One call for each text: bOn ? Say("On") : Say("Off"), never Say(bOn ? "On" : "Off").
//
// A widget says its texts when it is built. When the player chooses another language the screens are built anew
// (Private/Common/ScreenHost.cpp), so nothing has to listen for the change. Texts of the view are in the player's
// language already and never go through here.
#pragma once

#include "CoreMinimal.h"
#include "client/view/words.h"

#include <memory>

namespace CyberlaneWords {

/** The words from now on; null for plain English. CyberlaneGame gives them before the first screen is built. */
CYBERLANEUI_API void Use(std::shared_ptr<const cl::view::Words> Words);
/** Changes when the language does. */
CYBERLANEUI_API uint32 Revision();

CYBERLANEUI_API FText Say(const char* English);
CYBERLANEUI_API FText SayIn(const char* Context, const char* English);
CYBERLANEUI_API FText SayFormat(const char* Pattern, const cl::view::WordArgs& Args);
CYBERLANEUI_API FText SayCount(double N, int32 Decimals, const char* One, const char* Other, const cl::view::WordArgs& Args = {});

/**
 * A text in capitals, as the language shown writes them: the one way of the interface to do it. The engine's rule knows
 * the letters of every script (Türme, TÜRME) but goes by the computer's language, which need not be the game's; what a
 * language wants otherwise stands in its language.json ("capitals").
 */
CYBERLANEUI_API FString Upper(const FString& Text);
CYBERLANEUI_API FText Upper(const FText& Text);

}  // namespace CyberlaneWords
