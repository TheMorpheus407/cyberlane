// The model behind the Program editor (src/shop/editorModel.ts) against the real block registry and compiler:
// names for everything, starting values, edits by path, type changes, slider mapping, and messages placed at the
// node they name. Every example Program and every bot build must read back unchanged.
import assert from "node:assert/strict";
import { readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { test } from "node:test";
import { BUILDS } from "@cyberlane/botclient";
import type { ParamSpec, ProgramDef, ProgramSettings } from "@cyberlane/sim";
import { BLOCKS, BODY_SCALE_STATS, compileProgram } from "@cyberlane/sim";
import type { PlainNode } from "../src/shop/editorModel.ts";
import {
  addChild,
  amountParts,
  amountValue,
  blockName,
  blocksOfCategory,
  changeType,
  changeTypeAt,
  clone,
  createNode,
  EditHistory,
  formatPath,
  fromSlider,
  hasDirectHits,
  hasParamLabel,
  hasSlotTitle,
  humanizeError,
  inertParams,
  isNode,
  moveAt,
  nodeAt,
  parseError,
  parsePath,
  placeContext,
  placeErrors,
  plainText,
  removeAt,
  sliderMax,
  sliderScale,
  SLIDER_STEPS,
  stepFor,
  toSlider,
  validParam,
  walkNodes,
} from "../src/shop/editorModel.ts";

const repo = join(import.meta.dirname, "..", "..", "..");
const settings = (JSON.parse(readFileSync(join(repo, "content", "balance.json"), "utf8")) as { programs: ProgramSettings }).programs;

function examples(): ProgramDef[] {
  const dir = join(repo, "content", "programs", "examples");
  const out: ProgramDef[] = [];
  for (const f of readdirSync(dir).filter((n) => n.endsWith(".json")).sort()) {
    const j = JSON.parse(readFileSync(join(dir, f), "utf8")) as { programs: ProgramDef[] };
    out.push(...j.programs);
  }
  return out;
}

function botPrograms(): ProgramDef[] {
  const seen = new Map<string, ProgramDef>();
  for (const b of Object.values(BUILDS)) for (const s of b.opening) if ("program" in s) seen.set(s.program.id, s.program);
  return [...seen.values()];
}

const ALL = (): ProgramDef[] => [...examples(), ...botPrograms()];

/** A message is understandable if it is plain text and names a place that exists, or none at all. */
function assertUnderstandable(def: ProgramDef, errors: string[], what: string): void {
  for (const e of errors) {
    assert.equal(typeof e, "string", what);
    const p = parseError(e);
    if (p.path) assert.ok(nodeAt(def, p.path) !== undefined, `${what}: message names a missing node: ${e}`);
    const text = humanizeError(p.text, p.block, BLOCKS);
    assert.ok(text.length > 3, `${what}: empty message`);
    assert.doesNotMatch(text, /undefined|NaN|\[object|Program "/, `${what}: ${text}`);
  }
  const placed = placeErrors(def, errors, BLOCKS);
  assert.equal(placed.nodes.length + placed.header.length + placed.top.length, errors.length, what);
}

test("editor: every block, slot and parameter has a name in plain words", () => {
  const ids = Object.keys(BLOCKS);
  assert.ok(ids.length > 0, "registry is non-empty");
  const seenNames = new Set<string>();
  for (const id of ids) {
    const name = blockName(id, BLOCKS);
    assert.ok(name.length > 0, `block name for ${id}`);
    assert.doesNotMatch(name, /^[a-z]{2,4}\.[a-z_]+$|`/, `plain block name for ${id}: ${name}`);
    assert.ok(!seenNames.has(name), `duplicate block name "${name}" on ${id}`);
    seenNames.add(name);
    for (const slot of Object.keys(BLOCKS[id].slots)) assert.ok(hasSlotTitle(id, slot), `slot title for ${id}.${slot}`);
    for (const p of Object.keys(BLOCKS[id].params)) assert.ok(hasParamLabel(id, p), `label for ${id}.${p}`);
    const summary = plainText(BLOCKS[id].summary, id, BLOCKS);
    assert.doesNotMatch(summary, /`|survey/, `${id}: ${summary}`);
  }
  assert.equal(seenNames.size, ids.length, "block names are unique");
});

test("editor: paths parse, format and address nodes", () => {
  assert.deepEqual(parsePath("root"), []);
  assert.deepEqual(parsePath("root.do[0].onHit[12]"), [
    { slot: "do", index: 0 },
    { slot: "onHit", index: 12 },
  ]);
  assert.deepEqual(parsePath("root.charges.sources[1]"), [
    { slot: "charges", index: null },
    { slot: "sources", index: 1 },
  ]);
  assert.equal(parsePath("do[0]"), null);
  assert.equal(parsePath("root..x"), null);
  assert.equal(formatPath(parsePath("root.charges.sources[1]") ?? []), "root.charges.sources[1]");
  const def = clone(botPrograms().find((p) => p.id === "lance") as ProgramDef);
  assert.equal((nodeAt(def, "root.do[0].hit") as PlainNode).block, "hit.pierce");
  assert.equal((nodeAt(def, "root.do[0].onHit[1]") as PlainNode).block, "cc.slow");
  assert.equal(nodeAt(def, "root.do[0].onHit[2]"), undefined);
  assert.equal(nodeAt(def, "root.do"), undefined, "a list is not a node");
  assert.equal(nodeAt(def, "root.constructor"), undefined, "no prototype keys");
  assert.equal(nodeAt(def, "root.do[0].onHit[0].amount.flat"), 60);
});

test("editor: new blocks start with legal values and their required parts", () => {
  const active = createNode("act.active", BLOCKS);
  assert.deepEqual(active, {
    block: "act.active",
    castTime: 0,
    charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 8 }] },
  });
  for (const id of Object.keys(BLOCKS)) {
    const n = createNode(id, BLOCKS);
    const spec = BLOCKS[id];
    for (const [name, ps] of Object.entries(spec.params) as [string, ParamSpec][]) {
      if (n[name] === undefined) {
        assert.ok(ps.kind === "number" && ps.optional, `${id}.${name} left out only if optional`);
        continue;
      }
      assert.ok(validParam(ps, n[name]), `${id}.${name} = ${JSON.stringify(n[name])}`);
    }
  }
  assert.equal((createNode("act.recast", BLOCKS).stages as PlainNode[])[0].block, "act.stage");
  assert.equal(createNode("del.line", BLOCKS).onHit, undefined, "effect lists are not filled by guesswork");
});

