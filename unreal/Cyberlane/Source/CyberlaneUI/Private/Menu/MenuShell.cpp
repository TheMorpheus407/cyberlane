// The page of the menu: the hub at home, the room, and the drawer at the right over both. The hub lies on the key
// image: top bar with the player's name and the settings, the wordmark, three large cards (Quick match, With friends,
// Local network) and three small ones (Account, Scripts, Build orders). Every entry opens its panel in the drawer;
// the page under it never moves. The one screen of the menu; every other file of Private/Menu is a part it builds
// (MenuParts.h). Design: docs/unreal/modules/ui/menus.md, section MenuShell.cpp.
#include "CyberlaneScreenRegistry.h"
#include "CyberlaneUiContext.h"
#include "MenuParts.h"
#include "MenuPieces.h"

#include "Common/SButton.h"
#include "Common/SField.h"
#include "Common/SPanel.h"
#include "Common/SScroll.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

namespace MenuShell {

// The menu stands alone: nothing of the match is up with it (UI.md section 2 gives it no layer).
constexpr int32 Layer = 0;
constexpr int32 MonoWeight = 600;
constexpr float BrandTracking = 0.045f;
constexpr float BrandMarkWidth = 22.f, BrandMarkHeight = 20.f;
constexpr float ConnectionMark = 6.f;
constexpr float RoomBottom = 32.f;
constexpr float NameWidth = 180.f, NoticeWidth = 560.f;
constexpr float KeyArtFromTop = 0.3f, ShadeMidAt = 0.4f, ShadeLeftEndsAt = 0.67f, ShadeBottomEndsAt = 0.62f;
constexpr float CardTitlePx = 30.f, EntryTitlePx = 15.f;
constexpr float CardArtFromTop = 0.18f, CardShadeDeep = 0.94f, CardShadeEndsAt = 0.62f;
/** The height of a large card's controls: the Play button's, so that the three titles stand on one line. */
constexpr float CardControls = 52.f;
/** The settings in the top bar, in this order; the other entries have a small card. */
const TCHAR* const Settings[] = {TEXT("sound"), TEXT("graphics"), TEXT("settings"), TEXT("keys")};

bool IsShown(const cl::view::Frame& Frame) {
  return Frame.screen == cl::view::Screen::Home || Frame.screen == cl::view::Screen::Room;
}

/** The top bar's height: clamp(46 px, 6.5 vh, 70 px). */
float BarHeight(const FCyberlaneUiScale& Scale) {
  return FCyberlaneUiScale::Clamp(46.f, Scale.Vh(6.5f), 70.f);
}

/** The brand's mark: two parallel slanted bars in the accent. */
int32 PaintBrandMark(const CyberlaneUiBrushes::FPaint& Paint) {
  const FVector2D Size = Paint.Geometry.GetLocalSize();
  const FLinearColor Accent = FCyberlaneUiStyle::Get().CAccent;
  const FVector2D Left[] = {{0.25 * Size.X, 0.}, {0.47 * Size.X, 0.}, {0.22 * Size.X, Size.Y}, {0., Size.Y}};
  const FVector2D Right[] = {{0.78 * Size.X, 0.}, {Size.X, 0.}, {0.75 * Size.X, Size.Y}, {0.53 * Size.X, Size.Y}};
  CyberlaneUiBrushes::Polygon(Paint, Left, Accent);
  return CyberlaneUiBrushes::Polygon(Paint, Right, Accent);
}

/** The top bar: brand, where the player is, the tools of the page, the connection. */
class STopBar final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(STopBar) {}
  /** Stands before the connection at the right (the hub's player name and settings); may be null. */
  SLATE_ARGUMENT(TSharedPtr<SWidget>, Tools)
  SLATE_END_ARGS()

