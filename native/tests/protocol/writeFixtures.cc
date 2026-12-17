// Generate the protocol samples with the same encoder and validator as the game.
// Run cl-protocol-fixtures --write after an intentional wire or content change. --check only compares bytes.
#include <exception>
#include <string>

#include "base/host.h"
#include "bots/index.h"
#include "league/content.h"
#include "protocol/codec.h"
#include "protocol/messages.h"
#include "protocol/snapshot.h"
#include "protocol/validate.h"
#include "sim/context.h"
#include "sim/systems/commands.h"
#include "sim/systems/events.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"
#include "sim/view/view.h"
#include "sim/world/world.h"
#include "tests/protocol/valueHash.h"

namespace cl::protocol {

static const std::string HASH = base::repeat("3f", 32);
static const std::string TOKEN = "k7Qm2xLw9ZpRt4VnB8sYc1Hd";
static const std::string VERSION = base::cat(PROTOCOL_VERSION);

/** A server message given as JSON, read into its type. */
static ServerMessage server(const std::string& json) {
  return base::castJson<ServerMessage>(base::Json::parse(json));
}

/** The `start` of seat 2 in a 2v2 on backstreet: map, balance, mode and pricing as content/ holds them now. */
static ServerMessage startMessage() {
  const auto content = league::loadContent("backstreet", "2v2");
  const auto ctx = sim::createContext(content->map, content->balance, content->mode, content->pricing);
  const auto roster = base::castJson<base::Array<base::Ref<RosterEntry>>>(base::Json::parse(base::cat(
      R"J([{"seat":0,"team":"A","name":"Ada","bot":null,"figure":"lux","script":{"name":"assist-orbwalk","level":"noMovement","hash":")J", HASH,
      R"J("}},{"seat":1,"team":"A","name":"Denier","bot":"denier","figure":"hush"},)J",
      R"J({"seat":2,"team":"B","name":"Björn Ünal","bot":null,"figure":"magpie"},{"seat":3,"team":"B","name":"Denier","bot":"denier","figure":"halo"}])J")));
  return base::make<ServerMessageStart>({.match = base::make<MatchStart>({.modeId = "2v2",
                                                                          .mapId = "backstreet",
                                                                          .seat = 2,
                                                                          .team = sim::TeamName::B,
                                                                          .tickRate = ctx->rules->tickRate,
                                                                          .windowTicks = ctx->windowTicks,
                                                                          .map = content->map,
                                                                          .balance = ctx->balance,
                                                                          .mode = content->mode,
                                                                          .roster = roster,
                                                                          .pricing = content->pricing,
                                                                          .automation = AutomationLevelName::full})});
}