/** A minimal Program around a fresh node of every block, so that it sits where its category may stand. */
function frame(id: string): ProgramDef {
  const n = createNode(id, BLOCKS);
  const spec = BLOCKS[id];
  const base = createNode("act.active", BLOCKS);
  const hit = (inner: unknown): PlainNode => ({ block: "del.target_enemy", range: 8, effects: [inner] });
  switch (spec.category) {
    case "root":
      return { id: "t", root: n };
    case "charges":
      return { id: "t", root: { ...base, charges: n, do: [{ block: "mob.haste", pct: 0.2 }] } };
    case "source":
      return { id: "t", root: { ...base, charges: { block: "act.charges", sources: [n] }, do: [{ block: "mob.haste", pct: 0.2 }] } };
    case "cost":
      return { id: "t", root: { ...base, cost: n, do: [{ block: "mob.haste", pct: 0.2 }] } };
    case "recast":
      return { id: "t", root: { ...base, recast: n, do: [{ block: "mob.haste", pct: 0.2 }] } };
    case "stage":
      return { id: "t", root: { ...base, recast: { block: "act.recast", window: 3, stages: [n] }, do: [{ block: "mob.haste", pct: 0.2 }] } };
    case "hit":
      return {
        id: "t",
        root: {
          ...base,
          do: [
            {
              ...createNode("del.line", BLOCKS),
              hit: n,
              onHit: [createNode("dmg.direct", BLOCKS)],
              ...(id === "hit.stick" ? { onEnd: [{ block: "del.nova", radius: 3, effects: [createNode("dmg.direct", BLOCKS)] }] } : {}),
            },
          ],
        },
      };
    case "trigger":
      return { id: "t", root: { block: "act.passive", trigger: n } };
    case "effect":
      if (id === "mob.carry_ally") return { id: "t", root: { ...base, do: [{ block: "del.target_ally", range: 8, includeSelf: false, effects: [n] }] } };
      return { id: "t", root: { ...base, do: [spec.helpful ? n : hit(n)] } };
    default:
      if (id === "wld.sensor") return { id: "t", root: { block: "act.passive", standing: [n] } };
      return { id: "t", root: { ...base, do: [n] } };
  }
}

