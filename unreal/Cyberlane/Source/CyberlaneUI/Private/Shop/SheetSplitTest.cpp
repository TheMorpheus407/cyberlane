// The sheet's split held by a test: the least heights of both panels, and the default.
// Design: docs/unreal/modules/ui/shop.md, section "The sheet grid" ("The split between Programs and Passives").
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "SheetSplit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneSheetSplitTest, "Cyberlane.UI.SheetSplit",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCyberlaneSheetSplitTest::RunTest(const FString&) {
  using namespace SheetSplit;
  // A measured column: 776 units shared by the two panels, the least panel 211 units.
  constexpr float Shared = 776.f, MinPanel = 211.f;
  TestEqual(TEXT("the default share stands in a column with room"), ClampShare(DefaultShare, Shared, MinPanel), DefaultShare);
  TestEqual(TEXT("the Passives panel is never lower than the least panel"), ClampShare(0.f, Shared, MinPanel) * Shared, MinPanel, 0.01f);
  TestEqual(TEXT("the Programs panel is never lower than the least panel"), (1.f - ClampShare(1.f, Shared, MinPanel)) * Shared, MinPanel, 0.01f);
  // A low column: the least panel is 0.3 of it, so that the grip still has a way to go.
  TestEqual(TEXT("in a low column the least panel is 0.3 of it"), LeastPanel(400.f, MinPanel), 120.f, 0.01f);
  TestEqual(TEXT("a share in a low column"), ClampShare(0.95f, 400.f, MinPanel), 0.7f, 0.0001f);
  // Before the first layout the column has no height: the share is left as it is.
  TestEqual(TEXT("no height, no clamp"), ClampShare(0.6f, 0.f, MinPanel), 0.6f);
  return true;
}
#endif
