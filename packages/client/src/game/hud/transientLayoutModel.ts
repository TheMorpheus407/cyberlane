export const transientSlots = {
  upper: {
    safety: ["threats"],
    objective: ["banner", "relay"],
    warning: ["upperCues"],
  },
  lower: {
    instruction: ["firstCast", "move", "firstProgram", "followLane"],
    feedback: ["toast", "lowerCues"],
    speech: ["captions"],
    details: ["programTip"],
  },
  feed: { takedowns: ["killFeed"] },
  left: { warning: ["leftCues"] },
  right: { warning: ["rightCues"] },
} as const;

export type TransientStack = keyof typeof transientSlots;
type SlotGroup = (typeof transientSlots)[TransientStack];
type Values<T> = T extends unknown ? T[keyof T] : never;
export type TransientItem = Values<SlotGroup>[number];
export type TransientSurface = "match" | "modal" | "result";

export const transientStacks = Object.keys(transientSlots) as TransientStack[];

export function layoutTransients(
  available: ReadonlySet<TransientItem>,
  surface: TransientSurface,
): ReadonlySet<TransientItem> {
  if (surface === "modal") return new Set();
  if (surface === "result") return new Set(available.has("captions") ? ["captions"] : []);

  const visible = new Set<TransientItem>();
  for (const stack of transientStacks) {
    for (const [name, slot] of Object.entries<readonly TransientItem[]>(transientSlots[stack])) {
      if (name === "feedback") {
        // Side by side leaves the playing field clear even at larger caption scales.
        for (const item of slot) if (available.has(item)) visible.add(item);
        continue;
      }
      // Each slot yields to its first available item. The other sources retain their own lifetimes.
      const item = slot.find((candidate) => available.has(candidate));
      if (item === "programTip" && (visible.has("captions") || visible.has("firstCast"))) continue;
      if (item) visible.add(item);
    }
  }
  return visible;
}

export interface ScreenBounds {
  left: number;
  top: number;
  right: number;
  bottom: number;
}

export function clearOfTransients(label: ScreenBounds, stacks: readonly ScreenBounds[]): boolean {
  return stacks.every((stack) => stack.right <= label.left || stack.left >= label.right
    || stack.bottom <= label.top || stack.top >= label.bottom);
}
