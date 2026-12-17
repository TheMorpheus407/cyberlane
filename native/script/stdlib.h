// The Lua code that ships with the host and runs next to every script (packages/script-host/src/stdlib.generated.ts),
// and the fingerprint of the runtime (native-fingerprint.generated.ts). The texts are long, so each is a function
// with the value inside (guide: module-level values); the body is written by native/script/embed.py.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::script {

/** lua/host/prelude.lua: the sandbox, the decoders and the entry points, in the form of the native variant. */
std::string PRELUDE_SOURCE();

/** lua/host/api.lua: the module `require("cyberlane")`. */
std::string API_SOURCE();

/** lua/lib/<name>.lua: the helper library, `require("cyberlane.<name>")`. */
base::Record<std::string> LIBRARY();

/**
 * The identity of the runtime a package's behaviour is fixed with; part of every package's hash (host: libraryHash).
 * Kept equal to the TypeScript host's, so that a package locks to the same hash in both while both are played; it
 * changes when the Lua build or the library changes.
 */
std::string NATIVE_RUNTIME_HASH();

}  // namespace cl::script
