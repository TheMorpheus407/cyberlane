import type { EffectView, ProgramStateView } from "@cyberlane/protocol";
import type { ProgramInfo } from "../../programs/model.ts";

export function chargeWaitModel(
  info: ProgramInfo,
  state: ProgramStateView | undefined,
  effects: readonly EffectView[],
  tickRate: number,
) {
  if (!state || state.maxCharges === 0 || state.charges > 0) return null;

  let rate = 0;
  for (const source of info.prog.sources) {
    if (source.block !== "rch.time") return null;
    rate += 1 / (source.p.seconds as number);
  }
  if (rate === 0) return null;

  // A boost contributes only until its expiry, including when the charge would take longer.
  let baseSecondsLeft = (1 - state.fill) / rate;
  let elapsed = 0;
  const boosts = effects.filter((effect) => effect.kind === "buff" && effect.name === "recharge")
    .map((effect) => ({ share: effect.value, until: effect.ticksLeft === null ? Infinity : effect.ticksLeft / tickRate }))
    .sort((a, b) => a.until - b.until);
  let speed = 1 + boosts.reduce((sum, boost) => sum + boost.share, 0);
  for (const boost of boosts) {
    const duration = Math.min(baseSecondsLeft / speed, boost.until - elapsed);
    baseSecondsLeft -= duration * speed;
    elapsed += duration;
    if (baseSecondsLeft <= 0) break;
    speed -= boost.share;
  }

  // The next view that grants the charge owns the transition to ready.
  const label = `${Math.max(1, Math.round(elapsed + baseSecondsLeft / speed))}s`;
  return { label, message: `${info.name} ready in ${label}` };
}

export type ChargeWait = NonNullable<ReturnType<typeof chargeWaitModel>>;
