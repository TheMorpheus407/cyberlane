import type { BuildRequest, PlayerView } from "@cyberlane/protocol";
import type { Preview, ProgramDef } from "@cyberlane/sim";

export function remainingSellLocks(view: PlayerView, tickRate: number): Record<string, number> {
  const locks: Record<string, number> = {};
  for (const program of view.self.programs) {
    const ticks = (program.sellLockedUntil ?? 0) - view.tick;
    if (ticks > 0) locks[program.id] = Math.ceil(ticks / tickRate);
  }
  return locks;
}

// A free-form edit can replace a block and raise the price in the same transaction.
// Compare the compiled composition as well as its standalone and whole-build price.
function retainsBlocks(before: ProgramDef, after: ProgramDef, preview: Preview): boolean {
  const previous = preview.validate(before).program;
  const next = preview.validate(after).program;
  if (!previous || !next || previous.nodes[0].block !== next.nodes[0].block || previous.kind !== next.kind) return false;
  const remaining = next.nodes.map(node => node.block);
  return previous.nodes.every(node => {
    const index = remaining.indexOf(node.block);
    if (index < 0) return false;
    remaining.splice(index, 1);
    return true;
  });
}

export function restrictedEdits(current: BuildRequest, next: BuildRequest, preview: Preview): string[] {
  return (current.programs ?? []).flatMap(program => {
    const replacement = next.programs?.find(p => p.id === program.id);
    if (!replacement) return [program.id];
    if (JSON.stringify(replacement) === JSON.stringify(program)) return [];
    const standalone = (p: ProgramDef) => preview.price({ augments: next.augments, programs: [p] });
    return retainsBlocks(program, replacement, preview) && standalone(replacement) >= standalone(program)
      && preview.price(next) >= preview.price(current) ? [] : [program.id];
  });
}
