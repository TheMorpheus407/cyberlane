#include "client/game/hud/announcementsModel.h"

#include "client/game/hud/teamsModel.h"

namespace cl::client {

static bool isNode(base::Ref<sim::StructureView> structure);

base::Ref<AnnouncementQueue> emptyAnnouncements() {
  static thread_local const auto value = base::make<AnnouncementQueue>({.active = base::none, .waiting = {}});
  return value;
}

constexpr double HOLD_MS = 2850;
constexpr double MAX_WAITING = 5;

base::Ref<AnnouncementQueue> advanceAnnouncements(base::Ref<AnnouncementQueue> queue, double now, base::Opt<base::Ref<Banner>> incoming) {
  const auto active = queue->active && now < queue->active->until ? queue->active : base::none;
  auto waiting = queue->waiting;
  if (incoming && (!active || active->banner->text != incoming->text) &&
      !waiting.some([&](base::Ref<Banner> banner) { return banner->text == incoming->text; })) {
    waiting = waiting.concat(base::Array<base::Ref<Banner>>{*incoming})
                  .sort([](base::Ref<Banner> a, base::Ref<Banner> b) { return b->priority - a->priority; })
                  .slice(0, MAX_WAITING);
  }
  if (active)
    return active == queue->active && waiting == queue->waiting ? queue : base::make<AnnouncementQueue>({.active = active, .waiting = waiting});
  if (!base::truthy(waiting.length())) return emptyAnnouncements();
  return base::make<AnnouncementQueue>(
      {.active = base::make<AnnouncementQueueActive>({.banner = waiting[0], .until = now + HOLD_MS}), .waiting = waiting.slice(1)});
}

base::Null<base::Ref<Banner>> structureBanner(base::Ref<sim::StructureView> structure, sim::StructureChange change, sim::TeamName own,
                                              bool firstNode) {
  const auto team = structure->team;
  const std::string whose = team == own ? "Your" : "Enemy";
  if (structure->kind == "core" && change == sim::StructureChange::destroyed) return base::none;
  if (firstNode)
    return base::make<Banner>({.text = base::cat("First Node down · ", whose, " ", structureName(structure->kind)), .team = team, .priority = 2});
  const std::string verb = change == sim::StructureChange::destroyed || change == sim::StructureChange::down ? "down" : "back online";
  // Gate-down and its Core-open use the same priority to preserve their order in a busy queue.
  return base::make<Banner>({.text = base::cat(whose, " ", structureName(structure->kind), " ", verb),
                             .team = team,
                             .priority = structure->kind == "gate" && change == sim::StructureChange::down ? 3.0 : 1.0});
}

base::Ref<CoreBannersResult> coreBanners(base::Null<base::Array<sim::TeamName>> previous, base::Array<base::Ref<sim::StructureView>> structures,
                                         sim::TeamName own) {
  const auto open = structures
                        .filter([](base::Ref<sim::StructureView> structure) {
                          return structure->kind == "core" && structure->status == sim::StructureViewStatus::up && structure->vulnerable;
                        })
                        .map([](base::Ref<sim::StructureView> structure) { return structure->team; });
  const auto banners =
      previous == base::none
          ? base::Array<base::Ref<Banner>>{}
          : open.filter([&](sim::TeamName team) { return !previous->includes(team); }).map([&](sim::TeamName team) {
              return base::make<Banner>({.text = base::cat(team == own ? "Your" : "Enemy", " Core open"), .team = team, .priority = 3});
            });
  return base::make<CoreBannersResult>({.open = open, .banners = banners});
}

static bool isNode(base::Ref<sim::StructureView> structure) {
  return structure->kind == "outer" || structure->kind == "middle";
}

base::Ref<ObjectiveBannersResult> objectiveBanners(base::Ref<ObjectiveBannerState> state, base::Ref<sim::PlayerView> view) {
  const auto changes = view->events.filter([](sim::ViewEvent event) { return event.is<sim::ViewEventStructure>(); });
  const auto fresh = base::Set<double>::from(
      changes.filter([](sim::ViewEvent event) { return event.as<sim::ViewEventStructure>()->change == sim::StructureChange::destroyed; })
          .map([](sim::ViewEvent event) { return event.as<sim::ViewEventStructure>()->structure; }));
  bool firstNodeSeen = state->firstNodeSeen.has() ? *state->firstNodeSeen : view->structures.some([&](base::Ref<sim::StructureView> s) {
    return isNode(s) && s->status == sim::StructureViewStatus::destroyed && !fresh.has(s->id);
  });
  const base::Array<base::Ref<Banner>> banners{};
  for (const auto& event : changes) {
    const auto structure =
        view->structures.find([&](base::Ref<sim::StructureView> s) { return s->id == event.as<sim::ViewEventStructure>()->structure; });
    if (!structure) continue;
    const bool first = !firstNodeSeen && event.as<sim::ViewEventStructure>()->change == sim::StructureChange::destroyed && isNode(*structure);
    if (first) firstNodeSeen = true;
    const auto banner = structureBanner(*structure, event.as<sim::ViewEventStructure>()->change, view->team, first);
    if (banner) banners.push(*banner);
  }
  const auto cores = coreBanners(state->openCores, view->structures, view->team);
  return base::make<ObjectiveBannersResult>(
      {.state = base::make<ObjectiveBannersResultState>({.openCores = cores->open, .firstNodeSeen = firstNodeSeen}),
       .banners = banners.concat(cores->banners)});
}

}  // namespace cl::client
