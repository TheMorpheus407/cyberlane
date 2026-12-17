// Key labels and binding codes for the key list, from docs/unreal/modules/ui/tokens.md, section KeyMap.
// See C/keybindings.ts:155-185 for labels and C/keybindings.ts:77-80 for refused keys.
#pragma once

#include "CoreMinimal.h"
#include "Containers/UnrealString.h"
#include "Internationalization/Text.h"
#include "client/view/types.h"

/** The pressed key supplied by Slate. */
struct FKey;

/** Keyboard position codes and their labels for the interface. */
namespace CyberlaneKeyMap {
/** The label of a setting's key code, prefixed with "Shift+" when bShift is true. An empty code gives empty text. */
FText Label(cl::view::Text Code, bool bShift = false);

/** The position code of a pressed key for KeyBind, or an empty string for a key without a code. */
FString CodeOf(const FKey& Key);

/** True when the key list refuses the pressed key: a key without a code, a modifier alone, CapsLock or F11. */
bool IsRefused(const FKey& Key);
}  // namespace CyberlaneKeyMap
