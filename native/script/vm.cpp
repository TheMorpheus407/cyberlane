// One Lua state (vm.h): packages/script-host/src/vm.ts on native Lua. The allocator with its limit, the count hook
// with the budget, compiling, the host function and the protected call do what they did there, step for step; what
// was WebAssembly plumbing (the instance, the heap views, copying bytes in and out) is gone. Platform code: it works
// with the Lua C API. Lua is built as C++ (native/third_party/CMakeLists.txt), so a Lua error is an exception and
// unwinds C++ frames properly.
#include "script/vm.h"

#include <cstdlib>
#include <cstring>
#include <exception>
#include <limits>
#include <memory>
#include <vector>

#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
#include "script/env.h"
#include "script/reader.h"
#include "script/schema.h"

namespace cl::script {

namespace {

/**
 * How much of a native byte counts against the memory limit. The limit was set for the WebAssembly Lua, whose
 * pointers are four bytes; here they are eight, and an object is at most twice as large (a table's nodes, a call's
 * record), a string or a list of numbers hardly larger. Counted at half, nothing that fitted there is refused here:
 * a recursion still ends in "stack overflow" before it ends in "memory", as the sandbox's tests expect. What a
 * script reads as its memory (stats, limits) is in these units.
 */
constexpr double MEMORY_SHARE = 0.5;

/** Longest error text handed out; a script can raise megabytes. */
constexpr double MAX_ERROR_TEXT = 4000;

}  // namespace

struct LuaVm::State {
  State() = default;
  State(const State&) = delete;
  State& operator=(const State&) = delete;
  ~State() {
    if (L != nullptr) lua_close(L);
  }

  LuaVm* vm = nullptr;
  lua_State* L = nullptr;
  std::string dead;
  bool isDead = false;
  int tracebackRef = 0;
  double budget = std::numeric_limits<double>::infinity();
  bool overBudget = false;
  /** Time limit of the budget in progress on the clock of nowMs; 0 for none. */
  double deadline = 0;
  bool overTime = false;
  /** The block Lua was last refused, to recognise its second request after the emergency collection. */
  void* retryPtr = reinterpret_cast<void*>(static_cast<std::intptr_t>(-1));
  std::size_t retrySize = 0;
  bool outOfMemory = false;
  std::vector<base::Fn<base::Uint8Array(std::string, std::string)>> hostFns;
  std::shared_ptr<reader::Plans> plans;
};

namespace {

void hook(lua_State* L1, lua_Debug* /*ar*/);

LuaVm::State* stateOf(lua_State* L) {
  void* ud = nullptr;
  lua_getallocf(L, &ud);
  return static_cast<LuaVm::State*>(ud);
}

void* allocate(void* ud, void* ptr, std::size_t osize, std::size_t nsize) {
  auto* st = static_cast<LuaVm::State*>(ud);
  LuaVm* vm = st->vm;
  if (nsize == 0) {
    if (ptr != nullptr) {
      vm->memoryUsed -= static_cast<double>(osize) * MEMORY_SHARE;
      std::free(ptr);
    }
    return nullptr;
  }
  // For a new block `osize` is a type tag, not a size.
  const double delta = (ptr != nullptr ? static_cast<double>(nsize) - static_cast<double>(osize) : static_cast<double>(nsize)) * MEMORY_SHARE;
  if (vm->memoryUsed + delta > vm->memoryLimit) {
    // Lua answers a refusal with a full collection and asks once more for the same block. A second refusal means the
    // script really needs more than it may have. It could catch the error and try again, with a full collection
    // every time and hardly an instruction in between, so from here on the budget is gone: the count hook ends the
    // call the next time it runs.
    if (st->retryPtr == ptr && st->retrySize == nsize) {
      st->outOfMemory = true;
      st->budget = -1;
      if (st->L != nullptr) lua_sethook(st->L, hook, LUA_MASKCOUNT, 1);
    }
    st->retryPtr = ptr;
    st->retrySize = nsize;
    return nullptr;
  }
  if (delta > 0) st->retryPtr = reinterpret_cast<void*>(static_cast<std::intptr_t>(-1));
  void* p = std::realloc(ptr, nsize);
  if (p != nullptr) {
    vm->memoryUsed += delta;
    if (vm->memoryUsed > vm->memoryPeak) vm->memoryPeak = vm->memoryUsed;
  }
  return p;
}

// The count hook. Once the budget is gone the hook switches the running thread to "every instruction" and raises an
// error: a script can catch that error with pcall, but the very next instruction outside the protected call raises it
// again, in every coroutine that keeps running. Each pcall level takes one error and executes nothing, so the stack
// unwinds to the host within a bounded number of steps.
void hook(lua_State* L1, lua_Debug* /*ar*/) {
  LuaVm::State* st = stateOf(L1);
  LuaVm* vm = st->vm;
  vm->instructions += HOOK_GRAIN;
  // The optional time limit is looked at here, every HOOK_GRAIN instructions: it ends a call whose single
  // instructions are slow (a sort, a large text), which the count alone would let run for a long time.
  if (st->deadline > 0 && !st->overTime && nowMs() > st->deadline) {
    st->overTime = true;
    st->budget = -1;
  }
  if (vm->instructions > st->budget) {
    st->overBudget = true;
    lua_sethook(L1, hook, LUA_MASKCOUNT, 1);
    lua_pushstring(L1, st->overTime ? "time limit exceeded" : "instruction budget exceeded");
    lua_error(L1);
  }
}

std::string readString(lua_State* L, int index) {
  std::size_t length = 0;
  const char* text = lua_tolstring(L, index, &length);
  if (text == nullptr) return "";
  // Lossy on purpose, as TextDecoder: bytes that are not UTF-8 become replacement characters.
  return decodeUtf8Lossy(std::string(text, length));
}

std::string errorText(lua_State* L) {
  const std::string text = lua_type(L, -1) == LUA_TSTRING ? readString(L, -1) : "(error value is not a text)";
  return base::length(text) > MAX_ERROR_TEXT ? base::slice(text, 0, MAX_ERROR_TEXT) + " ..." : text;
}

std::string bytesOf(base::Uint8Array bytes) {
  std::string out;
  out.reserve(static_cast<std::size_t>(bytes.length()));
  for (const double b : bytes) out.push_back(static_cast<char>(static_cast<unsigned char>(b)));
  return out;
}

int panic(lua_State* L) {
  throw std::runtime_error(errorText(L));
}

/** The host function: two texts in, a byte string out; a failure of the host becomes a Lua error of the caller. */
int callHost(lua_State* L1) {
  LuaVm::State* st = stateOf(L1);
  const auto index = static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(lua_touserdata(L1, lua_upvalueindex(1))));
  bool failed = false;
  {
    std::string out;
    try {
      const std::string op = readString(L1, 1);
      const std::string arg = readString(L1, 2);
      out = bytesOf(st->hostFns[index](op, arg));
    } catch (const std::exception& e) {
      out = e.what();
      failed = true;
    }
    lua_pushlstring(L1, out.data(), out.size());
  }
  if (failed) return lua_error(L1);
  return 1;
}

}  // namespace

