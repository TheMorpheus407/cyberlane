// Imported world mesh names and registry lookup, from World.md §3 (CyberlaneAssets).
// No corresponding browser file.
#include "CyberlaneAssets.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "CyberlaneSettingsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeLock.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneWorld, Log, All);

namespace {
constexpr uint8 Utf8PrefixMask = 0xc0;
constexpr uint8 Utf8ContinuationPrefix = 0x80;
constexpr const TCHAR* TierNames[] = {TEXT("low"), TEXT("medium"), TEXT("high"), TEXT("ultra")};

void LogMissing(const FString& Path) {
  static FCriticalSection Lock;
  static TSet<FString> Reported;
  FScopeLock Guard(&Lock);
  bool bAlreadyReported;
  Reported.Add(Path, &bAlreadyReported);
  if (!bAlreadyReported) {
    UE_LOG(LogCyberlaneWorld, Warning, TEXT("CYBERLANE asset missing: %s"), *Path);
  }
}
void FindMeshAssets(const FString& Path, TArray<FAssetData>& Found) {
  if (Path.Len() < NAME_SIZE && FPackageName::IsValidLongPackageName(Path)) {
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    FARFilter Filter;
    // The importer can put a GLB's mesh packages in subdirectories of its content path.
    Filter.PackagePaths.Add(FName(*Path));
    Filter.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
    Filter.bRecursivePaths = true;
    Registry.GetAssets(Filter, Found);
    if (Found.IsEmpty()) {
      Filter.PackagePaths.Reset();
      Filter.PackageNames.Add(FName(*Path));
      Registry.GetAssets(Filter, Found);
    }
  }
}
}  // namespace

FString CyberlaneAssets::ContentPath(cl::view::Text Model, ECyberlaneTier Tier) {
  const auto Separator = Model.rfind('/');
  if (Separator != Model.npos && Separator > 0) {
    const auto ParentSeparator = Model.rfind('/', Separator - 1);
    if (ParentSeparator != Model.npos) {
      Model.remove_prefix(ParentSeparator + 1);
    }
  }

  const int32 TierIndex = static_cast<int32>(Tier);
  if (Model.empty() || Model.back() == '/' || TierIndex >= UE_ARRAY_COUNT(TierNames)) {
    return {};
  }

  FString Path(TEXT("/Game/World/"));
  for (const unsigned char Byte : Model) {
    // The importer replaces each non-ASCII code point once, including the directory separator.
    if ((Byte & Utf8PrefixMask) == Utf8ContinuationPrefix) continue;
    const bool bLetter = (Byte >= 'A' && Byte <= 'Z') || (Byte >= 'a' && Byte <= 'z');
    const bool bDigit = Byte >= '0' && Byte <= '9';
    Path.AppendChar(bLetter || bDigit ? static_cast<TCHAR>(Byte) : TEXT('_'));
  }
  Path.AppendChar(TEXT('_'));
  Path += TierNames[TierIndex];
  return Path;
}

UStaticMesh* CyberlaneAssets::FindMesh(const FString& Path) {
  TArray<FAssetData> Found;
  FindMeshAssets(Path, Found);
  Found.Sort([](const FAssetData& A, const FAssetData& B) {
    if (A.PackageName == B.PackageName) return A.AssetName.LexicalLess(B.AssetName);
    return A.PackageName.LexicalLess(B.PackageName);
  });
  for (const FAssetData& Asset : Found) {
    if (UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset())) return Mesh;
  }

  LogMissing(Path);
  return nullptr;
}

ECyberlaneTier CyberlaneAssets::TierFor(cl::view::Text Model) {
  UWorld* World = GWorld;
  UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
  const auto* Settings = UGameInstance::GetSubsystem<UCyberlaneSettingsSubsystem>(GameInstance);
  if (!Settings) return ECyberlaneTier::Low;

  static const FName WorldDetail(TEXT("world.detail"));
  const int32 Cap = Settings->Level(WorldDetail);
  for (int32 Index = Cap; Index >= static_cast<int32>(ECyberlaneTier::Low); --Index) {
    const auto Tier = static_cast<ECyberlaneTier>(Index);
    TArray<FAssetData> Found;
    FindMeshAssets(ContentPath(Model, Tier), Found);
    if (!Found.IsEmpty()) return Tier;
  }
  return ECyberlaneTier::Low;
}
