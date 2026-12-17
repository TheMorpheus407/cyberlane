// npm run accounts:smoke: the account try-out page, once all the way through, in headless Chromium with a virtual
// authenticator (DevTools protocol, WebAuthn domain). No window appears; everything it starts, it stops.
//
// Builds the page, starts a match server with accounts on 127.0.0.1 (in-memory database, fast clock) that serves it
// as http://localhost:<port>/account.html, and then, as a person would with the mouse:
//   create an account, rename it, add a second passkey on a second authenticator, sign out, sign in with the second
//   passkey, remove the first, download the data, find a 1v1 match in the queue and let the server play it to the
//   end, delete the account, and find that the passkey opens nothing any more.
// It checks what the page shows, what the browser stored (one HttpOnly cookie, nothing in script-readable storage),
// that the console stayed clean, and writes screenshots and a report to packages/client/shots/.
//
//   CHROME   path of the Chromium binary
import type { ChildProcess } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import { freePort, launchChrome, Tab } from "./cdp.ts";
import { startServer } from "@cyberlane/server";
import { ACCOUNT_DEMO_DIR } from "./vite.account.config.ts";

const here = dirname(fileURLToPath(import.meta.url));
const SHOTS = join(here, "..", "shots");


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

  await build({ configFile: join(here, "vite.account.config.ts") });
  const port = await freePort();
  const origin = `http://localhost:${port}`;
  const logs: string[] = [];
  const server = await startServer({
    port,
    host: "127.0.0.1",
    staticDir: ACCOUNT_DEMO_DIR,
    logDir: null,
    speed: 240,
    log: (line) => logs.push(line),
    queue: { tickMs: 100, statusEveryTicks: 5, rated: true },
    accounts: { rpId: "localhost", origins: [origin], serverName: "smoke run", matchmaking: { botFillAfterMs: 1500 } },
  });
  const tmp = mkdtempSync(join(tmpdir(), "cyberlane-account-smoke-"));
  let chrome: ChildProcess | undefined;
  let tab: Tab | undefined;
  const consoleProblems: string[] = [];
  try {
    const launched = await launchChrome(join(tmp, "profile"), "1100,1400", ["--disable-gpu", "--renderer-process-limit=1"]);
    chrome = launched.chrome;
    const devtools = launched.devtools;
    tab = await Tab.open(devtools);
    const t = tab;
    const { product } = await t.send<{ product: string }>("Browser.getVersion");
    await t.send("Page.enable");
    await t.send("Runtime.enable");
    await t.send("Network.enable");
    await t.send("Emulation.setFocusEmulationEnabled", { enabled: true });
    // The page's own failures count. A refused sign-in shows up in the console as a failed request (401); that is
    // the browser reporting an answer the page expects and handles, so those lines are set aside.
    t.on((method, params) => {
      if (method === "Runtime.exceptionThrown") consoleProblems.push(`exception: ${JSON.stringify((params.exceptionDetails as { text?: string }).text)}`);
      if (method === "Runtime.consoleAPICalled" && (params.type === "error" || params.type === "warning")) consoleProblems.push(`console.${String(params.type)}: ${JSON.stringify(params.args).slice(0, 300)}`);
      if (method === "Page.javascriptDialogOpening") void t.send("Page.handleJavaScriptDialog", { accept: true });
    });

    // --- a virtual authenticator, as a phone or laptop with a platform passkey would be -------------------------
    await t.send("WebAuthn.enable");
    const authenticator = { protocol: "ctap2", ctap2Version: "ctap2_1", transport: "internal", hasResidentKey: true, hasUserVerification: true, isUserVerified: true, automaticPresenceSimulation: true };
    const first = (await t.send<{ authenticatorId: string }>("WebAuthn.addVirtualAuthenticator", { options: authenticator })).authenticatorId;

    await t.send("Page.navigate", { url: `${origin}/account.html` });
    await t.waitFor(`document.querySelector('[data-view="signed-out"]')`, "the signed-out view");
    const notice = await t.text("recovery");
    check("the page says plainly that a lost passkey means a lost account", /no reset/.test(notice) && /lost for good/.test(notice) && /second passkey/.test(notice));
    check("a guest connection is open before any account exists", (await t.text("connection")).startsWith("connected as guest"));
    await t.screenshot(join(SHOTS, "account-01-signed-out.png"));

    // --- create an account -------------------------------------------------------------------------------------
    await t.click("register");
    await t.waitFor(`document.querySelector('.acc-panel')?.dataset.signedIn === '1'`, "the account overview after registering");
    await t.idle();
    const generated = await t.text("display-name");
    check("an account was created with nothing but the passkey", /^[A-Za-z]+\d{4}$/.test(generated), generated);
    const creds1 = (await t.send<{ credentials: { isResidentCredential: boolean; rpId: string; userHandle?: string }[] }>("WebAuthn.getCredentials", { authenticatorId: first })).credentials;
    check("the authenticator holds one discoverable passkey bound to localhost", creds1.length === 1 && creds1[0].isResidentCredential && creds1[0].rpId === "localhost");
    await t.waitFor(`window.__account.account === true`, "the connection to be the account's");
    check("the WebSocket connection is the account's", (await t.text("connection")) === `connected as ${generated} (account)`);
    check("the single-passkey warning is shown", (await t.text("single-passkey")).includes("one passkey"));
    check("the ten standard characters are owned", (await t.text("characters")).split(",").length === 10);

    // --- what the browser stored ---------------------------------------------------------------------------------
    const cookies = (await t.send<{ cookies: { name: string; value: string; httpOnly: boolean; sameSite?: string; path: string; session: boolean }[] }>("Network.getCookies", { urls: [origin] })).cookies;
    const session = cookies.find((c) => c.name === "cl_session");
    check("the session is one cookie: HttpOnly, SameSite=Strict, path /", cookies.length === 1 && session !== undefined && session.httpOnly && session.sameSite === "Strict" && session.path === "/", cookies.map((c) => c.name).join(","));
    const visible = await t.eval<{ cookie: string; local: number; sessionStore: number; url: string }>(`({ cookie: document.cookie, local: localStorage.length, sessionStore: sessionStorage.length, url: location.href })`);
    check("scripts of the page cannot read the session, and nothing is kept in script-readable storage", visible.cookie === "" && visible.local === 0 && visible.sessionStore === 0);
    check("no token in the address", visible.url === `${origin}/account.html`);

    // --- a name --------------------------------------------------------------------------------------------------
    await t.type("name", "<img src=x>");
    await t.click("set-name");
    await t.idle();
    check("a name outside the allowed characters is refused and shown as text", (await t.text("message")).includes("letters, digits") && (await t.text("display-name")) === generated && (await t.eval<number>(`document.querySelectorAll('.acc-panel img').length`)) === 0);
    await t.type("name", "Smoke Tester");
    await t.click("set-name");
    await t.idle();
    check("the name was changed", (await t.text("display-name")) === "Smoke Tester");
    await t.waitFor(`window.__account.name === 'Smoke Tester' && window.__account.account === true`, "the connection to carry the new name");

    // --- a second passkey on a second authenticator (the backup), then the first one is "lost" -------------------
    // Adding asks twice: an existing passkey confirms the action, then the new one is created. The first
    // authenticator answers the confirmation. Between the two dialogs (while the request that starts the creation
    // is held) it is taken away, being the device that will be "lost", and the second one, which will hold the
    // backup, is put in its place and answers the creation.
    const confirmedBefore = server.accounts?.ceremonies.verifications ?? 0;
    let second = "";
    const swap = await t.holdNext("*/api/passkeys/options", async () => {
      await t.send("WebAuthn.removeVirtualAuthenticator", { authenticatorId: first });
      second = (await t.send<{ authenticatorId: string }>("WebAuthn.addVirtualAuthenticator", { options: authenticator })).authenticatorId;
    });
    await t.type("passkey-label", "backup key");
    await t.click("add-passkey");
    await swap.released;
    check("adding a passkey was confirmed with an existing passkey first", (server.accounts?.ceremonies.verifications ?? 0) === confirmedBefore + 1);
    await t.waitFor(`document.querySelectorAll('[data-list="passkeys"] li').length === 2`, "two passkeys in the list");
    await t.idle();
    check("a second passkey was added", (await t.eval<string>(`document.querySelector('[data-list="passkeys"]').textContent`)).includes("backup key"));
    check("the single-passkey warning is gone", (await t.eval<boolean>(`document.querySelector('[data-text="single-passkey"]') === null`)) === true);
    await t.screenshot(join(SHOTS, "account-02-overview.png"));

    await t.click("sign-out");
    await t.waitFor(`document.querySelector('[data-view="signed-out"]')`, "the signed-out view after signing out");
    check("signing out removed the cookie", (await t.send<{ cookies: unknown[] }>("Network.getCookies", { urls: [origin] })).cookies.length === 0);
    await t.waitFor(`window.__account.connected === true && window.__account.account === false`, "the connection to be a guest's again");

    await t.click("sign-in");
    await t.waitFor(`document.querySelector('.acc-panel')?.dataset.signedIn === '1'`, "the account overview after signing in with the backup");
    await t.idle();
    check("the backup passkey opens the same account", (await t.text("display-name")) === "Smoke Tester");
    const list = await t.eval<string[]>(`Array.from(document.querySelectorAll('[data-list="passkeys"] li')).map((li) => li.textContent)`);
    const inUse = list.filter((x) => x.includes("signed in with this one"));
    const other = list.filter((x) => !x.includes("signed in with this one"));
    check("the list marks the passkey in use (the backup) and offers to remove only the other", list.length === 2 && inUse.length === 1 && inUse[0].includes("backup key") && !inUse[0].includes("Remove") && other[0].includes("Remove"), list.join(" | "));
    await t.click("remove-passkey");
    await t.waitFor(`document.querySelectorAll('[data-list="passkeys"] li').length === 1`, "one passkey in the list");
    await t.idle();
    check("the lost passkey was removed", (await t.text("message")).includes("removed"));

    // --- the data export ------------------------------------------------------------------------------------------
    const exported = await t.eval<{ status: number; disposition: string; format: string; name: string; passkeys: number }>(
      `fetch(document.querySelector('[data-action="export"]').getAttribute('href')).then(async (r) => { const j = await r.json(); return { status: r.status, disposition: r.headers.get('content-disposition'), format: j.format, name: j.account.displayName, passkeys: j.passkeys.length }; })`,
    );
    check("the data export is a download with the account's data", exported.status === 200 && exported.disposition.includes("attachment") && exported.format === "cyberlane-account-export/1" && exported.name === "Smoke Tester" && exported.passkeys === 1);

    // --- the queue: a 1v1 against a bot, played by the server to the end ------------------------------------------
    await t.waitFor(`window.__account.account === true`, "the account's connection");
    await t.waitFor(`document.querySelector('[data-view="queue"]')`, "the queue controls");
    await t.type("queue-mode", "1v1");
    await t.click("queue-search");
    await t.waitFor(`document.querySelector('[data-text="queue-status"]')`, "the search status");
    check("the search is shown", (await t.text("queue-status")).startsWith("Searching 1v1"));
    await t.waitFor(`window.__account.start !== null`, "the match to start", 30000);
    const start = await t.eval<{ mode: string; roster: string[] }>(`window.__account.start`);
    check("a match was found: the account against a bot", start.mode === "1v1" && start.roster.includes("Smoke Tester") && start.roster.some((n) => n.endsWith(" bot")), start.roster.join(" vs "));
    const room = await t.eval<{ kind: string; ranked: boolean }>(`window.__account.room`);
    check("the room is the matchmaker's and ranked", room.kind === "queue" && room.ranked === true);
    await t.waitFor(`window.__account.result !== null`, "the result of the match", 300000);
    const result = await t.eval<{ outcome: string; ranked: boolean; tierAfter: string }>(`window.__account.result`);
    check("the match was played to the end and booked", (result.outcome === "win" || result.outcome === "loss") && result.ranked && result.tierAfter === "Unplaced", result.outcome);
    await t.waitFor(`document.querySelectorAll('[data-list="history"] li').length === 1`, "the match in the history");
    check("the overview shows the result and a tier, no number", (await t.text("match-result")).length > 0 && /1v1: Unplaced/.test(await t.eval<string>(`document.querySelector('[data-list="ratings"]').textContent`)));
    const stats = server.accounts?.store.stats();
    check("the server booked one match", stats?.matches === 1 && stats.accounts === 1);
    await t.screenshot(join(SHOTS, "account-03-after-match.png"));

    // --- deletion ---------------------------------------------------------------------------------------------------
    // Deleting asks for the passkey, like every sensitive action, however fresh the sign-in is: the page runs the
    // confirmation ceremony for exactly this action and sends the deletion with the confirmation it got.
    const verifiedBefore = server.accounts?.ceremonies.verifications ?? 0;
    await t.click("delete-account");
    await t.waitFor(`document.querySelector('[data-view="signed-out"]')`, "the signed-out view after deleting");
    check("the account is gone from the database", server.accounts?.store.stats().accounts === 0 && server.accounts?.store.stats().passkeys === 0);
    check("deleting asked for the passkey first (a confirmation for this one action), then went through", (server.accounts?.ceremonies.verifications ?? 0) === verifiedBefore + 1);
    await t.click("sign-in");
    await t.waitFor(`document.querySelector('[data-text="message"]')`, "the answer to signing in with the deleted account's passkey");
    check("the passkey of the deleted account opens nothing", (await t.text("message")).includes("does not open an account"));
    void second;

    // --- the console and the log ------------------------------------------------------------------------------------
    check("the console stayed clean", consoleProblems.length === 0, consoleProblems.join(" | ") || undefined);
    const all = logs.join("\n");
    check("the server's log names no address and no player", !all.includes("127.0.0.1") && !all.includes("Smoke Tester") && !all.includes(generated));

    mkdirSync(SHOTS, { recursive: true });
    writeFileSync(join(SHOTS, "account-smoke-report.json"), JSON.stringify({ date: new Date().toISOString().slice(0, 10), browser: `${product} (headless, virtual authenticator over the DevTools protocol)`, steps }, null, 2) + "\n");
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
