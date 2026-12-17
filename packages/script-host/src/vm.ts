// One Lua 5.4 state inside its own WebAssembly instance (wasmoon's build of the reference interpreter), reached
// through the raw C API. This file is the only place that talks to the runtime.
//
// What it guarantees to the rest of the host:
// - Memory is bounded: the state allocates through an allocator that refuses to go beyond the limit.
// - Running time is bounded and deterministic: a count hook adds up executed VM instructions, and a call that
//   goes over its budget is ended by an error that script code cannot hold on to (see `hook`).
// - Nothing of the host enters the Lua state except byte strings, numbers and the one host function given to
//   `boot`. Lua code cannot reach JavaScript objects, because there are none in its world.
// - A fresh instance per state makes a script's behaviour a function of its inputs: the seed of Lua's string
//   hashing depends on the clock and on addresses, so the clock is pinned while the state is created and no
//   other state shares the instance's memory.
import wasmoon from "wasmoon";
import { nativeRuntime } from "./native-runtime.ts";
import type { NativeRuntime } from "./native-runtime.ts";
import { hostVariant } from "./performance.ts";
import type { HostVariant } from "./performance.ts";
import { nowMs, utf8Decoder, utf8Encoder } from "./env.ts";

/** The part of wasmoon's module object that is used here. */
interface Emscripten {
  HEAPU8: Uint8Array;
  HEAPU32: Uint32Array;
  _malloc(size: number): number;
  _free(ptr: number): void;
  _realloc(ptr: number, size: number): number;
  addFunction(fn: (...args: number[]) => number | void, signature: string): number;
  _lua_newstate(alloc: number, ud: number): number;
  _luaL_openlibs(L: number): void;
  _lua_version(L: number): number;
  _lua_settop(L: number, index: number): void;
  _lua_gettop(L: number): number;
  _lua_pushlstring(L: number, ptr: number, len: number): number;
  _lua_pushinteger(L: number, n: bigint): void;
  _lua_pushvalue(L: number, index: number): void;
  _lua_pushcclosure(L: number, fn: number, upvalues: number): void;
  _lua_tolstring(L: number, index: number, lenPtr: number): number;
  _lua_type(L: number, index: number): number;
  _lua_rawgeti(L: number, index: number, n: bigint): number;
  _luaL_ref(L: number, table: number): number;
  _luaL_loadbufferx(L: number, buf: number, size: number, name: number, mode: number): number;
  _lua_pcallk(L: number, nargs: number, nresults: number, msgh: number, ctx: number, k: number): number;
  _lua_sethook(L: number, fn: number, mask: number, count: number): void;
  _lua_error(L: number): number;
}

interface WasmoonModule {
  LuaFactory: new (wasmUri?: string, environment?: Record<string, string>) => { getLuaModule(): Promise<{ module: Emscripten }> };
}

const LUA_REGISTRYINDEX = -1001000;
const LUA_MASKCOUNT = 8;
const LUA_TSTRING = 4;
const LUA_OK = 0;
const LUA_ERRMEM = 4;

/** Instructions between two runs of the count hook: the grain of the budget. */
export const HOOK_GRAIN = 1000;

export type CallArg = string | number | Uint8Array | Uint8Array[];

export type CallResult =
  | { ok: true; value: string }
  | {
      ok: false;
      /** error: the script raised an error. budget: it ran out of instructions. memory: out of memory. crash: the runtime itself failed. */
      kind: "error" | "budget" | "memory" | "crash";
      message: string;
    };

export interface VmOptions {
  /** Upper bound of the Lua state's memory in bytes. */
  memoryBytes: number;
  /** Where the browser finds wasmoon's glue.wasm. Node finds it next to the package. */
  wasmUri?: string;
}

const FIXED_ENVIRONMENT: Record<string, string> = { LANG: "C.UTF-8", _: "lua" };

/** Longest error text handed out; a script can raise megabytes. */
const MAX_ERROR_TEXT = 4000;

export class LuaVm {
  private readonly m: Emscripten;
  readonly variant: HostVariant;
  private readonly native?: NativeRuntime;
  private readonly L: number;
  private readonly hookPtr: number;
  private scratch = 0;
  private scratchSize = 0;
  private readonly lenPtr: number;
  private readonly modeText: number;
  private dead: string | null = null;
  private tracebackRef = 0;

