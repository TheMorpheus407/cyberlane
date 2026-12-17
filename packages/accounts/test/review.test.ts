// Regression tests of the hardening of sessions, sign-ins and bookings (docs/accounts.md, section 13). Each one
// restages the attack or the mishap it guards against, at the level of the account service.
import assert from "node:assert/strict";
import { existsSync, mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";
import type { AccountsOptions, MatchReport } from "../src/index.ts";
import { AccountError, AccountService, AccountStore, appendErasure, erasureHash, newAccountId, openDatabase, STANDARD_CHARACTERS } from "../src/index.ts";
import { confirmAction, SoftAuthenticator } from "./authenticator.ts";

const ORIGIN = "https://play.example.org";
const RP_ID = "example.org";

function setup(extra: Partial<AccountsOptions> = {}): { service: AccountService; clock: { now: number } } {
  const clock = { now: Date.UTC(2026, 10, 16, 12) };
  return { service: new AccountService({ rpId: RP_ID, origins: [ORIGIN], clock: () => clock.now, ...extra }), clock };
}

function device(counting = false): SoftAuthenticator {
  return new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID, counting });
}

async function register(service: AccountService, d: SoftAuthenticator, caller = "c1"): Promise<string> {
  const start = await service.registerOptions(caller);
  const done = await service.registerVerify(caller, start.flow, d.create(start.options));
  return done.token as string;
}

async function code(p: Promise<unknown> | (() => unknown)): Promise<string> {
  try {
    await (typeof p === "function" ? p() : p);
  } catch (err) {
    if (err instanceof AccountError) return err.code;
    throw err;
  }
  return "ok";
}

test("a session that was revoked while a request waited can do nothing any more", async () => {
  const { service } = setup();
  const owner = device();
  const token = await register(service, owner);
  // What a request holds after it resolved its cookie: the session object.
  const held = service.require(token);
  const accountId = held.accountId;
  const attacker = device();
  const add = await service.addPasskeyOptions(held, await confirmAction(service, held, owner, "addPasskey"));
  const answer = attacker.create(add.options);

  // The owner signs out. The request that was already under way finishes afterwards.
  service.logout(token);
  assert.equal(await code(service.addPasskeyVerify(held, add.flow, answer, "")), "notSignedIn");
  assert.equal(service.store.passkeys(accountId).length, 1, "no passkey was added");
  // Every other action of the dead session is refused as well.
  assert.equal(await code(service.addPasskeyOptions(held, "any")), "notSignedIn");
  assert.equal(await code(() => service.deleteAccount(held, "any")), "notSignedIn");
  assert.ok(service.store.account(accountId), "the account is still there");
  assert.equal(await code(() => service.setName(held, "Mallory")), "notSignedIn");
  assert.equal(await code(() => service.ticket(held)), "notSignedIn");
  assert.equal(await code(() => service.exportData(held)), "notSignedIn");
  assert.equal(await code(() => service.view(held)), "notSignedIn");
  assert.equal(await code(() => service.setPasskeyLabel(held, Array.from(owner.credentials.keys())[0], "x")), "notSignedIn");
  assert.equal(await code(() => service.removePasskey(held, "whatever", "any")), "notSignedIn");

  // The revocation can also fall into the middle of the verification itself.
  const l = await service.loginOptions("c1");
  const token3 = (await service.loginVerify("c1", l.flow, owner.get(l.options), null)).token as string;
  const held3 = service.require(token3);
  const add3 = await service.addPasskeyOptions(held3, await confirmAction(service, held3, owner, "addPasskey"));
  const pending = service.addPasskeyVerify(held3, add3.flow, attacker.create(add3.options), "");
  service.logout(token3); // while the library is verifying
  assert.equal(await code(pending), "notSignedIn");
  assert.equal(service.store.passkeys(accountId).length, 1);

  // A ceremony started by a session dies with the session: a new session of the same account cannot finish it.
  const l4 = await service.loginOptions("c1");
  const token4 = (await service.loginVerify("c1", l4.flow, owner.get(l4.options), null)).token as string;
  const add4 = await service.addPasskeyOptions(service.require(token4), await confirmAction(service, service.require(token4), owner, "addPasskey"));
  assert.equal(service.ceremonies.waiting, 1);
  service.logout(token4);
  assert.equal(service.ceremonies.waiting, 0, "the pending ceremony was dropped with its session");
  const l5 = await service.loginOptions("c1");
  const token5 = (await service.loginVerify("c1", l5.flow, owner.get(l5.options), null)).token as string;
  assert.equal(await code(service.addPasskeyVerify(service.require(token5), add4.flow, attacker.create(add4.options), "")), "registrationFailed");
  assert.equal(service.store.passkeys(accountId).length, 1);

  // A session that has run out of time is as dead as a revoked one, even while its freshness window is open.
  const short = setup({ sessions: { sessionTtlMs: 60_000 } });
  const t = await register(short.service, device());
  const s = short.service.require(t);
  short.clock.now += 61_000;
  assert.equal(await code(short.service.addPasskeyOptions(s, "any")), "notSignedIn");
  assert.equal(await code(() => short.service.deleteAccount(s, "any")), "notSignedIn");
  short.service.close();
  service.close();
});

