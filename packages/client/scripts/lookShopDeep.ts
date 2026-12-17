import { verifyShopExpansion } from "./shopExpansionSweep.ts";
import { sweepShopFamilies } from "./shopFilterSweep.ts";
import { expectShop as expect, verifyShopClick } from "./shopSweepChecks.ts";
import { DEFAULT_CATALOGUE, type BuildRequest } from "@cyberlane/sim";
import type { StageMatch } from "./lookHud.ts";
import { wheelCheck, type SweepPage } from "./lookShopSweep.ts";
import { deepShopBuild, fixturePreview, installShopFixture } from "./shopFixture.ts";

type Stage = <T>(name: string, setup: (match: StageMatch) => T) => Promise<T>;
type ReviewPage = SweepPage & { size(width: number, height: number): Promise<void> };
const g = "window.__cyber.game()";

export async function lookShopDeep(page: ReviewPage, stage: Stage, seat: number, shot: (name: string) => Promise<void>, transactions: boolean) {
  const fixture = await stage("four scaled families, three sources and two Daemons", m => deepShopBuild(fixturePreview(m)));
  const install = async (build: BuildRequest, locked: boolean) => {
    const revision = await stage("restore shop fixture", m => installShopFixture(m, seat, build, locked));
    await expect(page, `${g}.latest.self.revision === ${revision} && ${g}.shop.version === ${revision} && !${g}.shop.checkout.pending`, "confirmed fixture");
  };
  await install(fixture, true);
  const minus = '[data-focus="prog-contact-down"]';
  await expect(page, `document.querySelector('${minus}:disabled')?.textContent.endsWith('s')`, "locked minus");
  const initial = await page.eval<string>(`document.querySelector('${minus}').textContent`);
  await expect(page, `document.querySelector('${minus}').textContent !== ${JSON.stringify(initial)}`, "sell lock counts down");
  const quotes = await page.eval<number>(`${g}.shop.stats.quotes`);
  await page.eval(`document.querySelector('${minus}').closest('[data-row-key]').focus()`);
  await page.key("Minus", "-", 189);
  await page.clickEl(minus);
  if (await page.eval<number>(`${g}.shop.stats.quotes`) !== quotes) throw new Error("Locked sale sent a quote");
  await page.clickEl('.prog-block:not(.expanded) > .prog-row:has([data-focus="prog-needle-up"]) .row-name');
  await expect(page, `document.querySelector('.effect-block[data-effect-block="dmg.direct"]')`, "deep Program expanded");
  for (const [w, h] of [[1920, 1080], [1280, 720]]) {
    await page.size(w, h);
    await page.mouse("mouseMoved", 4, h / 2);
    await page.eval("document.activeElement?.blur(); document.querySelectorAll('.sheet-scroll').forEach(e => e.scrollTop = 0)");
    const clipped = await page.eval<string[]>(`(() => {
      const shell = document.querySelector('.shop-window-shell').getBoundingClientRect();
      if (shell.left < 0 || shell.top < 0 || shell.right > innerWidth || shell.bottom > innerHeight) return ['window'];
      return [...document.querySelectorAll('.sheet-scroll .sheet-row')].filter(el => {
        const r = el.getBoundingClientRect(), container = el.closest('.sheet-scroll').getBoundingClientRect();
        return r.left < container.left - 1 || r.right > container.right + 1 || el.scrollWidth > el.clientWidth + 2;
      }).map(el => [el.dataset.rowKey, el.clientWidth, el.scrollWidth, ...[...el.querySelectorAll("*")].filter(n => n.getBoundingClientRect().right > el.getBoundingClientRect().right + 1).map(n => n.className)].join(" "));
    })()`);
    await shot(`08-shop-deep-${w}`);
    if (clipped.length) throw new Error(`Clipped at ${w}×${h}: ${clipped.join(", ")}`);
  }
  const damage = '.effect-block[data-effect-block="dmg.direct"]:has(> [data-row-key^="eff:needle:"])';
  await expect(page, `document.querySelector(${JSON.stringify(damage)})`, "Needle damage effect");
  if (await page.eval<boolean>(`!!document.querySelector(${JSON.stringify(damage + ":not(.expanded)")})`)) {
    await page.clickEl(damage + " > .effect-head");
  }
  await expect(page, `document.querySelector(${JSON.stringify(damage + ".expanded")})`, "Needle damage effect expanded");
  const scaling = damage + ' .param-scaling-link[data-row-key$="|amount.flat"]';
  const list = damage + ' .param-scaling-list';
  await expect(page, `document.querySelector(${JSON.stringify(scaling)})`, "Needle damage scaling toggle");
  await page.clickEl(scaling + '[aria-expanded="false"]');
  await expect(page, `document.querySelector(${JSON.stringify(list)})`, "Needle damage scaling list");
  if (transactions) {
    const failures: string[] = [];
    await wheelCheck(page, list, "scaling stats", failures);
    if (failures.length) throw new Error(failures.join("\n"));
  }
  const filter = damage + ' .scaling-search';
  await expect(page, `document.querySelector('${filter}')`, "per-value scaling filter");
  await page.eval(`(() => { const input = document.querySelector('${filter}'); input.focus(); input.value = 'crit'; input.dispatchEvent(new Event('input')); })()`);
  await expect(page, `document.querySelectorAll(${JSON.stringify(list + " .scaling-row")}).length === 1`, "scaling filter narrows to Critical strike");
  await shot("08-shop-scaling-1280");
  if (transactions) {
    const choice = list + ' .btn-plus[data-offer]';
    const id = await page.eval<string>(`document.querySelector('${choice}').dataset.offer`);
    await verifyShopClick(page, choice, id);
  }
  await page.clickEl(scaling);
  await stage("low Credits", m => { m.world.players[seat].credits = 0; });
  await expect(page, "document.querySelector('.stat-row .btn-plus.short:disabled')", "shortfall at low Credits");
  const shortfallQuotes = await page.eval<number>(`${g}.shop.stats.quotes`);
  await page.eval("document.querySelector('.stat-row .btn-plus.short:disabled').closest('[data-row-key]').focus()");
  await page.key("Equal", "+", 187);
  if (await page.eval<number>(`${g}.shop.stats.quotes`) !== shortfallQuotes) throw new Error("Unaffordable step sent a quote");
  await shot("08-shop-deep-low-credits");
  if (!transactions) return;
  await install(fixture, false);
  await sweepShopFamilies(page, () => install(fixture, false));
  const ownedStats = { ...fixture, augments: Object.fromEntries(Object.keys(DEFAULT_CATALOGUE.stats).map(id => [id, 1])) };
  await install(ownedStats, false);
  await sweepInstalledSteps(page, ownedStats, install);
}