/** A server message of every kind but `view` (views.jsonl has those), some of them twice with other fields. */
static base::Array<ServerMessage> serverMessages() {
  const std::string seats = base::cat(
      R"J([{"seat":0,"team":"A","slot":0,"human":{"name":"Ada","connected":true,"account":true,"tier":"Gold","script":{"name":"assist-orbwalk","level":"noMovement","hash":")J",
      HASH,
      R"J("}},"bot":"laner","lane":"mid","figure":"lux"},{"seat":1,"team":"A","slot":1,"human":null,"bot":"denier","lane":"mid","figure":"hush"},)J",
      R"J({"seat":2,"team":"B","slot":0,"human":{"name":"Björn Ünal","connected":false},"bot":"laner","lane":"mid","figure":"magpie"},)J",
      R"J({"seat":3,"team":"B","slot":1,"human":null,"bot":"denier","lane":"mid","figure":"halo"}])J");
  const std::string welcome = base::cat(R"J({"t":"welcome","v":)J", VERSION, R"J(,"token":")J", TOKEN, R"J(","name":"Ada",)J");
  const base::Array<ServerMessage> out;
  out.push(server(base::cat(welcome, R"J("modes":[{"id":"4v4","maps":["district"],"teamSize":4,"windowTicks":3,"automation":"scripted"},)J",
                            R"J({"id":"1v1","maps":["backstreet"],"teamSize":1,"windowTicks":3,"automation":"scripted"}]})J")));
  out.push(server(base::cat(welcome, R"J("modes":[],"account":true})J")));
  out.push(server(base::cat(
      R"J({"t":"room","room":{"code":"QWXZ","mode":"2v2","map":"backstreet","state":"lobby","hostName":"Ada","isHost":true,"you":0,"seats":)J", seats,
      R"J(,"watching":["Cem","Dörte \"D\" Müller"],"lastWinner":null,"bots":"default","automation":"full"}})J")));
  out.push(server(base::cat(
      R"J({"t":"room","room":{"code":"HJKL","mode":"2v2","map":"backstreet","state":"running","hostName":"","isHost":false,"you":null,"seats":)J",
      seats, R"J(,"watching":[],"lastWinner":"draw","bots":"programs","kind":"queue","ranked":true,"automation":"human"}})J")));
  out.push(
      server(R"J({"t":"party","party":{"code":"ABCDEF","members":[{"name":"Ada","leader":true},{"name":"Cem","leader":false}],"isLeader":true}})J"));
  out.push(server(R"J({"t":"party","party":null})J"));
  out.push(server(R"J({"t":"queue","queue":{"mode":"4v4","waited":12.5,"waiting":3,"botsAfter":45}})J"));
  out.push(server(R"J({"t":"queue","queue":null})J"));
  out.push(server(R"J({"t":"result","result":{"mode":"4v4","ranked":true,"outcome":"win","left":false,"tierBefore":"Silver","tierAfter":"Gold"}})J"));
  out.push(server(R"J({"t":"result","result":{"mode":"1v1","ranked":false,"outcome":"aborted","left":true,"tierBefore":null,"tierAfter":null}})J"));
  out.push(server(R"J({"t":"lobby"})J"));
  out.push(startMessage());
  out.push(server(R"J({"t":"loading","loading":{"phase":"loading","ms":20000,"progress":[0,0.25,1,1],"ready":[false,false,true,true]}})J"));
  out.push(server(R"J({"t":"loading","loading":{"phase":"countdown","ms":2999.5,"progress":[1,1,1,1],"ready":[true,true,true,true]}})J"));
  out.push(server(R"J({"t":"loading","loading":{"phase":"running","ms":0,"progress":[1,0.5],"ready":[true,false]}})J"));
  out.push(server(R"J({"t":"ack","n":0,"w":0,"q":0})J"));
  out.push(server(R"J({"t":"ack","n":4711,"w":1570,"q":2147483647})J"));
  // Every error code, in turn bare, with the command's number, and with a detail.
  double i = 0;
  for (const auto& name : base::enumNames<ErrorCode>()) {
    const ErrorCode code = *base::enumFrom<ErrorCode>(name);
    const double turn = base::mod(i, 3);
    if (turn == 0) {
      out.push(base::make<ServerMessageError>({.code = code}));
    } else if (turn == 1) {
      out.push(base::make<ServerMessageError>({.code = code, .n = i}));
    } else {
      out.push(base::make<ServerMessageError>({.code = code, .n = i * 7, .detail = base::cat("detail of ", name, ": \"quoted\" \\ and ünicode")}));
    }
    i++;
  }
  out.push(server(R"J({"t":"pong","c":1,"tick":0})J"));
  out.push(server(R"J({"t":"pong","c":1699999999.125,"tick":54000})J"));
  return out;
}

struct Frame {
  std::string kind;
  std::string text;
};

/** A program definition as a client sends it in a build. */
static std::string needle(const std::string& id) {
  return base::cat(
      R"J({"id":")J", id,
      R"J(","name":"Needle","root":{"block":"act.active","castTime":0.15,"charges":{"block":"act.charges","max":1,"sources":[{"block":"rch.time","seconds":16}]},)J",
      R"J("do":[{"block":"del.line","range":8,"width":0.6,"speed":24,"onHit":[{"block":"dmg.direct","amount":{"flat":20,"compute":0.4},"type":"tech"}]}]}})J");
}