  void Construct(const FArguments& InArgs, const FCyberlaneUiContext& Context, const FText& Location) {
    const FCyberlaneUiStyle& Style = *Context.Style;
    SetVisibility(EVisibility::SelfHitTestInvisible);
    const TSharedRef<STextBlock> Brand = CyberlaneMenu::Display(Context, Style.TBody, BrandTracking, Style.CInk);
    Brand->SetText(INVTEXT("CYBERLANE"));
    ChildSlot[
      SAssignNew(Height, SBox)[
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
          SNew(SBox).WidthOverride(BrandMarkWidth).HeightOverride(BrandMarkHeight)[SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint(&PaintBrandMark)]
        ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S2, 0.f, 0.f, 0.f)[Brand]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S5, 0.f, 0.f, 0.f)[SNew(STextBlock)
            .Text(CyberlaneUiText::Upper(Location)).Font(Style.Mono(Style.TMicro, MonoWeight, Style.TrackLabel)).ColorAndOpacity(Style.CInk2)]
        + SHorizontalBox::Slot().FillWidth(1.f)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Style.S5, 0.f)[
          InArgs._Tools ? InArgs._Tools.ToSharedRef() : SNullWidget::NullWidget
        ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
          SNew(SBox).WidthOverride(ConnectionMark * UE_SQRT_2).HeightOverride(ConnectionMark * UE_SQRT_2)[
            SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([this](const CyberlaneUiBrushes::FPaint& Paint) {
              // A square turned by 45 degrees.
              const FVector2D Size = Paint.Geometry.GetLocalSize();
              const FVector2D Diamond[] = {{Size.X * 0.5, 0.}, {Size.X, Size.Y * 0.5}, {Size.X * 0.5, Size.Y}, {0., Size.Y * 0.5}};
              return CyberlaneUiBrushes::Polygon(Paint, Diamond, MarkColour);
            })
          ]
        ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S2, 0.f, 0.f, 0.f)[SAssignNew(Connection, STextBlock)
            .Font(Style.Mono(Style.TMicro, MonoWeight, Style.TrackLabel)).ColorAndOpacity(Style.CInk2)]
      ]
    ];
  }

  void Update(const FCyberlaneUiContext& Now, cl::view::Connection State) {
    const float Wanted = BarHeight(Now.Scale);
    if (Wanted != ShownHeight) {
      ShownHeight = Wanted;
      Height->SetHeightOverride(Wanted);
    }
    if (!bStateShown || State != ShownState) {
      bStateShown = true;
      ShownState = State;
      const FCyberlaneUiStyle& Style = *Now.Style;
      MarkColour = State == cl::view::Connection::Online ? Style.COk : Style.CWarn;
      Connection->SetText(CyberlaneUiText::Upper(State == cl::view::Connection::Online ? INVTEXT("Server online")
                                                 : State == cl::view::Connection::Connecting ? FText::FromString(TEXT("Connecting…"))
                                                                                             : INVTEXT("Server offline")));
      Invalidate(EInvalidateWidgetReason::Paint);
    }
  }

private:
  TSharedPtr<SBox> Height;
  TSharedPtr<STextBlock> Connection;
  FLinearColor MarkColour = FLinearColor::Transparent;
  cl::view::Connection ShownState = cl::view::Connection::Offline;
  float ShownHeight = 0.f;
  bool bStateShown = false;
};

/** The key image under the hub, shaded from the left and from the bottom. */
TSharedRef<SWidget> KeyArt() {
  return SNew(SOverlay)
    + SOverlay::Slot()[SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
        return CyberlaneUiBrushes::Fill(Paint, FCyberlaneUiStyle::Get().MenuHeroInk);
      })]
    + SOverlay::Slot()[SNew(CyberlaneMenu::SCyberlaneMenuPicture).Path(CyberlaneMenu::PicturePath(CyberlaneMenu::EPicture::KeyArt)).Anchor(FVector2D(0.5, KeyArtFromTop))]
    + SOverlay::Slot()[SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
        const CyberlaneMenu::FInks& Inks = CyberlaneMenu::FInks::Get();
        CyberlaneUiBrushes::Gradient(Paint, CyberlaneMenu::Ramp(90.f, {{0.f, Inks.HeroShadeLeft}, {ShadeMidAt, Inks.HeroShadeMid}, {ShadeLeftEndsAt, Inks.HeroShadeMid.CopyWithNewOpacity(0.f)}}));
        return CyberlaneUiBrushes::Gradient({Paint.Out, Paint.Layer + 1, Paint.Geometry, Paint.Opacity},
                                            CyberlaneMenu::Ramp(0.f, {{0.f, Inks.HeroShadeBottom}, {ShadeBottomEndsAt, Inks.HeroShadeBottom.CopyWithNewOpacity(0.f)}}));
      })];
}