test("editor: a new block of every kind compiles or fails with understandable messages", () => {
  const failing: string[] = [];
  for (const id of Object.keys(BLOCKS)) {
    const def = frame(id);
    let r;
    assert.doesNotThrow(() => {
      r = compileProgram(def, BLOCKS, settings);
    }, id);
    const res = r as unknown as { ok: boolean; errors: string[] };
    if (!res.ok) {
      failing.push(id);
      assertUnderstandable(def, res.errors, id);
    }
  }
  // Blocks that need something inside them (a shot needs an effect) fail until it is added, and a catch recharge
  // needs a returning shot elsewhere. Every other leaf block compiles as it is created.
  for (const id of failing) assert.ok(Object.keys(BLOCKS[id].slots).length > 0 || id === "rch.catch", `${id} does not compile as created`);
});

test("editor: every example Program and bot build reads back unchanged", () => {
  const all = ALL();
  assert.ok(all.length >= 25, `found ${all.length} Programs`);
  for (const original of all) {
    const def = clone(original);
    assert.deepEqual(def, original, original.id);
    // Rebuilding every node as its own type keeps it as it is (this is what "Change type" does to the rest).
    const paths: string[] = [];
    walkNodes(def, (_n, path) => paths.push(path));
    assert.ok(paths.length > 1, original.id);
    for (const path of paths) {
      const node = nodeAt(def, path) as PlainNode;
      const r = changeTypeAt(def, path, node.block, BLOCKS);
      assert.ok(r, `${original.id} ${path}`);
      assert.equal(r.dropped, 0, `${original.id} ${path}`);
      assert.deepEqual(r.moved, [], `${original.id} ${path}`);
    }
    assert.deepEqual(def, original, `${original.id} after rebuilding every node`);
    const a = compileProgram(original, BLOCKS, settings);
    const b = compileProgram(def, BLOCKS, settings);
    assert.ok(a.ok, `${original.id}: ${a.errors.join("; ")}`);
    assert.equal(b.program?.key, a.program?.key, original.id);
  }
});

