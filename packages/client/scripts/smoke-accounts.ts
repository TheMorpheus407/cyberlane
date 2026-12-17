// npm run smoke:accounts (also the second half of npm run smoke): the game itself, once through with an account, in
// headless Chromium with a virtual authenticator. No window appears; everything it starts, it stops.
//
// Builds the client, starts a match server with accounts on 127.0.0.1 (in-memory database) that serves the build as
// http://localhost:<port>/, and then, as a player would: looks at the lobby as a guest, creates an account with a
// passkey, picks an Operative, enters the 1v1 queue, lands in the match the matchmaker made (against a bot), lets
// the server play it to the end, reads the result with the change of tier on the end screen, goes back to the
// lobby, signs out and signs in again. It checks what the page shows and what the server booked, that the console
// stayed clean, and writes screenshots (30 to 35) and a report to packages/client/shots/.
//
// The match is short on purpose: the server runs on a temporary copy of the content in which the short modes have
// fragile, harmless structures, at SMOKE_SPEED times real time (default 30). The player does not act and loses;
// the tier appears after this one match because the run sets the placement matches to 1 (the default is 5).
//
//   CHROME          path of the Chromium binary
//   SMOKE_BUILD=0   serve the build that is already in packages/client/dist
//   SMOKE_SPEED     clock speed of the match (default 30)
import type { ChildProcess } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import { startServer } from "@cyberlane/server";
import { freePort, launchChrome, PLATFORM_AUTHENTICATOR, sleep, Tab } from "./cdp.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const SHOTS = process.env.SMOKE_SHOTS ?? join(clientDir, "shots");
const DIST = join(clientDir, "dist");
const CONTENT = join(clientDir, "..", "..", "content");
const SPEED = Number(process.env.SMOKE_SPEED ?? 30);

/** A copy of the published content in which a 1v1 or 2v2 is over after a few minutes of game time. */
function shortMatchContent(dir: string): string {
  cpSync(join(CONTENT, "maps"), join(dir, "maps"), { recursive: true });
  for (const f of ["balance.json", "pricing.json"]) cpSync(join(CONTENT, f), join(dir, f));
  const modes = JSON.parse(readFileSync(join(CONTENT, "modes.json"), "utf8")) as Record<string, { balanceOverrides?: { structures?: Record<string, { integrity?: number; attack?: { damage?: number } }> } }>;
  for (const id of ["1v1", "2v2"]) {
    const structures = ((modes[id].balanceOverrides ??= {}).structures ??= {});
    for (const [kind, integrity] of [["outer", 120], ["middle", 120], ["gate", 150], ["core", 250]] as const) {
      const s = (structures[kind] ??= {});
      s.integrity = integrity;
      (s.attack ??= {}).damage = 5;
    }
  }
  writeFileSync(join(dir, "modes.json"), JSON.stringify(modes));
  return dir;
}

interface Step {
  step: string;
  ok: boolean;
  detail?: string;
}

