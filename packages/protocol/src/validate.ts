// Validation of untrusted client input. Every accepted message is rebuilt from scratch out of checked fields, so
// nothing the client sent (extra keys, prototypes, odd number values) travels further than this file.
import type { BuildRequest, Command, ProgramDef } from "@cyberlane/sim";
import type { BotStyle, ClientMessage, ClientMessageType, ErrorCode } from "./messages.ts";
import { BOT_STYLES, isAutomationLevel, isFigure, SCRIPT_HASH_PATTERN, SCRIPT_NAME_PATTERN, MAX_BUILD_MESSAGE_BYTES, MAX_CLIENT_MESSAGE_BYTES, PARTY_CODE_LENGTH, ROOM_CODE_ALPHABET, ROOM_CODE_LENGTH } from "./messages.ts";

export type Checked<T> = { ok: true; value: T } | { ok: false; code: ErrorCode; detail: string };

/** Largest coordinate a move may name. The core clamps to the map anyway; this keeps logs and hashes sane. */
export const MAX_COORDINATE = 100000;
/** Handles are positive 31-bit integers. */
export const MAX_HANDLE = 2147483647;
export const MAX_AUGMENT_LEVEL = 999;
export const MAX_AUGMENT_KEYS = 32;
/** Programs a build message may carry. The core's own limit (balance.programs) is lower; this only bounds the message. */
export const MAX_BUILD_PROGRAMS = 32;
/** Nesting depth of a Program definition (objects and lists) and number of values in one build message. */
export const MAX_DEFINITION_DEPTH = 32;
export const MAX_DEFINITION_VALUES = 8000;
/** Longest text inside a Program definition (names, block ids, keys, enum values). */
export const MAX_DEFINITION_TEXT = 48;
/** Raw name length accepted before sanitising (the sanitised name is shorter). */
const MAX_RAW_NAME = 64;

const FIELDS: Record<ClientMessageType, readonly string[]> = {
  hello: ["t", "v", "name", "token", "ticket"],
  queue: ["t", "mode"],
  unqueue: ["t"],
  party: ["t", "op", "code"],
  create: ["t", "mode", "map", "bots", "automation"],
  join: ["t", "code"],
  config: ["t", "mode", "map", "bots", "automation"],
  seat: ["t", "seat"],
  figure: ["t", "figure"],
  script: ["t", "script"],
  start: ["t"],
  leave: ["t"],
  loading: ["t", "progress"],
  ready: ["t"],
  cmd: ["t", "n", "cmd"],
  ping: ["t", "c"],
};

const COMMAND_FIELDS: Record<Command["type"], readonly string[]> = {
  move: ["type", "x", "y"],
  stop: ["type"],
  attack: ["type", "target", "allowOwn", "keep"],
  attackMove: ["type", "x", "y", "target"],
  cast: ["type", "program", "target", "x", "y"],
  cancel: ["type"],
  quote: ["type", "build"],
  commit: ["type", "build", "quote"],
};

/** Commands that carry a whole build and may therefore use the larger message limit. */
export const BUILD_COMMANDS: ReadonlySet<string> = new Set(["quote", "commit"]);

const ID_PATTERN = /^[a-z0-9-]{1,24}$/;
/** Program ids as the core accepts them (programs/validate.ts). */
const PROGRAM_ID_PATTERN = /^[a-z0-9][a-z0-9_-]{0,31}$/;
/** Keys inside a Program definition: parameter and slot names of the blocks. */
const DEFINITION_KEY_PATTERN = /^[A-Za-z][A-Za-z0-9_]{0,31}$/;
/** Never accepted as keys, whatever the pattern says: they are special on plain objects. */
const FORBIDDEN_KEYS: ReadonlySet<string> = new Set(["constructor", "prototype", "toString", "valueOf", "hasOwnProperty"]);
const TOKEN_PATTERN = /^[A-Za-z0-9_-]{16,64}$/;
const AUGMENT_KEY_PATTERN = /^[A-Za-z][A-Za-z0-9_]{0,23}$/;

function fail<T>(code: ErrorCode, detail: string): Checked<T> {
  return { ok: false, code, detail };
}

function ok<T>(value: T): Checked<T> {
  return { ok: true, value };
}

/** An object as JSON.parse makes it: not null, not an array, plain prototype. */
export function isPlainObject(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v) && Object.getPrototypeOf(v) === Object.prototype;
}

