import { expectShop, verifyShopClick } from "./shopSweepChecks.ts";
// Automated live CDP sweep for the character-sheet shop (called from look.ts):
// verifies stage image mode (no 3D load while stage3d is off), wheel/key scrolling across every shop list
// under live passive income, buying through every filter chip and search field, expandable added effects
// with per-value scaling, +/- Credit/level accounting, and zero clipping at 1280x720.

export interface SweepPage {
  send<T = Record<string, unknown>>(method: string, params?: Record<string, unknown>): Promise<T>;
  eval<T = unknown>(expression: string): Promise<T>;
  waitFor(expression: string, ms: number, what: string): Promise<boolean>;
  mouse(type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button?: "left" | "right" | "none"): Promise<void>;
  clickEl(selector: string): Promise<boolean>;
  key(code: string, key: string, keyCode: number, type?: "keyDown" | "keyUp" | "press"): Promise<void>;
}

export interface ShopSweepResult {
  stageMode: string | null;
  stageHas3dCanvas: boolean;
  scrolled: Record<string, { immediate: number; afterIncome: number }>;
  filteredBuys: string[];
  stepChecks: { label: string; revDelta: number; creditsDelta: number }[];
  bounds720: { ok: boolean; left: number; top: number; right: number; bottom: number; width: number; height: number } | null;
  failures: string[];
}

const sleep = (ms: number) => new Promise(r => setTimeout(r, ms));

async function holdClick(page: SweepPage, sel: string, holdMs = 180): Promise<boolean> {
  const pt = await page.eval<{ x: number; y: number } | null>(
    `(() => { const e = document.querySelector(${JSON.stringify(sel)}); if (!e) return null; e.scrollIntoView({ block: 'center' }); const r = e.getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2 }; })()`,
  );
  if (!pt) return false;
  await page.mouse("mouseMoved", pt.x, pt.y);
  await page.mouse("mousePressed", pt.x, pt.y, "left");
  await sleep(holdMs);
  await page.mouse("mouseReleased", pt.x, pt.y, "left");
  return true;
}

export async function wheelCheck(page: SweepPage, sel: string, label: string, failures: string[]): Promise<{ immediate: number; afterIncome: number }> {
  const info = await page.eval<{ x: number; y: number; maxScroll: number } | null>(
    `(() => { const e = document.querySelector(${JSON.stringify(sel)}); if (!e) return null; e.scrollIntoView({ block: 'center' }); e.scrollTop = 0; const r = e.getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2, maxScroll: e.scrollHeight - e.clientHeight }; })()`,
  );
  if (!info || info.maxScroll <= 4) {
    failures.push(`scroll ${label}: container missing or not overflowing (${sel})`);
    return { immediate: 0, afterIncome: 0 };
  }
  await page.mouse("mouseMoved", info.x, info.y);
  await page.send("Input.dispatchMouseEvent", { type: "mouseWheel", x: info.x, y: info.y, deltaX: 0, deltaY: 260 });
  await page.waitFor(`(document.querySelector(${JSON.stringify(sel)})?.scrollTop ?? 0) > 0`, 1200, `wheel ${label}`);
  const immediate = await page.eval<number>(`document.querySelector(${JSON.stringify(sel)})?.scrollTop ?? 0`);
  // Wait across live passive income ticks to ensure scroll position is never reset by DOM rebuilds.
  await sleep(850);
  const afterIncome = await page.eval<number>(`document.querySelector(${JSON.stringify(sel)})?.scrollTop ?? 0`);
  if (immediate <= 0 || afterIncome < immediate) {
    failures.push(`scroll ${label}: expected persistent scrollTop > 0, got immediate=${immediate} afterIncome=${afterIncome}`);
  }
  await page.eval(`(() => { const list = document.querySelector(${JSON.stringify(sel)}); list.querySelector('[data-row-key]')?.focus(); })()`);
  await page.key("End", "End", 35);
  const end = await page.eval<number>(`document.querySelector(${JSON.stringify(sel)}).scrollTop`);
  await page.key("Home", "Home", 36);
  const home = await page.eval<number>(`document.querySelector(${JSON.stringify(sel)}).scrollTop`);
  if (end <= home) failures.push(`keyboard ${label}: End ${end}, Home ${home}`);
  return { immediate, afterIncome };
}

