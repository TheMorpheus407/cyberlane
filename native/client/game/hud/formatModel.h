#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

std::string formatClock(double seconds);

double fraction(double value, double maximum);

struct PlayerNameRoster {
  double seat;
  std::string name;
};
CL_FIELDS(PlayerNameRoster, seat, name);

std::string playerName(base::Array<base::Ref<PlayerNameRoster>> roster, double seat);

struct NumberFormat {
  base::Fn<std::string(double)> format;
};
CL_FIELDS(NumberFormat, format);

base::Ref<NumberFormat> numberFormat();

}  // namespace cl::client