function hasOwn(o: object, k: string): boolean {
  return Object.prototype.hasOwnProperty.call(o, k);
}

function onlyFields(o: Record<string, unknown>, allowed: readonly string[]): boolean {
  for (const k of Object.keys(o)) if (!allowed.includes(k)) return false;
  return true;
}

function isFiniteNumber(v: unknown): v is number {
  return typeof v === "number" && Number.isFinite(v);
}

function isIntIn(v: unknown, lo: number, hi: number): v is number {
  return typeof v === "number" && Number.isInteger(v) && v >= lo && v <= hi;
}

/** Checks a command and returns a fresh, canonical copy of it. Rule checks happen later, in the core. */
export function validateCommand(raw: unknown): Checked<Command> {
  if (!isPlainObject(raw)) return fail("badCommand", "command must be an object");
  const type = raw.type;
  if (typeof type !== "string" || !hasOwn(COMMAND_FIELDS, type)) return fail("badCommand", "unknown command type");
  if (!onlyFields(raw, COMMAND_FIELDS[type as Command["type"]])) return fail("badCommand", "unexpected field in command");
  switch (type) {
    case "move": {
      const { x, y } = raw;
      if (!isFiniteNumber(x) || !isFiniteNumber(y)) return fail("badCommand", "move needs finite x and y");
      if (Math.abs(x) > MAX_COORDINATE || Math.abs(y) > MAX_COORDINATE) return fail("badCommand", "coordinate out of range");
      return ok({ type: "move", x, y });
    }
    case "stop":
      return ok({ type: "stop" });
    case "attack": {
      const { target, allowOwn, keep } = raw;
      if (!isIntIn(target, 1, MAX_HANDLE)) return fail("badCommand", "attack needs a positive integer handle");
      if (allowOwn !== undefined && typeof allowOwn !== "boolean") return fail("badCommand", "allowOwn must be a boolean");
      if (keep !== undefined && typeof keep !== "boolean") return fail("badCommand", "keep must be a boolean");
      return ok({ type: "attack", target, ...(allowOwn === true ? { allowOwn: true } : {}), ...(keep === true ? { keep: true } : {}) });
    }
    case "attackMove": {
      const { x, y, target } = raw;
      if (!isFiniteNumber(x) || !isFiniteNumber(y)) return fail("badCommand", "attackMove needs finite x and y");
      if (Math.abs(x) > MAX_COORDINATE || Math.abs(y) > MAX_COORDINATE) return fail("badCommand", "coordinate out of range");
      if (target === undefined) return ok({ type: "attackMove", x, y });
      if (!isIntIn(target, 1, MAX_HANDLE)) return fail("badCommand", "attackMove target must be a positive integer handle");
      return ok({ type: "attackMove", x, y, target });
    }
    case "cast": {
      const { program, target, x, y } = raw;
      if (typeof program !== "string" || !PROGRAM_ID_PATTERN.test(program)) return fail("badCommand", "cast needs a Program id");
      if (target !== undefined && !isIntIn(target, 1, MAX_HANDLE)) return fail("badCommand", "cast target must be a positive integer handle");
      if ((x === undefined) !== (y === undefined)) return fail("badCommand", "cast needs both x and y or neither");
      const out: Extract<Command, { type: "cast" }> = { type: "cast", program };
      if (target !== undefined) out.target = target;
      if (x !== undefined && y !== undefined) {
        if (!isFiniteNumber(x) || !isFiniteNumber(y)) return fail("badCommand", "cast needs finite x and y");
        if (Math.abs(x) > MAX_COORDINATE || Math.abs(y) > MAX_COORDINATE) return fail("badCommand", "coordinate out of range");
        out.x = x;
        out.y = y;
      }
      return ok(out);
    }
    case "cancel":
      return ok({ type: "cancel" });
    case "quote": {
      const build = validateBuild(raw.build);
      if (!build.ok) return build;
      return ok({ type: "quote", build: build.value });
    }
    case "commit": {
      const build = validateBuild(raw.build);
      if (!build.ok) return build;
      if (raw.quote === undefined) return ok({ type: "commit", build: build.value });
      const q = raw.quote;
      if (!isPlainObject(q) || !onlyFields(q, ["revision", "cost", "refund"])) return fail("badCommand", "quote must be { revision, cost, refund? }");
      if (!isIntIn(q.revision, 0, MAX_HANDLE)) return fail("badCommand", "quote revision must be a non-negative integer");
      if (!isFiniteNumber(q.cost) || q.cost < 0 || q.cost > 1e9) return fail("badCommand", "quote cost must be a non-negative number");
      if (q.refund !== undefined && (!isFiniteNumber(q.refund) || q.refund < 0 || q.refund > 1e9)) {
        return fail("badCommand", "quote refund must be a non-negative number");
      }
      const quote = q.refund !== undefined ? { revision: q.revision, cost: q.cost, refund: q.refund } : { revision: q.revision, cost: q.cost };
      return ok({ type: "commit", build: build.value, quote });
    }
  }
  return fail("badCommand", "unknown command type");
}

