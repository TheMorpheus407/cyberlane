import type { SweepPage } from "./lookShopSweep.ts";
import { verifyShopClick } from "./shopSweepChecks.ts";

export async function sweepShopFamilies(page: SweepPage, restore: () => Promise<void>) {
  for (const [toggle, drawer] of [
    [".passive-add-btn", ".passive-drawer"],
    ['[data-row-key="add-toggle:needle"]', '.prog-block:has([data-focus="prog-needle-up"]) .grouped-drawer'],
  ]) {
    await page.clickEl(toggle);
    const families = await page.eval<string[]>(`[...document.querySelectorAll('${drawer} .family-chip[data-family]')].map(b => b.dataset.family)`);
    if (!families.length) throw new Error(`Missing family filters in ${drawer}`);
    for (const family of families) {
      if (!await page.eval<boolean>(`!!document.querySelector('${drawer}')`)) await page.clickEl(toggle);
      await page.clickEl(`${drawer} [data-family="${family}"]`);
      const first = `${drawer} button[data-offer]:enabled`;
      const offer = await page.eval<string>(`document.querySelector('${first}').dataset.offer`);
      await verifyShopClick(page, first, offer.includes(":") ? offer : `add:${offer}`);
      await restore();
    }
    if (await page.eval<boolean>(`!!document.querySelector('${drawer}')`)) await page.clickEl(toggle);
  }
  for (const id of ["signalcopy", "targetredirect", "campcommand"]) {
    await page.eval(`(() => { const i = document.querySelector('.shop-bar .shop-search'); i.value = '${id}'; i.dispatchEvent(new Event('input')); })()`);
    await verifyShopClick(page, `.starter-drawer [data-offer="${id}"]`, `add:${id}`);
    await page.clickEl(".shop-search-clear");
    await restore();
  }
}
