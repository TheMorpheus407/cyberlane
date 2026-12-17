import type { CatalogueStep, Preview, ProgramDef, StepDirection, StepKind } from "@cyberlane/sim";

export interface Upgrade {
  id: string;
  label: string;
  block: string;
  field: string;
  kind: StepKind;
  direction: StepDirection;
  addition: boolean;
  before: string;
  after: string;
  resolvedBefore?: string;
  resolvedAfter?: string;
  cost: number;
  refund: number;
  apply(def: ProgramDef): ProgramDef;
}

function toUpgrade(step: CatalogueStep, programId: string): Upgrade {
  return {
    id: step.id,
    label: step.label,
    block: step.block,
    field: step.field,
    kind: step.kind,
    direction: step.direction,
    addition: step.kind === "blockAdd",
    before: step.before,
    after: step.after,
    resolvedBefore: step.resolvedBefore,
    resolvedAfter: step.resolvedAfter,
    cost: step.cost,
    refund: step.refund,
    apply(source: ProgramDef): ProgramDef {
      return step.build.programs?.find(p => p.id === programId) ?? source;
    },
  };
}

/** All valid catalogue steps (up, down, scaling, additions, removals) for one Program, delegated to the core catalogue. */
export function upgrades(def: ProgramDef, preview: Pick<Preview, "programCatalogue">, augments: Record<string, number> = {}): Upgrade[] {
  const cat = preview.programCatalogue({ augments, programs: [def] }, def.id);
  if (!cat) return [];
  return cat.steps.filter(s => s.kind !== "programRemove").map(s => toUpgrade(s, def.id));
}