/**
 * Checks a build (`{ augments, programs? }`) and returns a fresh copy. Program definitions are untrusted JSON trees:
 * this keeps their shape (the rules core checks their meaning and answers with readable reasons) but rebuilds them
 * from plain values only: objects with simple keys, lists, finite numbers, short printable texts and booleans,
 * bounded in depth and size.
 */
export function validateBuild(raw: unknown): Checked<BuildRequest> {
  if (!isPlainObject(raw) || !onlyFields(raw, ["augments", "programs"])) return fail("badCommand", "build must be { augments, programs? }");
  const levels = raw.augments;
  if (!isPlainObject(levels)) return fail("badCommand", "augments must be an object");
  const keys = Object.keys(levels);
  if (keys.length > MAX_AUGMENT_KEYS) return fail("badCommand", "too many augments");
  const augments: Record<string, number> = {};
  for (const k of keys) {
    if (!AUGMENT_KEY_PATTERN.test(k) || FORBIDDEN_KEYS.has(k)) return fail("badCommand", "invalid augment id");
    const level = levels[k];
    if (!isIntIn(level, 0, MAX_AUGMENT_LEVEL)) return fail("badCommand", "augment level must be a small non-negative integer");
    augments[k] = level;
  }
  if (raw.programs === undefined) return ok({ augments });
  const list = raw.programs;
  if (!Array.isArray(list)) return fail("badCommand", "programs must be a list");
  if (list.length > MAX_BUILD_PROGRAMS) return fail("badCommand", "too many programs");
  const budget = { left: MAX_DEFINITION_VALUES };
  const programs: ProgramDef[] = [];
  for (const def of list) {
    if (!isPlainObject(def) || !onlyFields(def, ["id", "name", "proc", "root"])) return fail("badCommand", "a program must be { id, name?, proc?, root }");
    if (typeof def.id !== "string" || !PROGRAM_ID_PATTERN.test(def.id)) return fail("badCommand", "invalid program id");
    const out: ProgramDef = { id: def.id, root: null };
    if (def.name !== undefined) {
      if (!isCleanText(def.name)) return fail("badCommand", "program name must be a short printable text");
      out.name = def.name;
    }
    if (def.proc !== undefined) {
      if (!isFiniteNumber(def.proc)) return fail("badCommand", "proc must be a number");
      out.proc = def.proc;
    }
    const root = cleanDefinition(def.root, 1, budget);
    if (root === undefined) return fail("badCommand", "program definition is malformed or too large");
    out.root = root;
    programs.push(out);
  }
  return ok({ augments, programs });
}

function isCleanText(v: unknown): v is string {
  if (typeof v !== "string" || v.length > MAX_DEFINITION_TEXT) return false;
  UNPRINTABLE.lastIndex = 0;
  return !UNPRINTABLE.test(v);
}

/** A fresh copy of a definition subtree built from plain values only, or undefined if anything is off. */
function cleanDefinition(v: unknown, depth: number, budget: { left: number }): unknown {
  if (--budget.left < 0 || depth > MAX_DEFINITION_DEPTH) return undefined;
  if (typeof v === "boolean") return v;
  if (typeof v === "number") return Number.isFinite(v) ? v : undefined;
  if (typeof v === "string") return isCleanText(v) ? v : undefined;
  if (Array.isArray(v)) {
    const out: unknown[] = [];
    for (const item of v) {
      const c = cleanDefinition(item, depth + 1, budget);
      if (c === undefined) return undefined;
      out.push(c);
    }
    return out;
  }
  if (!isPlainObject(v)) return undefined;
  const out: Record<string, unknown> = {};
  for (const k of Object.keys(v)) {
    if (!DEFINITION_KEY_PATTERN.test(k) || FORBIDDEN_KEYS.has(k)) return undefined;
    const c = cleanDefinition(v[k], depth + 1, budget);
    if (c === undefined) return undefined;
    out[k] = c;
  }
  return out;
}