  /** Bytes the Lua state holds right now, and the most it ever held. */
  memoryUsed = 0;
  memoryPeak = 0;
  /** Upper bound of the state's memory in bytes; a host sets it before it loads a script. */
  memoryLimit: number;
  /** Instructions used by the call in progress (or the last one), in steps of HOOK_GRAIN. */
  instructions = 0;
  private budget = Infinity;
  private overBudget = false;
  /** Time limit of the budget in progress on the clock of nowMs; 0 for none. */
  private deadline = 0;
  private overTime = false;
  /** The block Lua was last refused, to recognise its second request after the emergency collection. */
  private retryPtr = -1;
  private retrySize = 0;
  private outOfMemory = false;

  private constructor(m: Emscripten, limit: number, variant: HostVariant, native?: NativeRuntime) {
    this.m = m;
    this.variant = variant;
    this.native = native;
    this.memoryLimit = limit;
    const alloc = m.addFunction((_ud: number, ptr: number, osize: number, nsize: number): number => {
      if (nsize === 0) {
        if (ptr !== 0) {
          this.memoryUsed -= osize;
          m._free(ptr);
        }
        return 0;
      }
      // For a new block `osize` is a type tag, not a size.
      const delta = ptr !== 0 ? nsize - osize : nsize;
      if (this.memoryUsed + delta > this.memoryLimit) {
        // Lua answers a refusal with a full collection and asks once more for the same block. A second refusal
        // means the script really needs more than it may have. It could catch the error and try again, with a
        // full collection every time and hardly an instruction in between, so from here on the budget is gone:
        // the count hook ends the call the next time it runs (at once on the main thread, within HOOK_GRAIN
        // instructions inside a coroutine).
        if (this.retryPtr === ptr && this.retrySize === nsize) {
          this.outOfMemory = true;
          this.budget = -1;
          m._lua_sethook(this.L, this.hookPtr, LUA_MASKCOUNT, 1);
        }
        this.retryPtr = ptr;
        this.retrySize = nsize;
        return 0;
      }
      if (delta > 0) this.retryPtr = -1;
      const p = m._realloc(ptr, nsize);
      if (p !== 0) {
        this.memoryUsed += delta;
        if (this.memoryUsed > this.memoryPeak) this.memoryPeak = this.memoryUsed;
      }
      return p;
    }, "iiiii");
    // Lua seeds its string hashing from the clock and from addresses. The addresses are the same in every fresh
    // instance; the clock is pinned for the one call that reads it.
    const realNow = Date.now;
    Date.now = () => 0;
    try {
      this.L = m._lua_newstate(alloc, 0);
    } finally {
      Date.now = realNow;
    }
    if (this.L === 0) throw new Error("the Lua state could not be created inside the memory limit");
    m._luaL_openlibs(this.L);
    this.lenPtr = m._malloc(8);
    this.modeText = this.cString("t");
    // The count hook. Once the budget is gone the hook switches the running thread to "every instruction" and
    // raises an error: a script can catch that error with pcall, but the very next instruction outside the
    // protected call raises it again, in every coroutine that keeps running. Each pcall level takes one error and
    // executes nothing, so the stack unwinds to the host within a bounded number of steps.
    this.hookPtr = m.addFunction((L1: number, _ar: number): void => {
      this.instructions += HOOK_GRAIN;
      // The optional time limit is looked at here, every HOOK_GRAIN instructions: it ends a call whose single
      // instructions are slow (a sort, a large text), which the count alone would let run for a long time.
      if (this.deadline > 0 && !this.overTime && nowMs() > this.deadline) {
        this.overTime = true;
        this.budget = -1;
      }
      if (this.instructions > this.budget) {
        this.overBudget = true;
        m._lua_sethook(L1, this.hookPtr, LUA_MASKCOUNT, 1);
        this.pushString(L1, this.overTime ? "time limit exceeded" : "instruction budget exceeded");
        m._lua_error(L1);
      }
    }, "vii");
    m._lua_sethook(this.L, this.hookPtr, LUA_MASKCOUNT, HOOK_GRAIN);
  }

  static async create(options: VmOptions): Promise<LuaVm> {
    const { LuaFactory } = wasmoon as unknown as WasmoonModule;
    // Outside Node the runtime would fetch its WebAssembly file from a public CDN if it is not told where it
    // lies. A game client ships that file itself; nothing is loaded from elsewhere behind its back.
    const inNode = typeof (globalThis as unknown as { process?: { versions?: { node?: string } } }).process?.versions?.node === "string";
    if (!inNode && !options.wasmUri) throw new Error("the script host needs `wasmUri` in a browser: the address of wasmoon's glue.wasm as the client serves it");
    // The runtime writes a process environment into its memory, and two entries of it follow the machine: LANG
    // (the browser's or Node's language) and "_" (the path of the running program). Their lengths shift every
    // address in the Lua state, and addresses decide Lua's hash seed and with it the order in which `pairs`
    // walks a table. Pinned, a script behaves the same in Node, in a browser and from any folder.
    const variant = hostVariant();
    const native = variant === "native" ? await nativeRuntime(options.wasmUri) : undefined;
    const lua = await new LuaFactory(native?.uri ?? options.wasmUri, FIXED_ENVIRONMENT).getLuaModule();
    return new LuaVm(lua.module, options.memoryBytes, variant, native);
  }

