// The Program editor's list view: the build's Programs, each with Edit, Duplicate and its remove button.
// Design: docs/unreal/modules/ui/shop.md, section EditorList.cpp.
// Browser reference: packages/client/src/shop/advancedEditor.ts (list), ui/shop.css (.editor-toolbar, .editor-program).
#include "Common/SButton.h"
#include "Common/SScroll.h"
#include "Editor.h"
#include "ShopViews.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace EditorList {
namespace {
// One Program of the build.
class SProgram final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SProgram) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv, const cl::view::EditorProgram& First) {
    Env = InEnv;
    Id.assign(First.id);
    const FCyberlaneUiStyle& Style = Env->Style();
    const FCyberlaneUiContext* Ui = Env->Ui;
    constexpr float IconSide = 32.f, Gap = 8.f, NamePx = 14.f, ErrorPx = 11.f;
    FShopBoxLook RowLook;
    RowLook.TopLine = Style.CLine;
    FShopBoxLook ErrorLook;
    ErrorLook.Fill = Style.CBadWash;
    ErrorLook.LeftLine = Style.CBad;
    ErrorLook.LeftLineWidth = 2.f;
    ErrorLook.Round(2.f);
    const auto Send = [this](auto Intent) {
      Intent.id = Id;
      Env->Send(Intent);
    };
    ChildSlot[SNew(SShopBox).Look(RowLook).Padding(FMargin(Gap))[
        SNew(SVerticalBox) +
        SVerticalBox::Slot().AutoHeight()[
            SNew(SHorizontalBox) +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap, 0.f)[
                SAssignNew(Icon, SShopIcon).Context(Ui).Size(IconSide).Frame(EShopIconFrame::Plain)] +
            SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, Gap, 0.f)[
                SAssignNew(Name, SShopLabel).Font(Style.Text(NamePx, 700)).ColorAndOpacity(Style.CInk).OverflowPolicy(ETextOverflowPolicy::Ellipsis)] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap, 0.f)[
                SNew(SCyberlaneButton).Context(Ui).Text(FText::FromString(TEXT("Edit"))).OnClicked_Lambda([Send] { Send(cl::view::EditorEdit{}); })] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Gap, 0.f)[
                SNew(SCyberlaneButton).Context(Ui).Text(FText::FromString(TEXT("Duplicate"))).OnClicked_Lambda([Send] { Send(cl::view::EditorDuplicate{}); })] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
                SAssignNew(Remove, SCyberlaneButton).Context(Ui).OnClicked_Lambda([Send] { Send(cl::view::EditorRemove{}); })]] +
        SVerticalBox::Slot().AutoHeight().Padding(6.f, 2.f, 6.f, 4.f)[
            SAssignNew(ErrorBox, SShopBox).Look(ErrorLook).Padding(FMargin(8.f, 3.f)).Visibility(EVisibility::Collapsed)[
                SAssignNew(Error, SShopLabel).Font(Style.Text(ErrorPx, 650)).ColorAndOpacity(Style.CBad).AutoWrapText(true)]]]];
  }

  void Update(const cl::view::EditorProgram& Program) {
    Icon->Show(Program.icon, Program.iconTint);
    Name->Show(Program.name);
    // `Remove`, `Remove · 120 CR` or the lock's words: the view's.
    if (RemoveLabel.Set(Program.remove)) Remove->SetText(RemoveLabel.Get());
    Remove->SetEnabled(Program.removable);
    Error->Show(Program.error);
    ErrorBox->SetVisibility(Program.error.empty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
  }

private:
  FShopEnv* Env = nullptr;
  std::string Id;
  TSharedPtr<SShopIcon> Icon;
  TSharedPtr<SShopLabel> Name, Error;
  TSharedPtr<SCyberlaneButton> Remove;
  TSharedPtr<SShopBox> ErrorBox;
  CyberlaneUiText::FKept RemoveLabel;
};

class SView final : public SShopView {
public:
  SLATE_BEGIN_ARGS(SView) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FShopEnv* InEnv) {
    Env = InEnv;
    const FCyberlaneUiStyle& Style = Env->Style();
    // The heading in the weight and size of the shop's panel titles.
    ChildSlot[SNew(SShopBox).Look(EditorViews::AreaLook()).Padding(FMargin(12.f, 8.f))[
        SNew(SVerticalBox) +
        SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[
            SNew(SHorizontalBox) +
            SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[
                SNew(STextBlock).Text(FText::FromString(TEXT("Advanced editor"))).Font(Style.Text(Env->Vw(14.f, 1.15f, 20.f), 750, -0.02f)).ColorAndOpacity(Style.CInk)] +
            SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
                SAssignNew(New, SCyberlaneButton).Context(Env->Ui).Text(FText::FromString(TEXT("New Program"))).OnClicked_Lambda([this] {
                  Env->Send(cl::view::EditorNew{});
                })]] +
        SVerticalBox::Slot().FillHeight(1.f)[SNew(SCyberlaneScroll).Context(Env->Ui).IsContained(true)[SAssignNew(Rows, SVerticalBox)]]]];
  }

  virtual void Update(const cl::view::Frame& Frame) override {
    const cl::view::Editor& Editor = Frame.editor;
    New->SetEnabled(Editor.canAdd);
    // The rows are made again only when the build's Programs are others; a row keeps its widget by its id.
    uint32 Now = static_cast<uint32>(Editor.programs.size());
    for (const cl::view::EditorProgram& Program : Editor.programs) Now = HashCombineFast(Now, FCrc::MemCrc32(Program.id.data(), static_cast<int32>(Program.id.size())));
    if (!bBuilt || Now != Shape) {
      bBuilt = true;
      Shape = Now;
      TMap<FString, TSharedPtr<SProgram>> Kept = MoveTemp(ById);
      ById.Reset();
      Ordered.Reset();
      Rows->ClearChildren();
      for (const cl::view::EditorProgram& Program : Editor.programs) {
        const FString Key = CyberlaneUiText::String(Program.id);
        TSharedPtr<SProgram> Row = Kept.FindRef(Key);
        if (!Row) SAssignNew(Row, SProgram, Env, Program);
        ById.Add(Key, Row);
        Ordered.Add(Row);
        Rows->AddSlot().AutoHeight()[Row.ToSharedRef()];
      }
    }
    for (int32 Index = 0; Index < Ordered.Num(); ++Index) Ordered[Index]->Update(Editor.programs[Index]);
  }

  virtual void TakeFocus() override { New->TakeFocus(); }

private:
  FShopEnv* Env = nullptr;
  TSharedPtr<SCyberlaneButton> New;
  TSharedPtr<SVerticalBox> Rows;
  TMap<FString, TSharedPtr<SProgram>> ById;
  TArray<TSharedPtr<SProgram>> Ordered;
  uint32 Shape = 0;
  bool bBuilt = false;
};
}  // namespace
}  // namespace EditorList

TSharedRef<SShopView> ShopViews::MakeEditorList(FShopEnv& Env) {
  return SNew(EditorList::SView, &Env);
}
