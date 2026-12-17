import { verifyShopClick } from "./shopSweepChecks.ts";
import { wheelCheck, type SweepPage } from "./lookShopSweep.ts";

// New catalogue steps must have a reachable control, including ones starting in a closed chooser.
export async function verifyShopExpansion(page: SweepPage, restore: () => Promise<void>) {
  const expected = await page.eval<string[]>(`(() => {
    const game = window.__cyber.game(), build = game.shop.draftBuild;
    return build.programs.flatMap(p => game.preview.programCatalogue(build, p.id).steps
      .filter(s => s.kind !== 'blockAdd' && s.kind !== 'conditionWrap').map(s => s.id));
  })()`);
  const scan = () => page.eval<string[]>("Array.from(document.querySelectorAll('.prog-block [data-offer]'), b => b.dataset.offer)");
  const seen = new Set(await scan());
  const toggles = await page.eval<string[]>(`Array.from(document.querySelectorAll(
    '.prog-block .param-scaling-link, .prog-block .selector-pill, .prog-block .recharge-add-btn'
  ), b => b.dataset.rowKey)`);
  const checked = new Set<string>();
  const failures: string[] = [];
  for (const key of toggles) {
    const toggle = `[data-row-key="${key}"]`;
    const wasOpen = await page.eval<boolean>(`document.querySelector(${JSON.stringify(toggle)}).getAttribute('aria-expanded') === 'true'`);
    if (!wasOpen && !await page.clickEl(toggle)) throw new Error(`Missing expandable row ${key}`);
    await page.eval(`(() => {
      const filter = document.querySelector(${JSON.stringify(toggle)})?.parentElement?.querySelector('.scaling-search');
      if (filter?.value) { filter.value = ''; filter.dispatchEvent(new Event('input')); }
    })()`);
    const open = await page.eval<boolean>(`document.querySelector(${JSON.stringify(toggle)})?.getAttribute('aria-expanded') === 'true'`);
    if (!open) throw new Error(`Row did not expand: ${key}`);
    const tray = await page.eval<{ key: string; kind: string } | null>(`(() => {
      const list = [...document.querySelectorAll('.selector-tray')].find(e => e.dataset.scrollKey === ${JSON.stringify("tray:" + key)});
      return list && list.scrollHeight > list.clientHeight + 5 ? { key: list.dataset.scrollKey, kind: list.dataset.selectorTray } : null;
    })()`);
    if (tray && !checked.has(tray.kind)) {
      await wheelCheck(page, `[data-scroll-key="${tray.key}"]`, tray.kind, failures);
      checked.add(tray.kind);
    }
    const next = await scan();
    const choices = [...new Set(next.filter(id => !seen.has(id)))];
    for (const id of choices) {
      const button = `button[data-offer="${id}"]:enabled`;
      if (!await page.eval<boolean>(`!!document.querySelector(${JSON.stringify(button)})`)) await page.clickEl(toggle);
      await verifyShopClick(page, button, id);
      await restore();
      seen.add(id);
    }
    const opened = await page.eval<boolean>(`document.querySelector(${JSON.stringify(toggle)})?.getAttribute('aria-expanded') === 'true'`);
    if (opened !== wasOpen) await page.clickEl(toggle);
  }
  const missing = expected.filter(id => !seen.has(id));
  if (missing.length) failures.push(`Unreachable catalogue steps: ${missing.join(", ")}`);
  if (failures.length) throw new Error(failures.join("\n"));
  console.log(`  Verified ${toggles.length} expandable controls and ${expected.length} catalogue editing steps`);
}
