// The buttons inside the shop's rows, pressed one after another as a player clicks them, with a still and the match
// server's state (the seat's Credits and build) after each: the browser's half of a comparison with the
// Unreal game. The steps and their names are those of the game's input script for the same
// buttons, so that the stills can be laid side by side.
//
//   LOOK_UI=1 LOOK_SHOP_BUTTONS=1 LOOK_FIGURE=lux LOOK_WIDTH=1920 LOOK_HEIGHT=1280 node packages/client/scripts/look.ts
import type { SweepPage } from "./lookShopSweep.ts";

interface ServerState {
  credits: number;
  programs: string[];
  augments: Record<string, number>;
}

const sleep = (ms: number): Promise<void> => new Promise((r) => setTimeout(r, ms));

export async function lookShopButtons(
  page: SweepPage,
  shot: (name: string) => Promise<void>,
  server: () => Promise<ServerState>,
  g: string,
): Promise<{ step: string; ok: boolean; server: ServerState }[]> {
  const steps: { step: string; ok: boolean; server: ServerState }[] = [];
  const settled = `!${g}.shop.checkout.pending && !${g}.shop.checkout.installed`;
  const q = (selector: string) => `document.querySelector(${JSON.stringify(selector)})`;
  const after = async (step: string, ok: boolean): Promise<void> => {
    await page.waitFor(settled, 6000, "the checkout");
    await page.mouse("mouseMoved", 4, 400);
    await sleep(500);
    await shot(`08-${step}`);
    steps.push({ step, ok, server: await server() });
    console.log(`  ${step}: ${ok ? "ok" : "NOT REACHED"} ${JSON.stringify(steps.at(-1)?.server)}`);
  };
  /** A press with the pointer at the middle of the element (the first that matches), as the game's script presses. */
  const press = async (selector: string): Promise<boolean> => page.clickEl(selector);
  /** The first buyable row (in the list's order) whose key starts so: its +. */
  const buyFirst = async (prefix: string): Promise<boolean> => {
    const key = await page.eval<string | null>(`(() => {
      const row = [...document.querySelectorAll('[data-row-key^=${JSON.stringify(prefix)}]')].find(r => r.querySelector('[data-offer]:not(:disabled)'));
      return row ? row.dataset.rowKey : null;
    })()`);
    return key !== null && (await press(`[data-row-key=${JSON.stringify(key)}] [data-offer]:not(:disabled)`));
  };
  /** A button by its text (the editor's link and the action line's `Editor ›` carry no other mark). */
  const pressText = async (selector: string, text: string): Promise<boolean> => {
    const at = await page.eval<{ x: number; y: number } | null>(`(() => {
      const b = [...document.querySelectorAll(${JSON.stringify(selector)})].find(e => e.textContent.trim() === ${JSON.stringify(text)});
      if (!b) return null;
      b.scrollIntoView({ block: "center" });
      const r = b.getBoundingClientRect();
      return { x: r.left + r.width / 2, y: r.top + r.height / 2 };
    })()`);
    if (!at) return false;
    await page.mouse("mouseMoved", at.x, at.y);
    await page.mouse("mousePressed", at.x, at.y, "left");
    await page.mouse("mouseReleased", at.x, at.y, "left");
    await sleep(120);
    return true;
  };
  const builds = (id: string) => `${g}.programDebug().build.includes(${JSON.stringify(id)})`;
  const count = (selector: string) => page.eval<number>(`document.querySelectorAll(${JSON.stringify(selector)}).length`);

  await after("b01-open", true);
  // `+ add passive`, the Protect chip, the first passive of it: the drawer closes after the purchase.
  let ok = await press(".passive-add-btn");
  await after("b02-add-passive", ok && (await page.waitFor(q(".passive-add-btn[aria-expanded=true]"), 3000, "passive drawer")));
  ok = await press('.passives-list .family-chip[data-family="protection"]');
  await after("b03-passive-family", ok && (await page.waitFor(q('.passives-list .family-chip.active[data-family="protection"]'), 3000, "Protect chip")));
  ok = await buyFirst("padd:");
  await after("b04-passive-bought", ok && (await page.waitFor(`${builds("overclock")} && !${q(".passive-add-btn[aria-expanded=true]")}`, 8000, "passive purchase")));
  // Contact on Q, opened.
  await press('[data-focus="empty-0-up"]');
  await page.waitFor(q("[data-offer=contact]:not(:disabled)"), 4000, "contact starter");
  ok = await press('[data-offer="contact"]');
  ok = ok && (await page.waitFor(builds("contact"), 8000, "contact purchase"));
  await page.waitFor(settled, 6000, "the checkout");
  ok = ok && (await press('[data-focus="slot-0"]'));
  await after("b05-contact-open", ok && (await page.waitFor(q('[data-row-key="add-toggle:contact"]'), 4000, "contact open")));
  // Range's `+ scaling`: its list with the search box; closed again.
  const scaling = '.param-scaling-link[data-row-key="pscale:step:contact:root.do[0]|range"]';
  ok = await press(scaling);
  await after("b06-scaling", ok && (await page.waitFor(q(`${scaling}[aria-expanded="true"]`), 3000, "scaling list")));
  await press(scaling);
  // `+ tuning`; closed again.
  ok = await press('[data-row-key="scale-toggle:contact"]');
  await after("b07-tuning", ok && (await page.waitFor(q('[data-row-key="scale-toggle:contact"][aria-expanded="true"]'), 3000, "tuning")));
  await press('[data-row-key="scale-toggle:contact"]');
  // `+ add effect`, the Protect chip, the first effect of it: the list closes, the new effects open.
  ok = await press('[data-row-key="add-toggle:contact"]');
  await after("b08-add-effect", ok && (await page.waitFor(q('[data-row-key="add-toggle:contact"][aria-expanded="true"]'), 3000, "add list")));
  ok = await press('.drawer-sub .family-chip[data-family="protection"]');
  await after("b09-effect-family", ok && (await page.waitFor(q('.drawer-sub .family-chip.active[data-family="protection"]'), 3000, "Protect chip")));
  const effects = await count(".effect-block");
  ok = await buyFirst("badd:contact:");
  await after("b10-effect-added", ok && (await page.waitFor(`document.querySelectorAll('.effect-block').length > ${effects} && !${q('[data-row-key="add-toggle:contact"][aria-expanded="true"]')}`, 8000, "effect purchase")));
  // The new effect's Remove.
  ok = await press('[data-offer="prog:contact:root.do[1]:remove"]');
  await after("b11-effect-removed", ok && (await page.waitFor(`document.querySelectorAll('.effect-block').length === ${effects}`, 8000, "effect removal")));
  // `+ add source`, the first source: the list closes; then that source's ×.
  ok = await press('[data-row-key="rch-toggle:contact"]');
  await after("b12-add-source", ok && (await page.waitFor(q('[data-row-key^="radd:contact:"]'), 3000, "recharge choices")));
  const sources = await count(".recharge-row");
  ok = await buyFirst("radd:contact:");
  await after("b13-source-added", ok && (await page.waitFor(`document.querySelectorAll('.recharge-row').length > ${sources} && !${q('[data-row-key^="radd:contact:"]')}`, 8000, "source purchase")));
  ok = await press('.recharge-rm[data-offer="prog:contact:root.charges.sources[1]:remove"]');
  await after("b14-source-removed", ok && (await page.waitFor(`document.querySelectorAll('.recharge-row').length === ${sources}`, 8000, "source removal")));
  // `Editor ›`: the advanced editor on Contact; back to the sheet by the top bar's link.
  ok = await pressText(".drawer-action", "Editor ›");
  await after("b15-editor", ok && (await page.waitFor(q(".advanced-editor:not([hidden]) .ed-card"), 4000, "editor")));
  ok = await pressText(".editor-link", "‹ Back to sheet");
  await after("b16-back", ok && (await page.waitFor(q('[data-row-key="add-toggle:contact"]'), 4000, "the sheet")));
  // Contact one step up (its minus lowers that step now), so the action line has `Sell +N`; then the sale.
  ok = await press('[data-focus="prog-contact-up"]');
  await after("b17-upgraded", ok && (await page.waitFor(q(".drawer-action.sell-all:not(:disabled)"), 8000, "the sale button")));
  ok = await press(".drawer-action.sell-all:not(:disabled)");
  await after("b18-sold", ok && (await page.waitFor(`!${builds("contact")}`, 8000, "sale")));
  return steps;
}
