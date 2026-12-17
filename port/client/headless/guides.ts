// The first-match guides, without a page: the reference of native/client/match/guides. What game.ts does with
// game/guide/*Model.ts between the match and the screen, with the drawing taken out: which model hears of which
// order, acknowledgement and view, and which guides a frame shows (view/hud.h GuideMark).
//
// Left to the engine, which has the camera: whether the move guide's ground anchor is on the screen (moveGuide.ts),
// and which of the lane's marks is the place of its marker (laneGuidePlacement.ts). The frame lists every mark of
// the route in order, the nearest first, and after them the line that stands in when no mark can be placed.
import type { MapData, PlayerView, TeamName } from "@cyberlane/protocol";
import { firstCastGuideModel } from "../../../packages/client/src/game/guide/firstCastGuideModel.ts";
import { firstProgramGuideState, type FirstProgramGuideState } from "../../../packages/client/src/game/guide/firstProgramGuideModel.ts";
import { LaneGuideModel } from "../../../packages/client/src/game/guide/laneGuideModel.ts";
import { MoveGuideModel, moveGuideAnchor } from "../../../packages/client/src/game/guide/moveGuideModel.ts";
import type { Nav } from "../../../packages/client/src/game/nav.ts";

type Json = Record<string, unknown>;

/** The browser's storage keys of what a guide has shown before (guide/guideProgress.ts). */
export const MOVE_GUIDE_KEY = "cyberlane.guide.move.v1";
export const FIRST_CAST_GUIDE_KEY = "cyberlane.guide.firstCast.v1";

/** A step of the guides that is remembered across matches (guide/guideProgress.ts). */
export interface GuideProgress {
  completed(): boolean;
  complete(): void;
}

function mark(id: string, text: string, slot: number, key: string, ground: { x: number; y: number } | null, dir: { x: number; y: number } | null): Json {
  return {
    id,
    text,
    slot,
    key,
    onGround: ground !== null,
    pos: { x: Math.fround(ground ? ground.x : 0), y: Math.fround(ground ? ground.y : 0) },
    dir: { x: Math.fround(dir ? dir.x : 0), y: Math.fround(dir ? dir.y : 0) },
  };
}

export class Guides {
  private laneGuide: LaneGuideModel | null;
  private firstProgram: FirstProgramGuideState | null;
  private readonly firstCastGuide: boolean;
  private firstCastDone: boolean;
  private moveGuide: MoveGuideModel | null;
  private readonly moveProgress: GuideProgress;
  private readonly firstCastProgress: GuideProgress;
  private readonly shopKey: string;

  /** game.ts constructor: which guides this match has. `shopKey` is the label of the shop's key at this moment. */
  constructor(map: MapData, team: TeamName, nav: Nav, moveProgress: GuideProgress, firstCastProgress: GuideProgress, shopKey: string) {
    this.moveProgress = moveProgress;
    this.firstCastProgress = firstCastProgress;
    this.shopKey = shopKey;
    this.firstCastDone = firstCastProgress.completed();
    this.laneGuide = map.id === "backstreet" ? new LaneGuideModel(map, team, nav) : null;
    this.moveGuide = moveProgress.completed() ? null : new MoveGuideModel();
    this.firstProgram = this.laneGuide ? "waiting" : null;
    this.firstCastGuide = this.laneGuide !== null && !this.firstCastDone;
  }

  /** game.ts onMessage, an acknowledgement. */
  ack(n: number, applies: number, seq: number): void {
    this.moveGuide?.ack(n, applies, seq);
  }

  /** game.ts orderMove: a move of the player's own was given. */
  laneOrdered(self: PlayerView["self"]): void {
    this.laneGuide?.ordered(self);
  }

  /** game.ts orderMove: the move was sent as command `n` and has a route. */
  moveOrdered(n: number, route: readonly number[]): void {
    this.moveGuide?.ordered(n, route);
  }

  /** game.ts onView. `previous` is the view before this one. */
  onView(previous: PlayerView | null, view: PlayerView): void {
    if (this.moveGuide && (this.moveGuide.observe(previous?.self, view) || this.moveGuide.walked(previous?.self, view.self))) {
      this.moveProgress.complete();
      this.moveGuide = null;
    }
    if (this.firstProgram !== null) this.firstProgram = firstProgramGuideState(this.firstProgram, view.self);
    this.laneGuide?.observe(view.self);
    if (this.laneGuide?.finished) this.laneGuide = null;
  }

  /** game.ts onView: the server shows a cast of the own Operative that is not the Uplink. */
  ownCast(): void {
    if (this.firstCastDone) return;
    this.firstCastDone = true;
    this.firstCastProgress.complete();
  }

  /**
   * game.ts frame: the guides this frame shows. `position` is the own Operative as drawn, `fieldOpen` whether the
   * field is the surface (no shop, scoreboard or result), `previewSlot` the slot whose aim is drawn, or null.
   */
  frame(self: PlayerView["self"], position: { x: number; y: number }, fieldOpen: boolean, previewSlot: number | null, label: (action: string) => string): Json[] {
    const out: Json[] = [];
    if (this.firstProgram !== null && fieldOpen && this.firstProgram === "available") out.push(mark("firstProgram", "Buy your first Program in base", -1, this.shopKey, null, null));
    if (this.moveGuide) {
      const anchor = moveGuideAnchor(self, position, fieldOpen);
      if (anchor) out.push(mark("move", "Right-click the ground to move", -1, "", anchor, null));
    }
    if (this.firstCastGuide) {
      const model = firstCastGuideModel(this.firstCastDone, previewSlot, (action) => label(action));
      if (model && previewSlot !== null) out.push(mark("firstCast", `Release ${model.key} to cast`, previewSlot, model.key, null, null));
    }
    if (this.laneGuide && fieldOpen && self.alive && this.laneGuide.marks.length > 0) {
      for (const m of this.laneGuide.marks) out.push(mark("lane", "To lane", -1, "", m, m.direction));
      const centerKey = label("cameraCenter");
      out.push(mark("lane", `Hold ${centerKey} to follow the lane`, -1, centerKey, null, null));
    }
    return out;
  }
}
