// The minimap with the mouse captured (Pointer Lock and the drawn cursor), the default. While the pointer is
// locked, Firefox gives every mouse event, also one constructed by the page, the point where the lock began as
// clientX/clientY (dom/events/Event.cpp, GetClientCoords); Chromium does not. So for this check the page reports
// them as Firefox does, and the clicks stay real input: a right click must order the walk to the point under the
// drawn cursor, a left click must take the camera there (2026-11-23: every minimap click went to the far top left).

interface LockPage {
  eval<T>(expression: string): Promise<T>;
  waitFor(expression: string, ms: number, what: string): Promise<void>;
  mouse(type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button?: "left" | "right" | "none"): Promise<void>;
  key(code: string, key: string, keyCode: number): Promise<void>;
}

const sleep = (ms: number): Promise<void> => new Promise((r) => setTimeout(r, ms));
const g = "window.__cyber.game()";

/** Clicks the minimap at `goal` (map metres) under Pointer Lock; returns what went wrong, empty when nothing did. */
export async function minimapUnderLock(page: LockPage, goal: { x: number; y: number }, start: { x: number; y: number }): Promise<string[]> {
  const failures: string[] = [];
  await page.eval(`(() => {
    const game = ${g};
    const lockedAt = { x: 0, y: 0 };
    window.addEventListener('pointermove', (e) => { if (e.isTrusted && !document.pointerLockElement) { lockedAt.x = e.clientX; lockedAt.y = e.clientY; } }, true);
    const undo = [];
    for (const proto of [MouseEvent.prototype, PointerEvent.prototype]) for (const key of ['clientX', 'clientY']) {
      const own = Object.getOwnPropertyDescriptor(proto, key);
      if (!own || !own.get) continue;
      const get = own.get;
      Object.defineProperty(proto, key, { ...own, get() { return document.pointerLockElement ? lockedAt[key === 'clientX' ? 'x' : 'y'] : get.call(this); } });
      undo.push(() => Object.defineProperty(proto, key, own));
    }
    const net = game.net;
    const command = net.command;
    const sent = [];
    net.command = (cmd) => { sent.push(cmd); return command.call(net, cmd); };
    undo.push(() => { net.command = command; });
    window.__minimapLock = { sent, undo: () => undo.forEach((u) => u()) };
    game.settings.mouseCapture = true;
    game.input.sync();
  })()`);
  let x = start.x;
  let y = start.y;
  try {
    await page.mouse("mouseMoved", x, y);
    await page.mouse("mousePressed", x, y, "left");
    await page.mouse("mouseReleased", x, y, "left");
    await page.waitFor("document.pointerLockElement && !document.querySelector('.match-cursor').hidden", 6000, "the field to capture the mouse");
    const aim = await page.eval<{ x: number; y: number }>(`(() => { const r = document.querySelector('.minimap').getBoundingClientRect(); const m = ${g}.match.map; return { x: r.left + ${goal.x} / m.width * r.width, y: r.top + ${goal.y} / m.height * r.height }; })()`);
    for (let i = 0; i < 6; i++) {
      const c = await page.eval<{ x: number; y: number }>("(() => { const r = document.querySelector('.match-cursor').getBoundingClientRect(); return { x: r.x, y: r.y }; })()");
      if (Math.abs(c.x - aim.x) < 1 && Math.abs(c.y - aim.y) < 1) break;
      x += aim.x - c.x;
      y += aim.y - c.y;
      await page.mouse("mouseMoved", x, y);
    }
    const click = async (button: "left" | "right"): Promise<void> => {
      await page.mouse("mousePressed", x, y, button);
      await page.mouse("mouseReleased", x, y, button);
      await sleep(300);
    };
    await click("right");
    const sent = await page.eval<{ type: string; x?: number; y?: number }[]>("JSON.parse(JSON.stringify(window.__minimapLock.sent))");
    const move = sent.find((c) => c.type === "move");
    if (!move || Math.hypot((move.x ?? 0) - goal.x, (move.y ?? 0) - goal.y) > 3) {
      failures.push(`a right click on the minimap under Pointer Lock ordered ${move ? `a walk to ${move.x?.toFixed(1)}, ${move.y?.toFixed(1)}` : "nothing"}, not to ${goal.x}, ${goal.y}`);
    }
    await click("left");
    const focus = await page.eval<{ x: number; y: number }>(`({ x: ${g}.rig.focusX, y: ${g}.rig.focusY })`);
    if (Math.hypot(focus.x - goal.x, focus.y - goal.y) > 3) {
      failures.push(`a left click on the minimap under Pointer Lock took the camera to ${focus.x.toFixed(1)}, ${focus.y.toFixed(1)}, not to ${goal.x}, ${goal.y}`);
    }
  } finally {
    await page.eval(`(() => { window.__minimapLock.undo(); document.exitPointerLock(); const game = ${g}; game.settings.mouseCapture = false; game.input.sync(); })()`);
    await page.waitFor("!document.pointerLockElement", 4000, "the mouse to be released");
    // The run goes on with the camera locked on the Operative, which the look click ended.
    if (!await page.eval<boolean>(`${g}.locked`)) await page.key("KeyY", "y", 89);
  }
  return failures;
}
