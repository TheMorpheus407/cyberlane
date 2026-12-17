export interface HudMessage {
  text: string | (() => string);
  until: number;
  priority: number;
}

export function showMessage(current: HudMessage | null, text: HudMessage["text"], now: number, duration = 1500, priority = 0): HudMessage {
  if (current && now < current.until && current.priority > priority) return current;
  return { text, until: now + duration, priority };
}

export function visibleMessage(message: HudMessage | null, now: number): string {
  if (!message || now >= message.until) return "";
  return typeof message.text === "function" ? message.text() : message.text;
}