/**
 * Parses and checks one text frame from a client. Unknown types, unknown fields and values of the wrong type are
 * refused; the error detail is fixed text and never echoes client input. Messages are limited to
 * MAX_CLIENT_MESSAGE_BYTES, except a command that carries a build (quote, commit), which may use
 * MAX_BUILD_MESSAGE_BYTES.
 */
export function parseClientMessage(text: string): Checked<ClientMessage> {
  if (text.length > MAX_BUILD_MESSAGE_BYTES) return fail("tooLarge", `messages are limited to ${MAX_CLIENT_MESSAGE_BYTES} bytes`);
  // A large text is only parsed if it can be a build command at all; everything else large is refused unread.
  if (text.length > MAX_CLIENT_MESSAGE_BYTES && !/"type"\s*:\s*"(quote|commit)"/.test(text)) {
    return fail("tooLarge", `messages are limited to ${MAX_CLIENT_MESSAGE_BYTES} bytes`);
  }
  let raw: unknown;
  try {
    raw = JSON.parse(text);
  } catch {
    return fail("badJson", "message is not valid JSON");
  }
  if (!isPlainObject(raw)) return fail("badMessage", "message must be a JSON object");
  const t = raw.t;
  const carriesBuild = t === "cmd" && isPlainObject(raw.cmd) && typeof raw.cmd.type === "string" && BUILD_COMMANDS.has(raw.cmd.type);
  if (text.length > MAX_CLIENT_MESSAGE_BYTES && !carriesBuild) return fail("tooLarge", `messages are limited to ${MAX_CLIENT_MESSAGE_BYTES} bytes`);
  if (typeof t !== "string" || !hasOwn(FIELDS, t)) return fail("badMessage", "unknown message type");
  if (!onlyFields(raw, FIELDS[t as ClientMessageType])) return fail("badMessage", "unexpected field");
  switch (t as ClientMessageType) {
    case "hello": {
      const { v, name, token, ticket } = raw;
      if (!isIntIn(v, 0, 1_000_000)) return fail("badMessage", "hello needs a protocol version");
      if (typeof name !== "string" || name.length > MAX_RAW_NAME) return fail("badMessage", "name must be a short string");
      if (token !== undefined && (typeof token !== "string" || !TOKEN_PATTERN.test(token))) return fail("badMessage", "malformed token");
      if (ticket !== undefined && (typeof ticket !== "string" || !TOKEN_PATTERN.test(ticket))) return fail("badMessage", "malformed ticket");
      const hello: Extract<ClientMessage, { t: "hello" }> = { t: "hello", v, name };
      if (token !== undefined) hello.token = token;
      if (ticket !== undefined) hello.ticket = ticket;
      return ok(hello);
    }
    case "queue": {
      const mode = raw.mode;
      if (typeof mode !== "string" || !ID_PATTERN.test(mode)) return fail("badMessage", "malformed mode id");
      return ok({ t: "queue", mode });
    }
    case "unqueue":
      return ok({ t: "unqueue" });
    case "party": {
      const { op, code } = raw;
      if (op === "create" || op === "leave") {
        if (code !== undefined) return fail("badMessage", "unexpected field");
        return ok({ t: "party", op });
      }
      if (op !== "join") return fail("badMessage", "unknown party operation");
      if (typeof code !== "string" || code.length !== PARTY_CODE_LENGTH) return fail("badMessage", "malformed party code");
      const upper = code.toUpperCase();
      for (const ch of upper) if (!ROOM_CODE_ALPHABET.includes(ch)) return fail("badMessage", "malformed party code");
      return ok({ t: "party", op: "join", code: upper });
    }
    case "create":
    case "config": {
      const { mode, map, bots, automation } = raw;
      if (typeof mode !== "string" || !ID_PATTERN.test(mode)) return fail("badMessage", "malformed mode id");
      if (typeof map !== "string" || !ID_PATTERN.test(map)) return fail("badMessage", "malformed map id");
      const out: Extract<ClientMessage, { t: "create" | "config" }> = { t: t as "create" | "config", mode, map };
      if (bots !== undefined) {
        if (typeof bots !== "string" || !(BOT_STYLES as readonly string[]).includes(bots)) return fail("badMessage", "unknown bot style");
        out.bots = bots as BotStyle;
      }
      if (automation !== undefined) {
        if (!isAutomationLevel(automation)) return fail("badMessage", "unknown automation level");
        out.automation = automation;
      }
      return ok(out);
    }
    case "join": {
      const code = raw.code;
      if (typeof code !== "string" || code.length !== ROOM_CODE_LENGTH) return fail("badMessage", "malformed room code");
      const upper = code.toUpperCase();
      for (const ch of upper) if (!ROOM_CODE_ALPHABET.includes(ch)) return fail("badMessage", "malformed room code");
      return ok({ t: "join", code: upper });
    }
    case "seat": {
      const seat = raw.seat;
      if (seat !== null && !isIntIn(seat, 0, 63)) return fail("badMessage", "seat must be a small integer or null");
      return ok({ t: "seat", seat });
    }
    case "figure": {
      // Only the ids of the published cast; anything else (other names, case variants, prototype keys) is refused.
      const figure = raw.figure;
      if (!isFigure(figure)) return fail("badMessage", "unknown figure");
      return ok({ t: "figure", figure });
    }
    case "script": {
      // A claim is rebuilt from three checked texts; null withdraws it.
      const script = raw.script;
      if (script === null) return ok({ t: "script", script: null });
      if (!isPlainObject(script) || !onlyFields(script, ["name", "level", "hash"])) return fail("badMessage", "malformed script claim");
      const { name, level, hash } = script;
      if (typeof name !== "string" || !SCRIPT_NAME_PATTERN.test(name)) return fail("badMessage", "malformed script name");
      if (!isAutomationLevel(level) || level === "human") return fail("badMessage", "unknown script level");
      if (typeof hash !== "string" || !SCRIPT_HASH_PATTERN.test(hash)) return fail("badMessage", "malformed script hash");
      return ok({ t: "script", script: { name, level, hash } });
    }
    case "start":
      return ok({ t: "start" });
    case "leave":
      return ok({ t: "leave" });
    case "loading": {
      const progress = raw.progress;
      if (!isFiniteNumber(progress) || progress < 0 || progress > 1) return fail("badMessage", "progress must be a number from 0 to 1");
      return ok({ t: "loading", progress });
    }
    case "ready":
      return ok({ t: "ready" });
    case "cmd": {
      const n = raw.n;
      if (!isIntIn(n, 0, MAX_HANDLE)) return fail("badMessage", "cmd needs a non-negative integer n");
      const cmd = validateCommand(raw.cmd);
      if (!cmd.ok) return cmd;
      return ok({ t: "cmd", n, cmd: cmd.value });
    }
    case "ping": {
      const c = raw.c;
      if (!isFiniteNumber(c)) return fail("badMessage", "ping needs a finite number");
      return ok({ t: "ping", c });
    }
  }
  return fail("badMessage", "unknown message type");
}

// C0/C1 controls, zero-width and bidi formatting characters, BOM and the replacement character, built from code
// points so that no invisible character sits in this source file.
const UNPRINTABLE_RANGES: [number, number][] = [
  [0x00, 0x1f],
  [0x7f, 0x9f],
  [0x200b, 0x200f],
  [0x2028, 0x202e],
  [0x2060, 0x206f],
  [0xfeff, 0xfeff],
  [0xfffd, 0xfffd],
];
const UNPRINTABLE = new RegExp(
  "[" + UNPRINTABLE_RANGES.map(([a, b]) => `\\u${a.toString(16).padStart(4, "0")}-\\u${b.toString(16).padStart(4, "0")}`).join("") + "]",
  "g",
);

/**
 * Display names: control and formatting characters removed, whitespace collapsed, at most `max` characters
 * (code points). Empty names become `fallback`.
 */
export function sanitizeName(raw: string, max: number, fallback: string): string {
  const cleaned = raw.replace(UNPRINTABLE, "");
  const collapsed = cleaned.replace(/\s+/g, " ").trim();
  const chars = Array.from(collapsed).slice(0, max).join("").trim();
  return chars.length > 0 ? chars : fallback;
}