test("editor: changing a block's type keeps parameters and children with the same name", () => {
  const line = {
    block: "del.line",
    range: 14,
    width: 1.6,
    speed: 22,
    side: "any",
    hit: { block: "hit.pierce", max: 6 },
    onHit: [{ block: "dmg.direct", amount: 50 }],
    onEnd: [{ block: "wld.zone", radius: 2, effects: [{ block: "cc.slow", pct: 0.2, seconds: 1 }] }],
  };
  // Skillshot -> circle: range and side stay, on-hit effects go to "effects", the end-of-shot zone goes to the point.
  const circle = changeType(line, "del.circle", BLOCKS);
  assert.equal(circle.node.range, 14);
  assert.equal(circle.node.side, "any");
  assert.equal(circle.node.radius, 2.5);
  assert.deepEqual(circle.node.effects, line.onHit);
  assert.deepEqual(circle.node.atPoint, line.onEnd);
  assert.equal(circle.node.hit, undefined);
  assert.equal(circle.dropped, 1, "the hit rule has no place");
  // A range beyond the new domain is clamped.
  assert.equal(changeType({ ...line, range: 300 }, "del.cone", BLOCKS).node.range, 20);
  // Damage -> damage over time keeps the amount and type.
  const dot = changeType({ block: "dmg.direct", amount: { flat: 70, compute: 0.6 }, type: "kinetic" }, "dmg.dot", BLOCKS);
  assert.deepEqual(dot.node.amount, { flat: 70, compute: 0.6 });
  assert.equal(dot.node.type, "kinetic");
  assert.equal(typeof dot.node.seconds, "number");
  // A pierce count of 1 is legal for a returning shot, a count above 24 is clamped.
  assert.equal(changeType({ block: "hit.pierce", max: 2 }, "hit.return", BLOCKS).node.max, 2);
  // Kinds: active -> passive keeps charges and cost and moves the effect list to "standing".
  const active = {
    block: "act.active",
    castTime: 0.2,
    charges: { block: "act.charges", max: 2, sources: [{ block: "rch.time", seconds: 9 }] },
    cost: { block: "res.cost", bandwidth: 40 },
    recast: { block: "act.recast", window: 3, stages: [{ block: "act.stage", do: [{ block: "mob.blink", distance: 4 }] }] },
    do: [
      { block: "del.self", effects: [{ block: "st.buff", stat: "weaponPower", amount: 10 }] },
      { block: "cnd.hp", who: "self", below: 0.3, then: [{ block: "def.heal", amount: 50 }] },
    ],
  };
  const passive = changeType(active, "act.passive", BLOCKS);
  assert.deepEqual(passive.node.charges, active.charges);
  assert.deepEqual(passive.node.cost, active.cost);
  assert.deepEqual(passive.node.standing, [active.do[0]]);
  assert.deepEqual(passive.moved, [{ from: "do", to: "standing", count: 1 }]);
  // No place in a passive: the recast with its stage and blink, the condition with its heal.
  assert.equal(passive.dropped, 5);
  // passive -> active: the standing list becomes the cast, charges are filled in because an active needs them.
  const back = changeType({ block: "act.passive", standing: [{ block: "mob.haste", pct: 0.1 }] }, "act.active", BLOCKS);
  assert.deepEqual(back.node.do, [{ block: "mob.haste", pct: 0.1 }]);
  assert.equal((back.node.charges as PlainNode).block, "act.charges");
  // active -> channel: the cast runs when the channel completes; -> toggle: while on.
  assert.deepEqual(changeType(active, "act.channel", BLOCKS).node.onComplete, active.do);
  assert.deepEqual(changeType(active, "act.toggle", BLOCKS).node.while, [active.do[0]]);
  // Every block can become every other block of its category without throwing, and the result keeps legal values.
  for (const id of Object.keys(BLOCKS)) {
    for (const other of blocksOfCategory(BLOCKS[id].category, BLOCKS)) {
      const r = changeType(createNode(id, BLOCKS), other.id, BLOCKS);
      assert.equal(r.node.block, other.id);
      for (const [name, ps] of Object.entries(other.params) as [string, ParamSpec][]) {
        if (r.node[name] !== undefined) assert.ok(validParam(ps, r.node[name]), `${id} -> ${other.id}: ${name}`);
      }
    }
  }
});