  /** LUA_VERSION_NUM of the runtime: 504 for Lua 5.4. */
  get luaVersion(): number {
    return this.m._lua_version(this.L);
  }

  /** Null while the state is usable; otherwise why it is not. */
  get deadReason(): string | null {
    return this.dead;
  }

  /** One closure upvalue: host-owned NUL-terminated schema field names. */
  viewDecoder(): number {
    if (!this.native) throw new Error("native reader is disabled");
    const ptr = this.m._malloc(this.native.keys.length);
    this.m.HEAPU8.set(this.native.keys, ptr);
    this.m._lua_pushinteger(this.L, BigInt(ptr));
    this.m._lua_pushcclosure(this.L, this.native.entry, 1);
    return this.m._luaL_ref(this.L, LUA_REGISTRYINDEX);
  }

  private cString(text: string): number {
    const bytes = utf8Encoder.encode(text);
    const ptr = this.m._malloc(bytes.length + 1);
    this.m.HEAPU8.set(bytes, ptr);
    this.m.HEAPU8[ptr + bytes.length] = 0;
    return ptr;
  }

  private ensureScratch(size: number): number {
    if (size > this.scratchSize) {
      if (this.scratch !== 0) this.m._free(this.scratch);
      this.scratchSize = Math.max(size, this.scratchSize * 2, 65536);
      this.scratch = this.m._malloc(this.scratchSize);
      if (this.scratch === 0) throw new Error("the WebAssembly memory is exhausted");
    }
    return this.scratch;
  }

  private pushBytes(L: number, parts: Uint8Array[]): void {
    let total = 0;
    for (const p of parts) total += p.length;
    const ptr = this.ensureScratch(total);
    let at = ptr;
    for (const p of parts) {
      // HEAPU8 is read anew every time: the heap object is replaced when the memory grows.
      this.m.HEAPU8.set(p, at);
      at += p.length;
    }
    this.m._lua_pushlstring(L, ptr, total);
  }

  private pushString(L: number, text: string): void {
    this.pushBytes(L, [utf8Encoder.encode(text)]);
  }

  private readString(index: number): string {
    const ptr = this.m._lua_tolstring(this.L, index, this.lenPtr);
    if (ptr === 0) return "";
    const len = this.m.HEAPU32[this.lenPtr >> 2];
    // A copy: the decoder must not read from memory that a later call may move.
    return utf8Decoder.decode(this.m.HEAPU8.slice(ptr, ptr + len));
  }

  private errorText(): string {
    const text = this.m._lua_type(this.L, -1) === LUA_TSTRING ? this.readString(-1) : "(error value is not a text)";
    return text.length > MAX_ERROR_TEXT ? text.slice(0, MAX_ERROR_TEXT) + " ..." : text;
  }

  /**
   * Starts a new budget: the next calls may use up to `instructions` VM instructions together. With
   * `milliseconds` above 0 they are also ended once that much time has passed; unlike the count, that limit
   * depends on the machine, so it is meant as a safety net far above what a script needs.
   */
  beginBudget(instructions: number, milliseconds = 0): void {
    this.instructions = 0;
    this.budget = instructions;
    this.overBudget = false;
    this.overTime = false;
    this.deadline = milliseconds > 0 ? nowMs() + milliseconds : 0;
    this.m._lua_sethook(this.L, this.hookPtr, LUA_MASKCOUNT, HOOK_GRAIN);
  }

  /** True if the last budget ended on its time limit and not on its count. */
  get timedOut(): boolean {
    return this.overTime;
  }

  /** Books work the host did on the script's behalf against its budget (price previews, for example). */
  charge(instructions: number): void {
    this.instructions += instructions;
  }

