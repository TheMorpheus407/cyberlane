#include "client/shop/sellLock.h"

#include "sim/programs/types.h"

namespace cl::client {

static bool retainsBlocks(base::Ref<sim::ProgramDef> before, base::Ref<sim::ProgramDef> after, base::Ref<sim::Preview> preview);

base::Record<double> remainingSellLocks(base::Ref<sim::PlayerView> view, double tickRate) {
  const base::Record<double> locks{};
  for (const auto& program : view->self->programs) {
    const double ticks = program->sellLockedUntil.orElse(0) - view->tick;
    if (ticks > 0) locks.set(program->id, base::ceil(ticks / tickRate));
  }
  return locks;
}

// A free-form edit can replace a block and raise the price in the same transaction.
// Compare the compiled composition as well as its standalone and whole-build price.
static bool retainsBlocks(base::Ref<sim::ProgramDef> before, base::Ref<sim::ProgramDef> after, base::Ref<sim::Preview> preview) {
  const auto previous = preview->validate(base::toJson(before))->program;
  const auto next = preview->validate(base::toJson(after))->program;
  if (!previous || !next || previous->nodes[0]->block != next->nodes[0]->block || previous->kind != next->kind) return false;
  const auto remaining = next->nodes.map([&](base::Ref<sim::CNode> node) { return node->block; });
  return previous->nodes.every([&](base::Ref<sim::CNode> node) {
    const double index = remaining.indexOf(node->block);
    if (index < 0) return false;
    remaining.splice(index, 1);
    return true;
  });
}

base::Array<std::string> restrictedEdits(base::Ref<sim::BuildRequest> current, base::Ref<sim::BuildRequest> next, base::Ref<sim::Preview> preview) {
  return current->programs.orElse(base::Array<base::Ref<sim::ProgramDef>>{}).flatMap([&](base::Ref<sim::ProgramDef> program) {
    const base::Opt<base::Ref<sim::ProgramDef>> replacement =
        next->programs ? next->programs->find([&](base::Ref<sim::ProgramDef> p) { return p->id == program->id; }) : base::none;
    if (!replacement) return base::Array<std::string>{program->id};
    if (base::stringify(*replacement) == base::stringify(program)) return base::Array<std::string>{};
    const auto standalone = [&](base::Ref<sim::ProgramDef> p) {
      return preview->price(
          base::toJson(base::make<sim::BuildRequest>({.augments = next->augments, .programs = base::Array<base::Ref<sim::ProgramDef>>{p}})));
    };
    return retainsBlocks(program, *replacement, preview) && standalone(*replacement) >= standalone(program) &&
                   preview->price(base::toJson(next)) >= preview->price(base::toJson(current))
               ? base::Array<std::string>{}
               : base::Array<std::string>{program->id};
  });
}

}  // namespace cl::client
