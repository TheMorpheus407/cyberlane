// Every event of a match that matters to the player has a sound of its own (a destroyed tower had none, like
// much else): the tape "victory" played through the seam's door, as the engine plays a
// match, each beat held against the sounds and lines the same frames ask for. The test plays the audio module's
// part: a voice it was handed ends a second and a half later (VoiceDropped), a line starts at once and ends after its
// length (SpeechStarted, SpeechEnded), as CyberlaneAudio reports them. Without those reports the logic's pool holds
// every voice for ever and lets in only what may take over a held voice: the first test shows how little that is.
// With CL_SOUND_LIST=<file> the whole list is written (one line per beat that is not combat noise, per sound and per
// line), to be read beside the match.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <variant>

#include "base/test.h"
#include "client/view/client.h"
#include "tests/client/seamTapeFile.h"

namespace cl::client {
namespace {

const char* busName(view::Bus bus) {
  switch (bus) {
    case view::Bus::Protected:
      return "protected";
    case view::Bus::Sfx:
      return "sfx";
    case view::Bus::Bed:
      return "bed";
    case view::Bus::Music:
      return "music";
    case view::Bus::Announcer:
      return "announcer";
    case view::Bus::Voice:
      return "voice";
  }
  return "?";
}

const char* subBusName(view::SubBus bus) {
  switch (bus) {
    case view::SubBus::None:
      return "";
    case view::SubBus::OwnCast:
      return "/ownCast";
    case view::SubBus::Incoming:
      return "/incoming";
    case view::SubBus::Crowd:
      return "/crowd";
    case view::SubBus::Ambient:
      return "/ambient";
  }
  return "";
}

const char* relationName(view::Relation relation) {
  return relation == view::Relation::Self    ? "self"
         : relation == view::Relation::Ally  ? "ally"
         : relation == view::Relation::Enemy ? "enemy"
                                             : "neutral";
}

/** A beat the list names (combat's attacks, hits and heals are not listed), or "". */
std::string beatName(const view::Beat& beat) {
  if (const auto* s = std::get_if<view::StructureChanged>(&beat)) {
    const char* change = s->change == view::StructureChange::Destroyed ? "destroyed" : s->change == view::StructureChange::Down ? "down" : "restored";
    return base::cat("structure ", std::string(s->kind), " ", relationName(s->relation), " ", change);
  }
  if (const auto* o = std::get_if<view::ObjectiveChanged>(&beat)) {
    const char* change = o->change == view::ObjectiveChange::Captured  ? "captured"
                         : o->change == view::ObjectiveChange::Spawned ? "spawned"
                                                                       : "taken";
    return base::cat("objective ", o->objective == view::ObjectiveType::Relay ? "relay" : "wrecker", " ", change, " ",
                     o->hasTeam ? relationName(o->relation) : "nobody");
  }
  if (const auto* d = std::get_if<view::Death>(&beat)) {
    if (d->kind == view::EntityKind::Operative) return base::cat("death operative ", relationName(d->relation));
    if (d->kind == view::EntityKind::Neutral) return base::cat("death neutral ", std::string(d->subtype));
    if (d->kind == view::EntityKind::Drone && std::string(d->subtype) == "wrecker") return "death mech";
    return "";
  }
  if (std::get_if<view::Respawn>(&beat)) return "respawn";
  if (std::get_if<view::Kill>(&beat)) return "kill";
  if (const auto* w = std::get_if<view::WaveLeft>(&beat)) return base::cat("wave ", w->wave);
  if (const auto* p = std::get_if<view::PickupTaken>(&beat)) return base::cat("pickup ", std::string(p->buff));
  if (const auto* l = std::get_if<view::LastHit>(&beat)) return l->denied ? "deny" : "lastHit";
  if (std::get_if<view::Purchase>(&beat)) return "purchase";
  if (const auto* u = std::get_if<view::Uplink>(&beat)) {
    return base::cat("uplink ", u->step == view::UplinkStep::Start    ? "start"
                                : u->step == view::UplinkStep::Break  ? "break"
                                : u->step == view::UplinkStep::Depart ? "depart"
                                                                      : "arrive");
  }
  if (const auto* e = std::get_if<view::MatchEnded>(&beat)) return base::cat("matchEnd ", e->draw ? "draw" : relationName(e->winner));
  if (const auto* c = std::get_if<view::ClockMark>(&beat)) return base::cat("clock ", std::string(c->id));
  return "";
}

/** A beat, a sound ("<id>"), a line ("line:<id>") or the end's stinger ("stinger:<id>") with the frame it came in. */
struct Entry {
  double frame;
  std::string name;
};

struct Due {
  double frame;
  std::uint32_t serial;
};

/** A sound as the logic handed it to the audio module. */
struct Played {
  double frame;
  std::string id;
  double gain;
  double priority;
  view::Bus bus;
  view::SubBus subBus;
  bool positional;
  double x;
  double y;
};

/** A basic attack of an enemy Operative leaving it, where it stood, and whether it was aimed at the own Operative. */
struct RivalAttack {
  double frame;
  double x;
  double y;
  bool atSelf;
  /** Distance to the own Operative (the camera follows it), metres. */
  double distance;
};

struct Heard {
  base::Array<base::Ref<Entry>> beats{};
  base::Array<base::Ref<Entry>> sounds{};
  base::Array<base::Ref<Played>> played{};
  base::Array<base::Ref<RivalAttack>> rivalAttacks{};
};

/**
 * Plays the tape "victory". `module` = the test reports what the audio module would; without it nothing ever ends.
 * `out` gets the list.
 */
Heard listen(double frames, bool module, std::FILE* out) {
  view::ClientConfig config;
  config.contentDir = base::repoPath("content");
  config.replayFile = tapeFile("victory.tape.jsonl");
  const std::unique_ptr<view::Client> client = view::Client::create(config);
  Heard heard;
  const base::Array<base::Ref<Due>> voices{};
  const base::Array<base::Ref<Due>> lines{};
  std::string stinger;
  for (double i = 0; i < frames; i++) {
    for (double k = voices.length() - 1; k >= 0; k--) {
      if (voices[k]->frame > i) continue;
      client->send(view::VoiceDropped{voices[k]->serial});
      voices.splice(k, 1);
    }
    for (double k = lines.length() - 1; k >= 0; k--) {
      if (lines[k]->frame > i) continue;
      client->send(view::SpeechEnded{lines[k]->serial});
      lines.splice(k, 1);
    }
    const view::Frame& frame = client->advance(1.0 / 60);
    for (const view::Event& event : frame.events) {
      if (const auto* release = std::get_if<view::AttackRelease>(&event.beat)) {
        const view::Entity* attacker = frame.find(release->attacker);
        const view::Entity* self = frame.find(frame.self.entity);
        if (attacker != nullptr && self != nullptr && attacker->kind == view::EntityKind::Operative && attacker->relation == view::Relation::Enemy) {
          heard.rivalAttacks.push(
              base::make<RivalAttack>({.frame = i,
                                       .x = static_cast<double>(attacker->pos.x),
                                       .y = static_cast<double>(attacker->pos.y),
                                       .atSelf = release->target == frame.self.entity,
                                       .distance = static_cast<double>(std::hypot(attacker->pos.x - self->pos.x, attacker->pos.y - self->pos.y))}));
        }
      }
      const std::string name = beatName(event.beat);
      if (name.empty()) continue;
      heard.beats.push(base::make<Entry>({.frame = i, .name = name}));
      if (out != nullptr) std::fprintf(out, "%6.0f %8.2f beat  %s\n", i, frame.now, name.c_str());
    }
    for (const view::Sound& sound : frame.audio.sounds) {
      heard.sounds.push(base::make<Entry>({.frame = i, .name = std::string(sound.id)}));
      heard.played.push(base::make<Played>({.frame = i,
                                            .id = std::string(sound.id),
                                            .gain = static_cast<double>(sound.gain),
                                            .priority = static_cast<double>(sound.priority),
                                            .bus = sound.bus,
                                            .subBus = sound.subBus,
                                            .positional = sound.positional,
                                            .x = static_cast<double>(sound.pos.x),
                                            .y = static_cast<double>(sound.pos.y)}));
      if (module) voices.push(base::make<Due>({.frame = i + 90, .serial = sound.serial}));
      if (out != nullptr)
        std::fprintf(out, "%6.0f %8.2f sound %-28s %-18s gain %.2f prio %2d %s%s\n", i, frame.now, std::string(sound.id).c_str(),
                     base::cat(busName(sound.bus), subBusName(sound.subBus)).c_str(), static_cast<double>(sound.gain), sound.priority,
                     sound.positional ? "placed" : "unplaced", sound.delay > 0 ? base::cat(" delay ", sound.delay).c_str() : "");
    }
    for (const view::Line& line : frame.audio.lines) {
      heard.sounds.push(base::make<Entry>({.frame = i, .name = base::cat("line:", std::string(line.id))}));
      if (module) {
        client->send(view::SpeechStarted{line.serial, 1.4f, 0.f});
        lines.push(base::make<Due>({.frame = i + 84, .serial = line.serial}));
      }
      if (out != nullptr) std::fprintf(out, "%6.0f %8.2f line  %s\n", i, frame.now, std::string(line.id).c_str());
    }
    const std::string now(frame.audio.music.stinger);
    if (now != stinger && !now.empty()) {
      heard.sounds.push(base::make<Entry>({.frame = i, .name = base::cat("stinger:", now)}));
      if (out != nullptr) std::fprintf(out, "%6.0f %8.2f music stinger %s\n", i, frame.now, now.c_str());
    }
    stinger = now;
  }
  return heard;
}

/** The beats whose name starts with `beat`, and how many of them have a sound whose name starts with `sound` from `before` frames before to `after` frames after. */
struct Answered {
  double beats = 0;
  double answered = 0;
};
Answered answered(const Heard& heard, const std::string& beat, const std::string& sound, double before, double after) {
  Answered a;
  for (const auto& b : heard.beats) {
    if (!base::startsWith(b->name, beat)) continue;
    a.beats++;
    for (const auto& s : heard.sounds) {
      if (s->frame < b->frame - before || s->frame > b->frame + after) continue;
      if (!base::startsWith(s->name, sound)) continue;
      a.answered++;
      break;
    }
  }
  return a;
}

base::Array<double> framesOf(const Heard& heard, const std::string& sound) {
  const base::Array<double> frames{};
  for (const auto& s : heard.sounds) {
    if (base::startsWith(s->name, sound)) frames.push(s->frame);
  }
  return frames;
}

}  // namespace

CL_TEST("sound list: without the audio module's reports the pool fills and most of the match goes unheard") {
  // The engine reported only the sounds it could not start (until 2026-11-25): every voice it did play stayed in the
  // logic's pool, and a sound came in only by taking over a voice of at most its own priority.
  const Heard without = listen(7950, false, nullptr);
  const Heard with = listen(7950, true, nullptr);
  double routineWithout = 0;
  double routineWith = 0;
  for (const auto& s : without.sounds) routineWithout += base::startsWith(s->name, "drone_") ? 1 : 0;
  for (const auto& s : with.sounds) routineWith += base::startsWith(s->name, "drone_") ? 1 : 0;
  std::printf("# victory.tape.jsonl: %.0f sounds without the audio module's reports, %.0f with them; of the Drones' %.0f and %.0f\n",
              static_cast<double>(without.sounds.length()), static_cast<double>(with.sounds.length()), routineWithout, routineWith);
  test::ok(with.sounds.length() >= 150, base::cat("with the reports the duel has its sounds (", with.sounds.length(), ")"));
  test::ok(without.sounds.length() < with.sounds.length() * 0.6,
           base::cat("without them fewer than six in ten are let in (", without.sounds.length(), " of ", with.sounds.length(), ")"));
  test::ok(routineWithout < routineWith * 0.5, base::cat("and of the Drones' sounds fewer than half (", routineWithout, " of ", routineWith, ")"));
}

CL_TEST("sound list: in the victory tape every event has its own sound, and the announcer's call follows the cue") {
  const char* path = std::getenv("CL_SOUND_LIST");  // NOLINT(concurrency-mt-unsafe)
  std::FILE* out = path != nullptr && *path != 0 ? std::fopen(path, "w") : nullptr;
  const Heard heard = listen(7950, true, out);
  if (out != nullptr) std::fclose(out);
  const auto expect = [&](const std::string& beat, const std::string& sound, double least, double after, double before = 2) {
    const Answered a = answered(heard, beat, sound, before, after);
    test::ok(a.beats >= least && a.answered == a.beats, base::cat(beat, " -> ", sound, ": ", a.answered, " of ", a.beats, " (at least ", least, ")"));
  };
  // A Node falls: the explosion where the listener stands near it, the news wherever it stands, then the call.
  // (Which Nodes fall, and where the own Operative stands then, is the tape's: the hand takes the enemy's outer Node
  // itself, its own outer Node falls behind its back.)
  expect("structure outer enemy", "node_destroyed", 1, 2);
  expect("structure outer enemy", "obj_node_enemy", 1, 2);
  expect("structure outer ally", "obj_node_own", 1, 2);
  expect("structure outer", "obj_node_", 2, 2);
  expect("structure middle", "obj_node_", 0, 2);
  const Answered farBoom = answered(heard, "structure outer ally", "node_destroyed", 2, 2);
  test::equal(farBoom.answered, 0.0, "the own Node's explosion is out of earshot: only its news is heard");
  expect("structure outer", "line:announcer/robot_system/node_", 2, 150);
  for (const double cue : framesOf(heard, "obj_node_")) {
    double call = -1;
    for (const double line : framesOf(heard, "line:announcer/robot_system/node_")) {
      if (line >= cue - 30 && (call < 0 || line < call)) call = line;
    }
    test::ok(call >= cue + 15,
             base::cat("the call on a Node comes at least a quarter of a second after its cue (cue at frame ", cue, ", call at ", call, ")"));
  }
  // The Gate that opens the Core: its explosion and the Core's signal (no second news cue on top).
  expect("structure gate enemy down", "gate_destroyed", 1, 2);
  expect("structure gate enemy down", "obj_core_exposed_enemy", 1, 4);
  test::equal(static_cast<double>(framesOf(heard, "obj_gate_").length()), 0.0,
              "a Gate that opens the Core has the Core's signal, not the Gate's news as well");
  // The own Operative: its death is its own sound, its return too.
  expect("death operative self", "op_death_self", 2, 10);
  test::equal(static_cast<double>(framesOf(heard, "op_death_ally").length()), 0.0, "the own death is not an ally's");
  double deathCalls = 0;
  for (const double cue : framesOf(heard, "op_death_self")) {
    double call = -1;
    for (const double line : framesOf(heard, "line:announcer/robot_system/death_you")) {
      if (line >= cue && (call < 0 || line < call)) call = line;
    }
    // The last death of the tape falls a fifth of a second before the Core: the match's end takes the call's place.
    if (call < 0) continue;
    deathCalls++;
    test::ok(call >= cue + 15, base::cat("\"You're out\" comes at least a quarter of a second after the own death's sound (", cue, ", ", call, ")"));
  }
  test::ok(deathCalls >= 2, base::cat("the own deaths are called (", deathCalls, ")"));
  expect("respawn", "op_respawn", 2, 2);
  expect("purchase", "ui_purchase", 1, 2);
  test::ok(framesOf(heard, "ui_click").length() >= 2, "the shop opening and closing clicks");
  // The match's start and end.
  const auto ticks = framesOf(heard, "countdown_tick");
  const auto horn = framesOf(heard, "match_start_horn");
  test::equal(static_cast<double>(ticks.length()), 3.0, "three beats count the match in");
  test::equal(static_cast<double>(horn.length()), 1.0, "one horn");
  if (ticks.length() == 3 && horn.length() == 1) {
    test::ok(ticks[1] - ticks[0] >= 55 && ticks[1] - ticks[0] <= 65 && ticks[2] - ticks[1] >= 55 && ticks[2] - ticks[1] <= 65,
             base::cat("the beats are a second apart (frames ", ticks[0], ", ", ticks[1], ", ", ticks[2], ")"));
    test::ok(horn[0] - ticks[2] >= 50 && horn[0] - ticks[2] <= 90,
             base::cat("the horn follows the last beat by about a second (", horn[0] - ticks[2], " frames)"));
  }
  expect("structure core enemy", "core_destroyed", 1, 2);
  expect("matchEnd", "stinger:victory", 1, 4, 12);
  expect("matchEnd", "line:announcer/robot_system/victory", 1, 400);
}

CL_TEST("sound list: a rival Operative's attack in earshot is heard, a little below the own") {
  // The duel of the victory tape: the enemy Operative's basic attacks within full hearing (11 m of the own Operative,
  // which the camera follows) each have their release cue, placed where it stood, below the own attack's cue and
  // above a fixed floor (the crowd's gain of 0.42 they had sat some 8 dB under the own, on a quieter bus).
  const Heard heard = listen(7950, true, nullptr);
  const auto attackCue = [](const std::string& id) {
    return base::startsWith(id, "op_atk_") || id == "op_attack_ranged";
  };
  double own = 0;
  double ownLeast = base::Infinity;
  for (const auto& p : heard.played) {
    if (!attackCue(p->id) || p->priority < 8) continue;
    own++;
    ownLeast = std::min(ownLeast, p->gain);
  }
  test::ok(own >= 10, base::cat("the own Operative's attacks are heard (", own, ")"));
  constexpr double FLOOR = 0.5;
  double near = 0;
  double heardNear = 0;
  double atSelf = 0;
  double loudest = 0;
  double quietest = base::Infinity;
  base::Array<std::string> missed{};
  for (const auto& a : heard.rivalAttacks) {
    if (a->distance > 11) continue;
    near++;
    atSelf += a->atSelf ? 1 : 0;
    base::Null<base::Ref<Played>> cue = base::none;
    for (const auto& p : heard.played) {
      if (p->frame < a->frame - 3 || p->frame > a->frame + 6 || !attackCue(p->id) || p->priority >= 8 || !p->positional) continue;
      if (std::hypot(p->x - a->x, p->y - a->y) > 2.5) continue;
      cue = p;
      break;
    }
    if (!cue) {
      missed.push(base::cat(a->frame, a->atSelf ? " at self" : " elsewhere"));
      continue;
    }
    heardNear++;
    loudest = std::max(loudest, cue->gain);
    quietest = std::min(quietest, cue->gain);
    test::ok(cue->gain < ownLeast && cue->gain > FLOOR,
             base::cat("rival attack at frame ", a->frame, ": ", cue->id, " gain ", cue->gain, " between ", FLOOR, " and the own ", ownLeast));
    if (a->atSelf)
      test::ok(cue->subBus != view::SubBus::Crowd, base::cat("an attack on the own Operative is not the crowd's (frame ", a->frame, ")"));
  }
  std::printf(
      "# rival attacks within 11 m: %.0f (%.0f at the own Operative), heard %.0f, gains %.3f .. %.3f; own attack cues %.0f, least gain %.3f; missed: "
      "%s\n",
      near, atSelf, heardNear, quietest, loudest, own, ownLeast, missed.join(", ").c_str());
  test::ok(near >= 5, base::cat("the duel has rival attacks in earshot (", near, ")"));
  test::equal(heardNear, near, base::cat("each rival attack in earshot is heard; missed: ", missed.join(", ")));
}

}  // namespace cl::client