// ---- CallArg --------------------------------------------------------------------------------------------------------

CallArg::CallArg(std::string text) : kind(Kind::text), text(std::move(text)) {}
CallArg::CallArg(double integer) : kind(Kind::integer), number(integer) {}
CallArg::CallArg(base::Uint8Array bytes) : kind(Kind::bytes), chunks{bytes} {}
CallArg::CallArg(base::Array<base::Uint8Array> parts) : kind(Kind::parts), chunks(std::move(parts)) {}
CallArg::CallArg(base::Ref<CallRef> ref) : kind(Kind::ref), number(ref->ref) {}

// ---- LuaVm ----------------------------------------------------------------------------------------------------------

LuaVm::LuaVm(double limit) : memoryLimit(limit), state_(base::create<State>()) {
  state_->vm = this;
}

base::Ref<LuaVm> LuaVm::create(base::Ref<VmOptions> options) {
  const base::Ref<LuaVm> vm = base::create<LuaVm>(options->memoryBytes);
  State* st = &*vm->state_;
  st->L = lua_newstate(allocate, st);
  if (st->L == nullptr) base::fail("the Lua state could not be created inside the memory limit");
  // An error outside any protected call (pushing an argument when memory is exhausted) ends in the panic function.
  // There it becomes a C++ exception: the call fails with "crash" and the state is not used again, as a trap of the
  // WebAssembly runtime did; the process goes on.
  lua_atpanic(st->L, panic);
  luaL_openlibs(st->L);
  lua_sethook(st->L, hook, LUA_MASKCOUNT, static_cast<int>(HOOK_GRAIN));
  return vm;
}

double LuaVm::luaVersion() {
  return lua_version(state_->L);
}

base::Null<std::string> LuaVm::deadReason() {
  if (!state_->isDead) return base::none;
  return state_->dead;
}

// LuaVm::viewDecoder() is in viewDecoder.cpp: the only place that needs the body of schema.cpp, so that a program
// that hands the schema over itself (the tests of the Lua state) links without it.
double LuaVm::viewDecoderFor(base::Ref<Struct> view, base::Array<base::Ref<Struct>> events) {
  if (!state_->plans) state_->plans = reader::compile(view, events);
  reader::push(state_->L, state_->plans.get());
  return luaL_ref(state_->L, LUA_REGISTRYINDEX);
}

