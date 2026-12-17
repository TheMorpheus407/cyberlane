// Registers the figure OMA with the numbers of docs/unreal/modules/Figures.md, section 4.9, the row `oma`.
// In the form of Operatives/Sudo.cpp: without an entry
// UCyberlaneFiguresSubsystem::Muzzle answers with the middle of the body and the shot starts there. Its extras of 4.9
// are not set here (FCyberlaneFigureExtras has no declaration to write them against yet).
#include "CyberlaneFigureRegistry.h"
#include "CyberlaneFigureTable.h"

CYBERLANE_REGISTER(Figure, Oma) {
  static const FName Id(TEXT("oma"));
  FCyberlaneFigureEntry Figure;
  // The mesh's path is the table's (Content/Data/figures.json), written once by the import.
  if (const FCyberlaneModelInfo* Model = FCyberlaneFigureTable::Get().Operative(Id)) Figure.Mesh = Model->Mesh;
  Figure.RunSpeed = 1.66f;
  Figure.BarLift = 0.0f;  // the table gives none
  Figure.RecoilScale = 0.12f;
  // The muzzle: the tip of her cane (a node of her model, not one of the table's sockets).
  Figure.MuzzleSocket = TEXT("cane_tip");
  Figure.Sync.FireMarker = 0.2f;
  Figure.Sync.HitMarker = 0.22f;
  Figure.Sync.WindupLeadRanged = 0.175f;
  Figure.Sync.WindupLeadMelee = 0.22f;
  Figure.Sync.TrailLead = 0.0f;
  Registry.Add(Id, MoveTemp(Figure));
}
