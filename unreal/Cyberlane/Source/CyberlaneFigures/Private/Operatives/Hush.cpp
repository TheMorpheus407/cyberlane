// Registers the figure HUSH with the numbers of docs/unreal/modules/Figures.md, section 4.9, the row `hush`.
// In the form of Operatives/Sudo.cpp: without an entry
// UCyberlaneFiguresSubsystem::Muzzle answers with the middle of the body and the shot starts there. Its extras of 4.9
// are not set here (FCyberlaneFigureExtras has no declaration to write them against yet).
#include "CyberlaneFigureRegistry.h"
#include "CyberlaneFigureTable.h"

CYBERLANE_REGISTER(Figure, Hush) {
  static const FName Id(TEXT("hush"));
  FCyberlaneFigureEntry Figure;
  // The mesh's path is the table's (Content/Data/figures.json), written once by the import.
  if (const FCyberlaneModelInfo* Model = FCyberlaneFigureTable::Get().Operative(Id)) Figure.Mesh = Model->Mesh;
  Figure.RunSpeed = 5.0f;
  Figure.BarLift = 0.54f;
  Figure.RecoilScale = 0.45f;
  // The muzzle: his emitter, 4 cm in front.
  Figure.MuzzleSocket = TEXT("socket_emitter");
  // Model axes (x, up, front), metres.
  Figure.MuzzleOffset = FVector(0.0, 0.0, 0.04);
  Figure.Sync.FireMarker = 0.2f;
  Figure.Sync.HitMarker = 0.25f;
  Figure.Sync.WindupLeadRanged = 0.2f;
  Figure.Sync.WindupLeadMelee = 0.25f;
  Figure.Sync.TrailLead = 0.1f;
  Registry.Add(Id, MoveTemp(Figure));
}