test("editor: add, remove and move by path", () => {
  const def: ProgramDef = { id: "t", root: createNode("act.active", BLOCKS) };
  const p0 = addChild(def, "root", "do", createNode("del.line", BLOCKS), BLOCKS);
  assert.equal(p0, "root.do[0]");
  const p1 = addChild(def, "root", "do", createNode("mob.dash", BLOCKS), BLOCKS);
  assert.equal(p1, "root.do[1]");
  assert.equal(addChild(def, "root.do[0]", "onHit", createNode("dmg.direct", BLOCKS), BLOCKS), "root.do[0].onHit[0]");
  assert.equal(addChild(def, "root", "cost", createNode("res.cost", BLOCKS), BLOCKS), "root.cost");
  assert.equal(addChild(def, "root", "nope", createNode("res.cost", BLOCKS), BLOCKS), null);
  assert.equal(addChild(def, "root.do[7]", "onHit", createNode("dmg.direct", BLOCKS), BLOCKS), null);
  assert.ok(compileProgram(def, BLOCKS, settings).ok, compileProgram(def, BLOCKS, settings).errors.join("; "));

  assert.equal(moveAt(def, "root.do[1]", -1), "root.do[0]");
  assert.equal((nodeAt(def, "root.do[0]") as PlainNode).block, "mob.dash");
  assert.equal(moveAt(def, "root.do[0]", -1), null);
  assert.equal(moveAt(def, "root.cost", 1), null);

  assert.ok(removeAt(def, "root.cost"));
  assert.equal(nodeAt(def, "root.cost"), undefined);
  assert.ok(removeAt(def, "root.do[1].onHit[0]"));
  assert.equal((nodeAt(def, "root.do[1]") as PlainNode).onHit, undefined, "an emptied list goes away");
  assert.equal(removeAt(def, "root"), false);
  assert.equal(removeAt(def, "root.do[9]"), false);
});

test("editor: compiler messages land at their node, in plain words", () => {
  const def: ProgramDef = clone(botPrograms().find((p) => p.id === "lance") as ProgramDef);
  const line = nodeAt(def, "root.do[0]") as PlainNode;
  line.speed = 500;
  (nodeAt(def, "root") as PlainNode).do = [line, { block: "del.laser" }];
  delete ((nodeAt(def, "root.charges") as PlainNode).sources as PlainNode[])[0].seconds;
  def.proc = 3;
  const r = compileProgram(def, BLOCKS, settings);
  assert.equal(r.ok, false);
  assertUnderstandable(def, r.errors, "broken lance");
  const placed = placeErrors(def, r.errors, BLOCKS);
  const at = (path: string) => placed.nodes.filter((n) => n.path === path);
  assert.deepEqual(at("root.do[0]").map((n) => [n.field, n.text]), [["speed", '"Speed" must be a number between 5 and 80 m/s, got 500']]);
  assert.deepEqual(at("root.do[1]").map((n) => n.text), ['Unknown block "del.laser"']);
  assert.deepEqual(
    at("root.charges.sources[0]").map((n) => [n.field, n.text]),
    [["seconds", '"Duration" is missing (a number between 0.5 and 600 s)']],
  );
  assert.deepEqual(placed.header, [{ field: "proc", text: "Proc must be a number between 0 and 1, got 3" }]);

  // Messages about nodes that are gone (the tree changed since) go to the top instead of the wrong card.
  const stale = placeErrors({ id: "t", root: createNode("act.active", BLOCKS) }, r.errors, BLOCKS);
  assert.ok(stale.top.some((t) => t === 'Line skillshot: "Speed" must be a number between 5 and 80 m/s, got 500'), stale.top.join(" | "));
  assert.equal(stale.nodes.length, 1, "only the charges message still has its node");

  // Slot messages and messages of the whole build.
  const empty = compileProgram({ id: "e", root: { block: "act.active", charges: createNode("act.charges", BLOCKS), do: [] } }, BLOCKS, settings);
  const emptyPlaced = placeErrors({ id: "e", root: { block: "act.active", do: [] } }, empty.errors, BLOCKS);
  assert.deepEqual(emptyPlaced.nodes.map((n) => [n.field, n.text]), [["do", '"Effects" needs at least one entry: what the cast does']]);
  const buildErrors = ['Program "x": its hits trigger on-hit Daemons (proc 1) and it is an on-hit Daemon itself', 'two Programs share the id "x"'];
  const build = placeErrors(def, buildErrors, BLOCKS);
  assert.deepEqual(build.top, ["Its hits trigger on-hit Daemons (proc 1) and it is an on-hit Daemon itself", 'Two Programs share the id "x"']);
  assert.equal(
    humanizeError('stacks "on: target" need a unit; put the block inside a delivery or a trigger, or use "on: self"', "stk.stack", BLOCKS),
    'Stacks "Stack bearer: The unit hit" need a unit; put the block inside a delivery or a trigger, or use "Stack bearer: Me"',
  );
  assert.equal(humanizeError("a shot needs something in onHit or onEnd", "del.line", BLOCKS), 'A shot needs something in "On hit" or "On end"');
  // Garbage in, no exceptions out.
  assert.doesNotThrow(() => placeErrors({ id: "x", root: 5 }, ["", "root.do[999999999999] (x): y", "Program \"\": root.a.b.c: d"], BLOCKS));
});

