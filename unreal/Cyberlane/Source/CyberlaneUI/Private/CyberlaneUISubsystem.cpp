// The world's interface: one screen host, made at the first use. Design: docs/unreal/modules/ui/tokens.md, section
// ScreenHost, "The subsystem". Browser reference: game/game.ts:578-589 (the layers), 1978-1985 (Escape).
#include "CyberlaneUISubsystem.h"

#include "Common/ScreenHost.h"

namespace CyberlaneUISubsystem {
/** The host, made at the first call: Bind and the menu's calls may come before the first frame. */
FCyberlaneScreenHost& HostOf(TSharedPtr<FCyberlaneScreenHost>& Host) {
  if (!Host) {
    Host = MakeShared<FCyberlaneScreenHost>();
  }
  return *Host;
}
}  // namespace CyberlaneUISubsystem

void UCyberlaneUISubsystem::ApplyFrame(const cl::view::Frame& Frame) {
  FCyberlaneScreenHost& ScreenHost = CyberlaneUISubsystem::HostOf(Host);
  // Start returns at once while its root stands in this world's viewport, and builds the screens anew when the
  // viewport is another one (or the first frame came before the world had one).
  ScreenHost.Start(*GetWorld());
  ScreenHost.Apply(Frame);
}

void UCyberlaneUISubsystem::Bind(FCyberlaneUiHooks Hooks) {
  Context().Hooks = MoveTemp(Hooks);
}

FCyberlaneUiContext& UCyberlaneUISubsystem::Context() {
  return CyberlaneUISubsystem::HostOf(Host).Context();
}

bool UCyberlaneUISubsystem::IsMenuOpen() const {
  return Host && Host->Context().Open.bMenu;
}

void UCyberlaneUISubsystem::SetMenuOpen(bool bOpen) {
  FCyberlaneUiOpen& Open = Context().Open;
  Open.bMenu = bOpen;
  if (bOpen) {
    // Menu and help are never both open: the one that opens closes the other.
    Open.bHelp = false;
  }
}

bool UCyberlaneUISubsystem::CloseOnEscape() {
  return Host && Host->CloseOnEscape();
}

void UCyberlaneUISubsystem::Deinitialize() {
  if (Host) {
    Host->Stop();
    Host.Reset();
  }
  Super::Deinitialize();
}
