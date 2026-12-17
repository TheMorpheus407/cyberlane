// Passing build orders on, the platform's side only: the file dialogs, the clipboard, a drop. It turns a file or the
// clipboard into a text and hands it to the client (OrderImport), writes the text the client made
// (BuildOrders::outgoing) and tells the client what came of it (OrderShareResult). It reads nothing of a text.
// Design: docs/unreal/modules/ui/shop.md, section OrderShare.cpp.
// Browser reference: packages/client/src/presets/shareView.ts.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"

class FDragDropEvent;

namespace OrderShare {
/**
 * Once per frame by every widget that shows build orders (the tile, the editor's column), while Context.Frame is
 * set: when the client has written an order out since the last call (`BuildOrders::outgoing.serial` moved), the text
 * goes to a file the player chooses or to the clipboard, and the outcome goes back as OrderShareResult. A serial is
 * handled once, whoever calls first; the serial that stands when the game first asks is taken as old.
 */
void Follow(const FCyberlaneUiContext& Context);
/** The tile's `Import file`: the platform's open dialog; the chosen file's text becomes OrderImport. Cancelling does nothing. */
void ImportFile(const FCyberlaneUiContext& Context);
/** The tile's `Paste` and the paste shortcut: the clipboard's text becomes OrderImport; without text PasteRefused. */
void Paste(const FCyberlaneUiContext& Context);
/** Whether a drag carries something from outside the game (a file, a text): the target shows its dashed outline. */
bool IsShareDrag(const FDragDropEvent& Event);
/** A drop on the tile or the editor: the first dropped file, else the dropped text, becomes OrderImport; neither: NothingDropped. */
void Drop(const FDragDropEvent& Event, const FCyberlaneUiContext& Context);
}  // namespace OrderShare
