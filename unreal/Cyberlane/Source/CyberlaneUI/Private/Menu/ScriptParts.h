// How the Scripts tile's files reach each other: ScriptsPanel.cpp holds the tile and its list, ScriptEditor.cpp the
// package editor inside it (the fields, the files, the code with its line numbers, the status and the actions).
// Browser reference: packages/client/src/scripts/lobbyPanel.ts and scripts/scripts.css.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneUiContext.h"
#include "Widgets/SCompoundWidget.h"

namespace CyberlaneMenu {

/** The package editor of the Scripts tile (lobbyPanel.ts buildEditor). */
class SCyberlaneScriptEditor : public SCompoundWidget {
public:
  /** Shows the frame's editor; takes the fields and the text again only when the editor's serial changed. */
  virtual void Update(const FCyberlaneUiContext& Context, const cl::view::ScriptEditor& Editor) = 0;
};

TSharedRef<SCyberlaneScriptEditor> MakeScriptEditor(FCyberlaneUiContext& Context);

}  // namespace CyberlaneMenu
