#pragma once
#include <vector>

#include "CoreMinimal.h"
#include "client/view/entities.h"
#include "client/view/events.h"

/**
 * What the stand-in client knows of the Uplinks in a recorded match: for every Operative that channels one, how
 * far the channel is (Action::progress, Action::anticipation, startedAt, endsAt), and the beats when one starts,
 * breaks, departs and arrives (view::Uplink). The rule is the browser client's (uplinkState.ts, UplinkTracker):
 *   - a body channels the Uplink: its channel is followed; the first frame of it is the start;
 *   - it stops channelling and stands more than 8 m from where it channelled: it departed there and arrived here;
 *   - it stops channelling where it stood, or dies: the channel broke;
 *   - it leaves the view while channelling: a departure when at most 0.35 s were left or 88 % were done, a break
 *     when it died, otherwise nothing is said.
 * The anticipation runs over the last min(0.45 s, 22 % of the channel) before the departure.
 */
class FCyberlaneStreamUplinks {
public:
  /** Forgets every channel (a seek). */
  void Reset() { Tracked.Reset(); }
  /**
   * Once per frame for every Operative listed, in any order. `bChannels`: it channels the Uplink and lives.
   * `Remaining` and `Total` in seconds. Fills `Body.action` while it channels and returns true when the channel
   * started this frame (the caller gives the action a new serial then); appends the beats to `Events`.
   */
  bool Sample(double Now, cl::view::Entity& Body, bool bChannels, double Remaining, double Total, std::vector<cl::view::Event>& Events);
  /** After the frame's samples: the channels whose body was not listed. `Died` says whether a body is dead. */
  void Finish(double Now, TFunctionRef<bool(cl::view::EntityId)> Died, std::vector<cl::view::Event>& Events);

  static double AnticipationWindow(double Total) { return Total <= 0.0 ? 0.0 : FMath::Min(0.45, Total * 0.22); }

private:
  struct FChannel {
    cl::view::Vec2 At;
    double StartedAt = 0.0, Remaining = 0.0;
    float Progress = 0.f;
    bool bSeen = false;
  };
  TMap<cl::view::EntityId, FChannel> Tracked;
};