/** A large card of the hub: a picture, its title and its controls at the foot. */
TSharedRef<SWidget> Card(const FCyberlaneUiContext& Context, CyberlaneMenu::EPicture Kind, cl::view::Text Picture, const FText& Title, const TSharedRef<SWidget>& Controls) {
  const FCyberlaneUiStyle& Style = *Context.Style;
  const TSharedRef<STextBlock> Heading = CyberlaneMenu::Display(Context, CardTitlePx, 0.f, Style.MenuPaper);
  Heading->SetText(Title);
  return SNew(CyberlaneMenu::SCyberlaneMenuBox).Paint(&CyberlaneMenu::PaintTerminal)[
    SNew(SOverlay)
    + SOverlay::Slot()[SNew(CyberlaneMenu::SCyberlaneMenuPicture).Path(CyberlaneMenu::PicturePath(Kind, Picture)).Anchor(FVector2D(0.5, CardArtFromTop))]
    + SOverlay::Slot()[SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
        const FLinearColor Deep = FCyberlaneUiStyle::Get().CVoid;
        return CyberlaneUiBrushes::Gradient(Paint, CyberlaneMenu::Ramp(0.f, {{0.f, Deep.CopyWithNewOpacity(CardShadeDeep)}, {CardShadeEndsAt, Deep.CopyWithNewOpacity(0.f)}}));
      })]
    + SOverlay::Slot().VAlign(VAlign_Bottom).Padding(Style.S4)[
      SNew(SVerticalBox)
      + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Style.S3)[Heading]
      + SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(CardControls).VAlign(VAlign_Center)[Controls]]
    ]
  ];
}

/** A small card of the hub with the note its entry writes every frame. */
struct FSmallCard {
  int32 Entry = INDEX_NONE;
  TSharedPtr<CyberlaneMenu::SCyberlaneMenuEntry> Card;
  TSharedPtr<STextBlock> Note;
  FString NoteNow, NoteShown;
};

class SMenuShell final : public SCompoundWidget {
public:
  SLATE_BEGIN_ARGS(SMenuShell) {}
  SLATE_END_ARGS()

