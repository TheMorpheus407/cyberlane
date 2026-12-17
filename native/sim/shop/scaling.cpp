// Pure scaling utilities: normalising Amount parts, universal parameter scaling steps, evaluating against
// standing stats, and formatting readable breakdowns such as "20 + 50% Weapon power = 45" or
// "3 s + 0.1 s per m Attack range = 3.6 s" for shops, tooltips, and Lua scripts.
#include "sim/shop/scaling.h"

#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/shop/types.h"

namespace cl::sim {

static base::Array<double> NICE_STEPS();
static std::string fmtPctTrim(double v);
static std::string fmtParamVal(double v, std::string unit, bool precise = false);
static std::string formatAmountTerm(base::Ref<AmountPartSpec> spec, double coeff);
static std::string labelForValue(std::string blockId, std::string key, ParamSpec ps, base::Opt<base::Ref<CatalogueData>> data = base::none);

base::Array<base::Ref<AmountPartSpec>> AMOUNT_PART_SPECS() {
  static thread_local const auto value = AMOUNT_KEYS().map([](std::string key) {
    if (key == "flat") return base::make<AmountPartSpec>({.key = key, .label = "Flat", .ratio = false, .bodyStat = false, .unit = ""});
    if (key == "perStack") return base::make<AmountPartSpec>({.key = key, .label = "Per stack", .ratio = false, .bodyStat = false, .unit = ""});
    if (key == "perMetre") return base::make<AmountPartSpec>({.key = key, .label = "Per metre", .ratio = false, .bodyStat = false, .unit = ""});
    const auto s = BODY_SCALE_MAP()[*base::enumFrom<BodyScaleKey>(key)];
    return base::make<AmountPartSpec>({.key = key, .label = s->label, .ratio = s->dim == StatDimension::points, .bodyStat = true, .unit = s->unit});
  });
  return value;
}

static base::Array<double> NICE_STEPS() {
  static thread_local const base::Array<double> value = {
      0.00001, 0.00002, 0.00005, 0.0001, 0.0002, 0.0005, 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1,  0.2,
      0.5,     1,       2,       5,      10,     20,     50,    100,   200,   500,  1000, 2000, 5000,
  };
  return value;
}

/** Removes binary floating-point noise deterministically without forbidden Math methods. */
double tidyNumber(double v) {
  const double r = base::round(v * 1000000) / 1000000;
  return r == 0 ? 0 : r;
}

/** Formats a number to at most two decimal places with trailing zeros trimmed. */
std::string fmtNum(double v) {
  const double r = base::round(v * 100) / 100;
  return r == 0 ? "0" : base::str(r);
}

/** Formats a number to at most four decimal places with trailing zeros trimmed (for small scaling coefficients). */
std::string fmtTrim(double v) {
  const double r = base::round(v * 10000) / 10000;
  return r == 0 ? "0" : base::str(r);
}

/** Formats a ratio as a percentage ("50%", "2.5%"). */
std::string fmtPct(double v) {
  return base::cat(fmtNum(v * 100), "%");
}

static std::string fmtPctTrim(double v) {
  return base::cat(fmtTrim(v * 100), "%");
}

static std::string fmtParamVal(double v, std::string unit, bool precise) {
  const base::Fn<std::string(double)> f = precise ? fmtTrim : fmtNum;
  if (base::startsWith(unit, "share")) return base::cat(f(v * 100), "%", base::slice(unit, 5));
  if (unit == "degrees") return base::cat(f(v), "°");
  return !unit.empty() ? base::cat(f(v), " ", unit) : f(v);
}

/** Compiler upper bound for a single part of an Amount parameter. */
double amountPartCap(std::string key) {
  return amountPartMax(key);
}

/** Normalises a raw number or object into a complete Amount record. */
base::Ref<Amount> amountPartsOf(base::Json raw) {
  const auto out = emptyAmount();
  if (raw.isNumber() && raw.asNumber() == raw.asNumber() && raw.asNumber() != base::Infinity && raw.asNumber() != -base::Infinity) {
    out->flat = base::max(0, raw.asNumber());
    return out;
  }
  if (raw.isObject()) {
    const auto src = raw.asObject();
    for (const auto& key : AMOUNT_KEYS()) {
      const auto x = src.get(key).orElse(base::Json{});
      if (x.isNumber() && x.asNumber() == x.asNumber() && x.asNumber() != base::Infinity && x.asNumber() != -base::Infinity)
        base::setField(out, key, base::max(0, x.asNumber()));
    }
  }
  return out;
}

/** Shortest valid JSON representation of an Amount (plain number if unscaled, object of non-zero parts otherwise). */
std::variant<double, base::Record<double>> compactAmount(base::Ref<Amount> parts) {
  bool hasExtra = false;
  for (const auto& key : AMOUNT_KEYS()) {
    if (key != "flat" && base::field<double>(parts, key) != 0) hasExtra = true;
  }
  if (!hasExtra) return tidyNumber(parts->flat);
  const base::Record<double> out{};
  for (const auto& key : AMOUNT_KEYS()) {
    const double v = tidyNumber(base::field<double>(parts, key));
    if (v != 0) out.set(key, v);
  }
  return out;
}

/** Formats one Amount scaling term cleanly ("30% Weapon power", "2 per /s Fire rate", "5 per stack"). */
std::string formatAmountPartShort(base::Ref<AmountPartSpec> spec, double coeff) {
  if (spec->ratio) return fmtPct(coeff);
  if (coeff == 0) return "0";
  if (spec->bodyStat && !spec->unit.empty()) return base::cat(fmtTrim(coeff), " per ", spec->unit);
  return fmtNum(coeff);
}

static std::string formatAmountTerm(base::Ref<AmountPartSpec> spec, double coeff) {
  if (spec->ratio) return base::cat(fmtPct(coeff), " ", spec->label);
  if (spec->bodyStat && !spec->unit.empty()) return base::cat(fmtTrim(coeff), " per ", spec->unit, " ", spec->label);
  return base::cat(fmtNum(coeff), " ", base::toLowerCase(spec->label));
}

/** True when a numeric parameter and a body stat share the same physical dimension (shown as a percentage ratio). */
bool isSameDimScale(std::string paramUnit, base::Ref<BodyScaleStatSpec> statSpec) {
  if ((paramUnit == "points" || paramUnit == "Integrity" || paramUnit == "damage") && statSpec->dim == StatDimension::points) return true;
  if (paramUnit == "m" && statSpec->dim == StatDimension::length) return true;
  if (paramUnit == "m/s" && statSpec->dim == StatDimension::speed) return true;
  if (paramUnit == "/s" && statSpec->dim == StatDimension::rate) return true;
  return false;
}

/** Short coefficient label for a numeric-parameter scaling step's `before`/`after` fields ("0%", "10%", "0.1 s per m"). */
std::string formatScaleShort(double coeff, std::string paramUnit, base::Ref<BodyScaleStatSpec> statSpec) {
  if (isSameDimScale(paramUnit, statSpec)) return coeff == 0 ? "0%" : fmtPctTrim(coeff);
  if (coeff == 0) return "0";
  if (statSpec->dim == StatDimension::points) return base::cat(fmtParamVal(coeff * 100, paramUnit, true), " per 100");
  return base::cat(fmtParamVal(coeff, paramUnit, true), " per ", statSpec->unit);
}

/** Full scaling term for a numeric-parameter breakdown ("10% Attack range", "0.1 s per m Attack range", "5% per 100 Compute"). */
std::string formatScaleTerm(double coeff, std::string paramUnit, base::Ref<BodyScaleStatSpec> statSpec) {
  if (isSameDimScale(paramUnit, statSpec)) return base::cat(fmtPctTrim(coeff), " ", statSpec->label);
  if (statSpec->dim == StatDimension::points) return base::cat(fmtParamVal(coeff * 100, paramUnit, true), " per 100 ", statSpec->label);
  return base::cat(fmtParamVal(coeff, paramUnit, true), " per ", statSpec->unit, " ", statSpec->label);
}

/** Picks a clean, dimensionally sensible catalogue step size for scaling `blockId.key` from `statKey`. */
double paramScaleStep(std::string blockId, std::string key, base::Ref<ParamSpecNumber> ps, base::Record<base::Json> p, BodyScaleKey statKey,
                      base::Opt<double> paramStep) {
  const double cap = scaledParamCap(blockId, key, ps, p);
  const double span = base::max(1e-6, cap - ps->min);
  const double ref = BODY_SCALE_MAP()[statKey]->ref;
  const double maxCoeff = scaleCoeffMax(blockId, key, ps, statKey, p);
  const double targetAtRef = base::max(span * 0.03, paramStep.orElse(span * 0.05) * 0.4);
  const double raw = targetAtRef / base::max(0.1, ref);
  double chosen = NICE_STEPS()[NICE_STEPS().length() - 1];
  for (double i = 0; i < NICE_STEPS().length(); i++) {
    if (NICE_STEPS()[i] >= raw) {
      chosen = NICE_STEPS()[i];
      break;
    }
  }
  return base::min(maxCoeff, chosen);
}

/**
 * Evaluates an Amount against standing stats and formats it for display:
 * e.g. `{ flat: 20, weaponPower: 0.5 }` at 50 Weapon power -> `"20 + 50% Weapon power = 45"`,
 * or `{ flat: 12, fireRate: 2, attackRange: 0.5 }` -> `"12 + 2 per /s Fire rate + 0.5 per m Attack range = 17"`.
 */
base::Ref<AmountBreakdown> describeAmount(base::Json raw, base::Ref<Standing> standing, double max) {
  const auto a = amountPartsOf(raw);
  const base::Array<base::Ref<AmountTermView>> terms{};
  double scaledRaw = 0;
  bool hasStatScaling = false;
  for (const auto& part : AMOUNT_PART_SPECS()) {
    if (part->key == "flat") continue;
    const double coeff = base::field<double>(a, part->key);
    if (coeff == 0) continue;
    const auto key = *base::enumFrom<AmountScaleKey>(part->key);
    const double statValue = part->bodyStat ? readStandingStat(standing, *base::enumFrom<BodyScaleKey>(base::str(key))) : 0;
    const double contribution = part->bodyStat ? coeff * statValue : 0;
    if (part->bodyStat) {
      scaledRaw += contribution;
      hasStatScaling = true;
    }
    const auto unitText = formatAmountTerm(part, coeff);
    terms.push(base::make<AmountTermView>({.key = key,
                                           .label = part->label,
                                           .coefficient = coeff,
                                           .ratio = part->ratio,
                                           .unitText = unitText,
                                           .statValue = statValue,
                                           .contribution = contribution}));
  }
  const double statTotal = a->flat + capAmountScaled(a, scaledRaw, max);
  const base::Array<std::string> bits{};
  if (a->flat > 0 || terms.length() == 0) bits.push(fmtNum(a->flat));
  for (const auto& t : terms) bits.push(t->unitText.has() ? *t->unitText : base::cat(fmtNum(t->coefficient), " ", base::toLowerCase(t->label)));
  const auto expr = bits.join(" + ");
  const auto text = hasStatScaling ? base::cat(expr, " = ", fmtNum(statTotal)) : expr;
  return base::make<AmountBreakdown>({.flat = a->flat, .terms = terms, .total = tidyNumber(statTotal), .hasScaling = hasStatScaling, .text = text});
}

/** Evaluates any valued parameter (Amount or scalable numeric parameter) against standing stats into a unified ValueBreakdown. */
base::Ref<ValueBreakdown> describeValue(std::string blockId, std::string key, ParamSpec ps, base::Record<base::Json> p,
                                        base::Opt<NodeScaleMap> scales, base::Ref<Standing> standing) {
  if (const auto psAmount = ps.tryAs<ParamSpecAmount>()) {
    const auto ab = describeAmount(p.get(key).orElse(base::Json{}), standing, psAmount->max);
    const std::string unit = blockId == "dmg.dot" ? "/s" : "";
    const auto terms = ab->terms.map([&](base::Ref<AmountTermView> t) {
      return base::make<ValueTermView>({
          .key = t->key,
          .label = t->label,
          .coefficient = t->coefficient,
          .unitText = t->unitText.has() ? *t->unitText : base::cat(fmtNum(t->coefficient), " ", base::toLowerCase(t->label)),
          .statValue = t->statValue,
          .statUnit = t->key == ScaleKey::perStack || t->key == ScaleKey::perMetre
                          ? ""
                          : BODY_SCALE_MAP()[*base::enumFrom<BodyScaleKey>(base::str(t->key))]->unit,
          .contribution = tidyNumber(t->contribution),
      });
    });
    const auto baseText = !unit.empty() ? base::cat(fmtNum(ab->flat), unit) : fmtNum(ab->flat);
    const base::Array<std::string> bits{};
    if (ab->flat > 0 || terms.length() == 0) bits.push(baseText);
    for (const auto& t : terms) bits.push(t->unitText);
    const auto expr = bits.join(" + ");
    const auto totalText = !unit.empty() ? base::cat(fmtNum(ab->total), unit) : fmtNum(ab->total);
    const auto text = ab->hasScaling ? base::cat(expr, " = ", totalText) : expr;
    return base::make<ValueBreakdown>({.base_ = ab->flat,
                                       .unit = unit,
                                       .terms = terms,
                                       .unclamped = ab->total,
                                       .total = ab->total,
                                       .max = psAmount->max,
                                       .capped = false,
                                       .hasScaling = ab->hasScaling,
                                       .text = text});
  }
  if (!ps.is<ParamSpecNumber>()) {
    return base::make<ValueBreakdown>(
        {.base_ = 0, .unit = "", .terms = {}, .unclamped = 0, .total = 0, .max = 0, .capped = false, .hasScaling = false, .text = ""});
  }
  const auto psNumber = ps.as<ParamSpecNumber>();
  const double base_ = p.get(key).orElse(base::Json{}).isNumber() ? p[key].asNumber() : psNumber->def.orElse(psNumber->min);
  const double cap = scaledParamCap(blockId, key, psNumber, p, base_);
  const base::Opt<base::Record<double, BodyScaleKey>> scaleEntry = scales ? scales->get(key) : base::none;
  const base::Array<base::Ref<ValueTermView>> terms{};
  double sum = base_;
  if (scaleEntry) {
    for (double i = 0; i < BODY_SCALE_STATS().length(); i++) {
      const auto s = BODY_SCALE_STATS()[i];
      const auto coeff = scaleEntry->get(s->key);
      if (!coeff.has() || *coeff <= 0) continue;
      const double statValue = readStandingStat(standing, s->key);
      const double contribution = *coeff * statValue;
      sum += contribution;
      terms.push(base::make<ValueTermView>({
          .key = *base::enumFrom<ScaleKey>(base::str(s->key)),
          .label = s->label,
          .coefficient = *coeff,
          .unitText = formatScaleTerm(*coeff, psNumber->unit, s),
          .statValue = statValue,
          .statUnit = s->unit,
          .contribution = tidyNumber(contribution),
      }));
    }
  }
  const double unclamped = tidyNumber(sum);
  double total = base::min(cap, base::max(psNumber->min, unclamped));
  if (psNumber->integer.orElse(false)) total = base::round(total);
  total = tidyNumber(total);
  const bool capped = unclamped > cap + 1e-9;
  const auto baseText = fmtParamVal(base_, psNumber->unit);
  const bool hasScaling = terms.length() > 0;
  auto text = baseText;
  if (hasScaling) {
    const auto expr = base::cat(baseText, " + ", terms.map([&](base::Ref<ValueTermView> t) { return t->unitText; }).join(" + "));
    text = base::cat(expr, " = ", fmtParamVal(total, psNumber->unit), capped ? " (max)" : "");
  }
  return base::make<ValueBreakdown>({.base_ = base_,
                                     .unit = psNumber->unit,
                                     .terms = terms,
                                     .unclamped = unclamped,
                                     .total = total,
                                     .max = cap,
                                     .capped = capped,
                                     .hasScaling = hasScaling,
                                     .text = text});
}

static std::string labelForValue(std::string blockId, std::string key, ParamSpec ps, base::Opt<base::Ref<CatalogueData>> data) {
  if (ps.is<ParamSpecAmount>()) {
    if (blockId == "dmg.direct") return "Damage";
    if (blockId == "dmg.dot") return "Damage/s";
    if (blockId == "def.heal") return "Heal";
    if (blockId == "def.shield") return "Shield";
    return key == "damage" ? "Damage" : "Amount";
  }
  const auto step = data ? data->paramSteps.get(base::cat(blockId, ".", key)) : base::none;
  const auto known = step ? step->label : "";
  if (!known.empty()) return known;
  const auto spaced =
      base::trim(base::toLowerCase(base::RegExp("([a-z0-9])([A-Z])", "g").replace(base::RegExp("_", "g").replace(key, " "), "$1 $2")));
  return base::toUpperCase(base::charAt(spaced, 0)) + base::slice(spaced, 1);
}

/** Collects resolved Amount breakdowns for every Amount parameter in a compiled Program. */
base::Array<base::Ref<ProgramAmountView>> programAmounts(base::Ref<CompiledProgram> prog, base::Ref<Standing> standing) {
  const base::Array<base::Ref<ProgramAmountView>> out{};
  for (const auto& n : prog->nodes) {
    for (const auto& param : n->spec->params.keys()) {
      if (!n->spec->params[param].is<ParamSpecAmount>()) continue;
      out.push(base::make<ProgramAmountView>(
          {.path = n->path, .block = n->block, .param = param, .breakdown = describeAmount(n->p.get(param).orElse(base::Json{}), standing)}));
    }
  }
  return out;
}

/** Collects resolved ValueBreakdowns for every Amount and scalable numeric parameter in a compiled Program. */
base::Array<base::Ref<ProgramValueView>> programValues(base::Ref<CompiledProgram> prog, base::Ref<Standing> standing,
                                                       base::Opt<base::Ref<CatalogueData>> data) {
  const base::Array<base::Ref<ProgramValueView>> out{};
  for (const auto& n : prog->nodes) {
    const bool inHeld = (base::startsWith(n->path, "root.standing[") || base::startsWith(n->path, "root.while[")) && n->chain.indexOf("wld.zone") < 0;
    for (const auto& param : n->spec->params.keys()) {
      const auto ps = n->spec->params[param];
      if (ps.is<ParamSpecAmount>()) {  // NOLINT(bugprone-branch-clone)
        out.push(base::make<ProgramValueView>({.path = n->path,
                                               .block = n->block,
                                               .param = param,
                                               .label = labelForValue(n->block, param, ps, data),
                                               .breakdown = describeValue(n->block, param, ps, n->p, n->scales, standing)}));
      } else if (isScalableNumberParam(n->block, base::str(n->spec->category), param, ps, n->p, n->atCast, inHeld)) {
        out.push(base::make<ProgramValueView>({.path = n->path,
                                               .block = n->block,
                                               .param = param,
                                               .label = labelForValue(n->block, param, ps, data),
                                               .breakdown = describeValue(n->block, param, ps, n->p, n->scales, standing)}));
      }
    }
  }
  return out;
}

/** Builds a canonical plain `scale` object (sorted keys, zero entries omitted), or undefined if empty. */
base::Opt<base::Record<base::Record<double>>> canonicalScaleJson(base::Opt<NodeScaleMap> scales) {
  if (!scales) return base::none;
  const base::Record<base::Record<double>> out{};
  bool any = false;
  for (const auto& pName : scales->keys().sort()) {
    const auto entry = scales->get(pName);
    if (!entry) continue;
    const base::Record<double> eOut{};
    bool eAny = false;
    for (double i = 0; i < BODY_SCALE_STATS().length(); i++) {
      const auto sk = BODY_SCALE_STATS()[i]->key;
      const auto v = entry->get(sk);
      if (v.has() && *v > 0) {
        eOut.set(base::str(sk), tidyNumber(*v));
        eAny = true;
      }
    }
    if (eAny) {
      out.set(pName, eOut);
      any = true;
    }
  }
  return any ? base::Opt<base::Record<base::Record<double>>>(out) : base::none;
}

/** Convenience re-export helper for describing a single CNode parameter directly. */
base::Ref<ValueBreakdown> describeNodeValue(base::Ref<CNode> n, std::string key, base::Ref<Standing> standing) {
  const auto ps = n->spec->params.get(key);
  if (!ps)
    return base::make<ValueBreakdown>(
        {.base_ = 0, .unit = "", .terms = {}, .unclamped = 0, .total = 0, .max = 0, .capped = false, .hasScaling = false, .text = ""});
  return describeValue(n->block, key, *ps, n->p, n->scales, standing);
}

}  // namespace cl::sim
