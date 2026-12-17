// What the client knows about a Program: its definition compiled with the core's own validator (so it reads the
// same normalised tree the server runs), plus what casting and drawing need from it: what a cast must name, the
// cast range, the shape a preview shows, the damage type that picks the hologram pattern, and the runtime cost.
// Pure (no DOM, no three.js), so that tests run it in Node.
import type { BalanceData, CNode, CompiledProgram, ProgramDef, ProgramSettings } from "@cyberlane/sim";
import { BLOCKS, compileProgram, compileRules } from "@cyberlane/sim";

export type DamageLook = "kinetic" | "tech" | "override" | "none";

/** The geometry a cast shows while aiming, in metres, relative to the caster and the cursor. */
export type CastShape =
  /** A travelling or instant line from the caster towards the cursor. */
  | { kind: "line"; length: number; width: number }
  /** A sector from the caster towards the cursor. */
  | { kind: "cone"; range: number; angle: number }
  /** A circle placed at the cursor, pulled in to `range`; `delay` > 0 makes it a telegraph. */
  | { kind: "circle"; range: number; radius: number; delay: number }
  /** An area around the caster. */
  | { kind: "nova"; radius: number }
  /** A unit within `range` (centre to edge). */
  | { kind: "target"; range: number; side: "enemy" | "ally" }
  /** Movement towards the cursor over `distance` (dash, leap, blink). */
  | { kind: "move"; distance: number; blink: boolean }
  /** Nothing to aim: effects on the caster, global effects, recalls. */
  | { kind: "self" };

/** What one cast of a Program needs and shows: the first cast, or a further stage of a recast. */
export interface StageInfo {
  aim: "none" | "enemy" | "ally" | "point";
  castRange: number;
  shape: CastShape;
}

export interface ProgramInfo {
  def: ProgramDef;
  prog: CompiledProgram;
  id: string;
  name: string;
  kind: CompiledProgram["kind"];
  aim: "none" | "enemy" | "ally" | "point";
  /** Cast range against a unit (targeted casts), else 0. */
  castRange: number;
  shape: CastShape;
  /** Index 0 is the first cast (aim, castRange and shape above); further entries are the recast stages. */
  stages: StageInfo[];
  /** Seconds a further stage stays castable after a cast (0 without a recast). */
  recastWindow: number;
  look: DamageLook;
  cost: { integrity: number; bandwidth: number; energy: number; credits: number };
  castSeconds: number;
  maxCharges: number;
  /** Takes its owner home (mob.teleport to the base): the Uplink key casts it where the build buys the Uplink. */
  recall: boolean;
}

const CAST_SLOTS = ["do", "onStart", "onTick", "onComplete", "while"];

function kidsOf(prog: CompiledProgram, n: CNode, slots: string[]): CNode[] {
  const out: CNode[] = [];
  for (const s of slots) for (const k of n.kids[s] ?? []) out.push(prog.nodes[k]);
  return out;
}

/** The first node of the cast level that has a shape to show, in tree order (deliveries and movement first). */
function shapeOf(prog: CompiledProgram, stage = 0): CastShape {
  const root = prog.nodes[0];
  const stages = prog.recast !== null ? (prog.recast.kids.stages ?? []) : [];
  const level = stage > 0 && stages[stage - 1] !== undefined ? kidsOf(prog, prog.nodes[stages[stage - 1]], ["do"]) : kidsOf(prog, root, CAST_SLOTS);
  // Delays only defer what is below them: look through them.
  const flat: CNode[] = [];
  const visit = (n: CNode): void => {
    if (n.block === "del.delay") for (const k of kidsOf(prog, n, ["then"])) visit(k);
    else flat.push(n);
  };
  for (const n of level) visit(n);
  for (const n of flat) {
    const p = n.p;
    switch (n.block) {
      case "del.line":
      case "del.line_area":
        return { kind: "line", length: p.range as number, width: p.width as number };
      case "del.cone":
        return { kind: "cone", range: p.range as number, angle: p.angle as number };
      case "del.circle":
        return { kind: "circle", range: p.range as number, radius: p.radius as number, delay: (p.delay as number) ?? 0 };
      case "wld.trap":
        return { kind: "circle", range: p.range as number, radius: p.radius as number, delay: 0 };
      case "del.nova":
        return { kind: "nova", radius: p.radius as number };
      case "wld.zone":
        return { kind: "nova", radius: p.radius as number };
      case "del.target_enemy":
        return { kind: "target", range: p.range as number, side: "enemy" };
      case "del.target_ally":
        return { kind: "target", range: p.range as number, side: "ally" };
      case "mob.dash":
      case "mob.leap":
        return { kind: "move", distance: p.distance as number, blink: false };
      case "mob.blink":
        return { kind: "move", distance: p.distance as number, blink: true };
      default:
        break;
    }
  }
  return { kind: "self" };
}

