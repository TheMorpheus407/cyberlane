#include "client/shop/scalingChoices.h"

#include "sim/programs/scaling.h"
#include "sim/shop/index.h"

namespace cl::client {

static base::Map<sim::BodyScaleKey, base::Ref<sim::StatMeta>> bodyStats();

static base::Map<sim::BodyScaleKey, base::Ref<sim::StatMeta>> bodyStats() {
  static thread_local const auto value = [] {
    const base::Map<sim::BodyScaleKey, base::Ref<sim::StatMeta>> map;
    for (const auto& stat : sim::BODY_SCALE_STATS()) {
      map.set(stat->key, sim::DEFAULT_CATALOGUE()->stats[stat->augmentId]);
    }
    return map;
  }();
  return value;
}

base::Array<base::Ref<ProgramStepRowViewScalingGroups>> scalingChoices(base::Array<base::Ref<ProgramStepRowView>> rows, std::string query) {
  const base::Map<std::string, base::Array<base::Ref<ProgramStepRowView>>> groups;
  const auto needle = base::toLowerCase(base::trim(query));
  for (const auto& row : rows) {
    const auto offer = row->pair->up ? row->pair->up : row->pair->down;
    const auto key = offer ? offer->scaleStat : base::none;
    const auto stat = key.has() && *key != sim::ScaleKey::perStack && *key != sim::ScaleKey::perMetre
                          ? bodyStats().get(*base::enumFrom<sim::BodyScaleKey>(base::str(*key)))
                          : base::none;
    const std::string group = stat ? base::str(stat->group) : "situational";
    if (!needle.empty() && !base::Array<base::Opt<std::string>>{stat ? base::Opt<std::string>(stat->label) : base::none, row->pair->label, group,
                                                                key.has() ? base::Opt<std::string>(base::str(*key)) : base::none}
                                .some([&](base::Opt<std::string> s) { return s.has() && base::includes(base::toLowerCase(*s), needle); }))
      continue;
    const auto bucket = groups.get(group).orElse({});
    bucket.push(row);
    groups.set(group, bucket);
  }
  const auto order =
      base::Set<std::string>::from(sim::DEFAULT_CATALOGUE()->stats.values().map([&](base::Ref<sim::StatMeta> s) { return base::str(s->group); }))
          .values()
          .toArray()
          .concat(base::Array<std::string>{"situational"});
  return order.flatMap([&](std::string label) {
    const auto items = groups.get(label);
    return items
               ? base::Array<base::Ref<ProgramStepRowViewScalingGroups>>{base::make<ProgramStepRowViewScalingGroups>(
                     {.label = label, .items = items->sort([&](base::Ref<ProgramStepRowView> a, base::Ref<ProgramStepRowView> b) {
                        return base::truthyOr(
                            double(a->pair->up && a->pair->up->dormantScale.orElse(false)) -
                                double(b->pair->up && b->pair->up->dormantScale.orElse(false)),
                            base::truthyOr((a->pair->up ? a->pair->up->price : base::Infinity) - (b->pair->up ? b->pair->up->price : base::Infinity),
                                           base::localeCompare(a->pair->label, b->pair->label)));
                      })})}
               : base::Array<base::Ref<ProgramStepRowViewScalingGroups>>{};
  });
}

}  // namespace cl::client
