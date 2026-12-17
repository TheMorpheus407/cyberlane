// Reads Content/Data/figures.json once (Build/write_figure_data.py writes it; its header describes the form).
#include "CyberlaneFigureTable.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneFigureTable, Log, All);

static void ReadModels(const TSharedPtr<FJsonObject>& Root, const TCHAR* Field, TMap<FName, FCyberlaneModelInfo>& Out) {
  const TSharedPtr<FJsonObject>* Models;
  if (!Root->TryGetObjectField(Field, Models)) return;
  for (const auto& Pair : (*Models)->Values) {
    const TSharedPtr<FJsonObject>* M;
    if (!Pair.Value->TryGetObject(M)) continue;
    FCyberlaneModelInfo Info;
    Info.Id = FName(*Pair.Key);
    Info.Mesh = (*M)->GetStringField(TEXT("mesh"));
    const TArray<TSharedPtr<FJsonValue>>* Parts;
    if ((*M)->TryGetArrayField(TEXT("parts"), Parts))
      for (const TSharedPtr<FJsonValue>& P : *Parts) Info.Parts.Add(P->AsString());
    double Number = 0;
    if ((*M)->TryGetNumberField(TEXT("runSpeed"), Number)) Info.RunSpeed = Number;
    else if ((*M)->TryGetNumberField(TEXT("speed"), Number)) Info.RunSpeed = Number;
    if ((*M)->TryGetNumberField(TEXT("height"), Number)) Info.Height = Number;
    if ((*M)->TryGetNumberField(TEXT("radius"), Number)) Info.Radius = Number;
    const TSharedPtr<FJsonObject>* Clips;
    if ((*M)->TryGetObjectField(TEXT("clips"), Clips)) {
      for (const auto& ClipPair : (*Clips)->Values) {
        const TSharedPtr<FJsonObject>* C;
        if (!ClipPair.Value->TryGetObject(C)) continue;
        FCyberlaneClipInfo Clip;
        Clip.Asset = (*C)->GetStringField(TEXT("asset"));
        (*C)->TryGetBoolField(TEXT("loop"), Clip.bLoop);
        if ((*C)->TryGetNumberField(TEXT("fadeIn"), Number)) Clip.FadeIn = Number;
        const TSharedPtr<FJsonObject>* Markers;
        if ((*C)->TryGetObjectField(TEXT("markers"), Markers))
          for (const auto& Marker : (*Markers)->Values) Clip.Markers.Add(FName(*Marker.Key), Marker.Value->AsNumber());
        Info.Clips.Add(FName(*ClipPair.Key), MoveTemp(Clip));
      }
    }
    Out.Add(Info.Id, MoveTemp(Info));
  }
}

template <typename TValue, typename TRead>
static void ReadMap(const TSharedPtr<FJsonObject>& Root, const TCHAR* Field, TMap<FName, TValue>& Out, TRead Read) {
  const TSharedPtr<FJsonObject>* Object;
  if (!Root->TryGetObjectField(Field, Object)) return;
  for (const auto& Pair : (*Object)->Values) Out.Add(FName(*Pair.Key), Read(Pair.Value));
}

FCyberlaneFigureTable::FCyberlaneFigureTable() {
  const FString Path = FPaths::ProjectContentDir() / TEXT("Data/figures.json");
  FString Text;
  TSharedPtr<FJsonObject> Root;
  if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) {
    UE_LOG(LogCyberlaneFigureTable, Error, TEXT("CYBERLANE figure data missing or unreadable: %s (Build/write_figure_data.py writes it)"), *Path);
    return;
  }
  ReadModels(Root, TEXT("operatives"), Operatives);
  ReadModels(Root, TEXT("units"), Units);
  ReadModels(Root, TEXT("structures"), Structures);
  ReadMap(Root, TEXT("unitModel"), UnitModel, [](const TSharedPtr<FJsonValue>& V) { return FName(*V->AsString()); });
  ReadMap(Root, TEXT("structureModel"), StructureModel, [](const TSharedPtr<FJsonValue>& V) { return FName(*V->AsString()); });
  ReadMap(Root, TEXT("unitScale"), UnitScale, [](const TSharedPtr<FJsonValue>& V) { return float(V->AsNumber()); });
  ReadMap(Root, TEXT("unitLift"), UnitLift, [](const TSharedPtr<FJsonValue>& V) { return float(V->AsNumber()); });
  bLoaded = true;
  UE_LOG(LogCyberlaneFigureTable, Display, TEXT("CYBERLANE figure data: %d operatives, %d units, %d structures"), Operatives.Num(), Units.Num(), Structures.Num());
}

const FCyberlaneFigureTable& FCyberlaneFigureTable::Get() {
  static const FCyberlaneFigureTable Table;
  return Table;
}

const FCyberlaneModelInfo* FCyberlaneFigureTable::Unit(FName Subtype, float& OutScale, float& OutLift) const {
  const FName* Model = UnitModel.Find(Subtype);
  if (!Model) return nullptr;
  const float* Scale = UnitScale.Find(Subtype);
  const float* Lift = UnitLift.Find(Subtype);
  OutScale = Scale ? *Scale : 1.f;
  OutLift = Lift ? *Lift : 0.f;
  return Units.Find(*Model);
}

const FCyberlaneModelInfo* FCyberlaneFigureTable::Structure(FName Kind) const {
  const FName* Model = StructureModel.Find(Kind);
  return Model ? Structures.Find(*Model) : nullptr;
}
