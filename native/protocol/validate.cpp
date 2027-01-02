// Validation of untrusted client input. Every accepted message is rebuilt from scratch out of checked fields, so
// nothing the client sent (extra keys, prototypes, odd number values) travels further than this file.
#include "protocol/validate.h"

#include "sim/programs/types.h"
#include "sim/systems/transaction.h"

namespace cl::protocol {

static base::Record<base::Array<std::string>> FIELDS();
static base::Record<base::Array<std::string>> COMMAND_FIELDS();
static base::RegExp ID_PATTERN();
static base::RegExp PROGRAM_ID_PATTERN();
static base::RegExp DEFINITION_KEY_PATTERN();
static base::Set<std::string> FORBIDDEN_KEYS();
static base::RegExp TOKEN_PATTERN();
static base::RegExp AUGMENT_KEY_PATTERN();
static base::Array<std::tuple<double, double>> UNPRINTABLE_RANGES();
static bool hasUnprintable(std::string text);

template <class T>
static Checked<T> fail(ErrorCode code, std::string detail);
template <class T>
static Checked<T> ok(T value);
template <class T>
static bool hasOwn(base::Record<T> o, std::string k);
static bool onlyFields(base::Json o, base::Array<std::string> allowed);
static bool isFiniteNumber(base::Json v);
static bool isIntIn(base::Json v, double lo, double hi);
static bool isCleanText(base::Json v);
namespace {
struct DefinitionBudget;
}
static base::Json cleanDefinition(base::Json v, double depth, base::Ref<DefinitionBudget> budget);

/** Raw name length accepted before sanitising (the sanitised name is shorter). */
constexpr double MAX_RAW_NAME = 64;

static base::Record<base::Array<std::string>> FIELDS() {
  static thread_local const base::Record<base::Array<std::string>> value = {
      {"hello", {"t", "v", "name", "token", "ticket"}},
      {"queue", {"t", "mode"}},
      {"unqueue", {"t"}},
      {"party", {"t", "op", "code"}},
      {"create", {"t", "mode", "map", "bots", "automation"}},
      {"join", {"t", "code"}},
      {"config", {"t", "mode", "map", "bots", "automation"}},
      {"seat", {"t", "seat"}},
      {"figure", {"t", "figure"}},
      {"script", {"t", "script"}},
      {"start", {"t"}},
      {"leave", {"t"}},
      {"loading", {"t", "progress"}},
      {"ready", {"t"}},
      {"cmd", {"t", "n", "cmd"}},
      {"ping", {"t", "c"}},
  };
  return value;
}

static base::Record<base::Array<std::string>> COMMAND_FIELDS() {
  static thread_local const base::Record<base::Array<std::string>> value = {
      {"move", {"type", "x", "y"}},
      {"stop", {"type"}},
      {"attack", {"type", "target", "allowOwn", "keep"}},
      {"attackMove", {"type", "x", "y", "target"}},
      {"cast", {"type", "program", "target", "x", "y"}},
      {"cancel", {"type"}},
      {"quote", {"type", "build"}},
      {"commit", {"type", "build", "quote"}},
  };
  return value;
}

/** Commands that carry a whole build and may therefore use the larger message limit. */
base::Set<std::string> BUILD_COMMANDS() {
  static thread_local const base::Set<std::string> value = {"quote", "commit"};
  return value;
}

static base::RegExp ID_PATTERN() {
  static thread_local const base::RegExp value("^[a-z0-9-]{1,24}$");
  return value;
}
/** Program ids as the core accepts them (programs/validate.ts). */
static base::RegExp PROGRAM_ID_PATTERN() {
  static thread_local const base::RegExp value("^[a-z0-9][a-z0-9_-]{0,31}$");
  return value;
}
/** Keys inside a Program definition: parameter and slot names of the blocks. */
static base::RegExp DEFINITION_KEY_PATTERN() {
  static thread_local const base::RegExp value("^[A-Za-z][A-Za-z0-9_]{0,31}$");
  return value;
}
/** Never accepted as keys, whatever the pattern says: they are special on plain objects. */
static base::Set<std::string> FORBIDDEN_KEYS() {
  static thread_local const base::Set<std::string> value = {"constructor", "prototype", "toString", "valueOf", "hasOwnProperty"};
  return value;
}
static base::RegExp TOKEN_PATTERN() {
  static thread_local const base::RegExp value("^[A-Za-z0-9_-]{16,64}$");
  return value;
}
static base::RegExp AUGMENT_KEY_PATTERN() {
  static thread_local const base::RegExp value("^[A-Za-z][A-Za-z0-9_]{0,23}$");
  return value;
}

template <class T>
static Checked<T> fail(ErrorCode code, std::string detail) {
  return {.ok = false, .code = code, .detail = detail};
}

template <class T>
static Checked<T> ok(T value) {
  return {.ok = true, .value = value};
}

/** An object as JSON.parse makes it: not null, not an array, plain prototype. */
bool isPlainObject(base::Json v) {
  return v.typeOf() == "object" && !v.isNull() && !v.isArray() && v.isObject();
}

template <class T>
static bool hasOwn(base::Record<T> o, std::string k) {
  return o.has(k);
}

static bool onlyFields(base::Json o, base::Array<std::string> allowed) {
  for (const auto& k : o.asObject().keys())
    if (!allowed.includes(k)) return false;
  return true;
}

static bool isFiniteNumber(base::Json v) {
  return v.isNumber() && base::isFinite(v.asNumber());
}

static bool isIntIn(base::Json v, double lo, double hi) {
  return v.isNumber() && base::isInteger(v.asNumber()) && v.asNumber() >= lo && v.asNumber() <= hi;
}

/** Checks a command and returns a fresh, canonical copy of it. Rule checks happen later, in the core. */
Checked<sim::Command> validateCommand(base::Json raw) {
  if (!isPlainObject(raw)) return fail<sim::Command>(ErrorCode::badCommand, "command must be an object");
  const auto type = raw["type"];
  if (!type.isString() || !hasOwn(COMMAND_FIELDS(), type.asString())) return fail<sim::Command>(ErrorCode::badCommand, "unknown command type");
  if (!onlyFields(raw, COMMAND_FIELDS()[type.asString()])) return fail<sim::Command>(ErrorCode::badCommand, "unexpected field in command");
  switch (*base::enumFrom<sim::CommandTag>(type.asString())) {
    case sim::CommandTag::move: {
      const auto x = raw["x"];
      const auto y = raw["y"];
      if (!isFiniteNumber(x) || !isFiniteNumber(y)) return fail<sim::Command>(ErrorCode::badCommand, "move needs finite x and y");
      if (base::abs(x.asNumber()) > MAX_COORDINATE || base::abs(y.asNumber()) > MAX_COORDINATE)
        return fail<sim::Command>(ErrorCode::badCommand, "coordinate out of range");
      return ok<sim::Command>(base::make<sim::CommandMove>({.x = x.asNumber(), .y = y.asNumber()}));
    }
    case sim::CommandTag::stop:
      return ok<sim::Command>(base::make<sim::CommandStop>({}));
    case sim::CommandTag::attack: {
      const auto target = raw["target"];
      const auto allowOwn = raw["allowOwn"];
      const auto keep = raw["keep"];
      if (!isIntIn(target, 1, MAX_HANDLE)) return fail<sim::Command>(ErrorCode::badCommand, "attack needs a positive integer handle");
      if (!allowOwn.isUndefined() && !allowOwn.isBool()) return fail<sim::Command>(ErrorCode::badCommand, "allowOwn must be a boolean");
      if (!keep.isUndefined() && !keep.isBool()) return fail<sim::Command>(ErrorCode::badCommand, "keep must be a boolean");
      return ok<sim::Command>(base::make<sim::CommandAttack>({.target = target.asNumber(),
                                                              .allowOwn = allowOwn == true ? base::Opt<bool>{true} : base::none,
                                                              .keep = keep == true ? base::Opt<bool>{true} : base::none}));
    }
    case sim::CommandTag::attackMove: {
      const auto x = raw["x"];
      const auto y = raw["y"];
      const auto target = raw["target"];
      if (!isFiniteNumber(x) || !isFiniteNumber(y)) return fail<sim::Command>(ErrorCode::badCommand, "attackMove needs finite x and y");
      if (base::abs(x.asNumber()) > MAX_COORDINATE || base::abs(y.asNumber()) > MAX_COORDINATE)
        return fail<sim::Command>(ErrorCode::badCommand, "coordinate out of range");
      if (target.isUndefined()) return ok<sim::Command>(base::make<sim::CommandAttackMove>({.x = x.asNumber(), .y = y.asNumber()}));
      if (!isIntIn(target, 1, MAX_HANDLE)) return fail<sim::Command>(ErrorCode::badCommand, "attackMove target must be a positive integer handle");
      return ok<sim::Command>(base::make<sim::CommandAttackMove>({.x = x.asNumber(), .y = y.asNumber(), .target = target.asNumber()}));
    }
    case sim::CommandTag::cast: {
      const auto program = raw["program"];
      const auto target = raw["target"];
      const auto x = raw["x"];
      const auto y = raw["y"];
      if (!program.isString() || !PROGRAM_ID_PATTERN().test(program.asString()))
        return fail<sim::Command>(ErrorCode::badCommand, "cast needs a Program id");
      if (!target.isUndefined() && !isIntIn(target, 1, MAX_HANDLE))
        return fail<sim::Command>(ErrorCode::badCommand, "cast target must be a positive integer handle");
      if ((x.isUndefined()) != (y.isUndefined())) return fail<sim::Command>(ErrorCode::badCommand, "cast needs both x and y or neither");
      const auto out = base::make<sim::CommandCast>({.program = program.asString()});
      if (!target.isUndefined()) out->target = target.asNumber();
      if (!x.isUndefined() && !y.isUndefined()) {
        if (!isFiniteNumber(x) || !isFiniteNumber(y)) return fail<sim::Command>(ErrorCode::badCommand, "cast needs finite x and y");
        if (base::abs(x.asNumber()) > MAX_COORDINATE || base::abs(y.asNumber()) > MAX_COORDINATE)
          return fail<sim::Command>(ErrorCode::badCommand, "coordinate out of range");
        out->x = x.asNumber();
        out->y = y.asNumber();
      }
      return ok<sim::Command>(out);
    }
    case sim::CommandTag::cancel:
      return ok<sim::Command>(base::make<sim::CommandCancel>({}));
    case sim::CommandTag::quote: {
      const auto build = validateBuild(raw["build"]);
      if (!build.ok) return {.ok = false, .code = build.code, .detail = build.detail};
      return ok<sim::Command>(base::make<sim::CommandQuote>({.build = *build.value}));
    }
    case sim::CommandTag::commit: {
      const auto build = validateBuild(raw["build"]);
      if (!build.ok) return {.ok = false, .code = build.code, .detail = build.detail};
      if (raw["quote"].isUndefined()) return ok<sim::Command>(base::make<sim::CommandCommit>({.build = *build.value}));
      const auto q = raw["quote"];
      if (!isPlainObject(q) || !onlyFields(q, {"revision", "cost", "refund"}))
        return fail<sim::Command>(ErrorCode::badCommand, "quote must be { revision, cost, refund? }");
      if (!isIntIn(q["revision"], 0, MAX_HANDLE)) return fail<sim::Command>(ErrorCode::badCommand, "quote revision must be a non-negative integer");
      if (!isFiniteNumber(q["cost"]) || q["cost"].asNumber() < 0 || q["cost"].asNumber() > 1e9)
        return fail<sim::Command>(ErrorCode::badCommand, "quote cost must be a non-negative number");
      if (!q["refund"].isUndefined() && (!isFiniteNumber(q["refund"]) || q["refund"].asNumber() < 0 || q["refund"].asNumber() > 1e9)) {
        return fail<sim::Command>(ErrorCode::badCommand, "quote refund must be a non-negative number");
      }
      const auto quote =
          !q["refund"].isUndefined()
              ? base::make<sim::QuoteRef>({.revision = q["revision"].asNumber(), .cost = q["cost"].asNumber(), .refund = q["refund"].asNumber()})
              : base::make<sim::QuoteRef>({.revision = q["revision"].asNumber(), .cost = q["cost"].asNumber()});
      return ok<sim::Command>(base::make<sim::CommandCommit>({.build = *build.value, .quote = quote}));
    }
  }
  return fail<sim::Command>(ErrorCode::badCommand, "unknown command type");
}

namespace {
struct DefinitionBudget {
  double left;
};
CL_FIELDS(DefinitionBudget, left);
}  // namespace

/**
 * Checks a build (`{ augments, programs? }`) and returns a fresh copy. Program definitions are untrusted JSON trees:
 * this keeps their shape (the rules core checks their meaning and answers with readable reasons) but rebuilds them
 * from plain values only: objects with simple keys, lists, finite numbers, short printable texts and booleans,
 * bounded in depth and size.
 */
Checked<base::Json> validateBuild(base::Json raw) {
  if (!isPlainObject(raw) || !onlyFields(raw, {"augments", "programs"}))
    return fail<base::Json>(ErrorCode::badCommand, "build must be { augments, programs? }");
  const auto levels = raw["augments"];
  if (!isPlainObject(levels)) return fail<base::Json>(ErrorCode::badCommand, "augments must be an object");
  const auto keys = levels.asObject().keys();
  if (keys.length() > MAX_AUGMENT_KEYS) return fail<base::Json>(ErrorCode::badCommand, "too many augments");
  const base::JsonObject augments;
  for (const auto& k : keys) {
    if (!AUGMENT_KEY_PATTERN().test(k) || FORBIDDEN_KEYS().has(k)) return fail<base::Json>(ErrorCode::badCommand, "invalid augment id");
    const auto level = levels[k];
    if (!isIntIn(level, 0, MAX_AUGMENT_LEVEL)) return fail<base::Json>(ErrorCode::badCommand, "augment level must be a small non-negative integer");
    augments.set(k, level);
  }
  if (raw["programs"].isUndefined()) return ok<base::Json>(base::JsonObject{{"augments", augments}});
  const auto list = raw["programs"];
  if (!list.isArray()) return fail<base::Json>(ErrorCode::badCommand, "programs must be a list");
  if (list.asArray().length() > MAX_BUILD_PROGRAMS) return fail<base::Json>(ErrorCode::badCommand, "too many programs");
  const auto budget = base::make<DefinitionBudget>({.left = MAX_DEFINITION_VALUES});
  const base::JsonArray programs;
  for (const auto& def : list.asArray()) {
    if (!isPlainObject(def) || !onlyFields(def, {"id", "name", "proc", "root"}))
      return fail<base::Json>(ErrorCode::badCommand, "a program must be { id, name?, proc?, root }");
    if (!def["id"].isString() || !PROGRAM_ID_PATTERN().test(def["id"].asString()))
      return fail<base::Json>(ErrorCode::badCommand, "invalid program id");
    const base::JsonObject out{{"id", def["id"]}, {"root", nullptr}};
    if (!def["name"].isUndefined()) {
      if (!isCleanText(def["name"])) return fail<base::Json>(ErrorCode::badCommand, "program name must be a short printable text");
      out.set("name", def["name"]);
    }
    if (!def["proc"].isUndefined()) {
      if (!isFiniteNumber(def["proc"])) return fail<base::Json>(ErrorCode::badCommand, "proc must be a number");
      out.set("proc", def["proc"]);
    }
    const auto root = cleanDefinition(def["root"], 1, budget);
    if (root.isUndefined()) return fail<base::Json>(ErrorCode::badCommand, "program definition is malformed or too large");
    out.set("root", root);
    programs.push(out);
  }
  return ok<base::Json>(base::JsonObject{{"augments", augments}, {"programs", programs}});
}

static bool isCleanText(base::Json v) {
  if (!v.isString() || base::length(v.asString()) > MAX_DEFINITION_TEXT) return false;

  return !hasUnprintable(v.asString());
}

/** A fresh copy of a definition subtree built from plain values only, or undefined if anything is off. */
static base::Json cleanDefinition(base::Json v, double depth, base::Ref<DefinitionBudget> budget) {
  if (--budget->left < 0 || depth > MAX_DEFINITION_DEPTH) return {};
  if (v.isBool()) return v;
  if (v.isNumber()) return base::isFinite(v.asNumber()) ? v : base::Json{};
  if (v.isString()) return isCleanText(v) ? v : base::Json{};
  if (v.isArray()) {
    const base::JsonArray out;
    for (const auto& item : v.asArray()) {
      const auto c = cleanDefinition(item, depth + 1, budget);
      if (c.isUndefined()) return {};
      out.push(c);
    }
    return out;
  }
  if (!isPlainObject(v)) return {};
  const base::JsonObject out;
  for (const auto& k : v.asObject().keys()) {
    if (!DEFINITION_KEY_PATTERN().test(k) || FORBIDDEN_KEYS().has(k)) return {};
    const auto c = cleanDefinition(v[k], depth + 1, budget);
    if (c.isUndefined()) return {};
    out.set(k, c);
  }
  return out;
}

/**
 * True if `text` holds `"type"`, JSON white space, a colon, white space and `"quote"` or `"commit"` anywhere. It
 * decides whether a large frame is parsed at all, and the raw frame is outside input of any shape, so this is one
 * pass without backtracking or recursion (std::regex, under base::RegExp, recurses once per repeated character in
 * some standard libraries).
 */
static bool namesBuildCommand(std::string_view text) {
  constexpr std::string_view key = R"("type")";
  const auto skipSpace = [&](std::size_t at) {
    while (at < text.size() && (text[at] == ' ' || text[at] == '\t' || text[at] == '\n' || text[at] == '\r')) ++at;
    return at;
  };
  for (auto at = text.find(key); at != std::string_view::npos; at = text.find(key, at + 1)) {
    auto pos = skipSpace(at + key.size());
    if (pos >= text.size() || text[pos] != ':') continue;
    const auto value = text.substr(skipSpace(pos + 1));
    if (value.starts_with(R"("quote")") || value.starts_with(R"("commit")")) return true;
  }
  return false;
}

/**
 * Parses and checks one text frame from a client. Unknown types, unknown fields and values of the wrong type are
 * refused; the error detail is fixed text and never echoes client input. Messages are limited to
 * MAX_CLIENT_MESSAGE_BYTES, except a command that carries a build (quote, commit), which may use
 * MAX_BUILD_MESSAGE_BYTES.
 */
Checked<ClientMessage> parseClientMessage(std::string text) {
  if (base::length(text) > MAX_BUILD_MESSAGE_BYTES)
    return fail<ClientMessage>(ErrorCode::tooLarge, base::cat("messages are limited to ", MAX_CLIENT_MESSAGE_BYTES, " bytes"));
  // A large text is only parsed if it can be a build command at all; everything else large is refused unread.
  if (base::length(text) > MAX_CLIENT_MESSAGE_BYTES && !namesBuildCommand(text)) {
    return fail<ClientMessage>(ErrorCode::tooLarge, base::cat("messages are limited to ", MAX_CLIENT_MESSAGE_BYTES, " bytes"));
  }
  base::Json raw;
  try {
    // The deepest valid path to a root passes through message, cmd, build, programs and the program object.
    constexpr int maxMessageDepth = 5 + static_cast<int>(MAX_DEFINITION_DEPTH);
    raw = base::Json::parse(text, maxMessageDepth);
  } catch (const base::JsonDepthError&) {
    // A top-level array is already the wrong message shape, regardless of its contents.
    const auto start = text.find_first_not_of(" \t\r\n");
    if (start != std::string::npos && text[start] == '[') return fail<ClientMessage>(ErrorCode::badMessage, "message must be a JSON object");
    return fail<ClientMessage>(ErrorCode::badJson, "message is not valid JSON");
  } catch (const base::Error&) {
    return fail<ClientMessage>(ErrorCode::badJson, "message is not valid JSON");
  }
  if (!isPlainObject(raw)) return fail<ClientMessage>(ErrorCode::badMessage, "message must be a JSON object");
  const auto t = raw["t"];
  const auto carriesBuild =
      t == "cmd" && isPlainObject(raw["cmd"]) && raw["cmd"]["type"].isString() && BUILD_COMMANDS().has(raw["cmd"]["type"].asString());
  if (base::length(text) > MAX_CLIENT_MESSAGE_BYTES && !carriesBuild)
    return fail<ClientMessage>(ErrorCode::tooLarge, base::cat("messages are limited to ", MAX_CLIENT_MESSAGE_BYTES, " bytes"));
  if (!t.isString() || !hasOwn(FIELDS(), t.asString())) return fail<ClientMessage>(ErrorCode::badMessage, "unknown message type");
  if (!onlyFields(raw, FIELDS()[t.asString()])) return fail<ClientMessage>(ErrorCode::badMessage, "unexpected field");
  switch (*base::enumFrom<ClientMessageType>(t.asString())) {
    case ClientMessageTag::hello: {
      const auto v = raw["v"];
      const auto name = raw["name"];
      const auto token = raw["token"];
      const auto ticket = raw["ticket"];
      if (!isIntIn(v, 0, 1'000'000)) return fail<ClientMessage>(ErrorCode::badMessage, "hello needs a protocol version");
      if (!name.isString() || base::length(name.asString()) > MAX_RAW_NAME)
        return fail<ClientMessage>(ErrorCode::badMessage, "name must be a short string");
      if (!token.isUndefined() && (!token.isString() || !TOKEN_PATTERN().test(token.asString())))
        return fail<ClientMessage>(ErrorCode::badMessage, "malformed token");
      if (!ticket.isUndefined() && (!ticket.isString() || !TOKEN_PATTERN().test(ticket.asString())))
        return fail<ClientMessage>(ErrorCode::badMessage, "malformed ticket");
      const auto hello = base::make<ClientMessageHello>({.v = v.asNumber(), .name = name.asString()});
      if (!token.isUndefined()) hello->token = token.asString();
      if (!ticket.isUndefined()) hello->ticket = ticket.asString();
      return ok<ClientMessage>(hello);
    }
    case ClientMessageTag::queue: {
      const auto mode = raw["mode"];
      if (!mode.isString() || !ID_PATTERN().test(mode.asString())) return fail<ClientMessage>(ErrorCode::badMessage, "malformed mode id");
      return ok<ClientMessage>(base::make<ClientMessageQueue>({.mode = mode.asString()}));
    }
    case ClientMessageTag::unqueue:
      return ok<ClientMessage>(base::make<ClientMessageUnqueue>({}));
    case ClientMessageTag::party: {
      const auto op = raw["op"];
      const auto code = raw["code"];
      if (op == "create" || op == "leave") {
        if (!code.isUndefined()) return fail<ClientMessage>(ErrorCode::badMessage, "unexpected field");
        return ok<ClientMessage>(base::make<ClientMessageParty>({.op = *base::enumFrom<ClientMessagePartyOp>(op.asString())}));
      }
      if (op != "join") return fail<ClientMessage>(ErrorCode::badMessage, "unknown party operation");
      if (!code.isString() || base::length(code.asString()) != PARTY_CODE_LENGTH)
        return fail<ClientMessage>(ErrorCode::badMessage, "malformed party code");
      const auto upper = base::toUpperCase(code.asString());
      for (const auto& ch : upper)
        if (!base::includes(ROOM_CODE_ALPHABET, std::string(1, ch))) return fail<ClientMessage>(ErrorCode::badMessage, "malformed party code");
      return ok<ClientMessage>(base::make<ClientMessagePartyJoin>({.code = upper}));
    }
    case ClientMessageTag::create:
    case ClientMessageTag::config: {
      const auto mode = raw["mode"];
      const auto map = raw["map"];
      const auto bots = raw["bots"];
      const auto automation = raw["automation"];
      if (!mode.isString() || !ID_PATTERN().test(mode.asString())) return fail<ClientMessage>(ErrorCode::badMessage, "malformed mode id");
      if (!map.isString() || !ID_PATTERN().test(map.asString())) return fail<ClientMessage>(ErrorCode::badMessage, "malformed map id");
      const ClientMessage out = t == "create" ? ClientMessage(base::make<ClientMessageCreate>({.mode = mode.asString(), .map = map.asString()}))
                                              : ClientMessage(base::make<ClientMessageConfig>({.mode = mode.asString(), .map = map.asString()}));
      if (!bots.isUndefined()) {
        if (!bots.isString() || !BOT_STYLES().map([](BotStyle style) { return base::str(style); }).includes(bots.asString()))
          return fail<ClientMessage>(ErrorCode::badMessage, "unknown bot style");
        if (t == "create")
          out.as<ClientMessageCreate>()->bots = *base::enumFrom<BotStyle>(bots.asString());
        else
          out.as<ClientMessageConfig>()->bots = *base::enumFrom<BotStyle>(bots.asString());
      }
      if (!automation.isUndefined()) {
        if (!isAutomationLevel(automation)) return fail<ClientMessage>(ErrorCode::badMessage, "unknown automation level");
        if (t == "create")
          out.as<ClientMessageCreate>()->automation = *base::enumFrom<AutomationLevelName>(automation.asString());
        else
          out.as<ClientMessageConfig>()->automation = *base::enumFrom<AutomationLevelName>(automation.asString());
      }
      return ok<ClientMessage>(out);
    }
    case ClientMessageTag::join: {
      // Room and party codes are upper-cased for ASCII letters only. A character that JavaScript's Unicode case
      // mapping would turn into a code letter (U+017F becomes "S") stays as it is and fails the alphabet; codes are
      // made of ROOM_CODE_ALPHABET alone, so nobody who types a real code needs more.
      const auto code = raw["code"];
      if (!code.isString() || base::length(code.asString()) != ROOM_CODE_LENGTH)
        return fail<ClientMessage>(ErrorCode::badMessage, "malformed room code");
      const auto upper = base::toUpperCase(code.asString());
      for (const auto& ch : upper)
        if (!base::includes(ROOM_CODE_ALPHABET, std::string(1, ch))) return fail<ClientMessage>(ErrorCode::badMessage, "malformed room code");
      return ok<ClientMessage>(base::make<ClientMessageJoin>({.code = upper}));
    }
    case ClientMessageTag::seat: {
      const auto seat = raw["seat"];
      if (!seat.isNull() && !isIntIn(seat, 0, 63)) return fail<ClientMessage>(ErrorCode::badMessage, "seat must be a small integer or null");
      return ok<ClientMessage>(base::make<ClientMessageSeat>({.seat = seat.isNull() ? base::Null<double>{} : base::Null<double>{seat.asNumber()}}));
    }
    case ClientMessageTag::figure: {
      // Only the ids of the published cast; anything else (other names, case variants, prototype keys) is refused.
      const auto figure = raw["figure"];
      if (!isFigure(figure)) return fail<ClientMessage>(ErrorCode::badMessage, "unknown figure");
      return ok<ClientMessage>(base::make<ClientMessageFigure>({.figure = *base::enumFrom<FigureId>(figure.asString())}));
    }
    case ClientMessageTag::script: {
      // A claim is rebuilt from three checked texts; null withdraws it.
      const auto script = raw["script"];
      if (script.isNull()) return ok<ClientMessage>(base::make<ClientMessageScript>({.script = base::none}));
      if (!isPlainObject(script) || !onlyFields(script, {"name", "level", "hash"}))
        return fail<ClientMessage>(ErrorCode::badMessage, "malformed script claim");
      const auto name = script["name"];
      const auto level = script["level"];
      const auto hash = script["hash"];
      if (!name.isString() || !SCRIPT_NAME_PATTERN().test(name.asString()))
        return fail<ClientMessage>(ErrorCode::badMessage, "malformed script name");
      if (!isAutomationLevel(level) || level == "human") return fail<ClientMessage>(ErrorCode::badMessage, "unknown script level");
      if (!hash.isString() || !SCRIPT_HASH_PATTERN().test(hash.asString()))
        return fail<ClientMessage>(ErrorCode::badMessage, "malformed script hash");
      return ok<ClientMessage>(base::make<ClientMessageScript>(
          {.script = base::make<ScriptClaim>(
               {.name = name.asString(), .level = *base::enumFrom<ScriptClaimLevel>(level.asString()), .hash = hash.asString()})}));
    }
    case ClientMessageTag::start:
      return ok<ClientMessage>(base::make<ClientMessageStart>({}));
    case ClientMessageTag::leave:
      return ok<ClientMessage>(base::make<ClientMessageLeave>({}));
    case ClientMessageTag::loading: {
      const auto progress = raw["progress"];
      if (!isFiniteNumber(progress) || progress.asNumber() < 0 || progress.asNumber() > 1)
        return fail<ClientMessage>(ErrorCode::badMessage, "progress must be a number from 0 to 1");
      return ok<ClientMessage>(base::make<ClientMessageLoading>({.progress = progress.asNumber()}));
    }
    case ClientMessageTag::ready:
      return ok<ClientMessage>(base::make<ClientMessageReady>({}));
    case ClientMessageTag::cmd: {
      const auto n = raw["n"];
      if (!isIntIn(n, 0, MAX_HANDLE)) return fail<ClientMessage>(ErrorCode::badMessage, "cmd needs a non-negative integer n");
      const auto cmd = validateCommand(raw["cmd"]);
      if (!cmd.ok) return {.ok = false, .code = cmd.code, .detail = cmd.detail};
      return ok<ClientMessage>(base::make<ClientMessageCmd>({.n = n.asNumber(), .cmd = *cmd.value}));
    }
    case ClientMessageTag::ping: {
      const auto c = raw["c"];
      if (!isFiniteNumber(c)) return fail<ClientMessage>(ErrorCode::badMessage, "ping needs a finite number");
      return ok<ClientMessage>(base::make<ClientMessagePing>({.c = c.asNumber()}));
    }
  }
  return fail<ClientMessage>(ErrorCode::badMessage, "unknown message type");
}

// C0/C1 controls, zero-width and bidi formatting characters, BOM and the replacement character, built from code
// points so that no invisible character sits in this source file.
static base::Array<std::tuple<double, double>> UNPRINTABLE_RANGES() {
  static thread_local const base::Array<std::tuple<double, double>> value = {
      {0x00, 0x1f}, {0x7f, 0x9f}, {0x200b, 0x200f}, {0x2028, 0x202e}, {0x2060, 0x206f}, {0xfeff, 0xfeff}, {0xfffd, 0xfffd},
  };
  return value;
}
// The TypeScript builds one regular expression from the ranges, /[\u0000-\u001f...]/g. base::RegExp matches bytes and
// has no \u ranges, so the two uses of that expression (test and replace) walk the text's UTF-16 units against the
// ranges here; every range lies in the basic plane, so a unit is a character of the expression.
static bool isUnprintable(double unit) {
  for (const auto& range : UNPRINTABLE_RANGES()) {
    const auto [a, b] = range;
    if (unit >= a && unit <= b) return true;
  }
  return false;
}

static bool hasUnprintable(std::string text) {
  for (const char16_t unit : base::toUtf16(text)) {
    if (isUnprintable(unit)) return true;
  }
  return false;
}

// Characters a name loses besides those: they show nothing, or a blank that is no white space, so that a name made of
// them is empty to everybody else and one that contains them looks like another player's. Soft hyphen, joiners and
// marks without a glyph, the Hangul fillers, the empty Braille pattern, variation selectors and the tags beyond the
// basic plane. Only names: texts inside a build keep the rule above, which recorded matches were checked by.
static base::Array<std::tuple<double, double>> BLANK_RANGES() {
  static thread_local const base::Array<std::tuple<double, double>> value = {
      {0xad, 0xad},     {0x34f, 0x34f},   {0x61c, 0x61c},   {0x115f, 0x1160}, {0x17b4, 0x17b5},   {0x180b, 0x180f},   {0x2800, 0x2800},
      {0x3164, 0x3164}, {0xfe00, 0xfe0f}, {0xffa0, 0xffa0}, {0xfff0, 0xfffb}, {0x1d173, 0x1d17a}, {0xe0000, 0xe0fff},
  };
  return value;
}

static bool isBlank(double codePoint) {
  return isUnprintable(codePoint) || BLANK_RANGES().some([&](const std::tuple<double, double>& range) {
    return codePoint >= std::get<0>(range) && codePoint <= std::get<1>(range);
  });
}

/**
 * Display names: control, formatting and blank characters removed, whitespace collapsed, at most `max` characters
 * (code points). Empty names become `fallback`.
 */
std::string sanitizeName(std::string raw, double max, std::string fallback) {
  // One walk by code point: a run of white space (base::isSpace) becomes one space, kept only between two other
  // characters, and the walk stops at `max` code points.
  const auto units = base::toUtf16(raw);
  std::u16string kept;
  double count = 0;
  bool spaceBefore = false;
  for (auto next = units.begin(); next != units.end() && count < max;) {
    const auto first = next++;
    double codePoint = *first;
    if (*first >= 0xd800 && *first <= 0xdbff && next != units.end() && *next >= 0xdc00 && *next <= 0xdfff) {
      codePoint = 0x10000 + (*first - 0xd800) * 0x400 + (*next - 0xdc00);
      ++next;
    }
    if (isBlank(codePoint)) continue;
    if (base::isSpace(*first)) {
      spaceBefore = count > 0;
      continue;
    }
    if (spaceBefore) {
      if (count + 1 >= max) break;
      kept.push_back(u' ');
      ++count;
      spaceBefore = false;
    }
    kept.append(first, next);
    ++count;
  }
  return count > 0 ? base::fromUtf16(kept) : fallback;
}

}  // namespace cl::protocol