void LuaVm::beginBudget(double instructions, double milliseconds) {
  this->instructions = 0;
  state_->budget = instructions;
  state_->overBudget = false;
  state_->overTime = false;
  state_->deadline = milliseconds > 0 ? nowMs() + milliseconds : 0;
  lua_sethook(state_->L, hook, LUA_MASKCOUNT, static_cast<int>(HOOK_GRAIN));
}

bool LuaVm::timedOut() {
  return state_->overTime;
}

void LuaVm::charge(double instructions) {
  this->instructions += instructions;
}

double LuaVm::compile(const std::string& source, const std::string& chunkName) {
  if (state_->isDead) base::fail("the Lua state is gone: " + state_->dead);
  lua_State* L = state_->L;
  const int status = luaL_loadbufferx(L, source.data(), source.size(), chunkName.c_str(), "t");
  if (status != LUA_OK) {
    const std::string message = errorText(L);
    lua_settop(L, 0);
    base::fail(message);
  }
  return luaL_ref(L, LUA_REGISTRYINDEX);
}

double LuaVm::hostFunction(base::Fn<base::Uint8Array(std::string op, std::string arg)> fn) {
  lua_State* L = state_->L;
  const std::size_t index = state_->hostFns.size();
  state_->hostFns.push_back(std::move(fn));
  lua_pushlightuserdata(L, reinterpret_cast<void*>(static_cast<std::uintptr_t>(index)));
  lua_pushcclosure(L, callHost, 1);
  return luaL_ref(L, LUA_REGISTRYINDEX);
}

void LuaVm::setTraceback(double ref) {
  state_->tracebackRef = static_cast<int>(ref);
}

base::Ref<CallResult> LuaVm::call(double fn, base::Array<CallArg> args, bool keep) {
  State* st = &*state_;
  if (st->isDead) return base::make<CallResult>({.ok = false, .kind = CallResultKind::crash, .message = st->dead});
  lua_State* L = st->L;
  try {
    lua_settop(L, 0);
    int msgh = 0;
    if (st->tracebackRef != 0) {
      lua_rawgeti(L, LUA_REGISTRYINDEX, st->tracebackRef);
      msgh = 1;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, static_cast<lua_Integer>(fn));
    for (const auto& a : args) {
      switch (a.kind) {
        case CallArg::Kind::text:
          lua_pushlstring(L, a.text.data(), a.text.size());
          break;
        case CallArg::Kind::integer:
          lua_pushinteger(L, static_cast<lua_Integer>(a.number));
          break;
        case CallArg::Kind::bytes:
        case CallArg::Kind::parts: {
          std::string all;
          for (const auto& part : a.chunks) all += bytesOf(part);
          lua_pushlstring(L, all.data(), all.size());
          break;
        }
        case CallArg::Kind::ref:
          lua_rawgeti(L, LUA_REGISTRYINDEX, static_cast<lua_Integer>(a.number));
          break;
      }
    }
    const int status = lua_pcallk(L, static_cast<int>(args.length()), 1, msgh, 0, nullptr);
    if (status != LUA_OK) {
      const std::string message = errorText(L);
      lua_settop(L, 0);
      const CallResultKind kind = st->outOfMemory || status == LUA_ERRMEM ? CallResultKind::memory
                                  : st->overBudget                        ? CallResultKind::budget
                                                                          : CallResultKind::error;
      return base::make<CallResult>({.ok = false, .kind = kind, .message = message});
    }
    // A script that swallowed the error of a limit and returned normally has still gone over the limit.
    if (st->overBudget || st->outOfMemory) {
      lua_settop(L, 0);
      return base::make<CallResult>({.ok = false,
                                     .kind = st->outOfMemory ? CallResultKind::memory : CallResultKind::budget,
                                     .message = st->outOfMemory ? "not enough memory"
                                                : st->overTime  ? "time limit exceeded"
                                                                : "instruction budget exceeded"});
    }
    std::string value;
    if (keep) {
      value = base::str(static_cast<double>(luaL_ref(L, LUA_REGISTRYINDEX)));
    } else if (lua_type(L, -1) == LUA_TSTRING) {
      value = readString(L, -1);
    }
    lua_settop(L, 0);
    return base::make<CallResult>({.ok = true, .value = value});
  } catch (const std::exception& e) {
    // A failure inside the runtime. The state cannot be trusted any more.
    st->isDead = true;
    st->dead = std::string("the Lua runtime failed: ") + e.what();
    return base::make<CallResult>({.ok = false, .kind = CallResultKind::crash, .message = st->dead});
  }
}

}  // namespace cl::script
