// Commands and command windows. Commands are buffered when they arrive and take effect together at the next
// window boundary, ordered by seat and sequence number. That equalises every ping below the window length.
#pragma once

#include "base/base.h"

#include <string>

namespace cl::sim {

struct MatchContext;
struct World;
struct ProgramDef;
struct QuoteRef;
struct BuildRequest;

/**
 * What a player may ask for. `target` is an entity handle from the player's own view.
 * - cast: use a Program of the own build. `target` names a unit for targeted Programs, `x`, `y` an aim point for
 *   everything that is aimed or placed. The cast is checked when the command is applied.
 * - cancel: end the own channel.
 * - quote: ask what a build would cost right now; the answer is a private `quote` event.
 * - commit: buy a build. With `quote` the commit is bound to an earlier quote and refused if the build revision
 *   or the cost has changed since.
 * - attackMove: walk to the point and attack the enemies that come into attack range on the way (units before
 *   structures, never own Drones); with `target`, attack that unit first. At the point it stays in attack mode
 *   (orders.ts); another movement or attack command ends it. Added in the M2/M3 merge, so that clients and
 *   scripts need not run the rule.
 * - attack with `keep`: when the target is gone, stay in attack mode as an attack-move standing where the
 *   Operative is. The client sends it for a click on an enemy; without it the order ends with
 *   its target and the Operative stands guard like any without an order (orders.ts).
 * - stop: ends the order and makes the Operative hold: it takes no target by itself until its next move, attack
 *   or attack-move. A script that picks every target itself sends `stop` between them.
 * Reserved for later milestones: summonCommand, ping, say.
 */
CL_ENUM(CommandTag, move, stop, attack, attackMove, cast, cancel, quote, commit);

struct CommandMove {
  CommandTag type = CommandTag::move;
  double x;
  double y;
};
CL_FIELDS(CommandMove, type, x, y);
CL_TAG(CommandMove, type);

struct CommandStop {
  CommandTag type = CommandTag::stop;
};
CL_FIELDS(CommandStop, type);
CL_TAG(CommandStop, type);

struct CommandAttack {
  CommandTag type = CommandTag::attack;
  double target;
  base::Opt<bool> allowOwn = base::none;
  base::Opt<bool> keep = base::none;
};
CL_FIELDS(CommandAttack, type, target, allowOwn, keep);
CL_TAG(CommandAttack, type);

struct CommandAttackMove {
  CommandTag type = CommandTag::attackMove;
  double x;
  double y;
  base::Opt<double> target = base::none;
};
CL_FIELDS(CommandAttackMove, type, x, y, target);
CL_TAG(CommandAttackMove, type);

struct CommandCast {
  CommandTag type = CommandTag::cast;
  std::string program;
  base::Opt<double> target = base::none;
  base::Opt<double> x = base::none;
  base::Opt<double> y = base::none;
};
CL_FIELDS(CommandCast, type, program, target, x, y);
CL_TAG(CommandCast, type);

struct CommandCancel {
  CommandTag type = CommandTag::cancel;
};
CL_FIELDS(CommandCancel, type);
CL_TAG(CommandCancel, type);

struct CommandQuote {
  CommandTag type = CommandTag::quote;
  // Untrusted as it was sent: checked only to be an object here and
  // validated by normaliseBuild (systems/transaction), which answers each defect with an event.
  base::Json build;
};
CL_FIELDS(CommandQuote, type, build);
CL_TAG(CommandQuote, type);

struct CommandCommit {
  CommandTag type = CommandTag::commit;
  // Untrusted as it was sent, see CommandQuote.
  base::Json build;
  base::Opt<base::Ref<QuoteRef>> quote = base::none;
};
CL_FIELDS(CommandCommit, type, build, quote);
CL_TAG(CommandCommit, type);

using Command = base::Union<CommandMove, CommandStop, CommandAttack, CommandAttackMove, CommandCast, CommandCancel, CommandQuote, CommandCommit>;

/**
 * A build as a command names it: the whole purchase state. Augments that are left out count as level 0, and a
 * missing `programs` list means no Programs. Definitions are untrusted data and are validated when applied.
 */
struct BuildRequest {
  base::Record<double> augments;
  base::Opt<base::Array<base::Ref<ProgramDef>>> programs = base::none;
};
CL_FIELDS(BuildRequest, augments, programs);

struct CommandEnvelope {
  double seat;
  /** Per-seat counter, assigned on arrival. */
  double seq;
  /** Window in which the command arrived; it is applied at the end of that window. */
  double window;
  Command cmd;
};
CL_FIELDS(CommandEnvelope, seat, seq, window, cmd);

double currentWindow(base::Ref<MatchContext> ctx, base::Ref<World> world);

/** Structural check of untrusted input. Rule checks happen when the command is applied. */
bool isWellFormed(base::Json cmd);

/**
 * Accepts a command from a seat into the buffer of the current window. Returns the stamped envelope (which is
 * what a command log records) or null if the command was dropped.
 */
base::Null<base::Ref<CommandEnvelope>> submitCommand(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat, base::Json cmd);

/** Feeds a recorded envelope back in, for replays. The envelope must belong to the current window. */
void resubmitEnvelope(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<CommandEnvelope> env);

/**
 * Applies the buffered commands of the windows that have ended. Per seat, one movement command, one action
 * (attack, cast or cancel), one quote and one shop transaction take effect, the latest of each; they are applied
 * in that order, seat by seat.
 */
void applyCommands(base::Ref<MatchContext> ctx, base::Ref<World> world);

}  // namespace cl::sim
