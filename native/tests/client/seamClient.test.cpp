// The seam's door, as the engine uses it: cl::view::Client::create with a tape as socket and player
// (ClientConfig::replayFile), one advance() per recorded frame. What comes out are the seam's typed frames; the test
// holds them against what the tape's session did: the screens it went through, the own Operative among the entities,
// the Credits spent in the shop, a death and the respawn after it.
#include "client/view/client.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include "base/host.h"
#include "base/test.h"
#include "tests/client/seamTapeFile.h"

namespace cl::client {

CL_TEST("seam door: the skirmish tape played through Client::create fills the typed frame") {
  view::ClientConfig config;
  config.contentDir = base::repoPath("content");
  config.replayFile = tapeFile("skirmish.tape.jsonl");
  const std::unique_ptr<view::Client> client = view::Client::create(config);
  test::ok(client->frame().screen == view::Screen::Boot, "before the first advance the frame is the empty one of Boot");

  double home = 0;
  double loading = 0;
  double match = 0;
  double withSelf = 0;
  double mostEntities = 0;
  double structures = 0;
  double events = 0;
  double shopOpen = 0;
  double dead = 0;
  double aliveAfterDeath = 0;
  double lastNow = 0;
  double settingsRows = 0;
  double keyRows = 0;
  double worstStepBack = 0;
  double stepsBack = 0;
  double worldFrames = 0;
  double fogFrames = 0;
  double seenCells = 0;
  double hiddenCells = 0;
  std::uint32_t firstFogRev = 0;
  std::uint32_t lastFogRev = 0;
  bool worldChecked = false;
  for (double i = 0; i < 7200; i++) {
    const view::Frame& frame = client->advance(1.0 / 60);
    if (frame.screen == view::Screen::Home) {
      home++;
      test::ok(frame.world == nullptr, "no world layout outside a match");
    }
    if (i == 30) {
      settingsRows = static_cast<double>(frame.settings.settings.size());
      for (const view::Setting& setting : frame.settings.settings) {
        if (setting.kind == view::SettingKind::Key && !setting.key.empty()) keyRows++;
      }
    }
    if (frame.screen == view::Screen::Loading) loading++;
    if (frame.screen != view::Screen::Match) continue;
    match++;
    if (frame.world != nullptr) {
      worldFrames++;
      if (!worldChecked) {
        worldChecked = true;
        test::equal(frame.world->map, "district", "world map id");
        test::equal(frame.world->name, "District", "world display name");
        test::equal(frame.world->cols, 480, "world grid cols");
        test::equal(frame.world->rows, 300, "world grid rows");
        test::equal(static_cast<double>(frame.world->open.size()), 480.0 * 300.0, "world walkable grid size");
        test::equal(static_cast<double>(frame.world->lanes.size()), 2.0, "district has two lanes");
        test::equal(static_cast<double>(frame.world->bases.size()), 2.0, "district has two bases");
        if (frame.world->bases.size() == 2) {
          test::equal(static_cast<double>(frame.world->bases[0].radius), 20.0, "the plaza's radius");
          test::equal(static_cast<double>(frame.world->bases[0].home.x), 12.0, "the home area lies at the plaza's back");
          test::equal(static_cast<double>(frame.world->bases[0].homeRadius), 9.0, "the home area's radius");
          test::equal(static_cast<double>(frame.world->bases[1].home.x), 228.0, "the home area is mirrored for team B");
        }
        test::equal(static_cast<double>(frame.world->brush.size()), 19.0, "district has nineteen cover beds");
      }
    }
    if (frame.fog.cols > 0 && frame.fog.rows > 0 &&
        frame.fog.value.size() == static_cast<std::size_t>(frame.fog.cols) * static_cast<std::size_t>(frame.fog.rows)) {
      fogFrames++;
      if (firstFogRev == 0) firstFogRev = frame.fog.revision;
      lastFogRev = frame.fog.revision;
      if (seenCells == 0) {
        for (const float v : frame.fog.value) {
          if (v > 0.5f)
            seenCells++;
          else
            hiddenCells++;
        }
      }
    }
    if (frame.now < lastNow) {
      stepsBack++;
      worstStepBack = base::max(worstStepBack, lastNow - frame.now);
    }
    lastNow = frame.now;
    const view::Entity* self = frame.find(frame.self.entity);
    if (self != nullptr) withSelf++;
    mostEntities = base::max(mostEntities, static_cast<double>(frame.entities.size()));
    structures = base::max(structures, static_cast<double>(frame.structures.size()));
    events += static_cast<double>(frame.events.size());
    if (frame.shop.open) shopOpen++;
    const bool isDead = self != nullptr && self->action.kind == view::ActionKind::Dead;
    if (isDead || (self == nullptr && dead > 0 && aliveAfterDeath == 0)) dead++;
    if (!isDead && self != nullptr && dead > 0) aliveAfterDeath++;
  }
  test::ok(home > 0, base::cat("the session starts at home (", home, " frames)"));
  test::ok(settingsRows >= 40 && keyRows >= 20, base::cat("the settings are in the typed frame (", settingsRows, " rows, ", keyRows, " keys)"));
  test::ok(loading > 0, base::cat("it loads (", loading, " frames)"));
  test::ok(match > 6000, base::cat("it plays the match (", match, " frames)"));
  test::equal(worldFrames, match, "every match frame carries Frame::world");
  test::equal(fogFrames, match, "every match frame carries Frame::fog values");
  test::ok(seenCells > 500 && hiddenCells > 500, base::cat("fog splits seen (", seenCells, ") and unseen (", hiddenCells, ") ground"));
  test::ok(lastFogRev > firstFogRev, base::cat("fog revision advances (", firstFogRev, " -> ", lastFogRev, ")"));
  // The reference sets its display clock once, when the timeline has its first views (the browser client does the same).
  test::ok(stepsBack <= 1 && worstStepBack < 0.25, base::cat("the display clock runs forwards but for the one time it is set (", stepsBack,
                                                             " steps back, the largest ", worstStepBack, " s)"));
  test::ok(withSelf > 5000, base::cat("the own Operative is among the entities (", withSelf, " frames)"));
  test::ok(mostEntities >= 10, base::cat("units are listed (", mostEntities, " at most)"));
  test::ok(structures >= 10, base::cat("structures are listed (", structures, ")"));
  test::ok(events > 100, base::cat("beats are handed out (", events, ")"));
  test::ok(shopOpen > 0, base::cat("the shop was open (", shopOpen, " frames)"));
  test::ok(dead > 0, base::cat("the own Operative died (", dead, " frames dead)"));
  test::ok(aliveAfterDeath > 0, base::cat("and came back (", aliveAfterDeath, " frames after)"));
}

CL_TEST("seam door: a frame between the first view and the word of the loading does not skip the loading screen") {
  // The tape's clock of the case before gives the same name in every run; two at a time need the machine's.
  base::setClock({});
  // The skirmish tape until the clock runs, as recorded and with the first `loading` a few frames after the view.
  const auto matchFrom = [](double late) {
    std::ifstream in(tapeFile("skirmish.tape.jsonl"));
    const std::string path =
        (std::filesystem::temp_directory_path() / base::cat("cl-late-loading-", base::floor(base::nowMs() * 1000), "-", late, ".jsonl")).string();
    {
      std::ofstream out(path);
      std::string text;
      base::JsonArray held;
      double heldFor = late;
      for (double i = 0; i < 400 && std::getline(in, text); i++) {
        base::JsonObject line = base::Json::parse(text).asObject();
        if (held.length() == 0 && heldFor > 0 && text.find("{\\\"t\\\":\\\"start\\\"") != std::string::npos) {
          const base::JsonArray rx = line["rx"].asArray();
          const double last = rx.length() - 1;
          held.push(rx[last]);
          line.set("rx", base::Json(rx.slice(0, last)));
        } else if (held.length() > 0 && heldFor > 0 && --heldFor == 0) {
          line.set("rx", base::Json(held.concat(line["rx"].asArray())));
        }
        out << base::Json(line).stringify() << "\n";
      }
    }
    view::ClientConfig config;
    config.contentDir = base::repoPath("content");
    config.replayFile = path;
    const std::unique_ptr<view::Client> client = view::Client::create(config);
    double first = -1;
    for (double i = 0; i < 390 && first < 0; i++)
      if (client->advance(1.0 / 60).screen == view::Screen::Match) first = i;
    std::filesystem::remove(path);
    return first;
  };
  const double recorded = matchFrom(0);
  test::ok(recorded > 200, base::cat("the match begins after the loading and the countdown, at frame ", recorded));
  test::equal(matchFrom(1), recorded, "the loading one frame later");
  test::equal(matchFrom(5), recorded, "the loading five frames later");
}

CL_TEST("seam door: the menu's music, the match's music under the loading screen, the horn and the start's call with the match") {
  view::ClientConfig config;
  config.contentDir = base::repoPath("content");
  config.replayFile = tapeFile("skirmish.tape.jsonl");
  const std::unique_ptr<view::Client> client = view::Client::create(config);
  double home = 0;
  double homeMenu = 0;
  double loading = 0;
  double loadingMatchMusic = 0;
  double startedWhileLoading = 0;
  double countdownBeats = 0;
  double firstMatch = -1;
  double horns = 0;
  double hornAt = -1;
  double callAt = -1;
  for (double i = 0; i < 2400; i++) {
    const view::Frame& frame = client->advance(1.0 / 60);
    if (frame.screen == view::Screen::Home) {
      home++;
      if (frame.audio.music.mode == view::MusicMode::Menu) homeMenu++;
    }
    if (frame.screen == view::Screen::Loading) {
      loading++;
      if (frame.audio.music.mode == view::MusicMode::Match) loadingMatchMusic++;
      startedWhileLoading += static_cast<double>(frame.audio.lines.size());
      for (const view::Sound& sound : frame.audio.sounds) {
        // The countdown's three beats are the seam's own (seamSound.h); nothing of the match's director starts here.
        if (std::string(sound.id) == "countdown_tick" && frame.loading.phase == view::LoadingPhase::Countdown)
          countdownBeats++;
        else
          startedWhileLoading++;
      }
    }
    if (frame.screen == view::Screen::Match && firstMatch < 0) firstMatch = i;
    for (const view::Sound& sound : frame.audio.sounds) {
      if (std::string(sound.id) != "match_start_horn") continue;
      horns++;
      if (hornAt < 0) hornAt = i;
    }
    for (const view::Line& line : frame.audio.lines) {
      if (callAt < 0 && std::string(line.id).find("/match_start") != std::string::npos) callAt = i;
    }
  }
  test::ok(home > 0 && homeMenu == home, base::cat("the menu's music on every frame at home (", homeMenu, " of ", home, ")"));
  test::ok(loading > 0 && loadingMatchMusic == loading,
           base::cat("the match's music under the loading screen (", loadingMatchMusic, " of ", loading, ")"));
  test::equal(startedWhileLoading, 0.0, "nothing of the match starts under the loading screen, although its first view is there");
  test::equal(countdownBeats, 3.0, "the countdown's three seconds each have their beat");
  test::equal(horns, 1.0, "one horn");
  test::ok(firstMatch >= 0 && hornAt >= firstMatch && hornAt - firstMatch < 30,
           base::cat("the horn within half a second of the screen Match (frame ", hornAt, ", Match from ", firstMatch, ")"));
  test::ok(callAt >= 0 && (callAt - hornAt) / 60 >= 2.1 && (callAt - hornAt) / 60 < 2.6,
           base::cat("the announcer's start call 2.15 s after the horn (", (callAt - hornAt) / 60, " s)"));
}

CL_TEST("seam door: the Relay says when it opens until it is up, on the frame's clock") {
  // content/balance.json objectives.relay.firstSeconds: 120 (the skirmish's match ends before it).
  view::ClientConfig config;
  config.contentDir = base::repoPath("content");
  config.replayFile = tapeFile("skirmish.tape.jsonl");
  const std::unique_ptr<view::Client> client = view::Client::create(config);
  double closed = 0;
  double opensAtStart = 0;
  double up = 0;
  double upWithoutTime = 0;
  double wreckers = 0;
  double wreckersWithoutTime = 0;
  for (double i = 0; i < 7200; i++) {
    const view::Frame& frame = client->advance(1.0 / 60);
    if (frame.screen != view::Screen::Match) continue;
    for (const view::Objective& objective : frame.objectives) {
      if (objective.type == view::ObjectiveType::Wrecker) {
        wreckers++;
        if (objective.opensAt == 0) wreckersWithoutTime++;
        continue;
      }
      if (objective.up) {
        up++;
        if (objective.opensAt == 0) upWithoutTime++;
        continue;
      }
      closed++;
      if (std::fabs(objective.opensAt - 120.0) < 1e-9) opensAtStart++;
      test::ok(objective.opensAt > frame.now - 1.0,
               base::cat("the start lies ahead of the frame's clock (", objective.opensAt, " at ", frame.now, ")"));
    }
  }
  test::ok(closed > 6000, base::cat("the Relay is closed through the skirmish (", closed, " frames)"));
  test::equal(opensAtStart, closed, "every closed frame says it opens at 120 s");
  test::equal(upWithoutTime, up, "an open Relay has no opening time");
  test::ok(wreckers > 6000 && wreckersWithoutTime == wreckers, base::cat("the Wrecker has none (", wreckersWithoutTime, " of ", wreckers, ")"));
}

CL_TEST("seam door: credits earned in skirmish and victory emit display-clock credit floats and raise the HUD counter") {
  auto verifyTape = [](const std::string& name, double minFloats, double maxFrames) {
    view::ClientConfig config;
    config.contentDir = base::repoPath("content");
    config.replayFile = tapeFile(name);
    const std::unique_ptr<view::Client> client = view::Client::create(config);
    base::Set<std::uint32_t> creditSerials;
    base::Array<std::string> texts;
    double negativeAges = 0;
    double wrongLife = 0;
    double creditTicks = 0;
    double panelChanges = 0;
    std::string lastPanelCredits;
    for (double i = 0; i < maxFrames; i++) {
      const view::Frame& frame = client->advance(1.0 / 60);
      if (frame.screen != view::Screen::Match) continue;
      const std::string panelCr(frame.hud.panel.credits);
      if (!panelCr.empty() && panelCr != lastPanelCredits) {
        if (!lastPanelCredits.empty()) panelChanges++;
        lastPanelCredits = panelCr;
      }
      for (const view::CombatNumber& n : frame.hud.numbers) {
        if (n.kind != view::NumberKind::Credits && n.kind != view::NumberKind::LastHit && n.kind != view::NumberKind::Denied) continue;
        creditTicks++;
        const double age = frame.now - n.since;
        const double life = n.until - n.since;
        if (age < -1e-4 || age > life + 1e-4) negativeAges++;
        if (n.kind == view::NumberKind::Credits && (life < 1.09 || life > 1.11)) wrongLife++;
        if (!creditSerials.has(n.serial)) {
          creditSerials.add(n.serial);
          texts.push(std::string(n.text));
        }
      }
    }
    test::ok(creditSerials.size() >= minFloats,
             base::cat(name, ": expected at least ", minFloats, " distinct credit floats, got ", creditSerials.size(), " (", texts.join(", "), ")"));
    test::ok(creditSerials.size() == 0 || creditTicks > creditSerials.size() * 20,
             base::cat(name, ": credit floats persist across frames (", creditTicks, " frame-entries)"));
    test::equal(negativeAges, 0.0, base::cat(name, ": every credit float sits on Frame::now (no negative or expired age)"));
    test::equal(wrongLife, 0.0, base::cat(name, ": every gold credit float has 1.1 s lifetime"));
    test::ok(panelChanges >= 10, base::cat(name, ": HUD credits counter rises during the match (", panelChanges, " updates)"));
  };
  // The skirmish's hand takes no last hit any more: its build order buys at the clock's start, the
  // Cores stand at the plazas' front, and its fights go another way, away from the waves. What it
  // holds is checked (ages, lifetimes, the counter rising); the floats themselves are the victory tape's, which
  // must hold three.
  verifyTape("skirmish.tape.jsonl", 0, 7200);
  verifyTape("victory.tape.jsonl", 3, 18000);
}

CL_TEST("seam door: in skirmish and victory every time the client stamped sits on Frame::now at its moment and keeps it") {
  // Menus and loading put tens of seconds between the client's clock and the match's display clock. Every time a frame
  // hands out must be on the display clock: a kill line, a banner, a cut-in, a minimap ring, a cast, an order, the
  // countdown. A cast or an order is new when its time changes, so a time that wanders from frame to frame would read
  // as a new one with an old age.
  constexpr double kSlack = 0.25;  // the display clock follows the server's ticks: it may lag the client's by 1.7 %
  double seenFeed = 0, seenBanners = 0, seenRings = 0, seenCutIns = 0, seenCasts = 0, seenOrders = 0, seenCountdowns = 0;
  auto verifyTape = [&](const std::string& name, double maxFrames) {
    view::ClientConfig config;
    config.contentDir = base::repoPath("content");
    config.replayFile = tapeFile(name);
    const std::unique_ptr<view::Client> client = view::Client::create(config);
    double feed = 0, feedWrong = 0, banners = 0, bannerWrong = 0, rings = 0, ringWrong = 0, cutIns = 0, cutInWrong = 0;
    double casts = 0, castWrong = 0, orders = 0, orderWrong = 0, countdown = 0, countdownWrong = 0;
    double worstCast = 0, worstOrder = 0, lastLeft = -100;
    base::Set<double> countedDown;
    base::Map<double, double> castAt;
    double orderAt = 0;
    for (double i = 0; i < maxFrames; i++) {
      const view::Frame& f = client->advance(1.0 / 60);
      if (f.loading.phase == view::LoadingPhase::Countdown && f.loading.countdownEndsAt != 0.0) {
        const double left = f.loading.countdownEndsAt - f.now;
        if (f.screen == view::Screen::Loading && left > 0) {
          countdown++;
          countedDown.add(std::fmax(1.0, std::ceil(left)));
          if (left > 3.0 + kSlack) countdownWrong++;
        }
        if (f.screen == view::Screen::Loading) lastLeft = left;
      }
      if (f.screen != view::Screen::Match) continue;
      for (const view::KillLine& line : f.hud.killFeed) {
        feed++;
        const double left = line.until - f.now;
        if (left < -kSlack || left > 6.0 + kSlack) feedWrong++;
      }
      if (f.hud.banner.shown) {
        banners++;
        const bool held = f.now >= f.hud.banner.since - kSlack && f.now <= f.hud.banner.until + kSlack;
        if (!held || std::fabs(f.hud.banner.until - f.hud.banner.since - 2.85) > 1e-6) bannerWrong++;
      }
      for (const view::MapRing& ring : f.hud.minimap.rings) {
        rings++;
        const double age = f.now - ring.since;
        if (age < -kSlack || age > 2.5 + kSlack) ringWrong++;
      }
      if (f.hud.cutIn.shown) {
        cutIns++;
        const double age = f.now - f.hud.cutIn.since;
        if (age < -kSlack || age > 1.15 + kSlack) cutInWrong++;
      }
      for (const view::ProgramSlot& slot : f.self.programs) {
        const auto known = castAt.get(slot.slot);
        if (slot.castAt != 0.0 && (!known.has() || *known != slot.castAt)) {
          casts++;
          const double age = f.now - slot.castAt;
          worstCast = std::fmax(worstCast, std::fabs(age));
          if (age < -kSlack || age > kSlack) castWrong++;
        }
        castAt.set(slot.slot, slot.castAt);
      }
      if (f.self.orderAt != 0.0 && f.self.orderAt != orderAt) {
        orders++;
        const double age = f.now - f.self.orderAt;
        worstOrder = std::fmax(worstOrder, std::fabs(age));
        if (age < -kSlack || age > kSlack) orderWrong++;
      }
      orderAt = f.self.orderAt;
    }
    std::printf(
        "# %s: %g kill-line frames, %g banner frames, %g ring frames, %g cut-in frames, %g casts (largest age %.3f s), "
        "%g orders (largest age %.3f s), %g countdown frames %s, %.3f s of the countdown left in its last frame\n",
        name.c_str(), feed, banners, rings, cutIns, casts, worstCast, orders, worstOrder, countdown,
        countedDown.has(3) && countedDown.has(2) && countedDown.has(1) ? "counting 3, 2, 1" : "without 3, 2, 1", lastLeft);
    test::ok(feedWrong == 0, base::cat(name, ": kill lines live up to 6 s on Frame::now (", feedWrong, " wrong of ", feed, ")"));
    test::ok(bannerWrong == 0, base::cat(name, ": a banner shows between its since and until (", bannerWrong, " wrong of ", banners, ")"));
    test::ok(ringWrong == 0, base::cat(name, ": minimap rings are at most 2.5 s old (", ringWrong, " wrong of ", rings, ")"));
    test::ok(cutInWrong == 0, base::cat(name, ": a cut-in plays from its since (", cutInWrong, " wrong of ", cutIns, ")"));
    test::ok(castWrong == 0, base::cat(name, ": a cast's time is new only when it is cast (", castWrong, " wrong of ", casts, ", the largest age ",
                                       worstCast, " s)"));
    test::ok(orderWrong == 0, base::cat(name, ": an order's time is new only when it is given (", orderWrong, " wrong of ", orders,
                                        ", the largest age ", worstOrder, " s)"));
    test::ok(
        countdownWrong == 0 && (countdown == 0 || (countedDown.has(3) && countedDown.has(2) && countedDown.has(1))),
        base::cat(name, ": the countdown counts 3, 2, 1 (", countdown, " frames, ", countedDown.size(), " numbers, ", countdownWrong, " wrong)"));
    test::ok(countdown == 0 || (lastLeft > -kSlack && lastLeft < 0.1),
             base::cat(name, ": the countdown runs down to its end on the loading screen (", lastLeft, " s left in its last frame)"));
    seenFeed += feed;
    seenBanners += banners;
    seenRings += rings;
    seenCutIns += cutIns;
    seenCasts += casts;
    seenOrders += orders;
    seenCountdowns += countdown;
  };
  verifyTape("skirmish.tape.jsonl", 7200);
  verifyTape("victory.tape.jsonl", 18000);
  // What the two sessions did between them: kills, structures down, an ultimate, casts, orders and the countdown before
  // each. Neither reached an objective (the Relay is taken from 2:00, the Wrecker stands from 5:00), which is what pings
  // the minimap: its rings are held against Frame::now in seamFrame.test.cpp and in the connected match's proof.
  test::ok(seenFeed > 0 && seenBanners > 0 && seenCutIns > 0 && seenCasts > 0 && seenOrders > 0 && seenCountdowns > 0,
           base::cat("the tapes hold kill lines (", seenFeed, "), banners (", seenBanners, "), cut-ins (", seenCutIns, "), casts (", seenCasts,
                     "), orders (", seenOrders, ") and countdowns (", seenCountdowns, "); rings: ", seenRings));
}

}  // namespace cl::client
