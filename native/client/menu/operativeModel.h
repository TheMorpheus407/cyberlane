#pragma once

#include <string>

#include "base/base.h"
#include "protocol/messages.h"
#include "sim/content/data.h"

namespace cl::client {

struct OperativeModelResultCardsOthers {
  sim::TeamName team;
  bool human;
  std::string name;
};
CL_FIELDS(OperativeModelResultCardsOthers, team, human, name);

struct OperativeModelResultCards {
  protocol::FigureId id;
  std::string name;
  std::string line;
  bool selected;
  base::Array<base::Ref<OperativeModelResultCardsOthers>> others;
};
CL_FIELDS(OperativeModelResultCards, id, name, line, selected, others);

struct OperativeModelResult {
  base::Array<base::Ref<OperativeModelResultCards>> cards;
  bool disabled;
  base::Ref<OperativeModelResultCards> featured;
};
CL_FIELDS(OperativeModelResult, cards, disabled, featured);

base::Ref<OperativeModelResult> operativeModel(base::Null<protocol::FigureId> selected, bool disabled,
                                               base::Array<base::Ref<protocol::SeatInfo>> seats = {}, base::Null<double> own = base::none);

using OperativeView = OperativeModelResult;

base::Opt<std::string> previewLine(protocol::FigureId id, base::Record<std::string> lines);

}  // namespace cl::client
