// Execution contexts, runtime resource payments, used-program locks, and standing-passive lifecycle.
#pragma once

#include "base/base.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

base::Ref<Entity> ownerEntity(base::Ref<Rt> rt, base::Ref<Player> player);

base::Ref<Activation> newActivation(base::Ref<Rt> rt);

base::Ref<Exec> newExec(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<CompiledProgram> prog, ExecKind kind, base::Ref<Activation> act,
                        bool standing);

void recordUsedLock(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<CompiledProgram> prog, double minUntil = 0);

/** Locks the owning Program(s) of any active status on `e` matching `pred` (unifies base-acting standing passives). */
void lockProgramsByStatus(base::Ref<Rt> rt, base::Ref<Entity> e, base::Fn<bool(std::string kind, std::string stat)> pred);

/** Caps an expiry tick by a borrowed copy's hard lifetime (`x.expiresAt`), so no copy descendant outlives its borrow window. */
double capUntil(base::Ref<Rt> rt, base::Ref<Exec> x, double ticks);

base::Ref<CNode> rootOf(base::Ref<CompiledProgram> prog);

base::Null<std::string> canPay(base::Ref<Entity> e, base::Ref<RuntimeCost> cost, double credits);

void pay(base::Ref<Entity> e, base::Ref<RuntimeCost> cost, double share);

/** Credits per use: taken from the owner, who is told privately. Credits are only ever spent here. */
void payCredits(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<RuntimeCost> cost);

bool hasStanding(base::Ref<CompiledProgram> prog);

void startStanding(base::Ref<Rt> rt, base::Ref<Player> player, base::Ref<ProgramState> ps);

void stopStanding(base::Ref<Rt> rt, base::Ref<ProgramState> ps);

double periodOf(base::Ref<Rt> rt, base::Ref<CompiledProgram> prog);

}  // namespace cl::sim