/** `count` needles with the ids `<prefix>0`, `<prefix>1`, ..., separated by commas. */
static std::string needles(const std::string& prefix, double count) {
  std::string out;
  for (double i = 0; i < count; i++) out += base::cat(i == 0 ? "" : ",", needle(base::cat(prefix, i)));
  return out;
}

static std::string cmd(double n, const std::string& command) {
  return base::cat(R"J({"t":"cmd","n":)J", n, R"J(,"cmd":)J", command, "}");
}

/** Frames a client could send: every type well formed (`kind` is the type), then what must be refused (`bad`). */
static base::Array<Frame> clientFrames() {
  const std::string script = base::cat(R"J({"t":"script","script":{"name":"bot-needle","level":"full","hash":")J", HASH, "\"");
  const base::Array<Frame> out;
  const auto add = [&](const std::string& kind, const std::string& text) {
    out.push(Frame{.kind = kind, .text = text});
  };
  add("hello", base::cat(R"J({"t":"hello","v":)J", VERSION, R"J(,"name":"Ada"})J"));
  add("hello", base::cat(R"J({"t":"hello","v":)J", VERSION, R"J(,"name":"  Björn)J", "\u200b", R"J( Ünal  ","token":")J", TOKEN, "\"}"));
  add("hello", base::cat(R"J({"t":"hello","v":1,"name":"","ticket":")J", TOKEN, "\"}"));
  add("queue", R"J({"t":"queue","mode":"4v4"})J");
  add("unqueue", R"J({"t":"unqueue"})J");
  add("party", R"J({"t":"party","op":"create"})J");
  add("party", R"J({"t":"party","op":"leave"})J");
  add("party", R"J({"t":"party","op":"join","code":"abcdef"})J");
  add("create", R"J({"t":"create","mode":"4v4","map":"district"})J");
  add("create", R"J({"t":"create","mode":"2v2","map":"backstreet","bots":"programs","automation":"noMovement"})J");
  add("join", R"J({"t":"join","code":"qwxz"})J");
  add("config", R"J({"t":"config","mode":"1v1","map":"backstreet","automation":"human"})J");
  add("seat", R"J({"t":"seat","seat":3})J");
  add("seat", R"J({"t":"seat","seat":null})J");
  add("figure", R"J({"t":"figure","figure":"sudo"})J");
  add("script", base::cat(script, "}}"));
  add("script", R"J({"t":"script","script":null})J");
  add("start", R"J({"t":"start"})J");
  add("leave", R"J({"t":"leave"})J");
  add("loading", R"J({"t":"loading","progress":0})J");
  add("loading", R"J({"t":"loading","progress":0.375})J");
  add("loading", R"J({"t":"loading","progress":1})J");
  add("ready", R"J({"t":"ready"})J");
  add("ping", R"J({"t":"ping","c":1699999999.125})J");
  add("cmd", cmd(0, R"J({"type":"move","x":12.5,"y":40})J"));
  add("cmd", cmd(1, R"J({"type":"stop"})J"));
  add("cmd", cmd(2, R"J({"type":"attack","target":17})J"));
  add("cmd", cmd(3, R"J({"type":"attack","target":17,"allowOwn":true,"keep":true})J"));
  add("cmd", cmd(4, R"J({"type":"attackMove","x":100,"y":75,"target":9})J"));
  add("cmd", cmd(5, R"J({"type":"cast","program":"needle","x":30.25,"y":20})J"));
  add("cmd", cmd(6, R"J({"type":"cast","program":"lock","target":12})J"));
  add("cmd", cmd(7, R"J({"type":"cancel"})J"));
  add("cmd", cmd(8, R"J({"type":"quote","build":{"augments":{"weapon":2,"integrity":1}}})J"));
  add("cmd", cmd(9, base::cat(R"J({"type":"commit","build":{"augments":{"weapon":2},"programs":[)J", needle("needle"),
                              R"J(]},"quote":{"revision":3,"cost":250,"refund":0}})J")));
  add("cmd", cmd(10, base::cat(R"J({"type":"commit","build":{"augments":{"weapon":3},"programs":[)J", needles("needle", 12), "]}}")));
  // Spaces and another order of keys: the value is the same, its encoding is the codec's own.
  add("cmd", R"J({ "cmd" : { "y" : 2 , "x" : 1 , "type" : "move" } , "n" : 11 , "t" : "cmd" })J");
  for (const char* bad : {
           "",
           "{",
           "null",
           "[1,2]",
           R"J("hello")J",
           R"J({"t":"dance"})J",
           R"J({"t":"toString"})J",
           R"J({"t":7})J",
           R"J({"t":"leave","extra":1})J",
           R"J({"t":"loading","progress":1.5})J",
           R"J({"t":"loading","progress":-0.1})J",
           R"J({"t":"loading","progress":"half"})J",
           R"J({"t":"loading"})J",
           R"J({"t":"ready","progress":1})J",
           R"J({"t":"hello","v":"8","name":"Ada"})J",
           R"J({"t":"hello","v":8})J",
       }) {
    add("bad", bad);
  }
  add("bad", base::cat(R"J({"t":"hello","v":8,"name":")J", base::repeat("x", 300), "\"}"));
  for (const char* bad : {
           R"J({"t":"hello","v":8,"name":"Ada","token":"no spaces allowed"})J",
           R"J({"t":"queue","mode":"../etc"})J",
           R"J({"t":"party","op":"join","code":"ABC"})J",
           R"J({"t":"party","op":"join","code":"ABCDE1"})J",
           R"J({"t":"party","op":"create","code":"ABCDEF"})J",
           R"J({"t":"party","op":"merge"})J",
           R"J({"t":"create","mode":"4v4"})J",
           R"J({"t":"create","mode":"4v4","map":"district","bots":"fierce"})J",
           R"J({"t":"config","mode":"4v4","map":"district","automation":"total"})J",
           R"J({"t":"join","code":"QWIZ"})J",
           R"J({"t":"seat","seat":64})J",
           R"J({"t":"seat","seat":1.5})J",
           R"J({"t":"seat"})J",
           R"J({"t":"figure","figure":"Lux"})J",
           R"J({"t":"figure","figure":"constructor"})J",
       }) {
    add("bad", bad);
  }
  add("bad", base::cat(R"J({"t":"script","script":{"name":"bot-needle","level":"human","hash":")J", HASH, "\"}}"));
  add("bad", base::cat(R"J({"t":"script","script":{"name":"Bot Needle","level":"full","hash":")J", HASH, "\"}}"));
  add("bad", R"J({"t":"script","script":{"name":"bot-needle","level":"full","hash":"abc"}})J");
  add("bad", base::cat(script, R"J(,"more":1}})J"));
  for (const char* bad : {
           R"J({"t":"ping","c":"now"})J",
           R"J({"t":"ping","c":1e999})J",
           R"J({"t":"cmd","n":-1,"cmd":{"type":"stop"}})J",
           R"J({"t":"cmd","n":0})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"fly"}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"move","x":1}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"move","x":1,"y":2,"z":3}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"move","x":1e9,"y":2}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"attack","target":1.5}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"attack","target":3,"allowOwn":"yes"}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"cast","program":"needle","x":1}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"cast","program":"a program id that is far too long to be one"}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"quote"}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"commit","build":{"augments":{"weapon":-1}}}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"commit","build":{"augments":{"weapon":1.5}}}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"commit","build":{"augments":[]}}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"commit","build":{"augments":{},"programs":{}}}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"commit","build":{"augments":{}},"quote":{"revision":1}}})J",
           R"J({"t":"cmd","n":0,"cmd":{"type":"commit","build":{"augments":{},"__proto__":{"x":1}}}})J",
       }) {
    add("bad", bad);
  }
  add("bad", base::cat(R"J({"t":"hello","v":8,"name":")J", base::repeat("y", 5000), "\"}"));
  add("bad", cmd(0, base::cat(R"J({"type":"move","x":1,"y":2,"pad":")J", base::repeat("z", 5000), "\"}")));
  add("bad", cmd(0, base::cat(R"J({"type":"commit","build":{"augments":{},"programs":[)J", needles("n", 200), "]}}")));
  return out;
}

