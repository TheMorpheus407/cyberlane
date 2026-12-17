// Public surface of the rules core.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/systems/commands.h"
#include "sim/systems/damage.h"
#include "sim/systems/drones.h"
#include "sim/systems/economy.h"
#include "sim/systems/events.h"
#include "sim/systems/hashState.h"
#include "sim/systems/movement.h"
#include "sim/systems/respawn.h"
#include "sim/systems/step.h"
#include "sim/systems/swing.h"
#include "sim/systems/targeting.h"
#include "sim/systems/transaction.h"
#include "sim/systems/vision.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"
#include "sim/world/pathfind.h"
#include "sim/world/world.h"

// ---- M3: Programs and pricing
#include "sim/pricing/preview.h"
#include "sim/pricing/price.h"
#include "sim/pricing/reference.h"
#include "sim/programs/blocks/del.h"
#include "sim/programs/blocks/interference.h"
#include "sim/programs/lineage.h"
#include "sim/programs/registry.h"
#include "sim/programs/runtime.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/programs/uptime.h"
#include "sim/programs/validate.h"

// ---- Shop catalogue and scaling breakdowns
#include "sim/shop/index.h"
#include "sim/view/view.h"

// ---- M5: neutral objectives
#include "sim/math/hash.h"
#include "sim/math/prng.h"
#include "sim/systems/objectives.h"
