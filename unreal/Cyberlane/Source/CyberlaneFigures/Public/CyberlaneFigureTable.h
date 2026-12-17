#pragma once
#include "CoreMinimal.h"

/** One clip of a delivered model: its imported sequence and what the model table says about it. */
struct FCyberlaneClipInfo {
  /** Object path of the animation sequence (Build/import_figures.py proved it against the delivered file). */
  FString Asset;
  bool bLoop = false;
  /** Seconds into the clip: fire, hit, cast, go, land, peak, down, snap (those the table gives). */
  TMap<FName, float> Markers;
  float FadeIn = 0.1f;
};

/** One delivered rigged model: an Operative, a unit or a structure. */
struct FCyberlaneModelInfo {
  FName Id;
  /** The leading skeletal mesh and the further pieces on the same skeleton (they follow its pose). */
  FString Mesh;
  TArray<FString> Parts;
  TMap<FName, FCyberlaneClipInfo> Clips;
  /** Operatives: the ground speed at which the run clip plants its feet. Units: the table's speed. */
  float RunSpeed = 4.3f;
  float Height = 2.f;
  /** Units and structures: the radius the model was authored with. */
  float Radius = 0.5f;

  const FCyberlaneClipInfo* Clip(FName Name) const { return Clips.Find(Name); }
};

/**
 * The models the Figures module draws with, read once from Content/Data/figures.json (written by
 * Build/write_figure_data.py from the import's catalogue and the delivered tables). The per-figure registrants
 * (Operatives/<Name>.cpp and so on) add what a table cannot hold; a model that has no registrant yet is drawn
 * from this table alone.
 */
class CYBERLANEFIGURES_API FCyberlaneFigureTable {
public:
  static const FCyberlaneFigureTable& Get();

  bool IsLoaded() const { return bLoaded; }
  /** By figure id ("halo"). */
  const FCyberlaneModelInfo* Operative(FName Figure) const { return Operatives.Find(Figure); }
  /** By the rules' subtype of a Drone or neutral ("melee", "hounds"); gives the browser client's scale and lift. */
  const FCyberlaneModelInfo* Unit(FName Subtype, float& OutScale, float& OutLift) const;
  /** By the rules' structure kind ("outer", "middle", "gate", "core"). */
  const FCyberlaneModelInfo* Structure(FName Kind) const;
  /** Every subtype of a Drone or neutral and every structure kind the table knows: what a match's loading brings in. */
  void UnitSubtypes(TArray<FName>& Out) const { UnitModel.GetKeys(Out); }
  void StructureKinds(TArray<FName>& Out) const { StructureModel.GetKeys(Out); }

private:
  FCyberlaneFigureTable();
  bool bLoaded = false;
  TMap<FName, FCyberlaneModelInfo> Operatives, Units, Structures;
  TMap<FName, FName> UnitModel, StructureModel;
  TMap<FName, float> UnitScale, UnitLift;
};