async function sweepInstalledSteps(page: SweepPage, fixture: BuildRequest, install: (build: BuildRequest, locked: boolean) => Promise<void>) {
  // Expand the actual controls. Each location is exercised even when a header mirrors a nested step.
  for (const selector of [".prog-block:not(.expanded) > .prog-row:has([data-offer])",
    ".effect-block:not(.expanded) > .effect-head", '[data-row-key^="scale-toggle:"][aria-expanded="false"]']) {
    const keys = await page.eval<string[]>(`[...document.querySelectorAll(${JSON.stringify(selector)})].filter(e => !e.closest('.empty-slot-block')).map(e => e.dataset.rowKey)`);
    for (const key of keys) await page.clickEl(`[data-row-key="${key}"]` + (selector.startsWith(".") ? " .row-name" : ""));

  }
  const scrollFailures: string[] = [];
  await wheelCheck(page, ".passives-list", "expanded passives column", scrollFailures);
  if (scrollFailures.length) throw new Error(scrollFailures.join("\n"));
  await verifyShopExpansion(page, () => install(fixture, false));
  const controls = await page.eval<{ id: string; row: string; focus: string }[]>(`[...document.querySelectorAll('.sheet-row button[data-offer]:enabled')].map(b => ({
    id: b.dataset.offer, row: b.closest('[data-row-key]').dataset.rowKey, focus: b.dataset.focus
  }))`);
  if (!controls.some(c => c.id.includes("amount.attackRange:down")) || !controls.some(c => c.row.startsWith("passive:"))) throw new Error("Incomplete deep fixture expansion");
  for (const c of controls) {
    const selector = `[data-row-key="${c.row}"] [data-focus="${c.focus}"][data-offer="${c.id}"]`;
    await verifyShopClick(page, selector, c.id);
    await install(fixture, false);
  }
  const removals = await page.eval<string[]>("Array.from(document.querySelectorAll('.drawer-action[data-offer]:enabled'), button => button.dataset.offer)");
  for (const id of removals) {
    await verifyShopClick(page, `.drawer-action[data-offer="${id}"]`, id);
    await install(fixture, false);
  }
  console.log(`  Verified ${controls.length + removals.length} installed upgrade, downgrade and removal controls`);
}