test("editor: sliders and steps stay inside every parameter's domain", () => {
  for (const spec of Object.values(BLOCKS)) {
    for (const [name, ps] of Object.entries(spec.params) as [string, ParamSpec][]) {
      if (ps.kind !== "number") continue;
      const what = `${spec.id}.${name}`;
      const hi = sliderMax(ps);
      if (sliderScale(ps) !== "lin") assert.equal(hi, SLIDER_STEPS, what);
      assert.equal(fromSlider(ps, 0), ps.min, what);
      assert.equal(fromSlider(ps, hi), ps.max, what);
      let last = -Infinity;
      for (let pos = 0; pos <= hi; pos++) {
        const v = fromSlider(ps, pos);
        assert.ok(validParam(ps, v), `${what}: ${v}`);
        assert.ok(v >= last, `${what}: the slider runs one way`);
        last = v;
      }
      const probe = ps.def ?? ps.min;
      const back = fromSlider(ps, toSlider(ps, probe));
      assert.ok(Math.abs(back - probe) <= Math.max(stepFor(ps), probe * 0.05), `${what}: ${probe} -> ${back}`);
      if (ps.integer) assert.equal(stepFor(ps), 1, what);
    }
  }
  assert.equal(stepFor({ min: 0, max: 1 }), 0.05);
  assert.equal(sliderScale({ min: 0.5, max: 600 }), "log");
});

test("editor: amounts keep their shortest form", () => {
  assert.deepEqual(amountParts({ flat: 70, compute: 0.6 }), {
    flat: 70,
    ...Object.fromEntries(BODY_SCALE_STATS.map(stat => [stat.key, stat.key === "compute" ? 0.6 : 0])),
    perStack: 0,
    perMetre: 0,
  });
  for (const stat of BODY_SCALE_STATS) {
    const amount = { flat: 12, [stat.key]: stat.amtCap };
    assert.deepEqual(amountValue(amountParts(amount)), amount);
  }
  assert.equal(amountValue(amountParts(40)), 40);
  assert.deepEqual(amountValue(amountParts({ flat: 0, weaponPower: 1.1 })), { weaponPower: 1.1 });
  assert.equal(amountValue(amountParts("x")), 0);
  for (const p of ALL()) {
    walkNodes(p, (n) => {
      const spec = BLOCKS[n.block];
      for (const [name, ps] of Object.entries(spec.params) as [string, ParamSpec][]) {
        if (ps.kind !== "amount" || n[name] === undefined) continue;
        const v = amountValue(amountParts(n[name]));
        assert.ok(validParam(ps, v), `${p.id} ${n.block}.${name}`);
        assert.deepEqual(amountParts(v), amountParts(n[name]));
      }
    });
  }
  assert.ok(isNode({ block: "x" }) && !isNode(null) && !isNode([]));
});

