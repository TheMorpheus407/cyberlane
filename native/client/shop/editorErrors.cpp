#include "client/shop/editorErrors.h"

#include "client/shop/editorLabels.h"
#include "client/shop/editorPaths.h"
#include "client/shop/editorPrimitives.h"
#include "sim/programs/types.h"

namespace cl::client {

static base::RegExp PREFIX();
static base::RegExp AT();

static base::RegExp PREFIX() {
  static thread_local const base::RegExp value(R"re(^Program "[^"]*": )re");
  return value;
}

static base::RegExp AT() {
  static thread_local const base::RegExp value(R"re(^(root(?:\.[A-Za-z_][A-Za-z0-9_]*(?:\[\d+\])?)*)(?: \(([^()\s]+)\))?: ([\s\S]+)$)re");
  return value;
}

base::Ref<ParsedError> parseError(std::string message) {
  const auto text = PREFIX().replace(base::str(message), "");
  const auto m = AT().exec(text);
  if (m) return base::make<ParsedError>({.path = *(*m)[1], .block = (*m)[2], .field = base::none, .text = *(*m)[3]});
  const base::Null<ParsedErrorField> field = base::RegExp(R"(^name must\b)").test(text)   ? ParsedErrorField::name
                                             : base::RegExp(R"(^proc must\b)").test(text) ? base::Null<ParsedErrorField>(ParsedErrorField::proc)
                                                                                          : base::none;
  return base::make<ParsedError>({.path = base::none, .block = base::none, .field = field, .text = text});
}

/** Parameter or slot that a message (without its prefix) is about, if it names one of the block's. */
base::Null<std::string> errorField(std::string text, base::Opt<base::Ref<sim::BlockSpec>> spec) {
  if (!spec) return base::none;
  const auto m = base::RegExp(R"re(^(?:parameter )?"([A-Za-z_][A-Za-z0-9_]*)")re").exec(text);
  if (!m) return base::none;
  return spec->params.has(*(*m)[1]) || spec->slots.has(*(*m)[1]) ? (*m)[1] : base::none;
}

/** Rewords one compiler message (prefix already removed) in the editor's words. */
std::string humanizeError(std::string text, base::Null<std::string> blockId, Blocks blocks) {
  const auto spec = blockId.has() && !blockId->empty() ? blocks.get(*blockId) : base::none;
  const auto label = [&](std::string name) -> base::Null<std::string> {
    if (!spec) return base::none;
    if (spec->slots.has(name)) return slotTitle(spec->id, name);
    if (spec->params.has(name)) return paramLabel(spec->id, name);
    return base::none;
  };
  auto t = text;
  // Slot messages in plain words.
  t = base::RegExp(R"re(^"(\w+)" is missing \(([\s\S]*)\)$)re").replace(t, [&](base::Array<base::Opt<std::string>> m) {
    const auto name = *m[1];
    return spec && spec->slots.has(name) ? base::cat("\"", slotTitle(spec->id, name), "\" is missing: ", lowerFirst(slotDoc(*m[2], blocks))) : *m[0];
  });
  t = base::RegExp(R"re(^"(\w+)" must not be empty \(([\s\S]*)\)$)re").replace(t, [&](base::Array<base::Opt<std::string>> m) {
    const auto name = *m[1];
    return spec && spec->slots.has(name)
               ? base::cat("\"", slotTitle(spec->id, name), "\" needs at least one entry: ", lowerFirst(slotDoc(*m[2], blocks)))
               : *m[0];
  });
  t = base::RegExp(R"re(^parameter "(\w+)" is missing)re").replace(t, [&](base::Array<base::Opt<std::string>> m) {
    const auto name = *m[1];
    const auto l = label(name);
    return l.has() && !l->empty() ? base::cat("\"", *l, "\" is missing") : *m[0];
  });
  // "name" and "name: value" in quotes.
  t = base::RegExp(R"re("(\w+)(?:: (\w+))?")re", "g").replace(t, [&](base::Array<base::Opt<std::string>> m) {
    const auto name = *m[1];
    const auto value = m[2];
    const auto l = label(name);
    if (!l.has() || l->empty()) return *m[0];
    return value == base::none ? base::cat("\"", *l, "\"") : base::cat("\"", *l, ": ", valueLabel(*value, name), "\"");
  });
  // Bare slot names in "something in then or else".
  t = base::RegExp(R"re(\b(in|or) ([a-z]+)\b)re", "g").replace(t, [&](base::Array<base::Opt<std::string>> m) {
    const auto word = *m[1];
    const auto name = *m[2];
    return spec && spec->slots.has(name) ? base::cat(word, " \"", slotTitle(spec->id, name), "\"") : *m[0];
  });
  // Bare camelCase names of slots, parameters and enum values: "onHit", "weaponPower".
  t = base::RegExp(R"re(\b([a-z]+[A-Z][A-Za-z0-9]*)\b)re", "g").replace(t, [&](base::Array<base::Opt<std::string>> m) {
    const auto name = *m[1];
    const auto l = label(name);
    if (l.has() && !l->empty()) return base::cat("\"", *l, "\"");
    if (spec)
      for (const auto& ps : spec->params.values()) {
        if (const auto psEnum = ps.tryAs<sim::ParamSpecEnum>(); psEnum && psEnum->values.indexOf(name) >= 0) return valueLabel(name);
      }
    return *m[0];
  });
  // Block ids by their names.
  t = base::RegExp(R"re(\b([a-z]{2,4}\.[a-z_]+)\b)re", "g").replace(t, [&](base::Array<base::Opt<std::string>> m) {
    const auto id = *m[1];
    return blocks.has(id) ? base::cat("\"", blockName(id, blocks), "\"") : *m[0];
  });
  return capitalize(t);
}

/**
 * Sorts messages of compileProgram or checkBuild to the nodes they name. A path that no longer exists in `def` (or
 * names another block now) goes to the top, with the block's name in front.
 */
base::Ref<EditorErrorsPlacement> placeErrors(base::Ref<sim::ProgramDef> def, base::Array<std::string> errors, Blocks blocks) {
  const auto out = base::make<EditorErrorsPlacement>({.nodes = {}, .header = {}, .top = {}});
  for (const auto& message : errors) {
    const auto p = parseError(message);
    if (p->field.has()) {
      out->header.push(base::make<PlacementHeader>(
          {.field = *base::enumFrom<PlacementHeaderField>(base::str(*p->field)), .text = humanizeError(p->text, base::none, blocks)}));
      continue;
    }
    if (p->path.has()) {
      const auto node = nodeAt(def, *p->path);
      if (isNode(node) && (p->block == base::none || node["block"].asString() == *p->block)) {
        out->nodes.push(base::make<PlacedError>({.path = *p->path,
                                                 .field = errorField(p->text, blocks.get(node["block"].asString())),
                                                 .text = humanizeError(p->text, node["block"].asString(), blocks)}));
        continue;
      }
      const auto text = humanizeError(p->text, p->block, blocks);
      out->top.push(p->block.has() ? base::cat(blockName(*p->block, blocks), ": ", text) : text);
      continue;
    }
    out->top.push(humanizeError(p->text, base::none, blocks));
  }
  return out;
}

}  // namespace cl::client