test("two sign-ins with the same counter at the same time: one is refused; a removed passkey cannot finish a sign-in", async () => {
  const { service } = setup();
  const d = device(true);
  await register(service, d);
  const id = Array.from(d.credentials.keys())[0];
  const cred = d.credentials.get(id) as { signCount: number };
  const l0 = await service.loginOptions("c1");
  await service.loginVerify("c1", l0.flow, d.get(l0.options), null);
  assert.equal(service.store.passkey(id)?.counter, 1);

  // The authenticator and its clone answer two different challenges, both with counter 2.
  const a = await service.loginOptions("c1");
  const b = await service.loginOptions("c1");
  const answerA = d.get(a.options);
  cred.signCount = 1;
  const answerB = d.get(b.options);
  const results = await Promise.all([code(service.loginVerify("c1", a.flow, answerA, null)), code(service.loginVerify("c2", b.flow, answerB, null))]);
  assert.deepEqual(results.sort(), ["authFailed", "ok"], "the duplicate counter is noticed although the two verifications overlapped");
  assert.equal(service.store.passkey(id)?.counter, 2);

  // An older counter that finishes last never moves the stored counter backwards.
  const c = await service.loginOptions("c1");
  const e = await service.loginOptions("c1");
  cred.signCount = 2;
  const low = d.get(c.options); // counter 3
  cred.signCount = 8;
  const high = d.get(e.options); // counter 9
  const [rHigh, rLow] = await Promise.all([code(service.loginVerify("c1", e.flow, high, null)), code(service.loginVerify("c2", c.flow, low, null))]);
  assert.equal(rHigh, "ok");
  assert.equal(service.store.passkey(id)?.counter, 9, `the stored counter is the highest seen (the lower one: ${rLow})`);
  service.close();
});

test("a passkey removed during the verification of its sign-in opens nothing", async () => {
  const { service } = setup();
  const first = device();
  const token = await register(service, first);
  const s = service.require(token);
  const second = device();
  const add = await service.addPasskeyOptions(s, await confirmAction(service, s, first, "addPasskey"));
  await service.addPasskeyVerify(s, add.flow, second.create(add.options), "backup");
  const secondId = Array.from(second.credentials.keys())[0];

  // The owner has confirmed the removal; the confirmation is in hand before the sign-in below starts.
  const removal = await confirmAction(service, s, first, "removePasskey", secondId);
  const l = await service.loginOptions("c1");
  const pending = service.loginVerify("c2", l.flow, second.get(l.options), null);
  // While the library verifies the signature, the owner removes that passkey.
  assert.equal(service.removePasskey(s, secondId, removal).view.passkeys.length, 1);
  assert.equal(await code(pending), "authFailed");
  assert.equal(service.sessions.size, 1, "no session was opened for the removed passkey");

  // The same with the whole account gone.
  const deletion = await confirmAction(service, s, first, "deleteAccount");
  const l2 = await service.loginOptions("c1");
  const pending2 = service.loginVerify("c2", l2.flow, first.get(l2.options), null);
  service.deleteAccount(s, deletion);
  assert.equal(await code(pending2), "authFailed");
  assert.equal(service.sessions.size, 0);
  service.close();
});

