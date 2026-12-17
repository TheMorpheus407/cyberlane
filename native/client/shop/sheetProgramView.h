// Pure view-model builder for an equipped Program or Passive Daemon: selectors, recharge sources,
// delivery parameters, expandable Effect rows with per-value stat scaling, tuning, and grouped additions.
#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/characterModel.h"
#include "client/shop/purchase.h"
#include "client/shop/sheetCopy.h"
#include "client/shop/sheetTypes.h"

namespace cl::client {

base::Ref<PipsView> computePips(double level, double maxLevel);

bool matchesQuery(std::string needle, base::Array<base::Opt<base::Null<std::string>>> fields = {});

template <typename T>
base::Array<T> pickMatches(base::Array<T> all, std::string needle, bool keepAllOnEmpty, base::Fn<bool(std::type_identity_t<T> x)> pred) {
  if (needle.empty()) return all.slice();
  const auto matched = all.filter(pred);
  return matched.length() > 0 ? matched : (keepAllOnEmpty ? all.slice() : base::Array<T>{});
}

base::Ref<RowNotice> noticeFor(std::string rowKey, base::Null<base::Ref<StepFeedback>> feedback, base::Null<base::Ref<RowError>> rowError);

CL_ENUM(GroupByFamilyResultActive, damage, control, protection, mobility, vision, summons, signature, conditions, other, all);

template <typename T>
struct GroupByFamilyResult {
  base::Array<base::Ref<FamilyGroupView<T>>> groups;
  base::Array<base::Ref<FamilyMeta>> families;
  GroupByFamilyResultActive active;

  friend void clEachField(auto&& object, auto&& visit)
    requires std::same_as<std::remove_cvref_t<decltype(object)>, GroupByFamilyResult>
  {
    CL_FOR_EACH(CL_FIELD_VISIT, groups, families, active)
  }
};

template <typename T>
base::Ref<GroupByFamilyResult<T>> groupByFamily(base::Array<T> items, std::string filterKey, base::Ref<SheetUiState> ui) {
  const base::Map<ShopFamily, base::Array<T>> buckets;
  for (const auto& item : items) {
    auto list = buckets.get(item->family);
    if (!list) {
      list = base::Array<T>{};
      buckets.set(item->family, *list);
    }
    (*list).push(item);
  }
  const base::Array<base::Ref<FamilyMeta>> families;
  const base::Array<base::Ref<FamilyGroupView<T>>> allGroups;
  for (const auto& fm : FAMILY_ORDER()) {
    const auto list = buckets.get(fm->id);
    if (!list || (*list).length() == 0) continue;
    families.push(fm);
    allGroups.push(base::make<FamilyGroupView<T>>({.id = fm->id, .label = fm->label, .shortLabel = fm->shortLabel, .items = *list}));
  }
  const auto requested = ui->familyFilter.get(filterKey).orElse(SheetUiStateFamilyFilter::all);
  const auto active = requested != SheetUiStateFamilyFilter::all && buckets.has(*base::enumFrom<ShopFamily>(base::str(requested)))
                          ? *base::enumFrom<GroupByFamilyResultActive>(base::str(requested))
                          : GroupByFamilyResultActive::all;
  return base::make<GroupByFamilyResult<T>>({
      .groups = active == GroupByFamilyResultActive::all ? allGroups : allGroups.filter([&](base::Ref<FamilyGroupView<T>> g) {
        return base::str(g->id) == base::str(active);
      }),
      .families = families,
      .active = active,
  });
}

base::Null<base::Ref<EquippedProgramView>> buildEquippedProgramView(base::Ref<CharacterModelResultSlots> slot, base::Null<double> slotIndex,
                                                                    base::Null<std::string> keyLabel, base::Ref<SheetUiState> ui, std::string needle,
                                                                    base::Null<base::Ref<StepFeedback>> feedback,
                                                                    base::Null<base::Ref<RowError>> rowError);

}  // namespace cl::client
