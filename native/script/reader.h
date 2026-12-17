// The view reader: unpacks a view packet into fresh Lua tables through the Lua C API. It is what
// packages/script-host/src/view-wasm.ts assembled into the WebAssembly runtime, written in C++: the same tables, built
// by the same calls in the same order (table sizes, field order, integer and float subtypes, nil for absent fields),
// so that a script walks them as it did in the browser. It runs no VM instruction. Inside native/script only: the
// host reaches it through LuaVm::viewDecoder().
#pragma once

#include <memory>

#include "base/base.h"
#include "script/schema.h"

struct lua_State;

namespace cl::script::reader {

/** The schema made ready for reading: one plan per struct. Lives as long as the Lua state that uses it. */
class Plans;

/** Plans for the view and its events (VIEW() and EVENTS() of schema.h). */
std::shared_ptr<Plans> compile(base::Ref<Struct> view, base::Array<base::Ref<Struct>> events);

/**
 * Pushes the reader onto the stack of `L` as a C closure over `plans` (the caller keeps them alive): called with
 * (packet, one-based position, string pool, table of empty maps), it returns the view and the next position.
 */
void push(lua_State* L, Plans* plans);

}  // namespace cl::script::reader
