// Operative voice lines: who says what on which occasion, cooldowns, cadence and subtitle text (pure).
#include "client/audio/voiceDirector.h"

namespace cl::client {

base::Record<base::Record<std::string, VoiceOccasion>> VOICE_LINES() {
  static thread_local const base::Record<base::Record<std::string, VoiceOccasion>> value = {
      {"lux",
       {
           {VoiceOccasion::matchStart, "lux_match_start"},
           {VoiceOccasion::skillshotHit, "lux_focus_clip_that"},
           {VoiceOccasion::lowIntegrity, "lux_low_integrity"},
           {VoiceOccasion::kill, "lux_kill_on_halo"},
       }},
      {"hush",
       {
           {VoiceOccasion::matchStart, "hush_match_start"},
           {VoiceOccasion::beforeHit, "hush_before_hit"},
           {VoiceOccasion::kill, "hush_kill"},
           {VoiceOccasion::death, "hush_death"},
       }},
      {"magpie",
       {
           {VoiceOccasion::matchStart, "magpie_match_start"},
           {VoiceOccasion::kill, "magpie_kill_steal"},
           {VoiceOccasion::hitTaken, "magpie_hit_taken"},
           {VoiceOccasion::death, "magpie_death"},
       }},
      {"halo",
       {
           {VoiceOccasion::matchStart, "halo_match_start"},
           {VoiceOccasion::kill, "halo_kill"},
           {VoiceOccasion::buying, "halo_buying"},
           {VoiceOccasion::death, "halo_death"},
       }},
      {"afk",
       {
           {VoiceOccasion::matchStart, "afk_match_start"},
           {VoiceOccasion::kill, "afk_kill"},
           {VoiceOccasion::death, "afk_death"},
           {VoiceOccasion::impressed, "afk_impressed"},
       }},
      {"oma",
       {
           {VoiceOccasion::matchStart, "oma_match_start"},
           {VoiceOccasion::nodeDestroyed, "oma_node_destroyed"},
           {VoiceOccasion::kill, "oma_kill"},
           {VoiceOccasion::death, "oma_death"},
       }},
      {"opal",
       {
           {VoiceOccasion::matchStart, "opal_match_start"},
           {VoiceOccasion::kill, "opal_kill"},
           {VoiceOccasion::death, "opal_death"},
           {VoiceOccasion::buying, "opal_buying"},
       }},
      {"volty",
       {
           {VoiceOccasion::death, "volty_death_four_seasons"},
       }},
      {"mvp",
       {
           {VoiceOccasion::matchStart, "mvp_match_start"},
           {VoiceOccasion::kill, "mvp_kill"},
           {VoiceOccasion::death, "mvp_death"},
           {VoiceOccasion::buying, "mvp_buying"},
       }},
      {"sudo",
       {
           {VoiceOccasion::matchStart, "sudo_match_start"},
           {VoiceOccasion::kill, "sudo_kill"},
           {VoiceOccasion::death, "sudo_death"},
           {VoiceOccasion::fogHit, "sudo_fog_hit"},
       }},
  };
  return value;
}

base::Record<std::string> VOICE_TEXT() {
  static thread_local const base::Record<std::string> value = {
      {"lux_match_start", "Chat, we're live. Try to keep up."},
      {"lux_focus_clip_that", "Hold still. Hold still. Clip that."},
      {"lux_low_integrity", "Not the face. NOT the face!"},
      {"lux_kill_on_halo", "And that's why I get the close-ups!"},
      {"hush_match_start", "Let us be gentle with each other... as far as the rules allow."},
      {"hush_before_hit", "I am sorry... about this."},
      {"hush_kill", "Rest now. You will be back in a moment."},
      {"hush_death", "Ah... My turn."},
      {"magpie_match_start", "Dolores, say hello to the nice people!"},
      {"magpie_kill_steal", "Ooh, is that yours? Not anymore!"},
      {"magpie_hit_taken", "Ouch! Son of a socket wrench, that stung!"},
      {"magpie_death", "Hah! Worth it!"},
      {"halo_match_start", "Hello, district! Four more seasons."},
      {"halo_kill", "This one's for the fans!"},
      {"halo_buying", "The label will bill me for that."},
      {"halo_death", "Please... don't use that take."},
      {"afk_match_start", "Is it on? ... It's on."},
      {"afk_kill", "Huh... that branch works."},
      {"afk_death", "Okay. That's a bug. Mine or yours?"},
      {"afk_impressed", "Wait. Wait, show me how you did that."},
      {"oma_match_start", "Shall we? I have a programme at nine."},
      {"oma_node_destroyed", "Load-bearing weld, left side. I told them."},
      {"oma_kill", "You telegraph, dear."},
      {"oma_death", "At my age one sits down when one can."},
      {"opal_match_start", "Perfection doesn't age."},
      {"opal_kill", "Flawless."},
      {"opal_death", "This unit will be... I will be right back."},
      {"opal_buying", "New season. New me."},
      {"volty_death_four_seasons", "...four seasons."},
      {"mvp_match_start", "Welcome to the demo. Please hold your questions."},
      {"mvp_kill", "That feature is now live."},
      {"mvp_death", "This is a known issue."},
      {"mvp_buying", "Thank you to our investors. Both of them."},
      {"sudo_match_start", "Thank you for holding. How can I ruin your day?"},
      {"sudo_kill", "Ticket closed."},
      {"sudo_death", "Have you tried... Ugh. Respawning."},
      {"sudo_fog_hit", "That wasn't in your vision, sweetie. I checked server-side."},
  };
  return value;
}

base::Record<double, VoiceOccasion> VOICE_COOLDOWN() {
  static thread_local const base::Record<double, VoiceOccasion> value = {
      {VoiceOccasion::select, 0},    {VoiceOccasion::matchStart, 1e9},   {VoiceOccasion::kill, 6},          {VoiceOccasion::death, 3},
      {VoiceOccasion::buying, 45},   {VoiceOccasion::lowIntegrity, 40},  {VoiceOccasion::skillshotHit, 25}, {VoiceOccasion::beforeHit, 35},
      {VoiceOccasion::hitTaken, 30}, {VoiceOccasion::nodeDestroyed, 20}, {VoiceOccasion::impressed, 60},    {VoiceOccasion::fogHit, 30},
      {VoiceOccasion::victory, 1e9},
  };
  return value;
}

base::Record<double, VoiceOccasion> VOICE_STALE() {
  static thread_local const base::Record<double, VoiceOccasion> value = {
      {VoiceOccasion::select, 1},   {VoiceOccasion::matchStart, 6},    {VoiceOccasion::kill, 3.5},       {VoiceOccasion::death, 2.5},
      {VoiceOccasion::buying, 3},   {VoiceOccasion::lowIntegrity, 2},  {VoiceOccasion::skillshotHit, 2}, {VoiceOccasion::beforeHit, 1.5},
      {VoiceOccasion::hitTaken, 2}, {VoiceOccasion::nodeDestroyed, 3}, {VoiceOccasion::impressed, 3},    {VoiceOccasion::fogHit, 2},
      {VoiceOccasion::victory, 6},
  };
  return value;
}

/**
 * Whether a figure speaks on this occasion. In play the lines came too often, and a line after taking an
 * enemy Operative down was the one worth keeping. So by default only the take-down line;
 * every other occasion with the setting "More lines".
 */
bool speaksOn(VoiceOccasion occasion, bool moreLines) {
  return moreLines || occasion == VoiceOccasion::kill;
}

/**
 * The figures' lines when an Operative dies: the killer's take-down line if it killed an enemy Operative; with
 * "More lines" also the victim's line and the own figure's when a teammate made the kill.
 */
base::Array<base::Ref<KillLinesResult>> killLines(double killerSeat, double victimSeat, double mySeat,
                                                  base::Fn<base::Opt<std::string>(double seat)> teamOf, bool moreLines) {
  const auto killerTeam = killerSeat >= 0 ? teamOf(killerSeat) : base::none;
  const bool takedown = killerTeam.has() && killerTeam != teamOf(victimSeat);
  const base::Array<base::Ref<KillLinesResult>> lines = {};
  if (takedown) lines.push(base::make<KillLinesResult>({.seat = killerSeat, .occasion = VoiceOccasion::kill}));
  if (!moreLines) return lines;
  lines.push(base::make<KillLinesResult>({.seat = victimSeat, .occasion = VoiceOccasion::death}));
  if (takedown && killerSeat != mySeat && killerTeam == teamOf(mySeat))
    lines.push(base::make<KillLinesResult>({.seat = mySeat, .occasion = VoiceOccasion::impressed}));
  return lines;
}

base::Ref<VoicePriority> VOICE_PRIORITY() {
  static thread_local const auto value = base::make<VoicePriority>({.own = 2, .other = 1, .ownMatchStart = 3, .victory = 3});
  return value;
}

VoiceDirector::VoiceDirector(double globalCadence) : globalCadence{globalCadence} {}

/** Resolves the voice line ID for a figure & occasion, including select/victory reuse of existing cast files. */
base::Null<std::string> VoiceDirector::lineFor(std::string figure, VoiceOccasion occasion) {
  const auto entry = VOICE_LINES().get(figure);
  if (!entry) return base::none;
  if (occasion == VoiceOccasion::select) {
    const auto matchStart = entry->get(VoiceOccasion::matchStart);
    const auto death = entry->get(VoiceOccasion::death);
    return matchStart.has() ? matchStart : death;
  }
  if (occasion == VoiceOccasion::victory) {
    const auto kill = entry->get(VoiceOccasion::kill);
    const auto matchStart = entry->get(VoiceOccasion::matchStart);
    return kill.has() ? kill : matchStart;
  }
  return entry->get(occasion);
}

std::string VoiceDirector::textFor(std::string line) {
  return VOICE_TEXT().get(line).orElse("");
}

/** Informs the voice director that a critical alert/threat sounds until `until` (seconds). */
void VoiceDirector::setThreatBusy(double until) {
  this->threatBusyUntil = base::max(this->threatBusyUntil, until);
}

void VoiceDirector::reset() {
  this->last.clear();
  this->lastGlobalAt = -1e9;
  this->threatBusyUntil = 0;
}

/** The line the figure says now or as soon as the channel is free, or null if it says nothing. */
base::Null<base::Ref<VoiceGo>> VoiceDirector::request(double now, std::string figure, VoiceOccasion occasion, double priority) {
  const auto line = VoiceDirector::lineFor(figure, occasion);
  if (!line.has() || line->empty()) {
    this->stats->missing++;
    return base::none;
  }
  if (occasion != VoiceOccasion::select && occasion != VoiceOccasion::victory && priority < VOICE_PRIORITY()->ownMatchStart &&
      now < this->threatBusyUntil) {
    this->stats->yieldedThreat++;
    return base::none;
  }
  const auto key = base::cat(figure, ":", base::str(occasion));
  const auto last = this->last.get(key);
  if (last.has() && now - *last < VOICE_COOLDOWN()[occasion]) {
    this->stats->cooldown++;
    return base::none;
  }
  if (this->globalCadence > 0 && occasion != VoiceOccasion::select && occasion != VoiceOccasion::matchStart && occasion != VoiceOccasion::victory &&
      priority < VOICE_PRIORITY()->own) {
    if (now - this->lastGlobalAt < this->globalCadence) {
      this->stats->cadence++;
      return base::none;
    }
  }
  this->last.set(key, now);
  if (occasion != VoiceOccasion::select) this->lastGlobalAt = now;
  this->stats->said++;
  return base::make<VoiceGo>({.line = *line, .text = VoiceDirector::textFor(*line), .speaker = base::toUpperCase(figure)});
}

}  // namespace cl::client
