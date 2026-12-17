import { el } from "../game/hud/dom.ts";
import type { TransientLayoutView } from "../game/hud/transientLayoutView.ts";
import { edgeCueSlots, type AudioCuePresentation, type EdgeSlot, type SubtitleEntry, type ThreatBadge } from "./cuesModel.ts";

export class AudioCuesView {
  private readonly subBox: HTMLDivElement;
  private readonly threatBox: HTMLDivElement;
  private readonly edgeBoxes = new Map<EdgeSlot, HTMLDivElement>();
  private readonly signatures = new WeakMap<HTMLElement, string>();

  constructor(layout: TransientLayoutView) {
    this.threatBox = el("div", "audio-threats");
    this.subBox = el("div", "audio-subtitles");
    this.threatBox.setAttribute("aria-live", "polite");
    this.subBox.setAttribute("aria-live", "polite");
    layout.mount("threats", this.threatBox, () => this.threatBox.childElementCount > 0);
    layout.mount("captions", this.subBox, () => this.subBox.childElementCount > 0);

    for (const item of edgeCueSlots) {
      const box = el("div", "audio-edges");
      box.setAttribute("aria-live", "polite");
      this.edgeBoxes.set(item, box);
      layout.mount(item, box, () => box.childElementCount > 0);
    }
  }

  sync({ subtitles, badges, edges, scale }: AudioCuePresentation): void {
    const scaleValue = String(scale);
    if (this.subBox.dataset.scale !== scaleValue) this.subBox.dataset.scale = scaleValue;
    if (this.changed(this.subBox, subtitles.map((x) => x.id).join())) this.renderSubtitles(subtitles);
    if (this.changed(this.threatBox, badges.map((x) => `${x.id}:${x.label}`).join())) this.renderThreats(badges);

    for (const [slot, box] of this.edgeBoxes) {
      const group = edges.get(slot) ?? [];
      if (!this.changed(box, group.map((x) => x.id).join())) continue;
      box.replaceChildren();
      for (const e of group) el("div", `audio-edge audio-edge-${e.direction} audio-edge-${e.severity}`, box, e.label);
    }
  }

  private changed(box: HTMLElement, signature: string): boolean {
    if (this.signatures.get(box) === signature) return false;
    this.signatures.set(box, signature);
    return true;
  }

  private renderSubtitles(items: readonly SubtitleEntry[]): void {
    this.subBox.replaceChildren();
    for (const item of items) {
      const row = el("div", `audio-sub audio-sub-${item.kind}`, this.subBox);
      el("span", "audio-sub-speaker", row, item.speaker);
      el("span", "audio-sub-text", row, item.lines.join(" "));
    }
  }

  private renderThreats(badges: readonly ThreatBadge[]): void {
    this.threatBox.replaceChildren();
    for (const b of badges) {
      const pill = el("span", `audio-threat audio-threat-${b.severity}`, this.threatBox, b.label);
      pill.dataset.threat = b.id;
    }
  }

  dispose(): void {
    this.subBox.remove();
    this.threatBox.remove();
    for (const box of this.edgeBoxes.values()) box.remove();
  }
}
