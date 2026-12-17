// What a script draws for its own player: texts, rings, lines and markers with a colour and a lifetime. Drawings
// are the client's business alone. They never go to the server, never reach another player and never touch the
// rules core or its hash; the host only checks them and caps them, and the client draws them under its own
// rings, telegraphs and health bars and drops them when the script stops.
#include "script/draw.h"

namespace cl::script {

static base::Set<std::string> SCREEN();
static base::RegExp HEX();
static bool finite(base::Json v);
static base::Null<DrawAnchor> anchorOf(base::Json raw, bool screen);
static std::string colorOf(base::Json raw);
static base::Null<std::string> keyOf(base::Json raw);
static base::Null<base::Ref<Drawing>> drawingOf(base::Json raw, double tick, double tickRate);

base::Ref<DrawLimits> DRAW_LIMITS() {
  static thread_local const auto value = base::make<DrawLimits>({
      /** New drawings one window may send; the rest is refused. */
      .perWindow = 12,
      /** Drawings alive at once in the client; a new one beyond it pushes out the oldest. */
      .live = 32,
      .textChars = 40,
      .keyChars = 24,
      .radius = 30,
      .seconds = 10,
      .defaultSeconds = 0.5,
  });
  return value;
}

base::Record<std::string> DRAW_COLORS() {
  static thread_local const base::Record<std::string> value = {
      {"white", "#f2f4f8"},  {"cyan", "#4fd8ff"}, {"green", "#6cf08a"},  {"yellow", "#ffe066"},
      {"orange", "#ffa040"}, {"red", "#ff5a5a"},  {"violet", "#b38cff"},
  };
  return value;
}

static base::Set<std::string> SCREEN() {
  static thread_local const base::Set<std::string> value = {"top", "center", "bottom"};
  return value;
}

static base::RegExp HEX() {
  static thread_local const base::RegExp value("^#[0-9a-fA-F]{6}$");
  return value;
}

static bool finite(base::Json v) {
  return v.isNumber() && base::isFinite(v.asNumber());
}

static base::Null<DrawAnchor> anchorOf(base::Json raw, bool screen) {
  if (!raw.isObject()) return base::none;
  const auto a = raw;
  if (screen && a["screen"].isString() && SCREEN().has(a["screen"].asString())) {
    return base::make<DrawAnchorScreen>({.screen = *base::enumFrom<ScreenAnchor>(a["screen"].asString())});
  }
  if (finite(a["unit"]) && base::isInteger(a["unit"].asNumber())) return base::make<DrawAnchorUnit>({.unit = a["unit"].asNumber()});
  if (finite(a["x"]) && finite(a["y"])) return base::make<DrawAnchorPoint>({.x = a["x"].asNumber(), .y = a["y"].asNumber()});
  return base::none;
}

static std::string colorOf(base::Json raw) {
  if (!raw.isString()) return DRAW_COLORS()["white"];
  const auto color = DRAW_COLORS().get(raw.asString());
  return color.has() ? *color : (HEX().test(raw.asString()) ? base::toLowerCase(raw.asString()) : DRAW_COLORS()["white"]);
}

static base::Null<std::string> keyOf(base::Json raw) {
  return raw.isString() && base::length(raw.asString()) > 0 ? base::Null<std::string>(base::slice(raw.asString(), 0, DRAW_LIMITS()->keyChars))
                                                            : base::none;
}

static base::Null<base::Ref<Drawing>> drawingOf(base::Json raw, double tick, double tickRate) {
  const auto kind = raw["kind"];
  if (kind != "text" && kind != "ring" && kind != "line" && kind != "marker") return base::none;
  const auto at = anchorOf(raw["at"], kind == "text");
  if (at == base::none || (kind == "marker" && !at->is<DrawAnchorUnit>())) return base::none;
  const double seconds =
      finite(raw["seconds"]) ? base::min(DRAW_LIMITS()->seconds, base::max(0.1, raw["seconds"].asNumber())) : DRAW_LIMITS()->defaultSeconds;
  const auto d = base::make<Drawing>({.kind = *base::enumFrom<DrawingKind>(kind.asString()),
                                      .key = keyOf(raw["key"]),
                                      .at = *at,
                                      .color = colorOf(raw["color"]),
                                      .until = tick + base::round(seconds * tickRate)});
  if (kind == "text") {
    if (!raw["text"].isString()) return base::none;
    // Text is shown as text (never markup); line breaks and other control characters become spaces.
    const auto units = base::toUtf16(base::RegExp(R"([\u0000-\u001f\u007f])", "g").replace(raw["text"].asString(), " "));
    const base::Array<std::string> characters;
    for (auto it = units.begin(); it != units.end();) {
      const auto start = it++;
      if (*start >= 0xd800 && *start <= 0xdbff && it != units.end() && *it >= 0xdc00 && *it <= 0xdfff) ++it;
      characters.push(base::fromUtf16({start, it}));
    }
    d->text = characters.slice(0, DRAW_LIMITS()->textChars).join("");
  } else if (kind == "ring") {
    if (!finite(raw["radius"]) || raw["radius"].asNumber() <= 0) return base::none;
    d->radius = base::min(DRAW_LIMITS()->radius, raw["radius"].asNumber());
  } else if (kind == "line") {
    const auto to = anchorOf(raw["to"], false);
    if (to == base::none) return base::none;
    d->to = *to;
  }
  return d;
}

/**
 * Reads what the script drew in one window, in order. A clear passes always; drawings pass up to the window's
 * share. Returns the operations and how many drawings were refused as malformed or as too many.
 */
base::Ref<ReadDrawsResult> readDraws(base::Json raw, double tick, double tickRate) {
  const auto out = base::make<ReadDrawsResult>({.ops = {}, .malformed = 0, .tooMany = 0});
  if (!raw.isArray()) return out;
  double drawn = 0;
  for (const auto& item : raw.asArray()) {
    if (!item.isObject()) {
      out->malformed++;
      continue;
    }
    const auto r = item;
    if (r["kind"] == "clear") {
      out->ops.push(base::make<DrawOpClear>({.kind = DrawOpTag::clear, .key = keyOf(r["key"])}));
      continue;
    }
    const auto d = drawingOf(r, tick, tickRate);
    if (d == base::none)
      out->malformed++;
    else if (drawn >= DRAW_LIMITS()->perWindow)
      out->tooMany++;
    else {
      drawn++;
      out->ops.push(*d);
    }
  }
  return out;
}

}  // namespace cl::script
