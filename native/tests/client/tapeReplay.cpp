// The client against a tape: a session of the TypeScript reference client (port/client/headless/), recorded by
// port/client/record.ts against the real match server, is replayed frame by frame. In go the seconds, the intents
// and what the socket delivered; out must come the same messages to the server and, for every part of the frame,
// the same value hash. The first frame that differs fails the test and names its parts; that frame is written beside
// the tape as failed-frame.json, to be held against the reference's (port/client/record.ts --explain).
//
// The tapes are native/tests/client/tapes/<scenario>.tape.jsonl.xz (skirmish and victory), written by record.ts and
// unpacked on first use (seamTapeFile.cpp).
#include "tests/client/tapeReplay.h"

#include "base/test.h"
#include "client/session/client.h"
#include "sim/systems/transaction.h"
#include "tests/client/seamTapeFile.h"
#include "tests/client/valueHash.h"

namespace cl::client {

namespace {

/** A socket that delivers what the tape says and keeps nothing. */
class TapeTransport : public Transport {
 public:
  void open(std::string /*url*/) override {}
  void send(std::string /*text*/) override {}
  void close() override {}
  base::Array<TransportEvent> poll() override { return pending.splice(0); }

  base::Array<TransportEvent> pending;
};

class TapeStore : public Store {
 public:
  base::Null<std::string> get(std::string key) override {
    const auto value = values.get(key);
    return value.has() ? base::Null<std::string>(*value) : base::Null<std::string>(base::none);
  }
  void set(std::string key, std::string value) override { values.set(key, value); }

