// The four presets as values of the twelve settings of the picture (settings/sheet.md section 4.2, the port's table;
// the browser's presets are Q/game/render/graphicsOptions.ts). This table is also what makes a setting one "of the
// picture": the window's mode, its resolution and vertical sync have no row, belong to no preset and never count
// for Custom.
#include "Algo/AllOf.h"
#include "CyberlaneSettingsSubsystem.h"

namespace Presets {
constexpr int32 Columns = static_cast<int32>(ECyberlanePreset::Custom);

struct FRow {
  FName Id;
  FName Values[Columns];  // Low, Medium, High, Ultra
};

/** Made once; the panel asks for the preset whenever it draws. */
const TArray<FRow>& Rows() {
  static const TArray<FRow> Table = {
      {TEXT("world.detail"), {TEXT("low"), TEXT("medium"), TEXT("high"), TEXT("ultra")}},
      {TEXT("world.textures"), {TEXT("low"), TEXT("medium"), TEXT("high"), TEXT("ultra")}},
      {TEXT("world.shadows"), {TEXT("off"), TEXT("low"), TEXT("high"), TEXT("ultra")}},
      {TEXT("world.light"), {TEXT("low"), TEXT("medium"), TEXT("high"), TEXT("ultra")}},
      {TEXT("fx.density"), {TEXT("low"), TEXT("medium"), TEXT("high"), TEXT("high")}},
      {TEXT("world.weather"), {TEXT("off"), TEXT("light"), TEXT("full"), TEXT("full")}},
      {TEXT("world.plants"), {TEXT("on"), TEXT("on"), TEXT("on"), TEXT("on")}},
      {TEXT("post.bloom"), {TEXT("off"), TEXT("on"), TEXT("on"), TEXT("on")}},
      {TEXT("post.grade"), {TEXT("off"), TEXT("on"), TEXT("on"), TEXT("on")}},
      {TEXT("post.antialias"), {TEXT("off"), TEXT("taa"), TEXT("tsr"), TEXT("tsr")}},
      {TEXT("display.scale"), {TEXT("75"), TEXT("100"), TEXT("100"), TEXT("100")}},
      {TEXT("display.frameLimit"), {TEXT("0"), TEXT("0"), TEXT("0"), TEXT("0")}},
  };
  return Table;
}
}  // namespace Presets

FName UCyberlaneSettingsSubsystem::PresetValue(ECyberlanePreset InPreset, FName Id) {
  const int32 Column = static_cast<int32>(InPreset);
  if (Column >= Presets::Columns) return NAME_None;
  const Presets::FRow* Row = Presets::Rows().FindByPredicate([Id](const Presets::FRow& Candidate) { return Candidate.Id == Id; });
  return Row ? Row->Values[Column] : NAME_None;
}

void UCyberlaneSettingsSubsystem::ChoosePreset(ECyberlanePreset InPreset) {
  const int32 Column = static_cast<int32>(InPreset);
  if (Column >= Presets::Columns) return;
  for (const Presets::FRow& Row : Presets::Rows()) ChosenValue.Add(Row.Id, Row.Values[Column]);
  Machine.By = ECyberlaneChosenBy::Player;
  Save();
  const FCyberlaneSettingRegistry& Registry = CyberlaneSettingRegistry();
  for (const Presets::FRow& Row : Presets::Rows()) {
    const FCyberlaneSettingEntry* Entry = Registry.Find(Row.Id);
    if (Entry && Entry->When == ECyberlaneApply::Now) Enforce(Row.Id);
  }
}

ECyberlanePreset UCyberlaneSettingsSubsystem::Preset() const {
  for (int32 Column = 0; Column < Presets::Columns; ++Column) {
    const bool bAll = Algo::AllOf(Presets::Rows(), [this, Column](const Presets::FRow& Row) { return ChosenValue.FindRef(Row.Id) == Row.Values[Column]; });
    if (bAll) return static_cast<ECyberlanePreset>(Column);
  }
  return ECyberlanePreset::Custom;
}
