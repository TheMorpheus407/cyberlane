// Pure pooled Uplink lifecycle tracker (channel progress, anticipation, break, departure, arrival).
// No DOM, no three.js, zero per-frame pool allocations; tested directly in node:test.
#include "client/game/uplinkState.h"

#include "base/inexact.h"
#include "client/game/cameraFocus.h"

namespace cl::client {

static base::Ref<ActiveUplinkChannel> makeChannel();
static base::Ref<UplinkBurst> makeBurst();

static base::Ref<ActiveUplinkChannel> makeChannel() {
  return base::make<ActiveUplinkChannel>({
      .active = false,
      .unitId = 0,
      .figureId = base::none,
      .teamColor = 0xffffff,
      .enemy = false,
      .own = false,
      .x = 0,
      .y = 0,
      .totalSeconds = 0,
      .remainingSeconds = 0,
      .progress = 0,
      .anticipation = 0,
      .startedAt = 0,
  });
}

static base::Ref<UplinkBurst> makeBurst() {
  return base::make<UplinkBurst>({
      .active = false,
      .kind = UplinkBurstKind::depart,
      .unitId = 0,
      .figureId = base::none,
      .teamColor = 0xffffff,
      .enemy = false,
      .own = false,
      .x = 0,
      .y = 0,
      .born = 0,
      .life = 0.4,
      .progressAtEnd = 0,
  });
}

/** Computes the anticipation window length in seconds for a channel of `totalSeconds`. */
double uplinkAnticipationWindow(double totalSeconds) {
  if (totalSeconds <= 0) return 0;
  return base::min(UPLINK_ANTICIPATION_MAX_S, totalSeconds * 0.22);
}

UplinkTracker::UplinkTracker() {
  for (double i = 0; i < MAX_UPLINK_CHANNELS; i++) channels.push(makeChannel());
  for (double i = 0; i < MAX_UPLINK_BURSTS; i++) bursts.push(makeBurst());
}

/** Notes a confirmed unit death so a mid-channel disappearance reads as a break rather than fog exit. */
void UplinkTracker::noteDeath(double unitId) {
  deadThisFrame.add(unitId);
}

void UplinkTracker::spawnBurst(UplinkBurstKind kind, double now, double unitId, base::Null<std::string> figureId, double teamColor, bool enemy,
                               bool own, double x, double y, double progressAtEnd) {
  const auto slot = bursts[base::mod(burstCursor++, MAX_UPLINK_BURSTS)];
  slot->active = true;
  slot->kind = kind;
  slot->unitId = unitId;
  slot->figureId = figureId;
  slot->teamColor = teamColor;
  slot->enemy = enemy;
  slot->own = own;
  slot->x = x;
  slot->y = y;
  slot->born = now;
  slot->life = kind == UplinkBurstKind::break_ ? UPLINK_BREAK_LIFE_S : kind == UplinkBurstKind::depart ? UPLINK_DEPART_LIFE_S : UPLINK_ARRIVE_LIFE_S;
  slot->progressAtEnd = progressAtEnd;
}

void UplinkTracker::emit(UplinkTransitionKind kind, double unitId, base::Null<std::string> figureId, double teamColor, bool enemy, bool own, double x,
                         double y) {
  transitions.push(base::make<UplinkTransition>(
      {.kind = kind, .unitId = unitId, .figureId = figureId, .teamColor = teamColor, .enemy = enemy, .own = own, .x = x, .y = y}));
  if (kind == UplinkTransitionKind::start)
    stats->starts++;
  else if (kind == UplinkTransitionKind::break_)
    stats->breaks++;
  else if (kind == UplinkTransitionKind::depart)
    stats->departs++;
  else
    stats->arrives++;
}

/**
 * Updates active Uplink channels, expires completed bursts, and emits any start/break/depart/arrive transitions
 * observed this frame. Returns `this.transitions` (reused array; read before the next `update`).
 */
base::Array<base::Ref<UplinkTransition>> UplinkTracker::update(double now, base::Array<base::Ref<UplinkUnitSample>> samples) {
  stamp++;
  transitions.setLength(0);

  for (double i = 0; i < MAX_UPLINK_BURSTS; i++) {
    const auto b = bursts[i];
    if (b->active && now - b->born >= b->life) b->active = false;
  }

  double chCount = 0;
  for (const auto& s : samples) {
    const auto prev = tracked.get(s->id);
    if (s->channeling && s->alive && !s->broken.orElse(false)) {
      const double total = base::max(0.1, s->totalSeconds);
      const double rem = base::max(0, base::min(total, s->remainingSeconds));
      const double progress = base::max(0, base::min(1, 1 - rem / total));
      const double antWin = uplinkAnticipationWindow(total);
      const double anticipation = antWin > 1e-4 && rem <= antWin ? base::max(0, base::min(1, 1 - rem / antWin)) : 0;

      if (!prev) {
        tracked.set(s->id, base::make<TrackedUnit>({
                               .unitId = s->id,
                               .figureId = s->figureId,
                               .teamColor = s->teamColor,
                               .enemy = s->enemy,
                               .own = s->own,
                               .x = s->x,
                               .y = s->y,
                               .progress = progress,
                               .remainingSeconds = rem,
                               .totalSeconds = total,
                               .startedAt = now,
                               .seenStamp = stamp,
                           }));
        emit(UplinkTransitionKind::start, s->id, s->figureId, s->teamColor, s->enemy, s->own, s->x, s->y);
      } else {
        prev->figureId = s->figureId;
        prev->teamColor = s->teamColor;
        prev->x = s->x;
        prev->y = s->y;
        prev->progress = progress;
        prev->remainingSeconds = rem;
        prev->totalSeconds = total;
        prev->seenStamp = stamp;
      }

      if (chCount < MAX_UPLINK_CHANNELS) {
        const auto slot = channels[chCount++];
        slot->active = true;
        slot->unitId = s->id;
        slot->figureId = s->figureId;
        slot->teamColor = s->teamColor;
        slot->enemy = s->enemy;
        slot->own = s->own;
        slot->x = s->x;
        slot->y = s->y;
        slot->totalSeconds = total;
        slot->remainingSeconds = rem;
        slot->progress = progress;
        slot->anticipation = anticipation;
        slot->startedAt = prev ? prev->startedAt : now;
      }
    } else if (prev) {
      prev->seenStamp = stamp;
      const double jumpDist = base::inexact::hypot(s->x - prev->x, s->y - prev->y);
      if (s->alive && !s->broken.orElse(false) && jumpDist > CAMERA_RELOCATE_THRESHOLD_M) {
        // Completed Uplink teleport observed at both departure and arrival spots.
        spawnBurst(UplinkBurstKind::depart, now, s->id, prev->figureId, prev->teamColor, prev->enemy, prev->own, prev->x, prev->y, 1);
        spawnBurst(UplinkBurstKind::arrive, now, s->id, s->figureId.has() ? s->figureId : prev->figureId, s->teamColor, s->enemy, s->own, s->x, s->y,
                   1);
        emit(UplinkTransitionKind::depart, s->id, prev->figureId, prev->teamColor, prev->enemy, prev->own, prev->x, prev->y);
        emit(UplinkTransitionKind::arrive, s->id, s->figureId.has() ? s->figureId : prev->figureId, s->teamColor, s->enemy, s->own, s->x, s->y);
      } else {
        // Channel interrupted by damage, crowd control, death, or owner's own order.
        spawnBurst(UplinkBurstKind::break_, now, s->id, prev->figureId, prev->teamColor, prev->enemy, prev->own, prev->x, prev->y, prev->progress);
        emit(UplinkTransitionKind::break_, s->id, prev->figureId, prev->teamColor, prev->enemy, prev->own, prev->x, prev->y);
      }
      tracked.del(s->id);
    }
  }

  for (double i = chCount; i < MAX_UPLINK_CHANNELS; i++) channels[i]->active = false;

  // Units that disappeared from the visible set: an enemy finishing Uplink vanishes into fog right near zero remaining.
  for (const auto& [id, prev] : tracked) {
    if (prev->seenStamp == stamp) continue;
    const bool died = deadThisFrame.has(id);
    if (died) {
      spawnBurst(UplinkBurstKind::break_, now, id, prev->figureId, prev->teamColor, prev->enemy, prev->own, prev->x, prev->y, prev->progress);
      emit(UplinkTransitionKind::break_, id, prev->figureId, prev->teamColor, prev->enemy, prev->own, prev->x, prev->y);
    } else if (prev->remainingSeconds <= 0.35 || prev->progress >= 0.88) {
      spawnBurst(UplinkBurstKind::depart, now, id, prev->figureId, prev->teamColor, prev->enemy, prev->own, prev->x, prev->y, 1);
      emit(UplinkTransitionKind::depart, id, prev->figureId, prev->teamColor, prev->enemy, prev->own, prev->x, prev->y);
    }
    tracked.del(id);
  }

  deadThisFrame.clear();
  return transitions;
}

}  // namespace cl::client
