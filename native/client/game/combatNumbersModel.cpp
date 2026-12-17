#include "client/game/combatNumbersModel.h"

namespace cl::client {

static double rankOf(base::Ref<Receipt> r);

static double rankOf(base::Ref<Receipt> r) {
  return base::Record<double, HitPriority>{
             {HitPriority::ambient, 0}, {HitPriority::observed, 2}, {HitPriority::personal, 12}, {HitPriority::danger, 12}}[r->priority] +
         (r->heavy ? 3 : 0) + base::Record<double, NumberKind>{{NumberKind::tick, 0},   {NumberKind::basic, 1},   {NumberKind::heal, 2},
                                                               {NumberKind::shield, 2}, {NumberKind::program, 3}, {NumberKind::crit, 4}}[r->kind];
}

void CombatNumbers::expire(double now) {
  for (double i = labels.length() - 1; i >= 0; i--) {
    if (labels[i]->end <= now) labels.splice(i, 1);
  }
}

void CombatNumbers::add(base::Ref<Receipt> hit, double now) {
  if (hit->amount <= 0 || hit->priority == HitPriority::ambient) return;
  expire(now);
  if (hit->program.has() && hit->program->has() && !(*hit->program)->empty() &&
      (hit->priority == HitPriority::personal || hit->priority == HitPriority::observed)) {
    // Two Operatives can cast the same program on the same target inside one label lifetime.
    // Keep the personal receipt legible when the displayed program and amount coincide.
    for (double i = labels.length() - 1; i >= 0; i--) {
      const auto label = labels[i];
      if (label->target != hit->target || label->program != hit->program || label->kind != hit->kind ||
          base::round(label->amount) != base::round(hit->amount))
        continue;
      if (label->priority == HitPriority::personal && hit->priority == HitPriority::observed) return;
      if (label->priority == HitPriority::observed && hit->priority == HitPriority::personal) labels.splice(i, 1);
    }
  }
  const auto local = labels.filter([&](base::Ref<CombatLabel> label) { return label->target == hit->target; });
  const auto repeat = local.find([&](base::Ref<CombatLabel> label) {
    return now - label->updated <= 120 && label->kind == hit->kind && label->source == hit->source && label->program == hit->program &&
           label->heavy == hit->heavy;
  });
  const double rank = rankOf(hit);
  const double end = now + (rank >= 8 ? 780 : rank >= 5 ? 650 : 450);
  if (repeat) {
    repeat->amount += hit->amount;
    repeat->x = hit->x;
    repeat->y = hit->y;
    repeat->h = hit->h;
    repeat->updated = now;
    repeat->end = end;
    return;
  }
  const bool personal = hit->priority == HitPriority::personal || hit->priority == HitPriority::danger;
  const auto pool = local.length() >= 2 ? local : labels.length() >= 24 ? labels : base::Array<base::Ref<CombatLabel>>{};
  if (!personal && base::truthy(pool.length())) {
    const auto observed = pool.filter([](base::Ref<CombatLabel> label) { return label->priority == HitPriority::observed; });
    const auto weakest =
        observed.sort([](base::Ref<CombatLabel> a, base::Ref<CombatLabel> b) { return base::truthyOr(a->rank - b->rank, a->updated - b->updated); })
            .get(0);
    if (!weakest || weakest->rank > rank) return;
    labels.splice(labels.indexOf(*weakest), 1);
  }
  double slot = 0;
  while (labels.some([&](base::Ref<CombatLabel> label) { return label->target == hit->target && label->slot == slot; })) slot++;
  labels.push(base::make<CombatLabel>({*hit, ++sequence, slot, rank, now, now, end}));
}

std::string numberText(base::Ref<CombatLabel> label) {
  const auto prefix = base::Record<std::string, NumberKind>{{NumberKind::basic, ""}, {NumberKind::tick, "·"},   {NumberKind::program, "◆"},
                                                            {NumberKind::crit, "✦"}, {NumberKind::shield, "⬡"}, {NumberKind::heal, "+"}}[label->kind];
  const std::string sign = label->priority == HitPriority::danger && label->kind != NumberKind::heal ? "−" : "";
  return base::cat(prefix, sign, base::max(1, base::round(label->amount)));
}

}  // namespace cl::client
