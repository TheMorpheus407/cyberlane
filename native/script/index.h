// Lua 5.4 as WebAssembly for player scripts and bots: locked script packages, the sandbox, the public scripting
// API, automation levels. Runs in Node and in a browser's Web Worker (worker-entry.ts is the worker's entry,
// ScriptWorker the client's handle on it). Reading files is in ./node.ts.
#pragma once

#include "base/base.h"
#include "script/control.h"
#include "script/draw.h"
#include "script/host.h"
#include "script/package.h"
#include "script/schema.h"
#include "script/sha256.h"
#include "script/stdlib.h"
