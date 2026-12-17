// Registers the figure VOLTY with his numbers: docs/unreal/modules/Figures.md, section 4.9, the row `volty`.
// Browser reference: figureFx/volty.ts (the muzzle: the can's mouth, 0.30 m in front of his right hand's socket),
// voltyFx/attackSync.ts (the markers and leads), operatives_table.json (run speed, bar lift).
// Written with his effect kit, as SUDO's was: without this entry
// UCyberlaneFiguresSubsystem::Muzzle answers with the middle of his body, so his shots and every effect of his
// casts would leave from his belly instead of the can, and the dispatch would time his wind-up with the shared
// table's leads instead of his own 0.22 s. Nothing of Figures' own work is set here (no Extras).
#include "CyberlaneFigureRegistry.h"
#include "CyberlaneFigureTable.h"

CYBERLANE_REGISTER(Figure, Volty) {
  static const FName Id(TEXT("volty"));
  FCyberlaneFigureEntry Figure;
  // The mesh's path is the table's (Content/Data/figures.json), written once by the import.
  if (const FCyberlaneModelInfo* Model = FCyberlaneFigureTable::Get().Operative(Id)) Figure.Mesh = Model->Mesh;
  Figure.RunSpeed = 4.79f;
  Figure.BarLift = 0.46f;
  Figure.RecoilScale = 1.f;
  // The can's mouth; the offset is in the model's axes (x, up, front), metres.
  Figure.MuzzleSocket = TEXT("socket_hand_r");
  Figure.MuzzleOffset = FVector(0.0, 0.0, 0.30);
  Figure.Sync.FireMarker = 0.24f;
  Figure.Sync.HitMarker = 0.26f;
  Figure.Sync.WindupLeadRanged = 0.22f;
  Figure.Sync.WindupLeadMelee = 0.22f;
  Registry.Add(Id, MoveTemp(Figure));
}
