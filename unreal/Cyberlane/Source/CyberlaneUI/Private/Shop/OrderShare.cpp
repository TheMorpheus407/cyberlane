// The platform side of passing build orders on (OrderShare.h): save and open dialogs, the clipboard, a drop.
// Design: docs/unreal/modules/ui/shop.md, section OrderShare.cpp.
// Browser reference: packages/client/src/presets/shareView.ts (downloadText, pickFile, acceptDrop, copyText, pasteText).
#include "OrderShare.h"

#include "Common/UiText.h"
#include "CyberlaneUILog.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "Input/DragAndDrop.h"
#include "Input/Events.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// The platform's file dialogs are the engine's DesktopPlatform module. CyberlaneUI names it as an include-path and
// dynamically loaded module (no link dependency): where the module is not part of a build, the dialogs are absent
// and the fallbacks below hold.
#if __has_include("DesktopPlatformModule.h")
#include "DesktopPlatformModule.h"
#include "IDesktopPlatform.h"
#define CYBERLANE_ORDER_DIALOGS 1
#else
#define CYBERLANE_ORDER_DIALOGS 0
#endif

namespace OrderShare {
namespace {
using EOutcome = cl::view::OrderShareResult::Outcome;

// A file larger than this in bytes is not read at all (96 x 1024, the client's limit for a text).
constexpr int64 MaxFileBytes = 96 * 1024;
const TCHAR* const FileTypes = TEXT("Build order (*.build-order.json)|*.build-order.json|JSON (*.json)|*.json");

// The last serial of BuildOrders::outgoing that was written out. The clipboard and the file system belong to the
// process, not to a world or a widget, so this is the one place the state can live: tile and editor both call
// Follow, and a new widget must not write an old order out again.
struct FSeen {
  bool bAny = false;
  uint32 Serial = 0;
};

FSeen& Seen() {
  static FSeen State;
  return State;
}

std::string Utf8(const FString& Text) {
  return std::string(TCHAR_TO_UTF8(*Text));
}

void Tell(const FCyberlaneUiContext& Context, EOutcome Outcome, const FString& Name = FString()) {
  Context.Send(cl::view::OrderShareResult{Outcome, Utf8(Name)});
}

const void* ParentWindow() {
  return FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr);
}

// Where a dialog opens and where a file goes without one: the player's own folder.
FString HomeFolder() {
  return FPaths::ConvertRelativePathToFull(FPlatformProcess::UserDir());
}

// The file's text as an import, or TooLarge for a file that is not read at all.
void ImportPath(const FCyberlaneUiContext& Context, const FString& Path) {
  if (IFileManager::Get().FileSize(*Path) > MaxFileBytes) {
    Tell(Context, EOutcome::TooLarge);
    return;
  }
  FString Text;
  if (!FFileHelper::LoadFileToString(Text, *Path)) {
    UE_LOG(LogCyberlaneUI, Warning, TEXT("CYBERLANE build order: %s could not be read"), *Path);
    Tell(Context, EOutcome::NothingDropped);
    return;
  }
  Context.Send(cl::view::OrderImport{Utf8(Text)});
}

void WriteFile(const FCyberlaneUiContext& Context, const FString& FileName, const FString& Text) {
  FString Path;
#if CYBERLANE_ORDER_DIALOGS
  if (IDesktopPlatform* Platform = FDesktopPlatformModule::TryGet()) {
    // The platform's own modal dialog: the one thing here that holds the game thread, for as long as the player chooses.
    TArray<FString> Chosen;
    if (!Platform->SaveFileDialog(ParentWindow(), TEXT("Export build order"), HomeFolder(), FileName, FileTypes, 0, Chosen) || Chosen.IsEmpty()) {
      Tell(Context, EOutcome::Cancelled);
      return;
    }
    Path = Chosen[0];
  }
#endif
  // Without the dialogs the file goes where the player finds it: his own folder, under the client's file name.
  if (Path.IsEmpty()) Path = FPaths::Combine(HomeFolder(), FPaths::GetCleanFilename(FileName));
  if (!FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) {
    UE_LOG(LogCyberlaneUI, Warning, TEXT("CYBERLANE build order: %s could not be written"), *Path);
    Tell(Context, EOutcome::Cancelled);
    return;
  }
  Tell(Context, EOutcome::Exported, FPaths::GetCleanFilename(Path));
}

void WriteClipboard(const FCyberlaneUiContext& Context, const FString& Text) {
  // The platform says nothing about a failed copy: what stands in the clipboard afterwards does.
  FPlatformApplicationMisc::ClipboardCopy(*Text);
  FString Back;
  FPlatformApplicationMisc::ClipboardPaste(Back);
  Tell(Context, Back == Text ? EOutcome::Copied : EOutcome::ClipboardRefused);
}
}  // namespace

void Follow(const FCyberlaneUiContext& Context) {
  if (!Context.Frame) return;
  const cl::view::OrderOutgoing& Outgoing = Context.Frame->orders.outgoing;
  FSeen& State = Seen();
  // The first serial the game shows, and one that fell back (a new client counts from 0 again), is old.
  const bool bOld = !State.bAny || Outgoing.serial < State.Serial;
  if (Outgoing.serial == State.Serial && State.bAny) return;
  State.bAny = true;
  State.Serial = Outgoing.serial;
  if (bOld) return;
  // The texts are copied before anything is sent or shown: a dialog lets frames pass.
  const FString Text = CyberlaneUiText::String(Outgoing.text);
  if (Outgoing.toFile) {
    WriteFile(Context, CyberlaneUiText::String(Outgoing.fileName), Text);
  } else {
    WriteClipboard(Context, Text);
  }
}

void ImportFile(const FCyberlaneUiContext& Context) {
#if CYBERLANE_ORDER_DIALOGS
  if (IDesktopPlatform* Platform = FDesktopPlatformModule::TryGet()) {
    // The platform's own modal dialog; one file. Cancelling does nothing.
    TArray<FString> Chosen;
    if (Platform->OpenFileDialog(ParentWindow(), TEXT("Import build order"), HomeFolder(), FString(), FileTypes, 0, Chosen) && !Chosen.IsEmpty()) {
      ImportPath(Context, Chosen[0]);
    }
    return;
  }
#endif
  UE_LOG(LogCyberlaneUI, Warning, TEXT("CYBERLANE build order: this build has no file dialog; drop the file or paste its text"));
  Tell(Context, EOutcome::Cancelled);
}

void Paste(const FCyberlaneUiContext& Context) {
  FString Text;
  FPlatformApplicationMisc::ClipboardPaste(Text);
  if (Text.IsEmpty()) {
    Tell(Context, EOutcome::PasteRefused);
    return;
  }
  Context.Send(cl::view::OrderImport{Utf8(Text)});
}

bool IsShareDrag(const FDragDropEvent& Event) {
  return Event.GetOperationAs<FExternalDragOperation>().IsValid();
}

void Drop(const FDragDropEvent& Event, const FCyberlaneUiContext& Context) {
  const TSharedPtr<FExternalDragOperation> Dragged = Event.GetOperationAs<FExternalDragOperation>();
  // The first dropped file; without a file, dropped plain text; without either, a word to the player.
  if (Dragged && Dragged->HasFiles() && !Dragged->GetFiles().IsEmpty()) {
    ImportPath(Context, Dragged->GetFiles()[0]);
  } else if (Dragged && Dragged->HasText() && !Dragged->GetText().IsEmpty()) {
    Context.Send(cl::view::OrderImport{Utf8(Dragged->GetText())});
  } else {
    Tell(Context, EOutcome::NothingDropped);
  }
}

}  // namespace OrderShare
