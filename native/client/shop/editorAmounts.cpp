#include "client/shop/editorAmounts.h"

#include "client/shop/editorNumbers.h"
#include "client/shop/editorPrimitives.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/shop/scaling.h"

namespace cl::client {

base::Array<base::Ref<AmountPart>> AMOUNT_PARTS() {
  static thread_local const base::Array<base::Ref<AmountPart>> value =
      base::Array<base::Ref<AmountPart>>{base::make<AmountPart>({.key = "flat", .label = "Flat", .ratio = false})}
          .concat(sim::BODY_SCALE_STATS().map([](base::Ref<sim::BodyScaleStatSpec> stat) {
            const auto key = stat->key;
            const auto label = stat->label;
            return base::make<AmountPart>({.key = base::str(key), .label = label, .ratio = true});
          }))
          .concat(base::Array<base::Ref<AmountPart>>{base::make<AmountPart>({.key = "perStack", .label = "Per stack", .ratio = false}),
                                                     base::make<AmountPart>({.key = "perMetre", .label = "Per metre travelled", .ratio = false})});
  return value;
}

/** Largest value the compiler takes for one part of an amount: an engineering limit, amounts have no rule cap. */
double amountCap(std::string key) {
  return sim::amountPartCap(key);
}

/** The parts of an amount as numbers (missing and illegal parts are 0). */
base::Record<double> amountParts(base::Json v) {
  const base::Record<double> out{};
  for (const auto& p : AMOUNT_PARTS()) out.set(p->key, 0);
  if (isFiniteNumber(v)) {
    out.set("flat", base::max(0, v.asNumber()));
  } else if (isObject(v)) {
    for (const auto& p : AMOUNT_PARTS()) {
      if (isFiniteNumber(v[p->key])) out.set(p->key, base::max(0, v[p->key].asNumber()));
    }
  }
  return out;
}

/** The shortest plain form of an amount: a number if only the flat part is set, else the parts that are not 0. */
std::variant<double, base::Record<double>> amountValue(base::Record<double> parts) {
  bool scaled = false;
  for (const auto& p : AMOUNT_PARTS()) {
    if (p->key != "flat" && parts.get(p->key).orElse(0) != 0) scaled = true;
  }
  if (!scaled) return parts.get("flat").orElse(0);
  const base::Record<double> out{};
  for (const auto& p : AMOUNT_PARTS()) {
    if (parts.get(p->key).orElse(0) != 0) out.set(p->key, parts[p->key]);
  }
  return out;
}

/** "70 + 60% Compute" */
std::string amountSummary(base::Record<double> parts) {
  const base::Array<std::string> bits{};
  for (const auto& p : AMOUNT_PARTS()) {
    const double v = parts.get(p->key).orElse(0);
    if (p->key == "flat" || v == 0) continue;
    bits.push(p->ratio ? base::cat(tidy(v * 100), "% ", p->label) : base::cat(tidy(v), " ", base::toLowerCase(p->label)));
  }
  return bits.length() == 0 ? "" : base::cat(tidy(parts.get("flat").orElse(0)), " + ", bits.join(" + "));
}

}  // namespace cl::client
