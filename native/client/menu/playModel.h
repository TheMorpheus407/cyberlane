#pragma once

#include <string>

#include "base/base.h"
#include "protocol/messages.h"

namespace cl::client {

std::string modeLabel(std::string id);
std::string mapLabel(std::string id);

struct PlayModelDraft {
  std::string mode;
  std::string map;
};
CL_FIELDS(PlayModelDraft, mode, map);

struct PlayModelResultModes {
  std::string value;
  std::string label;
};
CL_FIELDS(PlayModelResultModes, value, label);

struct PlayModelResultMaps {
  std::string value;
  std::string label;
};
CL_FIELDS(PlayModelResultMaps, value, label);

struct PlayModelResultQuick {
  std::string mode;
  std::string map;
};
CL_FIELDS(PlayModelResultQuick, mode, map);

struct PlayModelResult {
  base::Array<base::Ref<PlayModelResultModes>> modes;
  base::Array<base::Ref<PlayModelResultMaps>> maps;
  std::string mode;
  std::string map;
  base::Null<base::Ref<PlayModelResultQuick>> quick;
};
CL_FIELDS(PlayModelResult, modes, maps, mode, map, quick);

base::Ref<PlayModelResult> playModel(base::Array<base::Ref<protocol::ModeInfo>> modes, base::Ref<PlayModelDraft> draft);

struct HomeState {
  std::string name;
  std::string code;
  bool signedIn;
  bool searching;
  bool displaced;
  bool hasProfile;
  std::string result;
};
CL_FIELDS(HomeState, name, code, signedIn, searching, displaced, hasProfile, result);

struct HomeModelResult {
  base::Ref<PlayModelResult> play;
  std::string name;
  std::string code;
  std::string identity;
  bool canQueue;
  bool searching;
  bool displaced;
  bool reconnectAccount;
  std::string result;
};
CL_FIELDS(HomeModelResult, play, name, code, identity, canQueue, searching, displaced, reconnectAccount, result);

base::Ref<HomeModelResult> homeModel(base::Ref<PlayModelResult> play, base::Ref<HomeState> state);

using HomeView = HomeModelResult;

}  // namespace cl::client