test("re-confirmation is bound to the account that asked; another account's passkey confirms nothing and switches nothing", async () => {
  const { service, clock } = setup();
  const a = device();
  const b = device();
  const tokenA = await register(service, a, "ca");
  await register(service, b, "cb");
  const sA = service.require(tokenA);
  const idA = sA.accountId;
  const idB = service.store.passkey(Array.from(b.credentials.keys())[0])?.accountId as string;
  clock.now += 60_000;
  assert.equal(await code(() => service.deleteAccount(sA, undefined)), "confirmationRequired");

  // The person picks account B's passkey in the browser's dialog.
  const start = await service.confirmOptions(sA, "deleteAccount", undefined);
  assert.deepEqual((start.options as { allowCredentials: { id: string }[] }).allowCredentials.map((c) => c.id), Array.from(a.credentials.keys()), "the browser is told which passkeys count");
  assert.equal(await code(service.confirmVerify(sA, start.flow, b.get(start.options))), "authFailed");
  assert.equal(service.require(tokenA).accountId, idA, "the session is still account A's");
  assert.ok(service.store.account(idB), "account B is untouched");
  assert.equal(await code(service.confirmVerify(sA, start.flow, a.get(start.options))), "authFailed", "the ceremony was spent");

  // A confirmation ceremony cannot be finished as a sign-in, nor a sign-in ceremony as a confirmation.
  const c2 = await service.confirmOptions(sA, "deleteAccount", undefined);
  assert.equal(await code(service.loginVerify("ca", c2.flow, a.get(c2.options), tokenA)), "authFailed");
  const l = await service.loginOptions("ca");
  assert.equal(await code(service.confirmVerify(sA, l.flow, a.get(l.options))), "authFailed");
  // Another session cannot finish this session's confirmation, even one of the same account.
  const l2 = await service.loginOptions("ca");
  const other = (await service.loginVerify("ca", l2.flow, a.get(l2.options), null)).token as string;
  const c3 = await service.confirmOptions(sA, "deleteAccount", undefined);
  assert.equal(await code(service.confirmVerify(service.require(other), c3.flow, a.get(c3.options))), "authFailed");

  // With the account's own passkey it confirms, and the action goes through.
  service.deleteAccount(sA, await confirmAction(service, sA, a, "deleteAccount"));
  assert.equal(service.store.account(idA), null);
  assert.ok(service.store.account(idB));
  service.close();
});

function report(id: string, seats: [string, "A" | "B", boolean?][], winner: "A" | "B" | null, outcome: "finished" | "aborted"): MatchReport {
  return {
    id,
    mode: "2v2",
    level: "full",
    map: "backstreet",
    ranked: true,
    outcome,
    winner,
    endedAt: Date.UTC(2026, 10, 16, 12),
    durationSeconds: 600,
    seats: seats.map(([accountId, team, left], seat) => ({ seat, team, accountId, isBot: accountId.startsWith("bot:"), left: left === true, rating: { mu: 25, sigma: 25 / 3 } })),
  };
}

test("a participant deleted before the booking does not cancel the others' result", () => {
  const NOW = Date.UTC(2026, 10, 16, 12);
  const store = new AccountStore(openDatabase(":memory:"));
  const add = (): string => {
    const id = newAccountId();
    store.createAccount({ id, displayName: `P${id.slice(0, 6)}`, passkey: { credentialId: `c-${id}`, publicKey: new Uint8Array([1]), counter: 0 }, standardCharacters: STANDARD_CHARACTERS, now: NOW });
    return id;
  };
  const stays = add();
  const partner = add();
  const gone = add();
  const bot = store.ensureBot("laner", NOW);
  store.deleteAccount(gone, NOW);

  // A finished match: the deleted account sat on the losing team.
  const changes = store.recordMatch(report("m1", [[stays, "A"], [partner, "A"], [gone, "B", true], [bot, "B"]], "A", "finished"));
  assert.ok(changes, "the match was booked");
  assert.ok((changes.get(stays)?.after.mu ?? 0) > 25);
  assert.equal(store.rating(stays, "2v2", "full").matches, 1);
  assert.equal(store.rating(partner, "2v2", "full").wins, 1);
  assert.ok(store.rating(bot, "2v2", "full").mu < 25, "the bot next to the deleted account is rated on the match as it was made");
  assert.equal(changes.has(gone), false, "no change is reported for an account that does not exist");
  const seat = store.db.prepare("SELECT account_id, is_bot, result, left_early, mu_before, mu_after FROM match_player WHERE match_id = 'm1' AND seat = 2").get() as Record<string, unknown>;
  assert.deepEqual({ ...seat }, { account_id: null, is_bot: 0, result: "loss", left_early: 1, mu_before: null, mu_after: null });
  assert.equal((store.db.prepare("SELECT COUNT(*) AS n FROM rating WHERE account_id = ?").get(gone) as { n: number }).n, 0, "the erased account was not brought back");
  assert.equal(store.account(gone), null);
  assert.equal(store.history(stays, 5).length, 1);

  // An aborted match in which the one who stayed had left too: the leaver is still rated, the row is written.
  const ab = store.recordMatch(report("m2", [[stays, "A", true], [bot, "A"], [gone, "B", true], [bot, "B"]], null, "aborted"));
  assert.ok(ab);
  assert.equal(ab.get(stays)?.result, "loss");
  assert.equal((store.db.prepare("SELECT COUNT(*) AS n FROM match_player WHERE match_id = 'm2'").get() as { n: number }).n, 4);
  assert.equal((store.db.prepare("SELECT account_id FROM match_player WHERE match_id = 'm2' AND seat = 2").get() as { account_id: string | null }).account_id, null);
  // A match of nothing but deleted accounts is still a row in the history, and still booked once.
  const gone2 = add();
  store.deleteAccount(gone2, NOW);
  assert.ok(store.recordMatch(report("m3", [[gone, "A"], [gone2, "B"]], "A", "finished")));
  assert.equal(store.recordMatch(report("m3", [[gone, "A"], [gone2, "B"]], "A", "finished")), null);
  store.db.close();
});

