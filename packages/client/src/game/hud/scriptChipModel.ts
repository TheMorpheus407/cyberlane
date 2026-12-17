import type { SwitchDomain } from "@cyberlane/script-host";
import { LEVEL_LABEL } from "../../scripts/levels.ts";
import { INSTRUCTION_LIMIT, median, SWITCHES, type RuntimeView } from "../../scripts/runtime.ts";
import { fraction, numberFormat } from "./formatModel.ts";

const domainLabels: Record<SwitchDomain, string> = { movement: "Movement", attack: "Attack", programs: "Programs", shop: "Shop" };

export function scriptChipModel(view: RuntimeView | null, over: boolean, haltReported: boolean, pauseKey: string) {
  if (!view || over || view.state === "starting" || view.state === "refused") return { panel: null, message: null };
  const state = view.state;
  const live = state !== "halted";
  const place = view.place;
  const location = place?.line == null ? place?.text ?? "" : `${place.file ?? "script"}, line ${place.line}: ${place.text}`;
  const error = live ? "" : [view.reason ?? "Unknown error", location].filter(Boolean).join(" · ");
  const message = !haltReported && error ? `Script halted: ${error.split("\n", 1)[0]}` : null;
  const { stats } = view;
  const used = stats.instructionsLast;
  const acknowledged = stats.onTime + stats.missed;
  return {
    message,
    panel: {
      state, name: view.name, access: LEVEL_LABEL[view.level], hash: view.hash, error,
      pause: live ? `${view.paused ? "Resume" : "Pause"} (${pauseKey})` : null,
      load: fraction(used, INSTRUCTION_LIMIT),
      budget: `${numberFormat.format(used)} / ${numberFormat.format(INSTRUCTION_LIMIT)} instructions`,
      timing: stats.commands ? `${stats.commands} sent · ${stats.onTime}/${acknowledged || "—"} in window · ${median(stats.answerMs).toFixed(1)} ms` : "",
      hand: live && state === "running" && view.hand.length
        ? `Your input has priority · ${view.hand.map((domain) => domainLabels[domain]).join(", ")} · ${view.handSeconds.toFixed(1)}s` : "",
      switches: SWITCHES.map((domain) => ({
        domain, label: domainLabels[domain], disabled: !live || !view.domains[domain],
        checked: view.domains[domain] && view.switches[domain],
      })),
      log: view.log.slice(-5),
    },
  };
}

export type ScriptChipModel = NonNullable<ReturnType<typeof scriptChipModel>["panel"]>;
