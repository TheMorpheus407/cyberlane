// The three buttons at the top right: shop, controls help, settings menu.
// Design: docs/unreal/modules/ui/hud.md, section ToolsPanel.cpp. Browser reference: game/hud/toolsPanel.ts:11-66,
// ui/hud.css:179-193.
#include "Common/KeyMap.h"
#include "HudDialog.h"
#include "TransientLayout.h"

namespace ToolsPanel {

using namespace CyberlaneHudPaint;

// hud.css:179-182, in HUD units.
constexpr float Gap = 3.f;
constexpr float Pad = 4.f;
constexpr float Bezel = 10.f;
constexpr float FrameBorder = 1.f;
/** The shop button's fill while a purchase is possible: this share of gold in the raised fill. */
constexpr float GlowGold = 0.11f;
constexpr int32 ToolCount = 3;
enum ETool { Shop, Help, Menu };

class SElement final : public SCyberlaneHudDialog {
public:
  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& InContext) {
    SCyberlaneHudDialog::Construct(InArgs, InContext);
    Tools[Shop].Icon = CyberlaneIcon::Find(ECyberlaneIconFamily::Line, FStringView(TEXT("shop")));
    Tools[Shop].Text = TEXT("Shop");
    Tools[Help].Text = TEXT("?");
    Tools[Help].bMono = true;
    Tools[Help].Ink = InContext.Style->CAccent;
    Tools[Menu].Icon = CyberlaneIcon::Find(ECyberlaneIconFamily::Line, FStringView(TEXT("menu")));
  }

  virtual void Take(const FCyberlaneUiContext& InContext) override {
    const cl::view::Frame& Frame = *InContext.Frame;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    const float U = InContext.Scale.Unit;
    bShopOpen = Frame.shop.open;
    // The shop key's label, by the binding the settings list carries.
    for (const cl::view::Setting& Setting : Frame.settings.settings) {
      if (Setting.kind != cl::view::SettingKind::Key || Setting.id != "shop") continue;
      if (ShopKey.Set(Setting.key) || Setting.shift != bShopShift) {
        bShopShift = Setting.shift;
        Tools[Shop].Key = CyberlaneKeyMap::Label(Setting.key, Setting.shift).ToString();
      }
      break;
    }
    CyberlaneHudDialog::FTool& ShopTool = Tools[Shop];
    if (Frame.shop.affordable) {
      // A purchase is possible: gold border, text and icon, a gold wash and the gold glow.
      ShopTool.Ink = ShopTool.IconInk = ShopTool.Line = Style.CGold;
      ShopTool.Fill = FCyberlaneUiStyle::Mix(Style.CGold, GlowGold, Style.HudRaised);
      ShopTool.Glow = &Style.GlowGold;
      ShopTool.bKeepTone = true;
    } else {
      ShopTool.Ink = Frame.self.canShop ? TOptional<FLinearColor>() : TOptional<FLinearColor>(Style.HudInkSoft);
      ShopTool.IconInk.Reset();
      ShopTool.Line.Reset();
      ShopTool.Fill.Reset();
      ShopTool.Glow = nullptr;
      ShopTool.bKeepTone = false;
    }

    float Width = (Pad * U + FrameBorder) * 2.f + Gap * U * (ToolCount - 1);
    float Height = 0.f;
    for (int32 Index = 0; Index < ToolCount; ++Index) {
      Sizes[Index] = CyberlaneHudDialog::ToolSize(InContext, Tools[Index], PaintedScale());
      Width += Sizes[Index].X;
      Height = FMath::Max(Height, static_cast<float>(Sizes[Index].Y));
    }
    Height += (Pad * U + FrameBorder) * 2.f;
    const float Right = static_cast<float>(InContext.Viewport.X) - InContext.Scale.Edge;
    Box = FSlateRect(Right - Width, InContext.Scale.Edge, Right, InContext.Scale.Edge + Height);
    FCyberlaneTransientLayout::Of(InContext).ReportFixed(ECyberlaneFixedPanel::Tools, Box);
  }

private:
  FSlateRect ToolBox(int32 Tool) const {
    const float U = Context->Scale.Unit;
    float X = Pad * U + FrameBorder;
    for (int32 Index = 0; Index < Tool; ++Index) X += Sizes[Index].X + Gap * U;
    const float Middle = (Box.Bottom - Box.Top) * 0.5f;
    return FSlateRect(X, Middle - Sizes[Tool].Y * 0.5f, X + Sizes[Tool].X, Middle + Sizes[Tool].Y * 0.5f);
  }

  virtual void Draw(const FSurface& Canvas) const override {
    Frame(Canvas, FSlateRect(0.f, 0.f, Box.Right - Box.Left, Box.Bottom - Box.Top), Bezel * Canvas.Scale().Unit);
    for (int32 Index = 0; Index < ToolCount; ++Index) CyberlaneHudDialog::DrawTool(Canvas, ToolBox(Index), Tools[Index], Pointer);
    Canvas.Layer += 2;
  }

  virtual void OnClick() override {
    FCyberlaneUiOpen& Open = CyberlaneHudDialog::OpenOf(*Context);
    if (Pointer.Clicked(ToolBox(Shop))) {
      Context->Send(cl::view::ShopToggle{!bShopOpen});
    } else if (Pointer.Clicked(ToolBox(Help))) {
      // Help and menu are never both open: the one that opens closes the other.
      Open.bHelp = !Open.bHelp;
      if (Open.bHelp) Open.bMenu = false;
    } else if (Pointer.Clicked(ToolBox(Menu))) {
      Open.bMenu = !Open.bMenu;
      if (Open.bMenu) Open.bHelp = false;
    }
  }

  CyberlaneHudDialog::FTool Tools[ToolCount];
  FVector2D Sizes[ToolCount];
  FCyberlaneHudText ShopKey;
  bool bShopShift = false;
  bool bShopOpen = false;
};

}  // namespace ToolsPanel

CYBERLANE_REGISTER(Screen, ToolsPanel) {
  Registry.Add(TEXT("ToolsPanel"), CyberlaneHud::Entry<ToolsPanel::SElement>(10, &CyberlaneHud::InMatch));
}