test("an unknown passkey costs the server the same signature check as a known one", async () => {
  const { service } = setup();
  const known = device();
  await register(service, known);
  const stranger = device();
  stranger.create((await service.registerOptions("c9")).options); // never sent to the server
  const before = service.ceremonies.verifications;
  assert.equal(typeof before, "number");

  const a = await service.loginOptions("c1");
  assert.equal(await code(service.loginVerify("c1", a.flow, stranger.get(a.options), null)), "authFailed");
  assert.equal(service.ceremonies.verifications, before + 1, "the unknown passkey's answer went through a signature verification too");

  const b = await service.loginOptions("c1");
  assert.equal(await code(service.loginVerify("c1", b.flow, known.get(b.options), null)), "ok");
  assert.equal(service.ceremonies.verifications, before + 2);

  // A passkey presented for another account is verified before it is refused, like any other.
  const second = device();
  await register(service, second, "c2");
  (Array.from(second.credentials.values())[0] as { userHandle: Buffer }).userHandle = Array.from(known.credentials.values())[0].userHandle;
  const beforeC = service.ceremonies.verifications;
  const c = await service.loginOptions("c1");
  assert.equal(await code(service.loginVerify("c1", c.flow, second.get(c.options), null)), "authFailed");
  assert.equal(service.ceremonies.verifications, beforeC + 1);
  service.close();
});

test("attestation with a certificate chain is refused before any certificate is looked at, and nothing is fetched", async () => {
  const { service } = setup();
  const realFetch = globalThis.fetch;
  const fetched: string[] = [];
  globalThis.fetch = ((input: unknown) => {
    fetched.push(String(input));
    return Promise.reject(new Error("no network in this test"));
  }) as typeof fetch;
  try {
    for (const kind of ["packed-x5c", "fido-u2f"] as const) {
      const before = service.ceremonies.verifications;
      assert.equal(typeof before, "number");
      const start = await service.registerOptions("c1");
      assert.equal(await code(service.registerVerify("c1", start.flow, device().create(start.options, kind))), "registrationFailed", kind);
      assert.equal(service.ceremonies.verifications, before, `${kind}: the library's verifier was not started`);
    }
    assert.equal(service.store.stats().accounts, 0);
    // A statement that is not even CBOR is refused the same way.
    const junk = await service.registerOptions("c1");
    const broken = device().create(junk.options) as { response: { attestationObject: string } };
    broken.response.attestationObject = "AAAA";
    assert.equal(await code(service.registerVerify("c1", junk.flow, broken)), "registrationFailed");

    // What a browser may pass through although "none" was asked for: a packed statement signed by the new key
    // itself. It carries no certificate, needs no network, and is accepted.
    const self = await service.registerOptions("c1");
    assert.equal(await code(service.registerVerify("c1", self.flow, device().create(self.options, "packed-self"))), "ok");
    const none = await service.registerOptions("c1");
    assert.equal(await code(service.registerVerify("c1", none.flow, device().create(none.options))), "ok");
    // The same rule holds for a further passkey of an existing account.
    const d = device();
    const token = await register(service, d, "c3");
    const add = await service.addPasskeyOptions(service.require(token), await confirmAction(service, service.require(token), d, "addPasskey"));
    assert.equal(await code(service.addPasskeyVerify(service.require(token), add.flow, device().create(add.options, "packed-x5c"), "")), "registrationFailed");
    assert.deepEqual(fetched, [], "no request left the process");
  } finally {
    globalThis.fetch = realFetch;
    service.close();
  }
});

test("the erasure journal is written through to the disk, line by line", () => {
  const dir = mkdtempSync(join(tmpdir(), "cyberlane-journal-"));
  try {
    const journal = join(dir, "accounts.db.erasures");
    const synced: string[] = [];
    appendErasure(journal, "account-one", 1_000_000, (what) => synced.push(what));
    appendErasure(journal, "account-two", 2_000_000, (what) => synced.push(what));
    assert.deepEqual(synced, ["file", "directory", "file"], "every line is synced; the directory entry once, when the file is new");
    assert.ok(existsSync(journal));
    assert.equal(readFileSync(journal, "utf8"), `1000 ${erasureHash("account-one")}\n2000 ${erasureHash("account-two")}\n`);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
