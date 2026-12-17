// Black-box acceptance of "rival Operatives' attacks are heard a little below the own": the victory duel played
// through cl::view::Client::create as the engine does it, every handed-out sound reported back as dropped 90 frames
// (1.5 s) after it appeared. Own and rival attack sounds are told apart from the outside only: an attack sound is a
// positional sound that starts within a few frames of an AttackRelease beat, within 1.5 m of the attacker and closer
// to the attacker than to where the attack goes. Sounds that coincide with a Damage beat at the same spot (an impact)
// are left out; an attack whose only nearby sounds were such impacts counts as ambiguous, not as unheard.
#include "client/view/client.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "base/test.h"
#include "tests/client/seamTapeFile.h"

namespace cl::client {

namespace {

constexpr double kEarshot = 11;      // full hearing around the own Operative, metres
constexpr double kFar = 32;          // beyond this a rival is far away
constexpr double kNearSource = 1.5;  // an attack sound sits on its attacker
constexpr int kWindow = 4;           // frames after the release in which its sound must start
constexpr double kFloor = 0.5;       // the old rival gain 0.42 fails this

struct Heard {
  int frame = 0;
  std::string id;
  double gain = 0;
  view::Bus bus = view::Bus::Sfx;
  view::SubBus sub = view::SubBus::None;
  double subDb = 0;  // the sub-bus's trim in force in that frame
  bool positional = false;
  view::Vec2 pos;
};

struct Attack {
  int frame = 0;
  view::Vec2 from, to;
  bool own = false, rival = false, enemyDrone = false, atOwn = false;
  double distOwn = 0;
  // After matching:
  bool heard = false, ambiguous = false;
  Heard loudest;
  std::vector<Heard> sounds;
};

struct Hit {
  int frame = 0;
  view::Vec2 pos;
};

double dist(view::Vec2 a, view::Vec2 b) {
  return std::hypot(static_cast<double>(a.x - b.x), static_cast<double>(a.y - b.y));
}

double db(double g) {
  return 20 * std::log10(g);
}

double median(std::vector<double> v) {
  if (v.empty()) return 0;
  std::sort(v.begin(), v.end());
  return v[v.size() / 2];
}

struct Data {
  std::vector<Attack> attacks;
  int frames = 0;
};

const Data& duel() {
  static const Data data = [] {
    Data d;
    view::ClientConfig config;
    config.contentDir = base::repoPath("content");
    config.replayFile = tapeFile("victory.tape.jsonl");
    const std::unique_ptr<view::Client> client = view::Client::create(config);
    std::vector<Heard> heard;
    std::vector<Hit> hits;
    std::vector<std::pair<int, std::uint32_t>> toDrop;
    for (int i = 0; i < 18000; i++) {
      for (auto it = toDrop.begin(); it != toDrop.end();) {
        if (it->first <= i) {
          client->send(view::VoiceDropped{it->second});
          it = toDrop.erase(it);
        } else {
          ++it;
        }
      }
      const view::Frame& f = client->advance(1.0 / 60);
      for (const view::Sound& s : f.audio.sounds) {
        toDrop.emplace_back(i + 90, s.serial);
        const double subDb = s.subBus == view::SubBus::None ? 0.0 : static_cast<double>(f.audio.subBusDb[static_cast<int>(s.subBus) - 1]);
        heard.push_back({i, std::string(s.id), static_cast<double>(s.gain), s.bus, s.subBus, subDb, s.positional, s.pos});
      }
      if (f.screen != view::Screen::Match) continue;
      d.frames++;
      const view::Entity* own = f.find(f.self.entity);
      for (const view::Event& e : f.events) {
        if (const auto* h = std::get_if<view::Damage>(&e.beat)) hits.push_back({i, h->pos});
        const auto* r = std::get_if<view::AttackRelease>(&e.beat);
        if (r == nullptr) continue;
        const view::Entity* who = f.find(r->attacker);
        if (who == nullptr || own == nullptr) continue;
        Attack a;
        a.frame = i;
        a.from = who->pos;
        a.to = r->to;
        if (const view::Entity* t = f.find(r->target)) a.to = t->pos;
        a.own = r->attacker == f.self.entity || who->relation == view::Relation::Self;
        a.rival = who->kind == view::EntityKind::Operative && who->relation == view::Relation::Enemy;
        a.enemyDrone = who->kind == view::EntityKind::Drone && who->relation == view::Relation::Enemy;
        a.atOwn = r->target == f.self.entity;
        a.distOwn = dist(who->pos, own->pos);
        d.attacks.push_back(a);
      }
    }
    for (Attack& a : d.attacks) {
      bool impactOnly = false;
      for (const Heard& h : heard) {
        if (h.frame < a.frame || h.frame > a.frame + kWindow || !h.positional) continue;
        const double toSource = dist(h.pos, a.from);
        if (toSource > kNearSource || toSource >= dist(h.pos, a.to)) continue;
        const bool impact = std::any_of(hits.begin(), hits.end(),
                                        [&](const Hit& x) { return x.frame >= h.frame - 1 && x.frame <= h.frame && dist(x.pos, h.pos) < 0.5; });
        if (impact) {
          impactOnly = true;
          continue;
        }
        a.sounds.push_back(h);
        if (!a.heard || h.gain > a.loudest.gain) a.loudest = h;
        a.heard = true;
      }
      a.ambiguous = !a.heard && impactOnly;
    }
    return d;
  }();
  return data;
}

std::vector<const Attack*> pick(bool (*keep)(const Attack&)) {
  std::vector<const Attack*> out;
  for (const Attack& a : duel().attacks)
    if (keep(a)) out.push_back(&a);
  return out;
}

/** The own Operative's attack sounds, loudest per attack. */
std::vector<double> ownGains() {
  std::vector<double> g;
  for (const Attack* a : pick([](const Attack& a) { return a.own && a.heard; })) g.push_back(a->loudest.gain);
  return g;
}

void show(const char* what, const Heard& h) {
  std::printf("#   %s: id=%s gain=%.3f bus=%d sub=%d subDb=%.2f\n", what, h.id.c_str(), h.gain, static_cast<int>(h.bus), static_cast<int>(h.sub),
              h.subDb);
}

}  // namespace

CL_TEST("rival qa: the own Operative's attacks are heard in the victory duel") {
  const auto own = pick([](const Attack& a) { return a.own; });
  const std::vector<double> g = ownGains();
  std::printf("# match frames %d, attacks %zu, own releases %zu, own heard %zu, own gain median %.3f min %.3f max %.3f\n", duel().frames,
              duel().attacks.size(), own.size(), g.size(), median(g), g.empty() ? 0.0 : *std::min_element(g.begin(), g.end()),
              g.empty() ? 0.0 : *std::max_element(g.begin(), g.end()));
  for (const Attack* a : own)
    if (a->heard) {
      show("own", a->loudest);
      break;
    }
  test::ok(g.size() >= 5, base::cat("own attack sounds found: ", g.size()));
}

CL_TEST("rival qa: every rival attack in earshot is heard on the attacker, below the own and above the floor") {
  const auto near = pick([](const Attack& a) { return a.rival && a.distOwn <= kEarshot; });
  const double ownMedian = median(ownGains());
  double unheard = 0, ambiguous = 0, tooLoud = 0, tooQuiet = 0;
  std::vector<double> g;
  for (const Attack* a : near) {
    if (a->ambiguous) {
      ambiguous++;
      continue;
    }
    if (!a->heard) {
      unheard++;
      std::printf("#   unheard rival attack at frame %d, %.1f m\n", a->frame, a->distOwn);
      continue;
    }
    g.push_back(a->loudest.gain);
    if (a->loudest.gain >= ownMedian) tooLoud++;
    if (a->loudest.gain <= kFloor) tooQuiet++;
  }
  std::printf("# rival releases in earshot %zu: heard %zu, unheard %.0f, ambiguous %.0f; gain median %.3f min %.3f max %.3f (own %.3f)\n",
              near.size(), g.size(), unheard, ambiguous, median(g), g.empty() ? 0.0 : *std::min_element(g.begin(), g.end()),
              g.empty() ? 0.0 : *std::max_element(g.begin(), g.end()), ownMedian);
  for (const Attack* a : near)
    if (a->heard) {
      show("rival", a->loudest);
      break;
    }
  test::ok(near.size() >= 3, base::cat("the duel has rival attacks in earshot: ", near.size()));
  test::ok(g.size() >= 3, base::cat("rival attack sounds found: ", g.size()));
  test::equal(unheard, 0.0, "every rival attack in earshot hands a sound to the audio module");
  test::equal(tooLoud, 0.0, base::cat("rival attack sounds below the own's gain ", ownMedian));
  test::equal(tooQuiet, 0.0, base::cat("rival attack sounds above the floor ", kFloor, " (median ", median(g), ")"));
}

CL_TEST("rival qa: a rival attack aimed at the own Operative is not on the Crowd sub-bus") {
  const auto atOwn = pick([](const Attack& a) { return a.rival && a.atOwn && a.heard; });
  double crowd = 0;
  for (const Attack* a : atOwn)
    for (const Heard& h : a->sounds)
      if (h.sub == view::SubBus::Crowd) crowd++;
  std::printf("# rival attacks at the own Operative with a sound: %zu, sounds on Crowd: %.0f\n", atOwn.size(), crowd);
  test::ok(atOwn.size() >= 3, base::cat("rival attacks at the own Operative heard: ", atOwn.size()));
  test::equal(crowd, 0.0, "no sound of a rival attack at the own Operative goes to the Crowd sub-bus");
}

CL_TEST("rival qa: the rival attack is about 4 to 6 dB below the own") {
  // The bus gains are the mix's (volumes, preset, ducks) and move over time; the per-sound gain and the sub-bus trim
  // are what tells the two paths apart. Same bus and sub-bus: the gains compare directly. Same bus, other sub-bus:
  // each sound's level is its gain in dB plus its sub-bus's trim in that frame. Other buses: not comparable from
  // here, only rival < own is asserted.
  std::vector<double> own, rival;
  std::vector<double> ownDb, rivalDb;
  view::Bus ownBus{}, rivalBus{};
  view::SubBus ownSub{}, rivalSub{};
  for (const Attack& a : duel().attacks) {
    if (!a.heard) continue;
    if (a.own) {
      own.push_back(a.loudest.gain);
      ownDb.push_back(db(a.loudest.gain) + a.loudest.subDb);
      ownBus = a.loudest.bus;
      ownSub = a.loudest.sub;
    } else if (a.rival && a.distOwn <= kEarshot) {
      rival.push_back(a.loudest.gain);
      rivalDb.push_back(db(a.loudest.gain) + a.loudest.subDb);
      rivalBus = a.loudest.bus;
      rivalSub = a.loudest.sub;
    }
  }
  test::ok(!own.empty() && !rival.empty(), "both sides heard");
  const double gainDb = db(median(rival) / median(own));
  const double pathDb = median(rivalDb) - median(ownDb);
  std::printf("# own bus %d sub %d, rival bus %d sub %d; gain difference %.2f dB, with sub-bus trims %.2f dB\n", static_cast<int>(ownBus),
              static_cast<int>(ownSub), static_cast<int>(rivalBus), static_cast<int>(rivalSub), gainDb, pathDb);
  test::ok(median(rival) < median(own), base::cat("rival below own: ", gainDb, " dB"));
  if (ownBus != rivalBus) return;
  const double diff = ownSub == rivalSub ? gainDb : pathDb;
  test::ok(diff >= -6.5 && diff <= -3.5, base::cat("rival attack ", diff, " dB against the own (expected -4..-6, +-0.5)"));
}

CL_TEST("rival qa: boundary: no rival attack sound is louder than the own; far rival attacks are only reported") {
  const std::vector<double> own = ownGains();
  test::ok(!own.empty(), "own attacks heard");
  const double ownMin = *std::min_element(own.begin(), own.end());
  double louder = 0, far = 0, farHeard = 0, farMax = 0;
  for (const Attack& a : duel().attacks) {
    if (!a.rival) continue;
    if (a.distOwn > kFar) {
      far++;
      if (a.heard) {
        farHeard++;
        farMax = std::max(farMax, a.loudest.gain);
      }
    }
    if (a.heard && a.loudest.gain > ownMin) louder++;
  }
  std::vector<double> drone;
  for (const Attack* a : pick([](const Attack& a) { return a.enemyDrone && a.heard && a.distOwn <= kEarshot; })) drone.push_back(a->loudest.gain);
  std::printf(
      "# own min %.3f; rival louder than it: %.0f; rival releases beyond %.0f m: %.0f (heard %.0f, max gain %.3f); "
      "enemy Drone attacks heard in earshot %zu, gain median %.3f\n",
      ownMin, louder, kFar, far, farHeard, farMax, drone.size(), median(drone));
  test::equal(louder, 0.0, "no rival attack sound is louder than the quietest own attack sound");
}

}  // namespace cl::client
