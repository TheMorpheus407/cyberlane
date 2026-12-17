// Pure ProgramDef tree inspection & baseline diff helpers for the character-sheet shop.
#include "client/shop/sheetTree.h"

#include "sim/shop/index.h"

namespace cl::client {

base::Null<base::Json> readNodeAtPath(base::Json root, std::string path) {
  if (path.empty() || path == "root") return root.typeOf() == "object" && !root.isNull() ? base::Null<base::Json>(root) : base::none;
  const auto stripped = base::startsWith(path, "root.") ? base::slice(path, 5) : path;
  auto cur = root;
  for (const auto& seg : base::split(stripped, ".")) {
    if (cur.typeOf() != "object" || cur.isNull()) return base::none;
    const auto m = base::RegExp(R"(^([^[]+)(?:\[(\d+)\])?$)").exec(seg);
    if (!m) return base::none;
    const auto key = *(*m)[1];
    cur = cur.isObject()                                ? cur[key]
          : key == "length"                             ? base::Json(cur.asArray().length())
          : base::RegExp("^(0|[1-9][0-9]*)$").test(key) ? cur[base::toNumber(key)]
                                                        : base::Json{};
    if ((*m)[2].has()) {
      if (!cur.isArray()) return base::none;
      cur = cur[base::toNumber(*(*m)[2])];
    }
  }
  return cur.typeOf() == "object" && !cur.isNull() ? base::Null<base::Json>(cur) : base::none;
}

base::Null<double> readFieldNumeric(base::Ref<sim::ProgramDef> def, std::string path, std::string field) {
  if (field == "proc") return def->proc.orElse(1);
  const auto node = readNodeAtPath(def->root, path);
  if (!node.has()) return base::none;
  const double dot = base::indexOf(field, ".");
  if (dot < 0) {
    const auto val = node->isObject()                                ? (*node)[field]
                     : field == "length"                             ? base::Json(node->asArray().length())
                     : base::RegExp("^(0|[1-9][0-9]*)$").test(field) ? (*node)[base::toNumber(field)]
                                                                     : base::Json{};
    return val.isNumber() ? base::Null<double>(val.asNumber()) : base::none;
  }
  const auto key = base::slice(field, 0, dot);
  const auto param = node->isObject()                              ? (*node)[key]
                     : key == "length"                             ? base::Json(node->asArray().length())
                     : base::RegExp("^(0|[1-9][0-9]*)$").test(key) ? (*node)[base::toNumber(key)]
                                                                   : base::Json{};
  const auto part = base::slice(field, dot + 1);
  if (param.isNumber()) return part == "flat" ? param.asNumber() : 0;
  if (param.typeOf() == "object" && !param.isNull()) {
    const auto v = param.isObject()                               ? param[part]
                   : part == "length"                             ? base::Json(param.asArray().length())
                   : base::RegExp("^(0|[1-9][0-9]*)$").test(part) ? param[base::toNumber(part)]
                                                                  : base::Json{};
    return v.isNumber() ? v.asNumber() : 0;
  }
  return base::none;
}

base::Null<base::Ref<sim::ProgramDef>> findTemplate(base::Ref<sim::ProgramDef> spell) {
  const auto baseId = base::RegExp(R"(-\d+$)").replace(spell->id, "");
  const auto entry =
      sim::DEFAULT_CATALOGUE()->programs.find([&](base::Ref<sim::CatalogueProgramEntry> p) { return p->id == spell->id || p->id == baseId; });
  return entry ? base::Null<base::Ref<sim::ProgramDef>>(entry->def) : base::none;
}

base::Json stripOptionalDefaults(base::Json value) {
  if (value.isArray()) return value.asArray().map(stripOptionalDefaults);
  if (value.typeOf() != "object" || value.isNull()) return value;
  const base::JsonObject out;
  for (const auto& key : value.asObject().keys().sort()) {
    const auto v = value[key];
    if (!v.isUndefined()) out.set(key, stripOptionalDefaults(v));
  }
  return out;
}

double countPrimaryDelta(base::Ref<sim::ProgramDef> spell, base::Ref<sim::ProgramDef> template_, base::Null<base::Ref<StepPair>> primary) {
  if (!primary) return 0;
  const auto cur = readFieldNumeric(spell, primary->path, primary->field);
  const auto base_ = readFieldNumeric(template_, primary->path, primary->field);
  if (!cur.has() || !base_.has() || cur == base_) return 0;
  const auto stepProbe = primary->up ? primary->up : primary->down;
  if (!stepProbe) return 0;
  const auto probeProg = stepProbe->build->programs
                             ? stepProbe->build->programs->find([&](base::Ref<sim::ProgramDef> p) { return p->id == spell->id; })
                             : base::Opt<base::Ref<sim::ProgramDef>>{};
  const auto probeVal = probeProg ? readFieldNumeric(*probeProg, primary->path, primary->field) : base::Null<double>{};
  if (!probeVal.has() || probeVal == cur) return 0;
  const double stepSize = base::abs(*probeVal - *cur);
  const bool upIncreases = stepProbe->direction == sim::StepDirection::up ? *probeVal > *cur : *probeVal < *cur;
  const double moved = upIncreases ? *cur - *base_ : *base_ - *cur;
  if (moved <= 1e-6 || stepSize <= 1e-6) return 0;
  return base::max(1, base::round(moved / stepSize));
}

base::Array<base::Ref<CollectExistingRechargeNodesResult>> collectExistingRechargeNodes(base::Ref<sim::ProgramDef> spell) {
  const auto root = spell->root;
  const auto charges = root.isObject() ? root["charges"] : base::Json{};
  if (!charges.truthy() || charges.typeOf() != "object") return {};
  const auto sources = charges.isObject() ? charges["sources"] : base::Json{};
  if (!sources.isArray()) return {};
  const base::Array<base::Ref<CollectExistingRechargeNodesResult>> out;
  for (double i = 0; i < sources.asArray().length(); i++) {
    const auto src = sources[i];
    if (src.truthy() && src.typeOf() == "object" && src.isObject() && src["block"].isString()) {
      out.push(
          base::make<CollectExistingRechargeNodesResult>({.block = src["block"].asString(), .path = base::cat("root.charges.sources[", i, "]")}));
    }
  }
  return out;
}

}  // namespace cl::client