  /**
   * Compiles Lua source text (never a precompiled chunk) and returns a reference to the function.
   * Throws with the compiler's message.
   */
  compile(source: string, chunkName: string): number {
    if (this.dead !== null) throw new Error("the Lua state is gone: " + this.dead);
    const bytes = utf8Encoder.encode(source);
    const name = this.cString(chunkName);
    const buf = this.m._malloc(Math.max(1, bytes.length));
    this.m.HEAPU8.set(bytes, buf);
    const status = this.m._luaL_loadbufferx(this.L, buf, bytes.length, name, this.modeText);
    this.m._free(buf);
    this.m._free(name);
    if (status !== LUA_OK) {
      const message = this.errorText();
      this.m._lua_settop(this.L, 0);
      throw new Error(message);
    }
    return this.m._luaL_ref(this.L, LUA_REGISTRYINDEX);
  }

  /**
   * Wraps a host function as a Lua function taking two texts and returning a byte string, and returns a reference to it.
   * An exception thrown by `fn` becomes a Lua error in the calling script.
   */
  hostFunction(fn: (op: string, arg: string) => Uint8Array): number {
    const ptr = this.m.addFunction((L1: number): number => {
      let result: Uint8Array | null = null;
      let failure = "";
      try {
        const op = utf8Decoder.decode(this.sliceArg(L1, 1));
        const arg = utf8Decoder.decode(this.sliceArg(L1, 2));
        result = fn(op, arg);
      } catch (err) {
        failure = err instanceof Error ? err.message : String(err);
      }
      if (result === null) {
        this.pushString(L1, failure);
        this.m._lua_error(L1);
        return 0;
      }
      this.pushBytes(L1, [result]);
      return 1;
    }, "ii");
    this.m._lua_pushcclosure(this.L, ptr, 0);
    return this.m._luaL_ref(this.L, LUA_REGISTRYINDEX);
  }

  private sliceArg(L1: number, index: number): Uint8Array {
    const ptr = this.m._lua_tolstring(L1, index, this.lenPtr);
    if (ptr === 0) return new Uint8Array(0);
    const len = this.m.HEAPU32[this.lenPtr >> 2];
    return this.m.HEAPU8.slice(ptr, ptr + len);
  }

  /** The function that turns an error into an error with a stack trace; set once by the host. */
  setTraceback(ref: number): void {
    this.tracebackRef = ref;
  }

  /**
   * Calls the referenced Lua function inside the current budget. Arguments are texts, byte strings, integers or
   * references to Lua values (`{ ref }`). With `keep`, the first result is stored and its reference returned as
   * text; otherwise the first result is returned if it is a text, else "".
   */
  call(fn: number, args: (CallArg | { ref: number })[], keep = false): CallResult {
    if (this.dead !== null) return { ok: false, kind: "crash", message: this.dead };
    const m = this.m;
    const L = this.L;
    try {
      m._lua_settop(L, 0);
      let msgh = 0;
      if (this.tracebackRef !== 0) {
        m._lua_rawgeti(L, LUA_REGISTRYINDEX, BigInt(this.tracebackRef));
        msgh = 1;
      }
      m._lua_rawgeti(L, LUA_REGISTRYINDEX, BigInt(fn));
      for (const a of args) {
        if (typeof a === "string") this.pushString(L, a);
        else if (typeof a === "number") m._lua_pushinteger(L, BigInt(a));
        else if (a instanceof Uint8Array) this.pushBytes(L, [a]);
        else if (Array.isArray(a)) this.pushBytes(L, a);
        else m._lua_rawgeti(L, LUA_REGISTRYINDEX, BigInt(a.ref));
      }
      const status = m._lua_pcallk(L, args.length, 1, msgh, 0, 0);
      if (status !== LUA_OK) {
        const message = this.errorText();
        m._lua_settop(L, 0);
        const kind = this.outOfMemory || status === LUA_ERRMEM ? "memory" : this.overBudget ? "budget" : "error";
        return { ok: false, kind, message };
      }
      // A script that swallowed the error of a limit and returned normally has still gone over the limit.
      if (this.overBudget || this.outOfMemory) {
        m._lua_settop(L, 0);
        return { ok: false, kind: this.outOfMemory ? "memory" : "budget", message: this.outOfMemory ? "not enough memory" : this.overTime ? "time limit exceeded" : "instruction budget exceeded" };
      }
      let value = "";
      if (keep) value = String(m._luaL_ref(L, LUA_REGISTRYINDEX));
      else if (m._lua_type(L, -1) === LUA_TSTRING) value = this.readString(-1);
      m._lua_settop(L, 0);
      return { ok: true, value };
    } catch (err) {
      // A trap or an abort inside the runtime. The instance cannot be trusted any more.
      this.dead = "the Lua runtime failed: " + (err instanceof Error ? err.message : String(err));
      return { ok: false, kind: "crash", message: this.dead };
    }
  }
}
