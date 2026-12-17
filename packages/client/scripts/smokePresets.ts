// node packages/client/scripts/smokePresets.ts: build orders and auto-buy once through, in headless Chromium.
// No window appears; everything it starts, it stops.
//
// Builds the client (SMOKE_BUILD=0 reuses the build), starts a match server on 127.0.0.1 that serves it, and then,
// with the mouse as a person would: opens the menu's build-order tile, makes a build order in the editor (stats,
// a Program, a scaling on one of its values, a step taken back), saves it, imports copies of it by paste and by a
// dropped file (and has wrong texts refused), starts a 1v1 quick match and waits until the game has bought from the
// order by itself, then pauses auto-buy in the shop. Last, a guest whose browser holds a library of the build of
// 2026-11-23 afternoon (format 1) reloads the page: the library is migrated, the tile and the editor say that a
// repeated Program purchase waits for the player's word. It checks what the page shows and stored and that the console
// stayed clean, and writes stills and a report to SMOKE_SHOTS (default packages/client/shots/).
//
//   CHROME   path of the Chromium binary
import type { ChildProcess } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";

const clientDir = join(dirname(fileURLToPath(import.meta.url)), "..");
const SHOTS = process.env.SMOKE_SHOTS ?? join(clientDir, "shots");
const DIST = process.env.SMOKE_DIST ?? join(clientDir, "dist");
const FIGURE = "hush";

