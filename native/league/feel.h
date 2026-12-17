// What a match feels like to the one who plays a seat, counted from the authoritative world: how soon the first
// purchase comes, how Credits flow, how long a kill takes, how long death and the trip home keep a player out of
// the match, and how much of the time nothing happens. A balance table says who wins; these numbers say whether
// the minutes in between are worth playing: what a player feels.
#pragma once

#include <string>

#include "base/base.h"
#include "league/match.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::league {

/** Seconds without damage between enemy Operatives after which the next hit opens a new engagement. */
inline constexpr double ENGAGEMENT_GAP_SECONDS = 5;
/** A stretch without an attack, a cast, a last hit or damage taken counts as "nothing happens" from this length on. */
inline constexpr double IDLE_SECONDS = 10;
/** A trip home is over when the Operative is this close to where it left, or acts again. */
inline constexpr double BACK_METRES = 12;
/** Purchases this early are the starting purchase. */
inline constexpr double START_SECONDS = 5;
inline constexpr double SLICE_SECONDS = 120;
base::Array<double> PRICE_MINUTES();
base::Array<double> REFERENCE_MINUTES();
/** The early lane: what Drones, Operatives and towers take from a seat is counted for this long. */
inline constexpr double LANE_SECONDS = 600;

struct Death {
  double second;
  double respawnSeconds;
  /** From the first damage of an enemy Operative in the engagement to the death; null if no Operative took part. */
  base::Null<double> ttkSeconds;
  double attackHits;
  double programHits;
  bool underTower;
  /** Own structures destroyed while this death lasted. */
  double structuresLost;
  /** What dealt the killing blow: "basicAttack", "program", "drone", "structure", ... (SourceKind). */
  std::string source;
};
CL_FIELDS(Death, second, respawnSeconds, ttkSeconds, attackHits, programHits, underTower, structuresLost, source);

CL_ENUM(TripVia, uplink, walk);

CL_ENUM(TripOutcome, completed, broken, died);

struct Trip {
  double second;
  TripVia via;
  /** Uplink only: the channel ended at home, was broken, or the Operative died on the way. */
  TripOutcome outcome;
  double integrityShare;
  double credits;
  bool shopped;
  /** From the start of the channel to being back within BACK_METRES of the place it left; null if it never came back. */
  base::Null<double> backSeconds;
  /** From the last thing it did in the lane to the first thing it did after coming back. */
  base::Null<double> awaySeconds;
};
CL_FIELDS(Trip, second, via, outcome, integrityShare, credits, shopped, backSeconds, awaySeconds);

struct Slice {
  double earned;
  double lastHits;
  double takedowns;
  double passive;
};
CL_FIELDS(Slice, earned, lastHits, takedowns, passive);

struct SeatFeelLaneTaken {
  double drone;
  double operative;
  double structure;
};
CL_FIELDS(SeatFeelLaneTaken, drone, operative, structure);

struct SeatFeel {
  double seat;
  double team;
  base::Null<double> firstPurchaseSecond;
  double firstPurchaseCredits;
  base::Null<double> firstProgramSecond;
  double purchases;
  double purchasesWhileDead;
  base::Array<base::Ref<Slice>> slices;
  base::Array<double> priceAt;
  /** Credits held, as a share of everything earned so far, averaged over the match. */
  double unspentShare;
  base::Array<base::Ref<Death>> deaths;
  base::Array<base::Ref<Trip>> trips;
  double aliveSeconds;
  double deadSeconds;
  double baseSeconds;
  double idleSeconds;
  double lastHits;
  /** Enemy Drones that died within BACK_METRES of the living Operative. */
  double dronesDiedNear;
  /** Integrity lost in the first LANE_SECONDS, by what dealt it. */
  base::Ref<SeatFeelLaneTaken> laneTaken;
};
CL_FIELDS(SeatFeel, seat, team, firstPurchaseSecond, firstPurchaseCredits, firstProgramSecond, purchases, purchasesWhileDead, slices, priceAt,
          unspentShare, deaths, trips, aliveSeconds, deadSeconds, baseSeconds, idleSeconds, lastHits, dronesDiedNear, laneTaken);

struct MatchFeelStructures {
  double team;
  std::string id;
  double second;
};
CL_FIELDS(MatchFeelStructures, team, id, second);

struct MatchFeelReferenceTtk {
  double minute;
  double seconds;
};
CL_FIELDS(MatchFeelReferenceTtk, minute, seconds);

struct MatchFeel {
  double seconds;
  base::Null<double> firstContactSecond;
  base::Null<double> firstBloodSecond;
  double kills;
  base::Array<base::Ref<MatchFeelStructures>> structures;
  /** Seconds one Operative's basic attacks need for the Operative opposite, both standing still, at REFERENCE_MINUTES. */
  base::Array<base::Ref<MatchFeelReferenceTtk>> referenceTtk;
  /** Second of the last change of the side that leads in Credits earned; 0 if the lead never changed hands. */
  double lastLeadChangeSecond;
  /** Team ahead in Credits earned at minute 4, or -1. */
  double leaderAt4;
  base::Array<base::Ref<SeatFeel>> seats;
};
CL_FIELDS(MatchFeel, seconds, firstContactSecond, firstBloodSecond, kills, structures, referenceTtk, lastLeadChangeSecond, leaderAt4, seats);

class FeelCollector : public MatchObserver {
 public:
  ~FeelCollector() override = default;
  virtual base::Ref<MatchFeel> result(base::Ref<sim::World> world) = 0;
};

base::Ref<FeelCollector> createFeel(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world);

}  // namespace cl::league