test("editor: undo and redo step through the edits; edits of one field in quick succession are one step", () => {
  const def = clone(botPrograms().find((p) => p.id === "needle") as ProgramDef);
  const h = new EditHistory(def);
  assert.equal(h.canUndo, false);
  const line = nodeAt(def, "root.do[0]") as PlainNode;
  // A slider drag: many values of one field within a moment are one step.
  for (const [i, r] of [12, 11, 10, 9].entries()) {
    line.range = r;
    h.record(def, "root.do[0]|p:range", 1000 + i * 50);
  }
  def.name = "Thin Needle";
  h.record(def, "header|name", 1300);
  // A structural edit never merges.
  addChild(def, "root.do[0]", "onHit", createNode("cc.slow", BLOCKS), BLOCKS);
  h.record(def, null, 1310);
  const back1 = h.undo() as ProgramDef;
  assert.equal(((back1.root as PlainNode).do as PlainNode[])[0].onHit instanceof Array && (((back1.root as PlainNode).do as PlainNode[])[0].onHit as unknown[]).length, 1, "the added slow is gone");
  const back2 = h.undo() as ProgramDef;
  assert.equal(back2.name, "Needle", "then the name");
  const back3 = h.undo() as ProgramDef;
  assert.equal((nodeAt(back3, "root.do[0]") as PlainNode).range, 13, "then the whole drag at once");
  assert.equal(h.undo(), null, "nothing before the start");
  assert.equal((nodeAt(h.redo() as ProgramDef, "root.do[0]") as PlainNode).range, 9, "redo brings the drag back");
  assert.equal(h.canRedo, true);
  // A new edit after an undo drops what could have been redone.
  const now = h.redo() as ProgramDef;
  now.name = "Other";
  h.record(now, "header|name", 9000);
  assert.equal(h.canRedo, false);
  // The same field after a pause is a new step; an unchanged definition records nothing.
  now.name = "Other 2";
  h.record(now, "header|name", 12000);
  h.record(now, "header|name", 12001);
  assert.equal((h.undo() as ProgramDef).name, "Other");
  h.reset(now);
  assert.equal(h.canUndo || h.canRedo, false, "opening another Program starts over");
});