async function main(): Promise<void> {
  const steps: { step: string; ok: boolean; detail?: string }[] = [];
  const check = (step: string, ok: boolean, detail?: string): void => {
    steps.push(detail === undefined ? { step, ok } : { step, ok, detail });
    console.log(`${ok ? "ok  " : "FAIL"} ${step}${detail ? `: ${detail}` : ""}`);
    if (!ok) throw new Error(`failed: ${step}${detail ? ` (${detail})` : ""}`);
  };
  mkdirSync(SHOTS, { recursive: true });
  if (process.env.SMOKE_BUILD !== "0") await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
  const server = await startServer({ port: 0, staticDir: DIST, logDir: null, log: () => {} });
  const tmp = mkdtempSync(join(tmpdir(), "cyberlane-presets-smoke-"));
  let chrome: ChildProcess | undefined;
  let tab: Tab | undefined;
  const problems: string[] = [];
  try {
    const launched = await launchChrome(join(tmp, "profile"), "1600,900", ["--hide-scrollbars", "--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--disable-background-timer-throttling", "--disable-renderer-backgrounding"]);
    chrome = launched.chrome;
    tab = await Tab.open(launched.devtools);
    const t = tab;
    await t.send("Page.enable");
    await t.send("Runtime.enable");
    await t.send("Emulation.setDeviceMetricsOverride", { width: 1600, height: 900, deviceScaleFactor: 1, mobile: false });
    await t.send("Emulation.setFocusEmulationEnabled", { enabled: true });
    t.on((method, params) => {
      if (method === "Runtime.exceptionThrown") problems.push(`exception: ${JSON.stringify(params.exceptionDetails).slice(0, 400)}`);
      if (method === "Runtime.consoleAPICalled" && params.type === "error") problems.push(`console.error: ${JSON.stringify(params.args).slice(0, 300)}`);
    });
    const shot = (name: string): Promise<void> => t.screenshot(join(SHOTS, `${name}.png`));
    /** A real press and release on the middle of an element: the sheet's step buttons act on the press. */
    const press = async (selector: string): Promise<void> => {
      const p = await t.eval<{ x: number; y: number } | null>(`(() => {
        const e = document.querySelector(${JSON.stringify(selector)});
        if (!e) return null;
        e.scrollIntoView({ block: "nearest" });
        const r = e.getBoundingClientRect();
        return { x: r.x + r.width / 2, y: r.y + r.height / 2 };
      })()`);
      if (!p) throw new Error(`nothing to press at ${selector}`);
      for (const type of ["mousePressed", "mouseReleased"]) await t.send("Input.dispatchMouseEvent", { type, x: p.x, y: p.y, button: "left", buttons: type === "mousePressed" ? 1 : 0, clickCount: 1 });
      await sleep(120);
    };
    const rows = (): Promise<number> => t.eval<number>("document.querySelectorAll('.preset-order-row').length");
    const stored = (): Promise<{ presets: { name: string; steps: string[] }[]; chosen: Record<string, string> }> =>
      t.eval("JSON.parse(localStorage.getItem('cyberlane.presets.v1') ?? '{\"presets\":[],\"chosen\":{}}')");

    // The Operative is picked before the page starts, as a returning player's is.
    await t.send("Page.addScriptToEvaluateOnNewDocument", { source: `localStorage.setItem('cyberlane.figure.v1', '${FIGURE}');` });
    await t.send("Page.navigate", { url: `${server.httpUrl}?capture=0&mute=1` });
    await t.waitFor("document.querySelector('.menu-tile-presets')", "the build-order tile");
    await t.eval("(() => { const tile = document.querySelector('.menu-tile-presets'); tile.open = true; tile.scrollIntoView({ block: 'start' }); })()");
    check("the tile explains itself and lists nothing yet", (await t.eval<string>("document.querySelector('.preset-menu').textContent")).includes("buys its next entries by itself") && (await t.eval<number>("document.querySelectorAll('.preset-item').length")) === 0);
    await shot("presets-01-menu-empty");

    // --- the editor: the shop with endless Credits ------------------------------------------------------------
    await press(".preset-new");
    await t.waitFor("document.querySelector('.preset-editor [data-row-key=\"stat:weapon\"] .btn-plus')", "the editor's sheet");
    await shot("presets-02-editor-empty");
    await press('.preset-editor [data-row-key="stat:weapon"] .btn-plus');
    await press('.preset-editor [data-row-key="stat:weapon"] .btn-plus');
    await press('.preset-editor [data-row-key="stat:fireRate"] .btn-plus');
    await press('.preset-editor [data-row-key="slot:0"]');
    await t.waitFor("document.querySelector('.preset-editor [data-row-key^=\"starter:0:\"] .picker-buy')", "the starter choices of the first key");
    await press('.preset-editor [data-row-key^="starter:0:"] .picker-buy');
    check("four purchases make four entries, in the order of the clicks", (await rows()) === 4, String(await rows()));
    check("the bought Program sits on the first key of the sheet", await t.eval<boolean>("!document.querySelector('.preset-editor [data-row-key^=\"starter:0:\"]')"));
    await press('.preset-editor [data-row-key="stat:integrity"] .btn-plus');
    await shot("presets-03-editor-order");
    // Scaling of a value and a switch that refunds: bought in the same rows as in the match shop.
    const lastRow = (): Promise<string> => t.eval<string>("document.querySelector('.preset-order-row:last-child')?.textContent ?? ''");
    await press(".preset-editor .prog-row .row-chev");
    await t.waitFor("document.querySelector('.preset-editor .param-scaling-link')", "the opened Program with its values");
    await press(".preset-editor .param-scaling-link");
    await t.waitFor("document.querySelector('.preset-editor .param-scaling .btn-plus')", "the scaling choices of a value");
    await press(".preset-editor .param-scaling .btn-plus");
    check("a scaling put on a value is an entry", (await rows()) === 6 && / per /.test(await lastRow()), `${await rows()} ${await lastRow()}`);
    await shot("presets-03b-editor-scaling");
    await press(".preset-order-row:last-child .preset-order-drop");
    await press('.preset-editor .selector-pill[data-selector-kind="shape"]');
    await t.waitFor("document.querySelector('.preset-editor .selector-tray .picker-buy')", "the shape choices");
    const refunding = await t.eval<boolean>("!!document.querySelector('.preset-editor .picker-buy.btn-minus:not(:disabled)')");
    if (refunding) {
      await press(".preset-editor .picker-buy.btn-minus:not(:disabled)");
      check("a switch that makes the Program cheaper is an entry that pays back", (await rows()) === 6 && (await lastRow()).includes("CR back"), `${await rows()} ${await lastRow()}`);
      await press(".preset-order-row:last-child .preset-order-drop");
    }
    steps.push({ step: "a refunding switch was on screen to try", ok: true, detail: String(refunding) });
    await press('.preset-editor [data-row-key="stat:weapon"] .btn-minus');
    check("a step down takes the last such purchase out of the order", (await rows()) === 4, String(await rows()));
    await press(".preset-order-row:last-child .preset-order-drop");
    check("an entry is removed from the list", (await rows()) === 3, String(await rows()));
    await t.eval("(() => { const i = document.querySelector('.preset-name'); i.value = 'Smoke carry'; i.dispatchEvent(new Event('input', { bubbles: true })); })()");
    await shot("presets-04-editor-final");
    await press(".preset-save");
    await t.waitFor("!document.querySelector('.preset-editor')", "the editor to close");
    const lib = await stored();
    check("the build order is stored in the browser with its three steps", lib.presets.length === 1 && lib.presets[0].name === "Smoke carry" && lib.presets[0].steps.length === 3, JSON.stringify(lib.presets));
    check("a first build order is in use for the picked Operative at once", Object.keys(lib.chosen).join() === FIGURE);
    check("the tile names it", (await t.eval<string>("document.querySelector('.menu-tile-presets .menu-tile-note').textContent")).endsWith("Smoke carry"));
    await t.eval("document.querySelector('.menu-tile-presets').scrollIntoView({ block: 'start' })");
    await shot("presets-05-menu-saved");

    // --- passing on: a pasted text and a dropped file become new build orders; a wrong text is refused ---------
    const shared = JSON.stringify({ format: "cyberlane-build-order", version: 1, name: "Smoke carry", figure: null, entries: [...lib.presets[0].steps, "stat:nothing:up"] });
    const status = (): Promise<string> => t.eval<string>("document.querySelector('.preset-share-status')?.textContent ?? ''");
    const give = (kind: "paste" | "drop", text: string): Promise<void> => t.eval(`(() => {
      const data = new DataTransfer();
      if (${JSON.stringify(kind)} === "paste") {
        data.setData("text/plain", ${JSON.stringify(text)});
        document.querySelector(".preset-menu").dispatchEvent(new ClipboardEvent("paste", { clipboardData: data, bubbles: true, cancelable: true }));
      } else {
        data.items.add(new File([${JSON.stringify(text)}], "shared.build-order.json", { type: "application/json" }));
        document.querySelector(".menu-tile-presets").dispatchEvent(new DragEvent("drop", { dataTransfer: data, bubbles: true, cancelable: true }));
      }
    })()`);
    await give("paste", shared);
    await t.waitFor("document.querySelectorAll('.preset-item').length === 2", "the pasted build order");
    check("a pasted build order is a new copy under a free name; its unknown entry is left out and named", (await stored()).presets[1].name === "Smoke carry 2" && (await stored()).presets[1].steps.length === 3 && (await status()).includes("stat:nothing:up"), await status());
    await give("drop", shared);
    await t.waitFor("document.querySelectorAll('.preset-item').length === 3", "the dropped build order");
    await give("paste", "{\"hello\":1}");
    await t.waitFor("document.querySelector('.preset-share-status')?.textContent.includes('not a build-order file')", "the refusal of a wrong text");
    await give("drop", shared.replace("\"version\":1", "\"version\":7"));
    await t.waitFor("document.querySelector('.preset-share-status')?.textContent.includes('newer version')", "the refusal of a newer version");
    check("refused texts add nothing", (await stored()).presets.length === 3);
    await t.eval("document.querySelector('.menu-tile-presets').scrollIntoView({ block: 'start' })");
    await shot("presets-05b-menu-imported");

    // --- the match: the game buys from the order by itself ----------------------------------------------------
    await press(".lobby-quick");
    await t.waitFor("window.__cyber.inGame && window.__cyber.game().debug().tick > 3", "the quick match", 90000);
    await t.waitFor("window.__cyber.game().autoBuy?.progress.bought >= 1", "auto-buy to buy from the order", 120000);
    const bought = await t.eval<{ progress: { bought: number; total: number }; augments: Record<string, number>; programs: number }>(
      "(() => { const g = window.__cyber.game(); return { progress: g.autoBuy.progress, augments: g.latest.self.build.augments, programs: g.latest.self.build.programs.length }; })()");
    check("the server's build holds the order's first entries", (bought.augments.weapon ?? 0) >= 1 && bought.progress.total === 3, JSON.stringify(bought));
    check("a notice says what was bought", await t.eval<boolean>("document.querySelector('.hud').textContent.includes('Auto-buy:')"));
    await shot("presets-06-match-notice");
    await t.send("Input.dispatchKeyEvent", { type: "keyDown", code: "KeyP", key: "p", windowsVirtualKeyCode: 80 });
    await t.send("Input.dispatchKeyEvent", { type: "keyUp", code: "KeyP", key: "p", windowsVirtualKeyCode: 80 });
    await t.waitFor("document.querySelector('.shop:not(.hidden) .autobuy-toggle')", "the shop with the auto-buy control");
    // On a slow machine the income has paid for the whole order before the shop is open: then there is nothing left to pause.
    const control = await t.eval<string>("document.querySelector('.autobuy-toggle').textContent");
    check("the shop shows the build order's progress", /^Auto-buy (\d\/3 · pause|complete)$/.test(control), control);
    const complete = control === "Auto-buy complete";
    await press(".autobuy-toggle");
    check("auto-buy can be paused in the shop", complete || ((await t.eval<boolean>("window.__cyber.game().autoBuy.paused")) && (await t.eval<string>("document.querySelector('.autobuy-toggle').textContent")).includes("paused")));
    await shot("presets-07-shop-paused");

    // --- a guest whose browser holds a library of the build of 2026-11-23 afternoon (format 1) -----------------
    // The case from play: the Needle, an upgrade, and a second click on the Needle's starter meant as an upgrade.
    const old = { presets: [{ id: "old1", name: "Needle carry", figure: null, steps: ["add:needle", "prog:needle:root:castTime:up", "add:needle", "stat:weapon:up"] }], chosen: {} };
    await t.eval(`localStorage.setItem('cyberlane.presets.v1', ${JSON.stringify(JSON.stringify(old))})`);
    // A new visit of the same guest: without the session token the page opens in the menu, not back in the match.
    await t.eval("sessionStorage.removeItem('cyberlane.token')");
    await t.send("Page.navigate", { url: `${server.httpUrl}?capture=0&mute=1` });
    await t.waitFor("document.querySelector('.menu-tile-presets')", "the build-order tile after the reload");
    await t.eval("(() => { const tile = document.querySelector('.menu-tile-presets'); tile.open = true; tile.scrollIntoView({ block: 'start' }); })()");
    const migrated = await t.eval<{ version?: number; presets: { steps: string[] }[] }>("JSON.parse(localStorage.getItem('cyberlane.presets.v1'))");
    check("the old library is migrated and written back: the first Needle named, the repeat waiting", migrated.version === 2 && migrated.presets[0].steps.join() === "add:needle:needle,prog:needle:root:castTime:up,add:needle,stat:weapon:up", JSON.stringify(migrated));
    await t.waitFor("document.querySelector('.preset-item-warning')", "the tile's warning about the order", 30000);
    check("the tile says before any match what waits", (await t.eval<string>("document.querySelector('.preset-item-warning').textContent")).startsWith("1 repeat purchase waits for your word"));
    await shot("presets-08-old-order-tile");
    await press(".preset-list .preset-item button.small:not(.ghost):not(.danger)");
    await t.waitFor("document.querySelector('.preset-editor .preset-order-row.has-problem .preset-order-keep')", "the marked repeat in the editor");
    check("the editor lists the repeat with its reason and buys one Needle", (await rows()) === 4 && (await t.eval<string>("document.querySelector('.preset-editor .shop-status').textContent")).includes("marked in the list"));
    await shot("presets-09-old-order-editor");
    await press(".preset-editor .preset-order-keep");
    check("kept on the player's word, the entry buys a second copy, said so", await t.eval<boolean>("!document.querySelector('.preset-editor .has-problem') && !!document.querySelector('.preset-editor .preset-order-row.further-copy')"));
    await press(".preset-editor .shop-close");
    check("the console stayed clean", problems.length === 0, problems.join(" | ").slice(0, 600));
  } finally {
    writeFileSync(join(SHOTS, "presets-report.json"), JSON.stringify({ steps, problems }, null, 2));
    tab?.close();
    if (chrome?.pid) {
      try {
        process.kill(-chrome.pid, "SIGKILL");
      } catch {
        // already gone
      }
    }
    await server.close();
    rmSync(tmp, { recursive: true, force: true });
  }
}

main().then(
  () => process.exit(0),
  (err) => {
    console.error(err);
    process.exit(1);
  },
);
