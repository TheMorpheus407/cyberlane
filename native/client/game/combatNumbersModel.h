#pragma once

#include <string>

#include "base/base.h"
#include "client/game/hitFeedbackModel.h"

namespace cl::client {

CL_ENUM(NumberKind, basic, program, tick, crit, heal, shield);

struct Receipt {
  double target;
  base::Null<double> source;
  NumberKind kind;
  base::Opt<base::Null<std::string>> program = base::none;
  HitPriority priority;
  double amount;
  bool heavy;
  double x;
  double y;
  double h;
};
CL_FIELDS(Receipt, target, source, kind, program, priority, amount, heavy, x, y, h);

struct CombatLabel : Receipt {
  double id;
  double slot;
  double rank;
  double born;
  double updated;
  double end;
};
CL_FIELDS_EXTENDS(CombatLabel, Receipt, id, slot, rank, born, updated, end);

class CombatNumbers {
 public:
  const base::Array<base::Ref<CombatLabel>> labels = {};

 private:
  double sequence = 0;

 public:
  void expire(double now);
  void add(base::Ref<Receipt> hit, double now);
};

std::string numberText(base::Ref<CombatLabel> label);

}  // namespace cl::client
