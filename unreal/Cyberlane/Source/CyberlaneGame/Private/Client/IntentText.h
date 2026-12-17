#pragma once
#include "CoreMinimal.h"
#include "client/view/intents.h"

/** An intent in words and what the client sends for it: "MoveTo 120.1/124.5 -> cmd move{x,y}". */
FString CyberlaneIntentText(const cl::view::Intent& Value);
/** Sent many times a second (the pointer, the loading progress): logged only when it changed in a way that matters. */
bool CyberlaneIntentIsQuiet(const cl::view::Intent& Value);