async function buyAndCheck(
  page: SweepPage, sel: string, label: string, g: string, failures: string[],
  stepChecks: ShopSweepResult["stepChecks"], holdMs = 180,
): Promise<boolean> {
  if (!await page.waitFor(`document.querySelector(${JSON.stringify(sel)}) && !document.querySelector(${JSON.stringify(sel)}).disabled`, 4000, label)) {
    failures.push(`${label}: control not enabled (${sel})`);
    return false;
  }
  const before = await page.eval<{ rev: number; credits: number; id: string }>(
    `({ rev: ${g}.latest.self.revision, credits: ${g}.latest.self.credits, id: document.querySelector(${JSON.stringify(sel)}).dataset.offer })`,
  );
  const id = before.id.includes(":") ? before.id : `add:${before.id}`;
  await verifyShopClick(page, sel, id, () => holdClick(page, sel, holdMs));
  const after = await page.eval<{ rev: number; credits: number }>(`({ rev: ${g}.latest.self.revision, credits: ${g}.latest.self.credits })`);
  stepChecks.push({ label, revDelta: after.rev - before.rev, creditsDelta: after.credits - before.credits });
  return true;
}

export async function runShopSweep(
  page: SweepPage,
  g: string,
  grantWealth: () => Promise<void>,
): Promise<ShopSweepResult> {
  const failures: string[] = [];
  const scrolled: ShopSweepResult["scrolled"] = {};
  const filteredBuys: string[] = [];
  const stepChecks: ShopSweepResult["stepChecks"] = [];

  // 1. Verify stage painting (splash image) is active and zero 3D stage chunks/close GLBs loaded while stage3d is off.
  const stageCheck = await page.eval<{ mode: string | null; hasCanvas: boolean; imgOk: boolean; leaked3d: string[] }>(`(() => {
    const s = document.querySelector('.character-stage');
    const leaked3d = performance.getEntriesByType('resource')
      .map(e => e.name)
      .filter(n => /stage3d|_close[-.]/i.test(n));
    return { mode: s?.dataset.stageMode ?? null, hasCanvas: !!s?.querySelector('canvas'), imgOk: (s?.querySelector('img')?.naturalWidth ?? 0) > 0, leaked3d };
  })()`);
  if (stageCheck.mode !== "art" || stageCheck.hasCanvas || !stageCheck.imgOk || stageCheck.leaked3d.length > 0) {
    failures.push(`stage image check failed: ${JSON.stringify(stageCheck)}`);
  }

  // 2. Test starter drawer wheel scroll + realistic 180ms clicks under live passive income (normal low credits first).
  await page.clickEl('[data-focus="empty-0-up"]');
  await page.waitFor("document.querySelector('.starter-drawer .drawer-scroll')", 4000, "starter drawer");
  scrolled.starters = await wheelCheck(page, ".starter-drawer .drawer-scroll", "starter drawer", failures);

  // Test keyboard PageDown scrolling inside the open starter drawer.
  await page.eval("document.querySelector('.starter-drawer .picker-row')?.focus({ preventScroll: true })");
  await page.key("PageDown", "PageDown", 34);
  await sleep(100);
  const keyFocus = await page.eval<string | null>("document.activeElement?.dataset?.rowKey ?? null");
  if (!keyFocus || !keyFocus.startsWith("starter:")) failures.push(`keyboard PageDown left starter list (${keyFocus})`);

  // 3. Test Damage filter chip -> buy Needle with 180ms press while passive income is ticking, then sell back.
  await holdClick(page, '.starter-drawer .family-chip[data-family="damage"]', 120);
  await sleep(120);
  if (await buyAndCheck(page, '.starter-drawer [data-offer="needle"]', "Damage filter -> Needle", g, failures, stepChecks, 180)) {
    filteredBuys.push("damage:needle");
    await buyAndCheck(page, '[data-focus="prog-needle-down"]', "Sell Needle back", g, failures, stepChecks, 120);
  }

  // Grant enough Credits for testing EVERY remaining family chip, search buy, added dmg.dot scaling, selectors, and recharge.
  await grantWealth();
  await sleep(120);

  // Cycle through EVERY starter family chip on the drawer, buying the first affordable starter and selling it back.
  await page.clickEl('[data-focus="empty-0-up"]');
  await page.waitFor("document.querySelector('.starter-drawer .family-chip[data-family]')", 4000, "family chips");
  const allFamilies = await page.eval<string[]>("[...document.querySelectorAll('.starter-drawer .family-chip[data-family]')].map(e => e.dataset.family).filter(Boolean)");
  for (const fam of allFamilies) {
    if (fam === "damage") continue; // already tested under normal low-credit passive income above
    if (!await page.eval<boolean>("!!document.querySelector('.starter-drawer')")) {
      await expectShop(page, `document.querySelector('[data-focus="empty-0-up"]')`, "slot after sale");
      await page.clickEl('[data-focus="empty-0-up"]');
      await page.waitFor("document.querySelector('.starter-drawer .family-chip[data-family]')", 4000, `starter drawer for ${fam}`);
    }
    await holdClick(page, `.starter-drawer .family-chip[data-family="${fam}"]`, 100);
    await sleep(90);
    const firstOffer = await page.eval<string | null>("document.querySelector('.starter-drawer .picker-buy:not(:disabled)')?.dataset.offer ?? null");
    if (!firstOffer) { failures.push(`family chip ${fam}: no affordable starter button`); continue; }
    if (await buyAndCheck(page, `.starter-drawer [data-offer="${firstOffer}"]`, `${fam} filter -> ${firstOffer}`, g, failures, stepChecks, 140)) {
      filteredBuys.push(`${fam}:${firstOffer}`);
      await buyAndCheck(page, `[data-focus="prog-${firstOffer}-down"]`, `Sell ${firstOffer} back`, g, failures, stepChecks, 90);
    }
  }

  // Test search field buy ("needle" -> buy Needle onto Q), then clear search.
  await page.clickEl('[data-focus="empty-0-up"]');
  await page.eval(`(() => { const i = document.querySelector('.shop-search'); i.focus(); i.value = 'needle'; i.dispatchEvent(new Event('input', { bubbles: true })); })()`);
  await sleep(150);
  if (await buyAndCheck(page, '.starter-drawer [data-offer="needle"]', "Search 'needle' -> Needle", g, failures, stepChecks, 160)) {
    filteredBuys.push("search:needle");
  }
  await page.clickEl(".shop-search-clear");
  await sleep(120);

  // 4. Test Passives drawer wheel scroll.
  await page.clickEl(".passive-add-btn");
  await page.waitFor("document.querySelector('.passive-drawer .drawer-scroll')", 4000, "passive drawer");
  scrolled.passives = await wheelCheck(page, ".passive-drawer .drawer-scroll", "passive drawer", failures);
  await page.clickEl(".passive-add-btn");

  // 5. Expand Needle -> test Shape selector tray scroll, Recharge add scroll, Add-effect scroll.
  await page.clickEl('[data-focus="slot-0"]');
  await page.waitFor("document.querySelector('[data-selector-kind=\"shape\"]')", 4000, "needle expanded");
  await page.clickEl('[data-selector-kind="shape"]');
  await page.waitFor("document.querySelector('[data-selector-tray=\"shape\"]')", 4000, "shape tray");
  scrolled.shapeTray = await wheelCheck(page, '[data-selector-tray="shape"]', "shape tray", failures);
  await page.clickEl('[data-selector-kind="shape"]');

  await page.clickEl('[data-focus="rch-add-needle"]');
  await page.waitFor("document.querySelector('.recharge-choices')", 4000, "recharge choices");
  scrolled.rechargeChoices = await wheelCheck(page, ".recharge-choices", "recharge choices", failures);
  await page.clickEl('[data-focus="rch-add-needle"]');

  await page.clickEl('[data-row-key="add-toggle:needle"]');
  await page.waitFor("document.querySelector('.programs-list .drawer-scroll')", 4000, "add effect drawer");
  scrolled.addEffects = await wheelCheck(page, ".programs-list .drawer-scroll", "add effect drawer", failures);

  // 6. Add Damage over time (dmg.dot) -> verify auto-expanded Effect row with level rows & per-value + scaling!
  await buyAndCheck(page, '[data-offer$=":add:dmg.dot"]', "Add Damage over time", g, failures, stepChecks, 120);
  const dotOk = await page.waitFor("document.querySelector('.effect-block.expanded[data-effect-block=\"dmg.dot\"] .param-scaling-link')", 4000, "auto-expanded dmg.dot with scaling");
  if (!dotOk) {
    failures.push("added dmg.dot did not auto-expand with per-value + scaling link");
  } else {
    // Open Damage/s + scaling (N), buy Weapon power scaling, then test +/- on Damage/s and Duration!
    await page.clickEl('.effect-block[data-effect-block="dmg.dot"] .param-scaling-link');
    await page.waitFor("document.querySelector('.effect-block[data-effect-block=\"dmg.dot\"] .param-scaling-list .scaling-row')", 3000, "dmg.dot scaling list");
    await buyAndCheck(page, '.effect-block[data-effect-block="dmg.dot"] [data-offer*=":amount.weaponPower:up"]', "dmg.dot Weapon power scaling +", g, failures, stepChecks, 100);
    await buyAndCheck(page, '.effect-block[data-effect-block="dmg.dot"] [data-offer*=":amount.flat:up"]', "dmg.dot Damage/s +", g, failures, stepChecks, 100);
    await buyAndCheck(page, '.effect-block[data-effect-block="dmg.dot"] [data-offer*=":amount.flat:down"]', "dmg.dot Damage/s -", g, failures, stepChecks, 100);
    await buyAndCheck(page, '.effect-block[data-effect-block="dmg.dot"] [data-offer*=":seconds:up"]', "dmg.dot Duration +", g, failures, stepChecks, 100);
    await buyAndCheck(page, '.effect-block[data-effect-block="dmg.dot"] [data-offer*=":seconds:down"]', "dmg.dot Duration -", g, failures, stepChecks, 100);
  }

  // Test Body stat +/- (Chassis size grows stage data-chassis) and sell back.
  await buyAndCheck(page, '[data-focus="stat-chassis-up"]', "Body Chassis +", g, failures, stepChecks, 100);
  const chLv = await page.eval<string>("document.querySelector('.character-stage')?.dataset.chassis ?? '0'");
  if (Number(chLv) < 1) failures.push(`chassis stage attribute did not rise (${chLv})`);
  await buyAndCheck(page, '[data-focus="stat-chassis-down"]', "Body Chassis -", g, failures, stepChecks, 100);

  // 7. Verify Programs column (and Body column when overflowing at 720p) scrolls cleanly AND window stays unclipped.
  scrolled.programsCol = await wheelCheck(page, ".programs-list", "programs column", failures);
  const bodyOverflows = await page.eval<boolean>("(() => { const e = document.querySelector('.body-list'); return !!e && e.scrollHeight - e.clientHeight > 6; })()");
  if (bodyOverflows) scrolled.bodyCol = await wheelCheck(page, ".body-list", "body column", failures);
  const bounds720 = await page.eval<ShopSweepResult["bounds720"]>(`(() => {
    const s = document.querySelector('.shop-window-shell');
    if (!s) return null;
    const r = s.getBoundingClientRect();
    const ok = r.left >= 8 && r.top >= 8 && r.right <= window.innerWidth - 8 && r.bottom <= window.innerHeight - 8;
    const rowsClipped = [...s.querySelectorAll('.sheet-row')].some(el => {
      const b = el.getBoundingClientRect();
      return b.width > 0 && b.height > 0 && (b.right > r.right + 2 || b.left < r.left - 2);
    });
    return { ok: ok && !rowsClipped, left: Math.round(r.left), top: Math.round(r.top), right: Math.round(r.right), bottom: Math.round(r.bottom), width: Math.round(r.width), height: Math.round(r.height) };
  })()`);
  if (!bounds720?.ok) failures.push(`shop window clipped viewport: ${JSON.stringify(bounds720)}`);

  // Clean up: sell Needle so caller resumes with empty Q or clean state.
  if (await page.eval<boolean>("!!document.querySelector('[data-focus=\"slot-0\"]')")) {
    await buyAndCheck(page, '[data-offer="remove:needle"]', "Cleanup Needle", g, failures, stepChecks, 80);
  }

  return {
    stageMode: stageCheck.mode,
    stageHas3dCanvas: stageCheck.hasCanvas,
    scrolled,
    filteredBuys,
    stepChecks,
    bounds720,
    failures,
  };
}
