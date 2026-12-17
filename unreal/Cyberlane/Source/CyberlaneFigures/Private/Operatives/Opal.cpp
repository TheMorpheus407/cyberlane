// Registers the figure OPAL with the numbers of docs/unreal/modules/Figures.md, section 4.9, the row `opal`.
// In the form of Operatives/Sudo.cpp: without an entry
// UCyberlaneFiguresSubsystem::Muzzle answers with the middle of the body and the shot starts there. Its extras of 4.9
// are not set here (FCyberlaneFigureExtras has no declaration to write them against yet).
#include "CyberlaneFigureRegistry.h"
#include "CyberlaneFigureTable.h"

CYBERLANE_REGISTER(Figure, Opal) {
  static const FName Id(TEXT("opal"));
  FCyberlaneFigureEntry Figure;
  // The mesh's path is the table's (Content/Data/figures.json), written once by the import.
  if (const FCyberlaneModelInfo* Model = FCyberlaneFigureTable::Get().Operative(Id)) Figure.Mesh = Model->Mesh;
  Figure.RunSpeed = 4.36f;
  Figure.BarLift = 0.42f;
  Figure.RecoilScale = 0.34f;
  // The muzzle: her right hand, 16 cm in front.
  Figure.MuzzleSocket = TEXT("socket_hand_r");
  // Model axes (x, up, front), metres.
  Figure.MuzzleOffset = FVector(0.0, 0.0, 0.16);
  Figure.Sync.FireMarker = 0.2f;
  Figure.Sync.HitMarker = 0.25f;
  Figure.Sync.WindupLeadRanged = 0.195f;
  Figure.Sync.WindupLeadMelee = 0.215f;
  Figure.Sync.TrailLead = 0.0f;
  Registry.Add(Id, MoveTemp(Figure));
}
