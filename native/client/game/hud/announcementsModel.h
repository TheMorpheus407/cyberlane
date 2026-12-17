#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"

namespace cl::client {

struct Banner {
  std::string text;
  base::Null<sim::TeamName> team;
  double priority;
};
CL_FIELDS(Banner, text, team, priority);

struct AnnouncementQueueActive {
  base::Ref<Banner> banner;
  double until;
};
CL_FIELDS(AnnouncementQueueActive, banner, until);

struct AnnouncementQueue {
  base::Null<base::Ref<AnnouncementQueueActive>> active;
  base::Array<base::Ref<Banner>> waiting;
};
CL_FIELDS(AnnouncementQueue, active, waiting);

base::Ref<AnnouncementQueue> emptyAnnouncements();

base::Ref<AnnouncementQueue> advanceAnnouncements(base::Ref<AnnouncementQueue> queue, double now, base::Opt<base::Ref<Banner>> incoming = base::none);

base::Null<base::Ref<Banner>> structureBanner(base::Ref<sim::StructureView> structure, sim::StructureChange change, sim::TeamName own,
                                              bool firstNode);

struct CoreBannersResult {
  base::Array<sim::TeamName> open;
  base::Array<base::Ref<Banner>> banners;
};
CL_FIELDS(CoreBannersResult, open, banners);

base::Ref<CoreBannersResult> coreBanners(base::Null<base::Array<sim::TeamName>> previous, base::Array<base::Ref<sim::StructureView>> structures,
                                         sim::TeamName own);

struct ObjectiveBannerState {
  base::Null<base::Array<sim::TeamName>> openCores;
  base::Null<bool> firstNodeSeen;
};
CL_FIELDS(ObjectiveBannerState, openCores, firstNodeSeen);

struct ObjectiveBannersResultState {
  base::Array<sim::TeamName> openCores;
  bool firstNodeSeen;
};
CL_FIELDS(ObjectiveBannersResultState, openCores, firstNodeSeen);

struct ObjectiveBannersResult {
  base::Ref<ObjectiveBannersResultState> state;
  base::Array<base::Ref<Banner>> banners;
};
CL_FIELDS(ObjectiveBannersResult, state, banners);

base::Ref<ObjectiveBannersResult> objectiveBanners(base::Ref<ObjectiveBannerState> state, base::Ref<sim::PlayerView> view);

}  // namespace cl::client