/** Damage type of the Program: of its first damage block in tree order, "none" if it deals no damage. */
function lookOf(prog: CompiledProgram): DamageLook {
  for (const n of prog.nodes) {
    if (n.block === "dmg.direct" || n.block === "dmg.dot") {
      const t = n.p.type as string | undefined;
      return t === "kinetic" || t === "tech" || t === "override" ? t : "tech";
    }
  }
  return "none";
}

/**
 * The Uplink every Operative holds without buying it (balance round 2: `innateUplink` in the balance of the match),
 * or null where the switch is off, the block is missing or its definition has no id. It is in nobody's build; its
 * state (charges, fill) is in the own view's `self.programs` under its id.
 */
export function innateUplinkDef(balance: BalanceData): ProgramDef | null {
  const data = balance.innateUplink;
  if (data === undefined || !data.enabled) return null;
  const def = data.definition as ProgramDef | null;
  return typeof def === "object" && def !== null && typeof def.id === "string" ? def : null;
}

/** Compiles definitions once and keeps what the client derives from them. */
export class ProgramBook {
  private readonly settings: ProgramSettings;
  private readonly cache = new Map<string, ProgramInfo | null>();
  /** The innate Uplink of this match's balance (null where the switch is off), compiled like any Program. */
  readonly uplink: ProgramInfo | null;

  constructor(balance: BalanceData) {
    this.settings = compileRules(balance).programs;
    const def = innateUplinkDef(balance);
    this.uplink = def ? this.info(def) : null;
  }

  /**
   * The Program a player holds under `id`: one of its build (`build`, the public definitions), else the innate
   * Uplink, which every player holds and nobody's build lists. Null if neither has the id.
   */
  held(build: readonly ProgramDef[] | undefined, id: string | null): ProgramInfo | null {
    if (id === null) return null;
    const def = build?.find((d) => d.id === id);
    if (def) return this.info(def);
    return this.uplink !== null && this.uplink.id === id ? this.uplink : null;
  }

  /** The info of a definition, or null if the core's validator refuses it. */
  info(def: ProgramDef): ProgramInfo | null {
    const key = JSON.stringify(def);
    const hit = this.cache.get(key);
    if (hit !== undefined) return hit;
    const r = compileProgram(def, BLOCKS, this.settings);
    let out: ProgramInfo | null = null;
    if (r.program) {
      const prog = r.program;
      const aim = prog.aims[0];
      const stages: StageInfo[] = prog.aims.map((a, i) => ({ aim: a.kind, castRange: a.range, shape: shapeOf(prog, i) }));
      out = {
        def,
        prog,
        id: prog.id,
        name: prog.name,
        kind: prog.kind,
        aim: aim.kind,
        castRange: aim.range,
        shape: stages[0].shape,
        stages,
        recastWindow: prog.recast !== null ? (prog.recast.p.window as number) : 0,
        look: lookOf(prog),
        cost: { ...prog.cost },
        castSeconds: prog.castSeconds,
        maxCharges: prog.maxCharges,
        recall: prog.nodes.some((n) => n.block === "mob.teleport"),
      };
    }
    if (this.cache.size > 400) this.cache.clear();
    this.cache.set(key, out);
    return out;
  }

  /** Checks a definition: the core's messages, empty if it is valid. */
  errors(def: unknown): string[] {
    return compileProgram(def, BLOCKS, this.settings).errors;
  }
}
