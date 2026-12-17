// A line of text in a panel ("No matching Programs.") and a list's own search box ("Find a scaling stat…").
// Design: docs/unreal/modules/ui/shop.md, section RowNote.cpp.
// Browser reference: packages/client/src/shop/sheetDrawers.ts, sheetEffectRows.ts (the scaling search),
// ui/shop-drawers.css (.drawer-empty, .picker-empty, .scaling-search).
#include "Rows.h"

namespace RowNote {

class SNote final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SNote) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    constexpr float NotePx = 12.f;
    FShopRowOptions Options;
    Options.bHover = false;
    Options.Padding = FMargin(6.f, 8.f);
    Options.BottomLine = FLinearColor::Transparent;
    BeginRow(*InEnv, Options);
    ConstructRow(SAssignNew(Words, SShopLabel).Font(InEnv->Style().Text(NotePx)).ColorAndOpacity(InEnv->Style().CInk3).AutoWrapText(true));
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override { Words->Show(Row.name); }
  virtual void OnPlusKey() override {}
  virtual void OnMinusKey() override {}

  TSharedPtr<SShopLabel> Words;
};

class SSearch final : public SShopRow {
public:
  SLATE_BEGIN_ARGS(SSearch) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    FShopEnv& E = *InEnv;
    const FCyberlaneUiStyle& Style = E.Style();
    FShopRowOptions Options;
    Options.bHover = false;
    Options.Padding = FMargin(0.f, 0.f, 0.f, 2.f);
    Options.BottomLine = FLinearColor::Transparent;
    BeginRow(E, Options);
    ConstructRow(SAssignNew(Field, SShopField)
                     .Context(E.Ui)
                     .Padding(FMargin(8.f, 4.f))
                     .FontPx(12.f)
                     .Fill(Style.CPanel)
                     .Border(Style.CLineStrong)
                     .FocusedBorder(Style.CAccent)
                     .FocusedRing(FLinearColor::Transparent)
                     .OnTextChanged_Lambda([this](const FString& Text) {
                       Env().Send(cl::view::ShopRowQuery{Key(), std::string(TCHAR_TO_UTF8(*Text))});
                       // The player changed the filter: the list under the box jumps to its top.
                       Env().ListTopUnder = Key();
                     })
                     // Escape closes the shop from a field too, as it did in the browser.
                     .OnEscape_Lambda([this] { Env().SendClose(); })
                     .OnArrowDown_Lambda([this] { Env().CursorFirstUnder = Key(); }));
  }

private:
  virtual void Show(const cl::view::ShopRow& Row) override {
    Field->SetHint(Row.name);
    // What the player typed stands in the field already; the view's text only arrives from outside it.
    if (!Field->HasFocus()) Field->Show(Row.query);
  }
  virtual void OnPlusKey() override {}
  virtual void OnMinusKey() override {}

  TSharedPtr<SShopField> Field;
};
}  // namespace RowNote

TSharedRef<SShopRow> ShopRows::MakeNote(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowNote::SNote, &Env);
}

TSharedRef<SShopRow> ShopRows::MakeSearch(FShopEnv& Env, const cl::view::ShopRow&) {
  return SNew(RowNote::SSearch, &Env);
}
