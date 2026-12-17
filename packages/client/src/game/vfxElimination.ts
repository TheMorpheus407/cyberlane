// The contact and landing get separate exposures so the weight shift reads at lane zoom.
export const POWER_DOWN = 0.32;

function progress(age: number, start: number, end: number): number {
  return Math.max(0, Math.min(1, (age - start) / (end - start)));
}

export function gearPower(age: number): number {
  return (1 - progress(age, 0.045, 0.125) * 0.62) * (1 - progress(age, 0.19, POWER_DOWN));
}

export function fallFrame(age: number) {
  const swing = progress(age, 0.070, 0.165);
  const landing = progress(age, 0.19, 0.28);
  return {
    contact: 1 - progress(age, 0.070, 0.15),
    sweep: swing * (1 - progress(age, 0.22, 0.36)),
    fall: 0.27 + 0.43 * swing + 0.30 * landing * landing,
    settle: progress(age, 0.28, 0.46),
  };
}
