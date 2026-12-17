import type { PlayerView } from "@cyberlane/protocol";
import type { ObjectiveRules } from "../objectives.ts";
import { concealStatus } from "../concealModel.ts";
import { formatClock, fraction, numberFormat } from "./formatModel.ts";

export const STATS = [
  ["damage", "Basic attack damage"],
  ["speed", "Basic attacks per second"],
  ["range", "Attack range in metres"],
  ["move", "Move speed in metres per second"],
  ["plating", "Plating"],
  ["firewall", "Firewall"],
] as const;

export function operativeModel(self: PlayerView["self"], credits: number, tickRate: number) {
  const meter = (label: string, current: number, maximum: number) => ({
    label, value: `${current} / ${Math.round(maximum)}`, fill: fraction(current, maximum),
  });
  return {
    meters: [
      { ...meter("Integrity", Math.ceil(self.integrity), self.maxIntegrity), fill: fraction(self.integrity, self.maxIntegrity) },
      { ...meter("Bandwidth", Math.floor(self.bandwidth), self.maxBandwidth), fill: fraction(self.bandwidth, self.maxBandwidth) },
      { ...meter("Energy", Math.floor(self.energy), self.maxEnergy), fill: fraction(self.energy, self.maxEnergy) },
    ],
    credits: numberFormat.format(credits),
    stats: [
      String(Math.round(self.attackDamage)), (tickRate / Math.max(1, self.attackCooldown)).toFixed(2),
      String(self.attackRange), self.moveSpeed.toFixed(2), String(Math.round(self.plating)), String(Math.round(self.firewall)),
    ],
    hidden: self.alive && self.hidden,
    status: concealStatus(self.alive, self.hidden, self.inCover),
    respawn: self.alive ? null : `Back online in ${Math.ceil(self.respawnIn / tickRate)}s`,
  };
}

export function buffModels(self: PlayerView["self"], rules: ObjectiveRules) {
  return (self.alive ? self.buffs : []).map((buff) => {
    const seconds = Math.ceil(buff.ticksLeft / rules.tickRate);
    return {
      name: buff.name, time: formatClock(seconds), low: seconds <= 10,
      fill: fraction(buff.ticksLeft, rules.buffTicks?.[buff.name] ?? buff.ticksLeft),
    };
  });
}

export function relayModel(view: PlayerView, rules: ObjectiveRules) {
  const owner = view.objectives?.find((objective) => objective.type === "relay")?.owner;
  return owner ? { team: owner, text: `${owner === view.team ? "Your" : "Enemy"} Relay · +${rules.relayIncomePerSecond ?? 0} CR/s` } : null;
}

export type OperativeModel = ReturnType<typeof operativeModel>;
export type BuffModel = ReturnType<typeof buffModels>[number];
