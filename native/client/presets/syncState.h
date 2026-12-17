// SyncState of packages/client/src/presets/storage.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.

#pragma once

#include "base/base.h"

namespace cl::client {

CL_ENUM(SyncState, local, account, unsaved);

}  // namespace cl::client
