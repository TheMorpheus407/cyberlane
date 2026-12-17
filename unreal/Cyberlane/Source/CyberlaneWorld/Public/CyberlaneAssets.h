// World mesh paths, lookup and detail tiers from docs/unreal/modules/World.md §3, line 93.
// Browser client references: none.
#pragma once

#include "CoreMinimal.h"
#include "client/view/types.h"

/** The imported mesh returned by the asset registry lookup. */
class UStaticMesh;

/** Delivered mesh detail tiers, ordered from coarsest to finest. */
enum class ECyberlaneTier : uint8 { Low, Medium, High, Ultra };

/** Access to imported world models. */
namespace CyberlaneAssets {
/**
 * Follow Build/import_world.py: join the last directory, file name and tier with underscores.
 * Replace each character other than a letter, digit or underscore in the asset name with an underscore.
 * For world/gen/buildings/bao at Ultra this gives /Game/World/buildings_bao_ultra.
 */
CYBERLANEWORLD_API FString ContentPath(cl::view::Text Model, ECyberlaneTier Tier);

/** Find the mesh by content path in the asset registry. Log "CYBERLANE asset missing: <path>" once per missing path. */
CYBERLANEWORLD_API UStaticMesh* FindMesh(const FString& Path);

/** The finest tier delivered for Model, capped by the world.detail setting of CyberlaneSettings. */
CYBERLANEWORLD_API ECyberlaneTier TierFor(cl::view::Text Model);
}  // namespace CyberlaneAssets