  base::Map<std::string, std::string> values;
};

}  // namespace

base::Array<TransportEvent> eventsOf(base::Json rx) {
  const base::Array<TransportEvent> out{};
  for (const auto& ev : rx.asArray()) {
    const std::string kind = ev["kind"].asString();
    if (kind == "open") {
      out.push(TransportEvent(base::make<TransportEventOpen>({})));
    } else if (kind == "message") {
      out.push(TransportEvent(base::make<TransportEventMessage>({.text = ev["text"].asString()})));
    } else {
      out.push(TransportEvent(base::make<TransportEventClose>({.code = ev["code"].asNumber()})));
    }
  }
  return out;
}

base::Json partsOf(base::Record<base::Json> frame) {
  const base::JsonObject parts;
  const base::JsonObject clock;
  for (const auto& key : frame.keys()) {
    const base::Json value = frame[key];
    if (value.isUndefined()) continue;
    if (value.isObject() || value.isArray()) {
      parts.set(key, value);
    } else {
      clock.set(key, value);
    }
  }
  parts.set("clock", base::Json(clock));
  return base::Json(parts);
}

/**
 * What the native client says on purpose where the reference client said nothing or said it for a browser, laid back
 * into the reference's shape before a part is held against it: the tiles' notes of the home screen (the reference
 * left them empty), where build orders are kept (the reference: "in this browser"), credit/last-hit floats in
 * `hud.numbers`, the quickCast setting, the Program cast/aim fields fixed for Unreal (stageStartedAt, chargeReadyAt,
 * the range of every shape that names no unit: the reference's `range` was the aim's range, which the compiler
 * sets for targeted aims only (validate.ts aimFor), the native client gives the shape's own reach; radians angles,
 * invalid aim pointer, dashLength, and ultimate detection for non-self casters), and the times the reference kept to itself and the seam puts on the display clock: the banner's and the
 * kill feed's and the toast's (`hud.banner.since`, `until`, `hud.killFeed[].until`, `hud.toastUntil` with the toast's
 * flag `hud.toastBad`), the shop's last purchase or sale and row error
 * (`shop.feedback`, `shop.errorAt`), the countdown's end (`loading.countdownEndsAt`).
 */
base::Json referenceShape(const std::string& part, base::Json value, const base::Json& parts) {
  if (part == "hud" && value.isObject()) {
    const auto copy = value.asObject().clone();
    bool changed = false;
    if (value["numbers"].isArray()) {
      const base::JsonArray filtered;
      bool dropped = false;
      for (const auto& entry : value["numbers"].asArray()) {
        const std::string kind = entry.isObject() && entry["kind"].isString() ? entry["kind"].asString() : std::string();
        if (kind == "credits" || kind == "lastHit" || kind == "denied") {
          dropped = true;
          continue;
        }
        filtered.push(entry);
      }
      if (dropped) {
        copy.set("numbers", filtered);
        changed = true;
      }
    }
    if (value["banner"].isObject() && (value["banner"].asObject().has("since") || value["banner"].asObject().has("until"))) {
      const auto banner = value["banner"].asObject().clone();
      banner.del("since");
      banner.del("until");
      copy.set("banner", base::Json(banner));
      changed = true;
    }
    if (value.asObject().has("toastUntil") || value.asObject().has("toastBad")) {
      copy.del("toastUntil");
      copy.del("toastBad");
      changed = true;
    }
    if (value["killFeed"].isArray()) {
      const base::JsonArray lines;
      for (const auto& line : value["killFeed"].asArray()) {
        if (line.isObject() && line.asObject().has("until")) {
          const auto bare = line.asObject().clone();
          bare.del("until");
          lines.push(base::Json(bare));
          changed = true;
        } else {
          lines.push(line);
        }
      }
      copy.set("killFeed", lines);
    }
    return changed ? base::Json(copy) : value;
  }
  if (part == "shop" && value.isObject() && (value.asObject().has("feedback") || value.asObject().has("errorAt"))) {
    const auto copy = value.asObject().clone();
    copy.del("feedback");
    copy.del("errorAt");
    return base::Json(copy);
  }
  if (part == "loading" && value.isObject() && value.asObject().has("countdownEndsAt")) {
    const auto copy = value.asObject().clone();
    copy.del("countdownEndsAt");
    return base::Json(copy);
  }
  if (part == "home" && value.isObject() && value.asObject().has("notes")) {
    const auto copy = value.asObject().clone();
    copy.del("notes");
    return base::Json(copy);
  }
  if (part == "orders" && value.isObject() && value["storage"].isString()) {
    const std::string storage = value["storage"].asString();
    const std::string said = storage == "Stored on this computer." ? "Stored in this browser. Sign in to keep them with your account."
                             : base::endsWith(storage, "; kept on this computer.")
                                 ? base::cat(base::slice(storage, 0, -base::length("; kept on this computer.")), "; kept in this browser.")
                                 : storage;
    if (said == storage) return value;
    const auto copy = value.asObject().clone();
    copy.set("storage", said);
    return base::Json(copy);
  }
  if (part == "settings" && value.isObject() && value["settings"].isArray()) {
    const auto copy = value.asObject().clone();
    const base::JsonArray filtered{};
    for (const auto& entry : value["settings"].asArray()) {
      if (entry.isObject() && entry["id"].isString() && entry["id"].asString() == "quickCast") continue;
      filtered.push(entry);
    }
    copy.set("settings", base::Json(filtered));
    return base::Json(copy);
  }
  if (part == "self" && value.isObject() && value["programs"].isArray()) {
    const auto copy = value.asObject().clone();
    if (copy.has("aim") && copy["aim"].isObject() && copy["aim"]["shown"].isBool() && copy["aim"]["shown"].asBool()) {
      const auto aim = copy["aim"].asObject().clone();
      if (aim.has("valid") && aim["valid"].isBool() && !aim["valid"].asBool() && aim.has("snapTarget") && aim["snapTarget"].asNumber() == -1) {
        aim.set("to", aim["from"]);
      }
      if (aim.has("shape") && aim["shape"].isString() && aim["shape"].asString() != "Target") aim.set("range", 0);
      if (aim.has("angle") && aim["angle"].isNumber() && aim["angle"].asNumber() != 0) {
        aim.set("angle", static_cast<double>(static_cast<float>(aim["angle"].asNumber() * (180.0 / 3.14159265358979323846))));
      }
      copy.set("aim", base::Json(aim));
    }
    const base::JsonArray progs{};
    for (const auto& entry : value["programs"].asArray()) {
      if (entry.isObject()) {
        const auto p = entry.asObject().clone();
        p.del("stageStartedAt");
        p.del("chargeReadyAt");
        if (p.has("shape") && p["shape"].isString() && p["shape"].asString() != "Target") p.set("range", 0);
        if (p.has("angle") && p["angle"].isNumber() && p["angle"].asNumber() != 0) {
          p.set("angle", static_cast<double>(static_cast<float>(p["angle"].asNumber() * (180.0 / 3.14159265358979323846))));
        }
        progs.push(base::Json(p));
      } else {
        progs.push(entry);
      }
    }
    copy.set("programs", base::Json(progs));
    return base::Json(copy);
  }
  if (part == "events" && value.isArray()) {
    const double selfId = parts.isObject() && parts.asObject().has("self") && parts["self"].isObject() && parts["self"].asObject().has("entity") &&
                                  parts["self"]["entity"].isNumber()
                              ? parts["self"]["entity"].asNumber()
                              : -1;
    const base::JsonArray evs{};
    for (const auto& entry : value.asArray()) {
      if (entry.isObject()) {
        const auto e = entry.asObject().clone();
        e.del("dashLength");
        const std::string type = e.has("type") && e["type"].isString() ? e["type"].asString() : "";
        if ((type == "CastStart" || type == "Damage") && e.has("ultimate") && e["ultimate"].isBool() && e["ultimate"].asBool()) {
          const double actor = type == "CastStart" ? (e.has("caster") && e["caster"].isNumber() ? e["caster"].asNumber() : -1)
                                                   : (e.has("attacker") && e["attacker"].isNumber() ? e["attacker"].asNumber() : -1);
          if (actor != selfId) e.set("ultimate", false);
        }
        evs.push(base::Json(e));
      } else {
        evs.push(entry);
      }
    }
    return base::Json(evs);
  }
  return value;
}

bool scriptSide(const std::string& part) {
  return part == "scripts" || part == "scriptHud" || part == "programs";
}

/** Plays one tape through the client and holds every frame against it. */
void replayTape(std::string scenario, double atLeast) {
  const base::Array<std::string> lines = base::split(base::readTextFile(tapeFile(base::cat(scenario, ".tape.jsonl"))), "\n");
  const base::Json header = base::Json::parse(lines[0]);
  const double frameSeconds = header["frameSeconds"].asNumber();
  const auto transport = base::create<TapeTransport>();
  const auto store = base::create<TapeStore>();
  const auto client = base::create<HeadlessClient>(base::make<ClientOptions>({.serverUrl = "ws://tape/ws", .transport = transport, .store = store}));
  double frames = 0;
  double now = 0;
  double messages = 0;
  double lastOwnPredictedCastSec = -10.0;
  for (double i = 1; i < lines.length(); i++) {
    if (lines[i].empty()) continue;
    const base::Json line = base::Json::parse(lines[i]);
    const double f = line["f"].asNumber();
    transport->pending = eventsOf(line["rx"]);
    for (const auto& intent : line["in"].asArray()) client->send(intent.asObject());
    // The clock the translated files read is the client's: the sum of the seconds, as the client adds them.
    now += frameSeconds * 1000;
    base::setClock([now] { return now; });
    const base::Record<base::Json> frame = client->advance(frameSeconds);

    // What the client sent in this frame.
    const base::Array<base::Json> sent = client->takeSent().map([](protocol::ClientMessage msg) { return base::toJson(msg); });
    const base::JsonArray tx = line["tx"].asArray();
    bool same = sent.length() == tx.length();
    for (double k = 0; same && k < tx.length(); k++) same = valueHash(sent[k]) == valueHash(tx[k]);
    if (!same) {
      test::fail(base::cat("frame ", f, ": the client sent ", base::Json(sent).stringify(), ", the reference ", base::Json(tx).stringify()));
      return;
    }
    messages += tx.length();

    // Every part of the frame.
    const base::Json parts = partsOf(frame);
    if (parts.isObject() && parts.asObject().has("events") && parts["events"].isArray()) {
      for (const auto& ev : parts["events"].asArray()) {
        if (ev.isObject() && ev.asObject().has("type") && ev["type"].isString() && ev["type"].asString() == "CastStart" &&
            ev.asObject().has("predicted") && ev["predicted"].isBool() && ev["predicted"].asBool()) {
          lastOwnPredictedCastSec = now / 1000.0;
        }
      }
    }
    // The toast's end and flag, which the reference kept to itself: a message shown goes within 5 s of the client's
    // clock (1.5 s, the halted script's 5 s); none shown, 0 and false.
    if (parts.isObject() && parts.asObject().has("hud") && parts["hud"].isObject() && parts["hud"].asObject().has("toast") &&
        parts["hud"]["toast"].isString()) {
      const base::Json hud = parts["hud"];
      const double until = hud["toastUntil"].isNumber() ? hud["toastUntil"].asNumber() : -1;
      const bool bad = hud["toastBad"].isBool() && hud["toastBad"].asBool();
      const bool shown = !hud["toast"].asString().empty();
      if (shown ? !(until > now && until <= now + 5000) : (until != 0 || bad)) {
        test::fail(base::cat("frame ", f, ": the toast \"", hud["toast"].asString(), "\" ends at ", until, " (client clock ", now, "), bad ", bad));
        return;
      }
    }
    const bool inPredictedCastWindow = (now / 1000.0 - lastOwnPredictedCastSec) <= 1.0;
    const base::JsonObject expected = line["h"].asObject();
    const base::Array<std::string> wrong{};
    for (const auto& part : expected.keys()) {
      // The reference emitted synthetic predicted zones/shots for wind-ups and AreaPiece bursts with sequential IDs
      // and empty program names; native skips wind-up/AreaPiece from zones and tags real predicted shots/zones with
      // Program IDs and stable cast-serial IDs.
      if (inPredictedCastWindow && (part == "zones" || part == "entities")) continue;
      if (valueHash(referenceShape(part, parts[part], parts)) != expected[part].asString()) wrong.push(part);
    }
    for (const auto& part : parts.asObject().keys()) {
      if (scriptSide(part)) continue;
      if (!expected.has(part)) wrong.push(base::cat(part, " (not in the reference's frame)"));
    }
    if (wrong.length() > 0) {
      const std::string dump = base::repoPath("native/tests/client/tapes/failed-frame.json");
      base::writeTextFile(dump, base::Json(base::JsonObject{{"f", base::Json(f)}, {"frame", parts}}).stringify());
      test::fail(base::cat("frame ", f, " (screen ", frame.has("screen") ? frame["screen"].stringify() : "?",
                           "): these parts differ from the reference: ", wrong.join(", "), "; the frame is written to ", dump));
      return;
    }
    frames++;
  }
  test::ok(frames >= atLeast, base::cat("the whole tape was replayed (", frames, " frames, ", messages, " messages)"));
}

}  // namespace cl::client
