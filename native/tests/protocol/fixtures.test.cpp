// The C++ codec against the recorded protocol bytes. writeFixtures.cc renews all three files.
//
// Each file under native/tests/protocol/fixtures/ holds one JSON object per line.
//   server.jsonl   {"kind", "text"}: decode `text`, encode the result, get the same bytes.
//   client.jsonl   {"kind", "text", "verdict"}: the same verdict; for a good frame, encoding the value gives `encoded`.
//   views.jsonl    {"w", "view", "key", "frame", "decoded"}: the encoder fed `view` after `view` gives `frame` byte for
//                  byte; the decoder fed `frame` after `frame` gives a view whose value hash is `decoded`.
#include <string>

#include "base/test.h"
#include "protocol/codec.h"
#include "protocol/messages.h"
#include "protocol/snapshot.h"
#include "protocol/validate.h"
#include "sim/systems/events.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"
#include "sim/view/types.h"
#include "tests/protocol/valueHash.h"

namespace cl::protocol {

/** The lines of a fixture file, each one parsed. */
static base::Array<base::Json> fixture(std::string name) {
  const std::string text = base::readTextFile(base::repoPath(base::cat("native/tests/protocol/fixtures/", name)));
  const base::Array<base::Json> out;
  for (const auto& line : base::split(text, "\n")) {
    if (!line.empty()) out.push(base::Json::parse(line));
  }
  return out;
}

/** Fails with the place of the first difference and the text around it; two long frames are not printed whole. */
static void sameBytes(std::string actual, std::string expected, std::string what) {
  if (actual == expected) return;
  // The length of the longest common beginning, by halving.
  double at = 0;
  double end = base::min(base::length(actual), base::length(expected));
  while (at < end) {
    const double mid = base::ceil((at + end) / 2);
    if (base::startsWith(expected, base::slice(actual, 0, mid))) {
      at = mid;
    } else {
      end = mid - 1;
    }
  }
  test::equal(base::slice(actual, base::max(0, at - 80), at + 80), base::slice(expected, base::max(0, at - 80), at + 80),
              base::cat(what, ": the bytes differ from position ", at, " (lengths ", base::length(actual), " and ", base::length(expected), ")"));
}

/** The first place where two JSON values differ, as a path like `self.build.programs[2].id`, or empty if they are equal. */
static std::string firstDifference(base::Json expected, base::Json actual, std::string path) {
  if (expected.isArray() && actual.isArray()) {
    for (double i = 0; i < base::min(expected.asArray().length(), actual.asArray().length()); i++) {
      const std::string d = firstDifference(expected[i], actual[i], base::cat(path, "[", i, "]"));
      if (!d.empty()) return d;
    }
    return expected.asArray().length() == actual.asArray().length() ? "" : base::cat(path, ".length");
  }
  if (expected.isObject() && actual.isObject()) {
    for (const auto& k : expected.asObject().keys().concat(actual.asObject().keys())) {
      const std::string sub = path.empty() ? k : base::cat(path, ".", k);
      if (!expected.asObject().has(k) || !actual.asObject().has(k)) return base::cat(sub, " (only on one side)");
      const std::string d = firstDifference(expected[k], actual[k], sub);
      if (!d.empty()) return d;
    }
    return "";
  }
  return expected == actual ? "" : base::cat(path, ": expected ", base::stringify(expected), ", got ", base::stringify(actual));
}

/** A recorded view as the typed view the rules core hands out. */
static base::Ref<sim::PlayerView> readView(base::Json json) {
  return base::castJson<base::Ref<sim::PlayerView>>(json);
}

CL_TEST("fixtures: every server message encodes to the recorded bytes") {
  double compared = 0;
  const base::Set<std::string> kinds;
  for (const auto& line : fixture("server.jsonl")) {
    const std::string text = line["text"].asString();
    const std::string what = base::cat("server message ", compared, " (", line["kind"].asString(), ")");
    const auto decoded = decodeServerMessage(text);
    test::ok(decoded.has(), base::cat(what, " is decoded"));
    const auto message = base::castJson<ServerMessage>(*decoded);
    const std::string encoded = encodeMessage(base::make<ServerMessage>(message));
    if (line["kind"].asString() == "start") {
      // A `start` carries the map, the balance, the mode and the pricing whole, as the TypeScript server sends the
      // parsed content files. Where a record's fields stand in another order than the keys of content/*.json, the
      // record says so (CL_JSON_ORDER in native/sim/content/data.h). A difference is named by its content first.
      const auto actual = base::Json::parse(encoded);
      const auto expected = base::Json::parse(text);
      for (const auto& key : base::Array<std::string>{"map", "balance", "mode", "pricing"}) {
        test::equal(firstDifference(expected["match"][key], actual["match"][key], key), "", what);
        sameBytes(base::stringify(actual["match"][key]), base::stringify(expected["match"][key]), base::cat(what, ": ", key));
      }
    }
    sameBytes(encoded, text, what);
    kinds.add(line["kind"].asString());
    compared++;
  }
  test::equal(compared, 54, "server messages compared");
  test::equal(kinds.size(), 11, "kinds of server messages");
}

CL_TEST("fixtures: every client frame gets the recorded verdict, an accepted one the recorded encoding") {
  double accepted = 0;
  double refused = 0;
  for (const auto& line : fixture("client.jsonl")) {
    const std::string text = line["text"].asString();
    const auto verdict = line["verdict"];
    const std::string what = base::cat("client frame ", accepted + refused, " (", line["kind"].asString(), ") ", base::slice(text, 0, 80));
    const auto checked = parseClientMessage(text);
    test::equal(checked.ok, verdict["ok"].asBool(), what);
    if (checked.ok) {
      sameBytes(encodeMessage(base::make<ClientMessage>(*checked.value)), verdict["encoded"].asString(), what);
      test::deepEqual(base::toJson(*checked.value), verdict["value"], what);
      accepted++;
    } else {
      test::equal(base::str(*checked.code), verdict["code"].asString(), what);
      test::equal(*checked.detail, verdict["detail"].asString(), what);
      refused++;
    }
  }
  test::equal(accepted, 36, "client frames accepted");
  test::equal(refused, 58, "client frames refused");
}

CL_TEST("fixtures: the view encoder gives every recorded frame byte for byte") {
  const auto lines = fixture("views.jsonl");
  test::equal(lines[0]["stream"].asString(), "views");
  ViewEncoder encoder;
  double frames = 0;
  double keys = 0;
  double bytes = 0;
  for (const auto& line : lines.slice(1)) {
    const double w = line["w"].asNumber();
    const auto view = readView(line["view"]);
    // The typed view is the recorded one: no key of it is lost on the way in.
    test::equal(firstDifference(line["view"], base::toJson(view), ""), "", base::cat("window ", w, ": the view as the types read it"));
    const auto wire = wireView(view);
    // A reconnect in the middle: the encoder starts again with a full snapshot.
    if (w == 250) encoder.reset();
    const auto msg = encoder.message(wire->snapshot, wire->events);
    test::equal(msg->key, line["key"].asBool(), base::cat("window ", w, ": full snapshot or delta"));
    const std::string frame = encodeMessage(base::make<ServerMessage>(ServerMessage(msg)));
    sameBytes(frame, line["frame"].asString(), base::cat("window ", w, msg->key ? " (full snapshot)" : " (delta)"));
    frames++;
    if (msg->key) keys++;
    bytes += base::length(frame);
  }
  test::equal(frames, 500, "frames compared");
  test::equal(keys, 2, "full snapshots among them");
  test::equal(bytes, 254776, "bytes compared");
}

CL_TEST("fixtures: the view decoder rebuilds every view from the recorded frames") {
  const auto lines = fixture("views.jsonl");
  ViewDecoder decoder;
  double views = 0;
  for (const auto& line : lines.slice(1)) {
    const double w = line["w"].asNumber();
    const auto frame = decodeServerMessage(line["frame"].asString());
    test::ok(frame.has(), base::cat("window ", w, ": the frame is decoded"));
    const auto message = base::castJson<base::Ref<ViewMessage>>(*frame);
    const auto decoded = decoder.apply(message);
    test::ok(decoded.has(), base::cat("window ", w, ": a view comes back"));
    // `{ ...snapshot, events }` as the decoder holds it, hashed as the TypeScript decoder's view was.
    const auto rebuilt = decoder.snapshot->clone();
    rebuilt.set("events", (*frame)["e"]);
    // The same value the encoder's side had: the wire form of the recorded view with its events.
    const auto wire = wireView(readView(line["view"]));
    const auto sent = wire->snapshot.clone();
    sent.set("events", base::toJson(wire->events));
    test::equal(firstDifference(sent, rebuilt, ""), "", base::cat("window ", w, ": the rebuilt view against the wire form of the recorded one"));
    test::equal(valueHash(rebuilt), line["decoded"].asString(), base::cat("window ", w, ": value hash of the rebuilt view"));
    // The typed view that comes back is that value.
    test::equal(firstDifference(rebuilt, base::toJson(*decoded), ""), "", base::cat("window ", w, ": the typed view"));
    views++;
  }
  test::equal(views, 500, "views rebuilt");
}

}  // namespace cl::protocol
