import type { BuildRequest } from "@cyberlane/sim";
import type { SweepPage } from "./lookShopSweep.ts";
const g = "window.__cyber.game()";

export async function expectShop(page: SweepPage, expression: string, label: string) {
  if (!await page.waitFor(expression, 8000, label)) throw new Error(label);
}

export async function verifyShopClick(page: SweepPage, selector: string, id: string, click = () => page.clickEl(selector)) {
  const before = await page.eval<{ revision: number; delta: number; build: BuildRequest }>(`(() => {
    const game = ${g}, self = game.latest.self;
    const step = game.preview.findStep(game.shop.draftBuild, ${JSON.stringify(id)});
    if (!step) throw Error('Catalogue has no ' + ${JSON.stringify(id)});
    return { revision: self.revision, delta: step.refund - step.cost, build: step.build };
  })()`);
  if (!await click()) throw new Error(`Missing ${selector}`);
  const confirmed = await page.waitFor(`${g}.latest.self.revision === ${before.revision + 1} && ${g}.shop.version === ${before.revision + 1} && !${g}.shop.checkout.installed && !${g}.shop.checkout.pending`, 8000, id);
  if (!confirmed) {
    const state = await page.eval(`(() => {
      const shop = ${g}.shop, b = document.querySelector(${JSON.stringify(selector)}), r = b?.getBoundingClientRect();
      const hit = r && document.elementFromPoint(r.x + r.width / 2, r.y + r.height / 2);
      return { revision: shop.version, status: shop.checkout.message, error: shop.checkout.rowError, stats: shop.stats,
        hit: hit?.outerHTML.slice(0, 150), disabled: b?.disabled };
    })()`);
    throw new Error(`Unconfirmed ${id} at revision ${before.revision}: ${JSON.stringify(state)}`);
  }
  const ok = await page.eval<boolean>(`(() => {
    const game = ${g}, expected = ${JSON.stringify(before.build)}, actual = game.shop.draftBuild;
    const defs = b => b.programs.map(p => [p.id, game.preview.validate(p).program.key]).sort();
    return JSON.stringify(defs(expected)) === JSON.stringify(defs(game.latest.self.build))
      && game.shop.checkout.feedback?.delta === ${before.delta}
      && [...new Set([...Object.keys(expected.augments), ...Object.keys(actual.augments)])].every(k => (actual.augments[k] ?? 0) === (expected.augments[k] ?? 0))
      && JSON.stringify(defs(expected)) === JSON.stringify(defs(actual));
  })()`);
  if (!ok) throw new Error(`Receipt or levels differ from catalogue for ${id}`);
}