  void Construct(const FArguments&, FCyberlaneUiContext& InContext) {
    Context = &InContext;
    const FCyberlaneUiStyle& Style = *InContext.Style;
    SetVisibility(EVisibility::Visible);
    Entries = CyberlaneMenu::MakeTiles(InContext);
    LanPart = CyberlaneMenu::MakeLanRail(InContext);
    Codes.Make(InContext);
    // In a room, every entry is a button in the row under the figure picker.
    const TSharedRef<SHorizontalBox> RoomRow = SNew(SHorizontalBox);
    for (int32 Index = 0; Index < Entries.Num(); ++Index) {
      RoomRow->AddSlot().AutoWidth().Padding(Index == 0 ? 0.f : Style.S2, 0.f, 0.f, 0.f)[EntryButton(Index)];
    }
    RoomPart = CyberlaneMenu::MakeRoom(InContext, RoomRow);
    ChildSlot[
      SNew(SOverlay)
      + SOverlay::Slot()[SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
          return CyberlaneUiBrushes::Gradient(Paint, FCyberlaneUiStyle::Get().TerminalMetal);
        })]
      + SOverlay::Slot()[SAssignNew(Pages, SWidgetSwitcher) + SWidgetSwitcher::Slot()[MakeHub()] + SWidgetSwitcher::Slot()[MakeRoomPage()]]
      + SOverlay::Slot()[SAssignNew(Drawer, CyberlaneMenu::SCyberlaneMenuDrawer, InContext)]
    ];
  }

  void Update(const FCyberlaneUiContext& Now) {
    const cl::view::Frame& Frame = *Now.Frame;
    const bool bRoom = Frame.screen == cl::view::Screen::Room;
    if (!bPlaced || bRoom != bInRoom) {
      // Built anew in another language with a panel open: it stands open again, without coming in from the edge.
      const int32 Again = bPlaced ? INDEX_NONE : Find(Context->MenuEntry);
      bPlaced = true;
      bInRoom = bRoom;
      // A panel open on the way between home and room closes; a room that arrives is seen from its top.
      if (Drawer->IsOpen()) Drawer->Close();
      Pages->SetActiveWidgetIndex(bRoom ? 1 : 0);
      if (bRoom) Page->ScrollToTop();
      if (Again != INDEX_NONE) {
        Open(Again);
        Drawer->SkipSlide();
      }
    }
    if (Now.Viewport != SizedFor) {
      SizedFor = Now.Viewport;
      const FCyberlaneUiScale& Scale = Now.Scale;
      const float Side = Scale.Vw(2.3f), RoomSide = FCyberlaneUiScale::Clamp(16.f, Scale.Vw(3.4f), 64.f);
      HomeBox->SetPadding(FMargin(Side, 0.f, Side, Scale.Vh(3.f)));
      Wordmark.Size(Now, FCyberlaneUiScale::Clamp(40.f, Scale.Vw(6.f), 112.f));
      CardRow->SetHeightOverride(FCyberlaneUiScale::Clamp(240.f, Scale.Vh(34.f), 520.f));
      RoomBox->SetPadding(FMargin(RoomSide, 0.f, RoomSide, RoomBottom));
    }
    // Online or not is the frame's; the home model says when a connection is being made.
    const cl::view::Connection State = Frame.connected ? cl::view::Connection::Online
                                       : Frame.home.connection == cl::view::Connection::Connecting ? cl::view::Connection::Connecting : cl::view::Connection::Offline;
    if (bRoom) {
      RoomBar->Update(Now, State);
      ShowAlert(*RoomAlert, RoomError, Frame.room.error);
      RoomPart->Update(Now);
    } else {
      HomeBar->Update(Now, State);
      ShowAlert(*HomeAlert, HomeError, Frame.home.error);
      UpdateHub(Now);
    }
    Drawer->Update(Now);
    Context->MenuEntry = Drawer->IsOpen() && Opened != INDEX_NONE ? Entries[Opened].Id : FName();
  }