/** server.jsonl: each message with its type, encoded. */
static std::string serverLines() {
  const base::Set<std::string> kinds;
  std::string out;
  for (const auto& message : serverMessages()) {
    const std::string text = encodeMessage(base::make<ServerMessage>(message));
    const base::JsonObject line;
    const auto kind = base::str(CL_GET(message, t));
    kinds.add(kind);
    line.set("kind", kind);
    line.set("text", text);
    out += base::cat(base::stringify(base::Json(line)), "\n");
  }
  for (const auto& tag : base::enumNames<ServerMessageTag>()) {
    if (tag != "view" && !kinds.has(tag)) base::fail(base::cat("missing server message: ", tag));
  }
  return out;
}

/** client.jsonl: each frame with the verdict of parseClientMessage; a frame of kind `bad` that passes stops it. */
static std::string clientLines() {
  const base::Set<std::string> kinds;
  std::string out;
  for (const auto& frame : clientFrames()) {
    const auto checked = parseClientMessage(frame.text);
    if (checked.ok == (frame.kind == "bad")) {
      base::fail(base::cat(checked.ok ? "unexpectedly accepted: " : "unexpectedly refused: ", base::slice(frame.text, 0, 80)));
    }
    const base::JsonObject verdict;
    verdict.set("ok", checked.ok);
    if (checked.ok) {
      const auto kind = base::str(CL_GET(*checked.value, t));
      if (kind != frame.kind) base::fail(base::cat("expected ", frame.kind, ", got ", kind));
      kinds.add(kind);
      verdict.set("value", base::toJson(*checked.value));
      verdict.set("encoded", encodeMessage(base::make<ClientMessage>(*checked.value)));
    } else {
      verdict.set("code", base::str(*checked.code));
      verdict.set("detail", *checked.detail);
    }
    const base::JsonObject line;
    line.set("kind", frame.kind);
    line.set("text", frame.text);
    line.set("verdict", verdict);
    out += base::cat(base::stringify(base::Json(line)), "\n");
  }
  for (const auto& tag : base::enumNames<ClientMessageTag>()) {
    if (!kinds.has(tag)) base::fail(base::cat("missing client frame: ", tag));
  }
  return out;
}