async function main(): Promise<void> {
  const steps: Step[] = [];
  const check = (step: string, ok: boolean, detail?: string): void => {
    steps.push(detail === undefined ? { step, ok } : { step, ok, detail });
    console.log(`${ok ? "ok  " : "FAIL"} ${step}${detail ? `: ${detail}` : ""}`);
    if (!ok) throw new Error(`failed: ${step}${detail ? ` (${detail})` : ""}`);
  };

  mkdirSync(SHOTS, { recursive: true });
  if (process.env.SMOKE_BUILD !== "0") await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn" });
  const tmp = mkdtempSync(join(tmpdir(), "cyberlane-smoke-accounts-"));
  const port = await freePort();
  const origin = `http://localhost:${port}`;
  const logs: string[] = [];
  const server = await startServer({
    port,
    host: "127.0.0.1",
    staticDir: DIST,
    logDir: null,
    speed: SPEED,
    contentDir: shortMatchContent(mkdtempSync(join(tmp, "content-"))),
    log: (line) => logs.push(line),
    queue: { tickMs: 200, statusEveryTicks: 5, rated: true },
    accounts: { rpId: "localhost", origins: [origin], serverName: "smoke run", matchmaking: { botFillAfterMs: 3000 }, tiers: { placementMatches: 1 } },
  });
  let chrome: ChildProcess | undefined;
  let tab: Tab | undefined;
  const problems: string[] = [];
  try {
    const launched = await launchChrome(join(tmp, "profile"), "1600,900", ["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--hide-scrollbars", "--disable-background-timer-throttling", "--disable-renderer-backgrounding"]);
    chrome = launched.chrome;
    tab = await Tab.open(launched.devtools);
    const t = tab;
    const { product } = await t.send<{ product: string }>("Browser.getVersion");
    await t.send("Page.enable");
    await t.send("Runtime.enable");
    await t.send("Log.enable");
    await t.send("Network.enable");
    await t.send("Emulation.setDeviceMetricsOverride", { width: 1600, height: 900, deviceScaleFactor: 1, mobile: false });
    await t.send("Emulation.setFocusEmulationEnabled", { enabled: true });
    t.on((method, params) => {
      if (method === "Runtime.exceptionThrown") problems.push(`exception: ${JSON.stringify((params.exceptionDetails as { text?: string }).text)}`);
      if (method === "Runtime.consoleAPICalled" && params.type === "error") problems.push(`console.error: ${JSON.stringify(params.args).slice(0, 300)}`);
      if (method === "Log.entryAdded" && (params.entry as { level?: string }).level === "error") problems.push(`[log] ${(params.entry as { text?: string }).text} ${(params.entry as { url?: string }).url ?? ""}`);
      if (method === "Page.javascriptDialogOpening") void t.send("Page.handleJavaScriptDialog", { accept: true });
    });
    await t.send("WebAuthn.enable");
    await t.send("WebAuthn.addVirtualAuthenticator", { options: PLATFORM_AUTHENTICATOR });
    const click = (selector: string): Promise<void> =>
      t.eval(`(() => { const e = document.querySelector(${JSON.stringify(selector)}); if (!e) throw new Error('nothing matches ' + ${JSON.stringify(selector)}); if (e.disabled) throw new Error(${JSON.stringify(selector)} + ' is disabled'); e.click(); })()`);
    const textOf = (selector: string): Promise<string> => t.eval(`document.querySelector(${JSON.stringify(selector)})?.textContent ?? ''`);
    const shot = async (name: string): Promise<void> => {
      await sleep(400);
      await t.screenshot(join(SHOTS, name));
    };

    // --- the lobby as a guest --------------------------------------------------------------------------------------
    await t.send("Page.navigate", { url: `${origin}/` });
    await t.waitFor(`window.__cyber && window.__cyber.net.status === 'open'`, "the connection");
    await t.waitFor(`document.querySelector('.lobby [data-view="signed-out"]')`, "the account panel in the lobby");
    check("a guest sees the lobby as before, with the name field open", (await t.eval<boolean>(`!document.querySelector('.lobby-name').disabled && !!document.querySelector('.lobby-create') && !!document.querySelector('.lobby-join')`)) === true);
    check("the connection is a guest's", (await t.eval<boolean>(`window.__cyber.net.account`)) === false && (await textOf(".lobby-identity")) === "guest");
    const notice = await textOf('.lobby [data-text="recovery"]');
    check("the lobby says plainly that a lost passkey without a second one costs the account", /lost for good/.test(notice) && /no reset/.test(notice) && /second passkey/.test(notice));
    check("a guest is offered no queue", (await t.eval<boolean>(`document.querySelector('[data-view="queue"]') === null`)) === true);
    await click(".menu-tile-account > summary");
    await shot("30-lobby-guest.png");

    // --- an account ---------------------------------------------------------------------------------------------------
    await click('[data-action="register"]');
    await t.waitFor(`window.__cyber.net.account === true`, "the connection to become the account's");
    await t.waitFor(`document.querySelector('.lobby [data-view="account-header"]')`, "the account in the lobby");
    const name = await textOf('.lobby [data-text="display-name"]');
    check("an account was created with nothing but the passkey", /^[A-Za-z]+\d{4}$/.test(name), name);
    check("the lobby shows the account's name, and the name field is the server's", (await t.eval<string>(`document.querySelector('.lobby-name').value`)) === name && (await t.eval<boolean>(`document.querySelector('.lobby-name').disabled`)) === true && (await textOf(".lobby-identity")) === "account");
    check("the warning about the single passkey is in the lobby", /lost for good/.test(await textOf('.lobby [data-text="single-passkey"]')));
    check("no tier yet", /No ranked matches yet/.test(await textOf('.lobby [data-text="tiers"]')));
    const cookies = (await t.send<{ cookies: { name: string; httpOnly: boolean; sameSite?: string }[] }>("Network.getCookies", { urls: [origin] })).cookies;
    check("the session is one HttpOnly cookie; the page's script storage holds no account token", cookies.length === 1 && cookies[0].httpOnly && cookies[0].sameSite === "Strict" && (await t.eval<string>(`document.cookie`)) === "");
    await shot("31-lobby-account.png");

    // --- the Operative, then the queue ---------------------------------------------------------------------------------
    await click(".lobby-queue");
    await click('.lobby-figures .figure-tile[data-figure="oma"]');
    await t.waitFor(`document.querySelector('.lobby-figures .figure-tile.chosen')?.dataset.figure === 'oma'`, "the chosen Operative");
    await t.eval(`(() => { const s = document.querySelector('[data-input="queue-mode"]'); s.value = '1v1'; s.dispatchEvent(new Event('change', { bubbles: true })); })()`);
    await click('[data-action="queue-search"]');
    await t.waitFor(`document.querySelector('[data-text="queue-status"]')`, "the search");
    check("the queue shows the search", (await textOf('[data-text="queue-status"]')).startsWith("Searching 1v1") && (await t.eval<boolean>(`!!document.querySelector('[data-action="queue-cancel"]')`)) === true);
    await shot("32-queue.png");
    // Leaving the queue and entering it again.
    await click('[data-action="queue-cancel"]');
    await t.waitFor(`window.__cyber.matchmaking.state.queue === null && !document.querySelector('[data-text="queue-status"]')`, "the search to stop");
    check("the queue was left", server.queue?.waiting("1v1") === 0);
    await click('[data-action="queue-search"]');

    // --- the match ----------------------------------------------------------------------------------------------------
    await t.waitFor(`window.__cyber.inGame === true`, "the match the matchmaker made", 60000);
    const match = await t.eval<{ seat: number; mode: string; roster: { name: string; bot: string | null; figure: string }[] }>(`(() => { const m = window.__cyber.game().match; return { seat: m.seat, mode: m.modeId, roster: m.roster.map((r) => ({ name: r.name, bot: r.bot, figure: r.figure })) }; })()`);
    check("the player landed in a 1v1 against a bot, under the account's name", match.mode === "1v1" && match.roster[match.seat].name === name && match.roster[1 - match.seat].bot !== null, match.roster.map((r) => r.name).join(" vs "));
    check("with the Operative chosen before the search", match.roster[match.seat].figure === "oma" && match.roster[1 - match.seat].figure !== "oma");
    const room = await t.eval<{ kind: string; ranked: boolean }>(`window.__cyber.room`);
    check("the room is the matchmaker's and ranked", room.kind === "queue" && room.ranked === true);
    await sleep(2500);
    await t.screenshot(join(SHOTS, "33-queue-match.png"));

    // --- the end: result and tier ---------------------------------------------------------------------------------------
    await t.waitFor(`window.__cyber.matchmaking.state.result !== null`, "the result of the match", 600000);
    await t.waitFor(`document.querySelector('.end-back') && !document.querySelector('.match-result').classList.contains('hidden')`, "the end screen with the result");
    const result = await t.eval<{ outcome: string; ranked: boolean; tierBefore: string; tierAfter: string }>(`window.__cyber.matchmaking.state.result`);
    const banner = await textOf(".match-result");
    check("the match was played to the end and booked", (result.outcome === "win" || result.outcome === "loss") && result.ranked, result.outcome);
    check("the end screen shows the result with the change of tier, not a number", banner.includes(result.outcome === "win" ? "Victory" : "Defeat") && banner.includes(`Tier: ${result.tierBefore} to ${result.tierAfter}`) && !/\d\d\.\d/.test(banner), banner);
    await shot("34-result.png");

    // --- back to the lobby ------------------------------------------------------------------------------------------------
    await click(".end-back");
    await t.waitFor(`window.__cyber.inGame === false && window.__cyber.room === null && !document.querySelector('.lobby').classList.contains('hidden')`, "the lobby after the match");
    await t.waitFor(`(document.querySelector('.lobby [data-text="tiers"]')?.textContent ?? '').startsWith('1v1:')`, "the tier in the lobby");
    const tiers = await textOf('.lobby [data-text="tiers"]');
    check("the lobby shows the tier", tiers === `1v1: ${result.tierAfter} (1 match)`, tiers);
    check("the last result stays readable next to the queue", (await textOf('.lobby [data-text="match-result"]')).length > 0);
    check("the server booked one match and closed the room", server.accounts?.store.stats().matches === 1 && server.rooms().length === 0);
    check("the player can search again", (await t.eval<boolean>(`!document.querySelector('[data-action="queue-search"]').disabled`)) === true);
    await shot("35-lobby-tier.png");

    // --- sign out, sign in ---------------------------------------------------------------------------------------------
    await click('[data-action="sign-out"]');
    await t.waitFor(`document.querySelector('.lobby [data-view="signed-out"]') && window.__cyber.net.status === 'open' && window.__cyber.net.account === false`, "the lobby as a guest after signing out");
    check("after signing out the player is a guest again: no cookie, name field open, no queue", (await t.send<{ cookies: unknown[] }>("Network.getCookies", { urls: [origin] })).cookies.length === 0 && (await t.eval<boolean>(`!document.querySelector('.lobby-name').disabled && document.querySelector('[data-view="queue"]') === null`)) === true);
    await click('[data-action="sign-in"]');
    await t.waitFor(`window.__cyber.net.account === true && document.querySelector('.lobby [data-view="account-header"]')`, "the account after signing in again");
    check("signing in again brings back name and tier", (await textOf('.lobby [data-text="display-name"]')) === name && (await textOf('.lobby [data-text="tiers"]')) === tiers);

    // --- the console and the log --------------------------------------------------------------------------------------
    check("the console stayed clean", problems.length === 0, problems.join(" | ") || undefined);
    const all = logs.join("\n");
    check("the server's log names no address and no player", !all.includes("127.0.0.1") && !all.includes(name));

    writeFileSync(join(SHOTS, "smoke-report-accounts.json"), JSON.stringify({ date: new Date().toISOString().slice(0, 10), browser: `${product} (headless, SwiftShader, virtual authenticator over the DevTools protocol)`, speed: SPEED, steps }, null, 2) + "\n");
    console.log(`\nall ${steps.length} checks passed (${product})`);
  } finally {
    tab?.close();
    if (chrome?.pid) {
      try {
        process.kill(-chrome.pid, "SIGKILL");
      } catch {
        // already gone
      }
    }
    await server.close();
    rmSync(tmp, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
  }
}

main().then(
  () => process.exit(0),
  (err: unknown) => {
    console.error(err instanceof Error ? err.message : String(err));
    process.exit(1);
  },
);