private:
  static void ShowAlert(SCyberlanePanel& Alert, CyberlaneUiText::FKept& Kept, cl::view::Text Error) {
    if (Kept.Set(Error)) Alert.SetText(Kept.Get());
    Alert.SetVisibility(Error.empty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
  }

  int32 Find(FName Id) const {
    return Id.IsNone() ? INDEX_NONE : Entries.IndexOfByPredicate([Id](const FCyberlaneMenuTile& Entry) { return Entry.Id == Id; });
  }

  void Open(int32 Index) {
    Drawer->Open(Entries[Index].Title, Entries[Index].Body.ToSharedRef());
    Opened = Index;
  }

  void OpenLan() {
    Drawer->Open(INVTEXT("Local network"), LanPart.ToSharedRef());
    Opened = INDEX_NONE;
  }

  TSharedRef<SWidget> EntryButton(int32 Index) {
    return SNew(SCyberlaneButton).Context(Context).Text(Entries[Index].Title).OnClicked_Lambda([this, Index] { Open(Index); });
  }

  /** The hub: the top bar, the wordmark with the notices under it, the large cards and the small ones on the key image. */
  TSharedRef<SWidget> MakeHub() {
    const FCyberlaneUiStyle& Style = *Context->Style;
    Identity.Block = CyberlaneMenu::Label(*Context);
    Identity.bUpper = true;
    Notice.Block = CyberlaneMenu::Text(*Context, Style.TSmall, 600, Style.CBad);
    Notice.Block->SetAutoWrapText(true);
    Result.Block = CyberlaneMenu::Note(*Context);

    const TSharedRef<SHorizontalBox> SettingsRow = SNew(SHorizontalBox);
    for (const TCHAR* Id : Settings) {
      SettingsRow->AddSlot().AutoWidth().Padding(SettingsRow->NumSlots() == 0 ? 0.f : Style.S2, 0.f, 0.f, 0.f)[EntryButton(Find(Id))];
    }
    const TSharedRef<SWidget> Tools = SNew(SHorizontalBox)
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, Style.S2, 0.f)[CyberlanePanel::Label(*Context, INVTEXT("Player name"))]
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(NameWidth)[Codes.Name.ToSharedRef()]]
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S2, 0.f, 0.f, 0.f)[Identity.Block.ToSharedRef()]
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S4, 0.f, 0.f, 0.f)[SettingsRow];

    const TSharedRef<SWidget> Quick = SNew(SHorizontalBox)
      + SHorizontalBox::Slot().FillWidth(1.f)[
        SAssignNew(Play, CyberlaneMenu::SCyberlaneMenuGoButton).Context(Context).Text(INVTEXT("Play")).HasArrow(true).MinHeight(CardControls).TextPx(Style.TLead)
          .OnClicked_Lambda([this] { Context->Send(cl::view::QuickPlay{}); })
      ]
      // Matchmaking (signed in): the Account entry at the queue's mode select.
      + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
        SAssignNew(QueuePlace, SBox).Padding(FMargin(Style.S2, 0.f, 0.f, 0.f))[
          SAssignNew(Queue, SCyberlaneButton).Context(Context).Text(INVTEXT("Matchmaking")).OnClicked_Lambda([this] { Open(Find(TEXT("account"))); })
        ]
      ];
    const TSharedRef<SWidget> Friends = SNew(SHorizontalBox)
      + SHorizontalBox::Slot().AutoWidth()[
        SAssignNew(Create, SCyberlaneButton).Context(Context).Text(INVTEXT("Create room")).OnClicked_Lambda([this] { Context->Send(cl::view::CreateRoom{}); })
      ]
      + SHorizontalBox::Slot().FillWidth(1.f).Padding(Style.S4, 0.f, 0.f, 0.f)[Codes.Code.ToSharedRef()]
      + SHorizontalBox::Slot().AutoWidth().Padding(Style.S2, 0.f, 0.f, 0.f)[Codes.Join.ToSharedRef()];
    // Host a game opens the drawer too: it says how the start goes and has Cancel.
    const TSharedRef<SWidget> Network = SNew(SHorizontalBox)
      + SHorizontalBox::Slot().AutoWidth()[
        SAssignNew(Host, SCyberlaneButton).Context(Context).Text(INVTEXT("Host a game")).OnClicked_Lambda([this] {
          OpenLan();
          Context->Send(cl::view::LanHost{});
        })
      ]
      + SHorizontalBox::Slot().AutoWidth().Padding(Style.S2, 0.f, 0.f, 0.f)[
        SNew(SCyberlaneButton).Context(Context).Text(INVTEXT("Find games")).OnClicked_Lambda([this] { OpenLan(); })
      ];

    const TSharedRef<SHorizontalBox> SmallRow = SNew(SHorizontalBox);
    for (int32 Index = 0; Index < Entries.Num(); ++Index) {
      if (!Entries[Index].Note) continue;
      FSmallCard& Small = SmallCards.AddDefaulted_GetRef();
      Small.Entry = Index;
      const TSharedRef<SHorizontalBox> After = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[
          SAssignNew(Small.Note, STextBlock).Font(Style.Text(Style.TSmall)).ColorAndOpacity(Style.CInk2)
        ];
      if (Entries[Index].Extra) After->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S2, 0.f, 0.f, 0.f)[Entries[Index].Extra.ToSharedRef()];
      SmallRow->AddSlot().FillWidth(1.f).Padding(SmallRow->NumSlots() == 0 ? 0.f : Style.S3, 0.f, 0.f, 0.f)[
        SAssignNew(Small.Card, CyberlaneMenu::SCyberlaneMenuEntry).Context(Context).Title(Entries[Index].Title).TitlePx(EntryTitlePx).After(After)
          .OnClicked_Lambda([this, Index] { Open(Index); })
      ];
    }

    return SNew(SOverlay)
      + SOverlay::Slot()[KeyArt()]
      + SOverlay::Slot()[
        SAssignNew(HomeBox, SBox)[
          SNew(SVerticalBox)
          + SVerticalBox::Slot().AutoHeight()[SAssignNew(HomeBar, STopBar, *Context, INVTEXT("Main menu")).Tools(Tools)]
          + SVerticalBox::Slot().AutoHeight()[SAssignNew(HomeAlert, SCyberlanePanel).Context(Context).Kind(ECyberlanePanelKind::Alert)]
          + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0.f, Style.S6, 0.f, 0.f)[Wordmark.Make(*Context)]
          + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[
            SNew(SBox).MaxDesiredWidth(NoticeWidth)[
              SNew(SVerticalBox)
              + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S4, 0.f, 0.f)[
                SAssignNew(NoticeBox, SCyberlanePanel).Context(Context).Kind(ECyberlanePanelKind::Alert)[
                  SNew(SHorizontalBox)
                  + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Notice.Block.ToSharedRef()]
                  + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(Style.S2, 0.f, 0.f, 0.f)[
                    SAssignNew(Reconnect, SCyberlaneButton).Context(Context).Text(INVTEXT("Reconnect"))
                      .OnClicked_Lambda([this] { Context->Send(cl::view::Reconnect{}); })
                  ]
                ]
              ]
              + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S3, 0.f, 0.f)[Result.Block.ToSharedRef()]
            ]
          ]
          + SVerticalBox::Slot().FillHeight(1.f)
          + SVerticalBox::Slot().AutoHeight()[
            SAssignNew(CardRow, SBox)[
              SNew(SHorizontalBox)
              + SHorizontalBox::Slot().FillWidth(1.f)[Card(*Context, CyberlaneMenu::EPicture::Stage, "volty", INVTEXT("Quick match"), Quick)]
              + SHorizontalBox::Slot().FillWidth(1.f).Padding(Style.S3, 0.f, 0.f, 0.f)[Card(*Context, CyberlaneMenu::EPicture::Stage, "lux", INVTEXT("With friends"), Friends)]
              + SHorizontalBox::Slot().FillWidth(1.f).Padding(Style.S3, 0.f, 0.f, 0.f)[Card(*Context, CyberlaneMenu::EPicture::LoadingArt, "district", INVTEXT("Local network"), Network)]
            ]
          ]
          + SVerticalBox::Slot().AutoHeight().Padding(0.f, Style.S3, 0.f, 0.f)[SmallRow]
        ]
      ];
  }

  /** The room: one centred column of at most the menu's width over the deck picture, scrolled as a page. */
  TSharedRef<SWidget> MakeRoomPage() {
    const FCyberlaneUiStyle& Style = *Context->Style;
    return SNew(SOverlay)
      + SOverlay::Slot()[SNew(CyberlaneMenu::SCyberlaneMenuPicture).Path(CyberlaneMenu::PicturePath(CyberlaneMenu::EPicture::Deck)).Anchor(FVector2D(0.5, 0.))]
      + SOverlay::Slot()[SNew(CyberlaneMenu::SCyberlaneMenuCanvas).Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
          const CyberlaneMenu::FInks& Inks = CyberlaneMenu::FInks::Get();
          return CyberlaneUiBrushes::Gradient(Paint, CyberlaneMenu::Ramp(105.f, {{0.f, Inks.DeckShadeFrom}, {0.6f, Inks.DeckShadeMid}, {1.f, Inks.DeckShadeTo}}));
        })]
      + SOverlay::Slot()[
        SAssignNew(Page, SCyberlaneScroll).Context(Context)[
          SNew(SBox).HAlign(HAlign_Center)[
            SAssignNew(RoomBox, SBox).MaxDesiredWidth(Style.MenuMaxWidth)[
              SNew(SVerticalBox)
              + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Style.S4)[
                SNew(CyberlaneMenu::SCyberlaneMenuBox).Paint([](const CyberlaneUiBrushes::FPaint& Paint) {
                  // The bar's lower border.
                  const FVector2D Size = Paint.Geometry.GetLocalSize();
                  return CyberlaneUiBrushes::FillRect(Paint, FVector2D(0., Size.Y - 1.), FVector2D(Size.X, 1.), FCyberlaneUiStyle::Get().CLine);
                })[SAssignNew(RoomBar, STopBar, *Context, INVTEXT("Match lobby"))]
              ]
              + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, Style.S3)[SAssignNew(RoomAlert, SCyberlanePanel).Context(Context).Kind(ECyberlanePanelKind::Alert)]
              + SVerticalBox::Slot().AutoHeight()[RoomPart.ToSharedRef()]
            ]
          ]
        ]
      ];
  }

  void UpdateHub(const FCyberlaneUiContext& Now) {
    const cl::view::Home& Model = Now.Frame->home;
    const cl::view::Lan& Network = Now.Frame->lan;
    Codes.Update(Model);
    Identity.Show(Model.identity);
    Play->SetEnabled(Model.canPlay && !Model.searching);
    QueuePlace->SetVisibility(Model.canQueue ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
    if (Model.searching != bShownSearching) {
      bShownSearching = Model.searching;
      Queue->SetText(Model.searching ? FText::FromString(TEXT("Searching…")) : INVTEXT("Matchmaking"));
    }
    Create->SetEnabled(!Model.modes.empty() && !Model.searching);
    Host->SetEnabled(Network.state == cl::view::LanState::Off && Network.available && !Model.searching);
    Notice.Show(Model.notice);
    NoticeBox->SetVisibility(Model.notice.empty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
    Reconnect->SetVisibility(Model.canReconnect ? EVisibility::Visible : EVisibility::Collapsed);
    Result.Show(Model.result);
    const int32 Current = Drawer->IsOpen() ? Opened : INDEX_NONE;
    for (FSmallCard& Small : SmallCards) {
      Small.NoteNow.Reset();
      Entries[Small.Entry].Note(Now, Small.NoteNow);
      if (Small.NoteNow != Small.NoteShown) {
        Small.NoteShown = Small.NoteNow;
        Small.Note->SetText(FText::FromString(Small.NoteShown));
      }
      Small.Card->SetIsCurrent(Small.Entry == Current);
    }
  }

  FCyberlaneUiContext* Context = nullptr;
  TArray<FCyberlaneMenuTile> Entries;
  TArray<FSmallCard> SmallCards;
  TSharedPtr<SCyberlaneMenuPart> LanPart, RoomPart;
  TSharedPtr<CyberlaneMenu::SCyberlaneMenuDrawer> Drawer;
  CyberlaneMenu::FNameAndCode Codes;
  CyberlaneMenu::FWordmark Wordmark;
  CyberlaneMenu::FViewText Identity, Notice, Result;
  TSharedPtr<CyberlaneMenu::SCyberlaneMenuGoButton> Play;
  TSharedPtr<SCyberlaneButton> Queue, Create, Host, Reconnect;
  TSharedPtr<SCyberlanePanel> NoticeBox, HomeAlert, RoomAlert;
  TSharedPtr<SCyberlaneScroll> Page;
  TSharedPtr<SWidgetSwitcher> Pages;
  TSharedPtr<SBox> HomeBox, CardRow, QueuePlace, RoomBox;
  TSharedPtr<STopBar> HomeBar, RoomBar;
  CyberlaneUiText::FKept HomeError, RoomError;
  /** The entry whose panel the drawer shows; INDEX_NONE for the Local network panel. */
  int32 Opened = INDEX_NONE;
  FVector2D SizedFor = FVector2D::ZeroVector;
  bool bPlaced = false, bInRoom = false, bShownSearching = false;
};

}  // namespace MenuShell

CYBERLANE_REGISTER(Screen, MenuShell) {
  FCyberlaneScreenEntry Entry;
  Entry.Layer = MenuShell::Layer;
  Entry.Make = [](FCyberlaneUiContext& Context) -> TSharedRef<SWidget> { return SNew(MenuShell::SMenuShell, Context); };
  Entry.Shown = &MenuShell::IsShown;
  Entry.Update = [](SWidget& Screen, const FCyberlaneUiContext& Context) { static_cast<MenuShell::SMenuShell&>(Screen).Update(Context); };
  Registry.Add(TEXT("MenuShell"), MoveTemp(Entry));
}
