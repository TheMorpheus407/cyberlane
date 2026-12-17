// When MERIDIAN says "Your Relay is contested" (pure). The view names a capturing team both while its progress
// rises and while it runs back to zero with nobody at the mast, and the call came on that, too: "Your Relay
// is contested" was heard while the progress bar sank back to 0 without a capture.
// So the call belongs to the moment an enemy's progress on the own Relay starts to rise, once per attempt; an
// attempt ends when the progress is gone, the Relay changes hands or the team loses sight of the mast.
import type { TeamName } from "@cyberlane/protocol";
import type { RelayState } from "../game/objectives.ts";

export class RelayContest {
  private last: number | null = null;
  private called = false;

  /** True in the update in which the call is due. */
  update(relay: Pick<RelayState, "owner" | "capturing" | "progress"> | null, team: TeamName): boolean {
    const enemy = relay !== null && relay.owner === team && relay.capturing !== null && relay.capturing !== team ? relay.progress : null;
    if (enemy === null || enemy <= 0) {
      this.last = null;
      this.called = false;
      return false;
    }
    const rising = this.last !== null && enemy > this.last;
    this.last = enemy;
    if (!rising || this.called) return false;
    this.called = true;
    return true;
  }
}
