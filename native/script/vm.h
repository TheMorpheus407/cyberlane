// One Lua 5.4 state, linked natively (native/third_party/lua, the commit wasmoon 1.16.0 builds), reached through its
// C API. This file is the only place of the host that talks to Lua.
//
// What it guarantees to the rest of the host, as packages/script-host/src/vm.ts did inside WebAssembly:
// - Memory is bounded: the state allocates through an allocator that refuses to go beyond the limit.
// - Running time is bounded and deterministic: a count hook adds up executed VM instructions, and a call that goes
//   over its budget is ended by an error that script code cannot hold on to.
// - Nothing of the host enters the Lua state except byte strings, numbers, the one host function given to `boot` and
//   the view reader.
// - A script behaves as it did in the browser: the string hash seed is the one every WebAssembly state had
//   (native/third_party/cl/cl_luaconf.h), and the inexact math functions are musl's, as there.
//
// Differences to vm.ts, all from what WebAssembly forced: `create` is synchronous; there is one form (vm.ts's
// "native" variant: views are built by a C function and cost no VM instructions), so `variant` is gone; the state is
// closed when the object goes, instead of with its WebAssembly instance.
#pragma once

#include <string>

#include "base/base.h"
#include "script/schema.h"

namespace cl::script {

/** Instructions between two runs of the count hook: the grain of the budget. */
inline constexpr double HOOK_GRAIN = 1000;

/** error: the script raised an error. budget: it ran out of instructions. memory: out of memory. crash: the runtime itself failed. */
CL_ENUM(CallResultKind, error, budget, memory, crash);

/** What `call` gives back. `ok`: `value` holds the result. Not `ok`: `kind` and `message` say why. */
struct CallResult {
  bool ok;
  std::string value = "";
  base::Opt<CallResultKind> kind = base::none;
  std::string message = "";
};
CL_FIELDS(CallResult, ok, value, kind, message);

/** A Lua value the host keeps in the registry, passed to `call` (`{ ref }`). */
struct CallRef {
  double ref;
};
CL_FIELDS(CallRef, ref);

/** One argument of `call`: a text, an integer, a byte string, a byte string in parts, or a kept Lua value. */
class CallArg {
 public:
  CallArg(std::string text);                     // NOLINT(google-explicit-constructor): as in TypeScript's union
  CallArg(double integer);                       // NOLINT(google-explicit-constructor)
  CallArg(base::Uint8Array bytes);               // NOLINT(google-explicit-constructor)
  CallArg(base::Array<base::Uint8Array> parts);  // NOLINT(google-explicit-constructor)
  CallArg(base::Ref<CallRef> ref);               // NOLINT(google-explicit-constructor)

  CL_ENUM(Kind, text, integer, bytes, parts, ref);
  Kind kind;
  std::string text;
  double number = 0;
  base::Array<base::Uint8Array> chunks;
};

struct VmOptions {
  /** Upper bound of the Lua state's memory in bytes. */
  double memoryBytes;
};
CL_FIELDS(VmOptions, memoryBytes);

class LuaVm : public base::Self {
 public:
  /** A fresh state with the standard libraries opened (the prelude makes the sandbox). Throws base::Error if it cannot be made. */
  static base::Ref<LuaVm> create(base::Ref<VmOptions> options);
  /** Only for `create`, which opens the state. */
  explicit LuaVm(double limit);

  /** Bytes the Lua state holds right now, and the most it ever held. */
  double memoryUsed = 0;
  double memoryPeak = 0;
  /** Upper bound of the state's memory in bytes; a host sets it before it loads a script. */
  double memoryLimit;
  /** Instructions used by the call in progress (or the last one), in steps of HOOK_GRAIN. */
  double instructions = 0;

  /** LUA_VERSION_NUM of the runtime: 504 for Lua 5.4. */
  double luaVersion();
  /** Null while the state is usable; otherwise why it is not. */
  base::Null<std::string> deadReason();
  /**
   * The view reader as a Lua function, kept in the registry: (packet, one-based position, string pool, table of empty
   * maps) -> view, next position (script/reader.h). It builds tables through the C API and costs no VM instructions.
   */
  double viewDecoder();
  /** The same reader for a schema given here (viewDecoder() gives schema.h's VIEW() and EVENTS()). */
  double viewDecoderFor(base::Ref<Struct> view, base::Array<base::Ref<Struct>> events);
  /**
   * Starts a new budget: the next calls may use up to `instructions` VM instructions together. With `milliseconds`
   * above 0 they are also ended once that much time has passed; unlike the count, that limit depends on the machine.
   */
  void beginBudget(double instructions, double milliseconds = 0);
  /** True if the last budget ended on its time limit and not on its count. */
  bool timedOut();
  /** Books work the host did on the script's behalf against its budget (price previews, for example). */
  void charge(double instructions);
  /** Compiles Lua source text (never a precompiled chunk) and returns a reference to the function. Throws with the compiler's message. */
  double compile(const std::string& source, const std::string& chunkName);
  /**
   * Wraps a host function as a Lua function taking two texts and returning a byte string, and returns a reference to
   * it. A base::Error thrown by `fn` becomes a Lua error in the calling script.
   */
  double hostFunction(base::Fn<base::Uint8Array(std::string op, std::string arg)> fn);
  /** The function that turns an error into an error with a stack trace; set once by the host. */
  void setTraceback(double ref);
  /**
   * Calls the referenced Lua function inside the current budget. With `keep`, the first result is stored and its
   * reference returned as text; otherwise the first result is returned if it is a text, else "".
   */
  base::Ref<CallResult> call(double fn, base::Array<CallArg> args, bool keep = false);

  /** The Lua state and what the hook and the allocator keep (script/vm.cpp); it closes the state when it goes. */
  struct State;

 private:
  base::Ref<State> state_;
};

}  // namespace cl::script