test("editor: parameters that do nothing in the combination are named with the reason", () => {
  // Damage without a percentage part: the share and its cap do nothing; per metre counts only below a skillshot.
  const lance = clone(botPrograms().find((p) => p.id === "lance") as ProgramDef);
  const dmg = inertParams(lance, "root.do[0].onHit[0]", BLOCKS);
  assert.ok(dmg.has("pct") && dmg.has("pctCap"));
  assert.ok(!dmg.has("amount.perMetre"), "below a skillshot's hits the distance counts");
  assert.ok(dmg.has("amount.perStack"));
  const n = nodeAt(lance, "root.do[0].onHit[0]") as PlainNode;
  n.pctOf = "max";
  assert.ok(inertParams(lance, "root.do[0].onHit[0]", BLOCKS).has("pctCap"), "a share of 0 has nothing to cap");
  n.pct = 0.05;
  assert.ok(!inertParams(lance, "root.do[0].onHit[0]", BLOCKS).has("pctCap"));
  // A ground circle below another delivery lies where that delivery hit: its range is not used.
  const mire = clone(botPrograms().find((p) => p.id === "mire") as ProgramDef);
  assert.ok(!inertParams(mire, "root.do[0]", BLOCKS).has("range"), "at cast level the range pulls the point in");
  const nested: ProgramDef = { id: "x", root: { block: "act.active", do: [{ block: "del.line", range: 10, width: 1, speed: 20, onHit: [{ block: "del.circle", range: 8, radius: 2, effects: [{ block: "dmg.direct", amount: 30 }] }] }] } };
  assert.match(inertParams(nested, "root.do[0].onHit[0]", BLOCKS).get("range") ?? "", /where that delivery hit/);
  assert.equal(inertParams(nested, "root.do[0].onHit[0].effects[0]", BLOCKS).has("amount.perMetre"), false, "the distance the shot flew carries down to what its hit sets off");
  assert.equal(inertParams(mire, "root.do[0].atPoint[0].effects[0]", BLOCKS).has("amount.perMetre"), true, "no shot above: nothing counts metres");
  // A timer that runs once has no interval; a stun's extra per metre counts only below a skillshot.
  const timer: ProgramDef = { id: "t", root: { block: "act.active", do: [{ block: "del.delay", seconds: 1, repeat: 1, then: [{ block: "del.nova", radius: 3, effects: [{ block: "cc.stun", seconds: 1 }] }] }] } };
  assert.ok(inertParams(timer, "root.do[0]", BLOCKS).has("interval"));
  const stun = inertParams(timer, "root.do[0].then[0].effects[0]", BLOCKS);
  assert.ok(stun.has("perMetre") && stun.has("maxSeconds"));
  // Directly in the always-on part a buff lasts while the Program is on.
  const passive: ProgramDef = { id: "p", root: { block: "act.passive", standing: [{ block: "st.buff", stat: "plating", amount: 10, seconds: 5 }] } };
  assert.match(inertParams(passive, "root.standing[0]", BLOCKS).get("seconds") ?? "", /as long as the Program is on/);
  // Consuming stacks adds none and lets none fade.
  const consume: ProgramDef = { id: "c", root: { block: "act.active", do: [{ block: "del.target_enemy", range: 8, effects: [{ block: "stk.stack", key: "mark", op: "consume" }] }] } };
  const st = inertParams(consume, "root.do[0].effects[0]", BLOCKS);
  assert.ok(st.has("add") && st.has("seconds") && st.has("threshold") && !st.has("max"));
  // Without direct hits the proc coefficient counts nothing.
  assert.equal(hasDirectHits(lance), true);
  assert.equal(hasDirectHits(passive), false);
  // Every example and bot Program: reasons are plain sentences.
  for (const p of ALL()) {
    walkNodes(p, (_node, path) => {
      for (const why of inertParams(p, path, BLOCKS).values()) assert.match(why, /^[A-Z"].*\.$/, `${p.id} ${path}: ${why}`);
    });
  }
});

test("editor: a new block starts with values that fit where it goes", () => {
  const zoneProgram: ProgramDef = {
    id: "z",
    root: { block: "act.active", do: [{ block: "del.circle", range: 10, radius: 3, atPoint: [{ block: "wld.zone", radius: 3, seconds: 3, interval: 0.5 }] }] },
  };
  // Damage below a zone: sixty per cast split over six pulses, not sixty on every pulse.
  const inZone = placeContext(zoneProgram, "root.do[0].atPoint[0]", "effects", BLOCKS);
  assert.equal(inZone.runs, 6);
  assert.equal(inZone.hasUnit, true);
  assert.equal(createNode("dmg.direct", BLOCKS, 0, inZone).amount, 8, "45 for an area over 6 pulses, rounded");
  // A single target keeps the full value; a timer that runs three times splits it.
  const shot = clone(botPrograms().find((p) => p.id === "needle") as ProgramDef);
  assert.equal(createNode("dmg.direct", BLOCKS, 0, placeContext(shot, "root.do[0]", "onHit", BLOCKS)).amount, 60);
  const timer: ProgramDef = { id: "t", root: { block: "act.active", do: [{ block: "del.delay", seconds: 1, repeat: 3, then: [] }] } };
  const inTimer = placeContext(timer, "root.do[0]", "then", BLOCKS);
  assert.equal(inTimer.runs, 3);
  assert.equal(inTimer.atCast, true, "a timer keeps the aim of the cast");
  // A condition at cast level reads the owner (there is no unit); inside a delivery the unit hit.
  const atCast = placeContext(shot, "root", "do", BLOCKS);
  assert.equal(createNode("cnd.hp", BLOCKS, 0, atCast).who, "self");
  assert.equal(createNode("cnd.hp", BLOCKS, 0, placeContext(shot, "root.do[0]", "onHit", BLOCKS)).who, "target");
  assert.equal(createNode("stk.stack", BLOCKS, 0, atCast).on, "self");
  // And it compiles where it was put: a condition added at cast level is valid at once.
  const withCondition = clone(shot);
  addChild(withCondition, "root", "do", createNode("cnd.hp", BLOCKS, 0, atCast), BLOCKS);
  addChild(withCondition, "root.do[1]", "then", createNode("def.shield", BLOCKS, 0, placeContext(withCondition, "root.do[1]", "then", BLOCKS)), BLOCKS);
  assert.deepEqual(compileProgram(withCondition, BLOCKS, settings).errors, []);
});
