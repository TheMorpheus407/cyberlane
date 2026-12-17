// Registers the figure SUDO with her numbers: docs/unreal/modules/Figures.md, section 4.9, the row `sudo`.
// Browser reference: figureFx/sudo.ts:7-11 (the muzzle: her tail's tip, no offset), sudoAttackSync.ts and
// basicAttackSync.ts (the markers and leads), operatives_table.json (run speed, bar lift).
// Written with her effect kit, because her shots leave from her tail's tip only when
// Figures knows her muzzle socket: without this entry UCyberlaneFiguresSubsystem::Muzzle answers with the middle
// of her body, and the dispatch's rule for her (Fx/Private/Runtime/Muzzle.h) then always takes its fallback point
// in front of her. Her extras of 4.9 (the helper bones, the tail spinner's turn) are not set here: they are
// Figures' own work and have no declaration to write them against yet (FCyberlaneFigureExtras).
#include "CyberlaneFigureRegistry.h"
#include "CyberlaneFigureTable.h"

CYBERLANE_REGISTER(Figure, Sudo) {
  static const FName Id(TEXT("sudo"));
  FCyberlaneFigureEntry Figure;
  // The mesh's path is the table's (Content/Data/figures.json), written once by the import.
  if (const FCyberlaneModelInfo* Model = FCyberlaneFigureTable::Get().Operative(Id)) Figure.Mesh = Model->Mesh;
  Figure.RunSpeed = 4.4f;
  Figure.BarLift = 1.24f;
  Figure.RecoilScale = 0.5f;
  // Her cybernetic tail: its tip is the emitter.
  Figure.MuzzleSocket = TEXT("spring_tail_end");
  Figure.Sync.FireMarker = 0.2f;
  Figure.Sync.HitMarker = 0.20f;
  Figure.Sync.WindupLeadRanged = 0.175f;
  Figure.Sync.WindupLeadMelee = 0.200f;
  Figure.Sync.TrailLead = 0.085f;
  Registry.Add(Id, MoveTemp(Figure));
}
