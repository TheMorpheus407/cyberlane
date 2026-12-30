// Shift + right click (settings: "Shift + right click attack-moves") through the client's input path: intents go into
// the session, and the command that leaves for the server is looked at. With the setting on, the drawing side
// (MatchInput.cpp) sends AttackMoveTo with whatever is under the pointer; MoveTo and AttackUnit, its other right
// clicks, lead to the same order while Shift is held. The match is the tape "skirmish" up to a frame in which an enemy and an allied Drone are in
// sight; from there on the test plays by itself.
#include "base/test.h"
#include "client/game/predict.h"
#include "client/seam/netTransport.h"
#include "client/session/client.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"
#include "tests/client/seamTapeFile.h"
#include "tests/client/tapeReplay.h"

namespace cl::client {

namespace {

class RecordedTransport : public Transport {
 public:
  void open(std::string /*url*/) override {}
  void send(std::string /*text*/) override {}
  void close() override {}
  base::Array<TransportEvent> poll() override { return pending.splice(0); }

  base::Array<TransportEvent> pending;
};

struct Field {
  base::Ref<HeadlessClient> client;
  double frameSeconds = 0;
  double enemy = -1;
  double ally = -1;
  double x = 0;
  double y = 0;
};

/** The tape played until an enemy unit and an allied Drone can be clicked. */
Field field() {
  const auto lines = base::split(base::readTextFile(tapeFile("skirmish.tape.jsonl")), "\n");
  const auto transport = base::create<RecordedTransport>();
  Field f{.client = base::create<HeadlessClient>(
              base::make<ClientOptions>({.serverUrl = "ws://tape/ws", .transport = transport, .store = createMemoryStore()}))};
  f.frameSeconds = base::Json::parse(lines[0])["frameSeconds"].asNumber();
  for (double i = 1; i < lines.length() && !lines[i].empty(); i++) {
    const auto line = base::Json::parse(lines[i]);
    transport->pending = eventsOf(line["rx"]);
    for (const auto& intent : line["in"].asArray()) f.client->send(intent.asObject());
    const auto frame = f.client->advance(f.frameSeconds);
    if (frame["screen"].asString() != "Match" || !frame["self"]["alive"].truthy()) continue;
    const auto match = *f.client->session->match;
    f.enemy = f.ally = -1;
    for (const auto& e : (*match->latest)->entities) {
      if (e->kind != sim::EntityViewKind::drone) continue;
      (base::str(e->team) == base::str((*match->latest)->team) ? f.ally : f.enemy) = e->id;
    }
    if (f.enemy < 0 || f.ally < 0) continue;
    f.x = match->predictor->x;
    f.y = match->predictor->y;
    f.client->takeSent();
    return f;
  }
  test::fail("the tape has no frame with an enemy and an allied Drone");
  return f;
}

/** Sends the intents in one frame and returns the commands that left for the server. */
base::Array<sim::Command> play(const Field& f, base::Array<PlayerIntent> intents) {
  for (const auto& intent : intents) f.client->send(intent);
  f.client->advance(f.frameSeconds);
  const base::Array<sim::Command> out;
  for (const auto& msg : f.client->takeSent())
    if (const auto cmd = msg.tryAs<protocol::ClientMessageCmd>()) out.push(cmd->cmd);
  return out;
}

PlayerIntent shift(bool held) {
  return PlayerIntent{{"type", "ShiftLayer"}, {"held", held}};
}

PlayerIntent setting(bool on) {
  return PlayerIntent{{"type", "SettingSet"}, {"id", "attackMoveClick"}, {"on", on}};
}

base::Json point(const Field& f) {
  return base::Json(base::JsonObject{{"x", f.x}, {"y", f.y}});
}

PlayerIntent ground(const Field& f) {
  return PlayerIntent{{"type", "MoveTo"}, {"pos", point(f)}, {"held", false}};
}

PlayerIntent unit(const Field& f, double id) {
  return PlayerIntent{{"type", "AttackUnit"}, {"target", id}, {"pos", point(f)}};
}

/** What the drawing side sends for the click with the setting on; -1 is the ground. */
PlayerIntent attackMove(const Field& f, double id) {
  return PlayerIntent{{"type", "AttackMoveTo"}, {"pos", point(f)}, {"target", id}};
}

/** The one order among the commands of a frame (a script or auto-buy may send others). */
sim::Command order(base::Array<sim::Command> sent) {
  const auto orders =
      sent.filter([](sim::Command c) { return c.is<sim::CommandMove>() || c.is<sim::CommandAttack>() || c.is<sim::CommandAttackMove>(); });
  test::equal(orders.length(), 1, base::cat("one order per click: ", base::toJson(sent).stringify()));
  return orders[0];
}

}  // namespace

CL_TEST("shift + right click, setting on: attack-move on the ground, the enemy first, an allied Drone denied") {
  const auto f = field();
  play(f, {setting(true), shift(true)});

  for (const auto& click : base::Array<PlayerIntent>{attackMove(f, -1), ground(f)}) {
    const auto walk = order(play(f, {click}));
    test::ok(walk.is<sim::CommandAttackMove>(), base::toJson(walk).stringify());
    test::equal(walk.as<sim::CommandAttackMove>()->target.has(), false, "on the ground it has no target");
  }
  for (const auto& click : base::Array<PlayerIntent>{attackMove(f, f.enemy), unit(f, f.enemy)}) {
    const auto enemy = order(play(f, {click}));
    test::ok(enemy.is<sim::CommandAttackMove>(), base::toJson(enemy).stringify());
    test::equal(*enemy.as<sim::CommandAttackMove>()->target, f.enemy, "it attacks the enemy under the pointer first");
  }
  for (const auto& click : base::Array<PlayerIntent>{attackMove(f, f.ally), unit(f, f.ally)}) {
    const auto deny = order(play(f, {click}));
    test::ok(deny.is<sim::CommandAttack>(), base::toJson(deny).stringify());
    test::equal(deny.as<sim::CommandAttack>()->target, f.ally);
    test::equal(deny.as<sim::CommandAttack>()->allowOwn.orElse(false), true, "an own Drone needs the explicit permission");
  }

  // Without Shift the setting changes nothing.
  play(f, {shift(false)});
  test::ok(order(play(f, {ground(f)})).is<sim::CommandMove>(), "Shift is up: a walk");
}

CL_TEST("shift + right click, setting off: the plain right click") {
  const auto f = field();
  play(f, {setting(false), shift(true)});

  test::ok(order(play(f, {ground(f)})).is<sim::CommandMove>(), "on the ground: a walk");

  const auto enemy = order(play(f, {unit(f, f.enemy)}));
  test::ok(enemy.is<sim::CommandAttack>(), base::toJson(enemy).stringify());
  test::equal(enemy.as<sim::CommandAttack>()->target, f.enemy);
  test::equal(enemy.as<sim::CommandAttack>()->allowOwn.has(), false);

  test::ok(order(play(f, {unit(f, f.ally)})).is<sim::CommandMove>(), "an allied Drone is no target: a walk to it");

  // Switched on again in the same match, it counts at the next click.
  play(f, {setting(true)});
  test::ok(order(play(f, {ground(f)})).is<sim::CommandAttackMove>());
}

}  // namespace cl::client