/** Keep the match that supplied the inputs to the codec on its original Backstreet layout and rules. */
static base::Ref<league::MatchContent> viewContent() {
  const auto content = league::loadContent("backstreet", "2v2");
  // The Cores stood at the plaza centres, the whole plaza was home, and Drones followed the lane.
  for (const auto& plaza : content->map->bases) {
    plaza->home = base::none;
    for (const auto& structure : content->map->structures) {
      if (structure->kind == sim::StructureKind::core && structure->team == plaza->team) structure->x = plaza->x;
    }
  }
  for (const auto& lane : content->map->lanes) lane->route = base::none;
  content->balance->operative->guard = base::none;
  return content;
}

/** views.jsonl: one seat's raw view, encoded frame and hash of the view reconstructed from the frame stream. */
static std::string viewLines() {
  constexpr double seed = 31;
  constexpr double recordedSeat = 2;
  constexpr double windows = 500;
  const base::Array<std::string> types = {"poke", "burst", "zone", "tank"};
  const auto content = viewContent();
  const auto ctx = sim::createContext(content->map, content->balance, content->mode, content->pricing);
  if (ctx->seats != types.length()) base::fail("the view match needs four seats");
  const auto world = sim::createWorld(ctx, seed);
  const base::Array<base::Ref<bots::Bot>> players;
  const base::JsonArray specs;
  for (double seat = 0; seat < ctx->seats; seat++) {
    const auto player = world->players[seat];
    const auto init = base::make<bots::BotInit>({.seat = seat,
                                                 .team = sim::teamName(player->team),
                                                 .slot = player->slot,
                                                 .teamSize = ctx->teamSize,
                                                 .seed = seed,
                                                 .tickRate = ctx->rules->tickRate,
                                                 .windowTicks = ctx->windowTicks,
                                                 .map = content->map,
                                                 .balance = ctx->balance,
                                                 .mode = content->mode,
                                                 .pricing = content->pricing,
                                                 .lane = "mid"});
    players.push(bots::createBot(types[seat], init));
    specs.push(base::JsonObject{{"type", types[seat]}, {"lane", init->lane}});
  }
  const base::JsonObject setup{{"core", "sim"}, {"map", content->mapId}, {"mode", content->modeId}, {"seed", seed}};
  const base::JsonObject header{{"stream", "views"}, {"setup", setup}, {"players", specs}, {"seat", recordedSeat}, {"windows", windows}};
  std::string out = base::stringify(base::Json(header)) + "\n";
  ViewEncoder encoder;
  ViewDecoder decoder;
  for (double w = 0; w < windows; w++) {
    if (world->winner != sim::WINNER_NONE) base::fail(base::cat("view match ended before window ", w));
    for (double seat = 0; seat < ctx->seats; seat++) {
      const auto view = sim::buildPlayerView(ctx, world, seat);
      if (seat == recordedSeat) {
        const auto wire = wireView(view);
        if (w == 250) encoder.reset();  // Reconnect halfway through.
        const auto msg = encoder.message(wire->snapshot, wire->events);
        const auto frame = encodeMessage(base::make<ServerMessage>(ServerMessage(msg)));
        const auto parsed = decodeServerMessage(frame);
        if (!parsed.has()) base::fail(base::cat("invalid view frame at window ", w));
        const auto decoded = decoder.apply(base::castJson<base::Ref<ViewMessage>>(*parsed));
        if (!decoded.has()) base::fail(base::cat("missing view at window ", w));
        const base::JsonObject line{
            {"w", w}, {"view", base::toJson(view)}, {"key", msg->key}, {"frame", frame}, {"decoded", valueHash(base::toJson(*decoded))}};
        out += base::stringify(base::Json(line)) + "\n";
      }
      for (const auto& cmd : players[seat]->onWindow(view)) sim::submitCommand(ctx, world, seat, base::toJson(cmd));
    }
    for (double i = 0; i < ctx->windowTicks && world->winner == sim::WINNER_NONE; i++) sim::step(ctx, world);
  }
  return out;
}

static void fixture(const std::string& name, const std::string& text, bool write) {
  const auto path = base::repoPath(base::cat("native/tests/protocol/fixtures/", name));
  if (write) {
    base::writeTextFile(path, text);
  } else if (base::readTextFile(path) != text) {
    base::fail(base::cat(name, " differs from the protocol writer's output"));
  }
}

}  // namespace cl::protocol

int main(int argc, char** argv) {
  using namespace cl::protocol;
  try {
    const std::string mode = argc == 2 ? argv[1] : "";
    if (mode != "--write" && mode != "--check") {
      cl::base::consoleError("usage: cl-protocol-fixtures --write | --check");
      return 2;
    }
    // Validate all cases before replacing any file.
    const auto messages = serverLines();
    const auto frames = clientLines();
    const auto views = viewLines();
    fixture("server.jsonl", messages, mode == "--write");
    fixture("client.jsonl", frames, mode == "--write");
    fixture("views.jsonl", views, mode == "--write");
    return 0;
  } catch (const std::exception& e) {
    cl::base::consoleError(e.what());
    return 1;
  }
}
