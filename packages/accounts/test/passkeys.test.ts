// Registration and sign-in against the software authenticator, and every way they must fail.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { AccountsOptions } from "../src/index.ts";
import { AccountError, AccountService } from "../src/index.ts";
import { confirmAction, SoftAuthenticator, strangerKey } from "./authenticator.ts";

const ORIGIN = "https://play.example.org";
const RP_ID = "example.org";

function setup(extra: Partial<AccountsOptions> = {}): { service: AccountService; clock: { now: number }; device: SoftAuthenticator } {
  const clock = { now: Date.UTC(2026, 10, 16, 12) };
  const service = new AccountService({ rpId: RP_ID, origins: [ORIGIN], clock: () => clock.now, ...extra });
  return { service, clock, device: new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID }) };
}

async function register(service: AccountService, device: SoftAuthenticator, caller = "c1"): Promise<{ token: string; name: string }> {
  const start = await service.registerOptions(caller);
  const done = await service.registerVerify(caller, start.flow, device.create(start.options));
  assert.ok(done.token);
  return { token: done.token, name: done.view.displayName };
}

async function login(service: AccountService, device: SoftAuthenticator, caller = "c1", current: string | null = null): Promise<string | null> {
  const start = await service.loginOptions(caller);
  const done = await service.loginVerify(caller, start.flow, device.get(start.options), current);
  return done.token;
}

async function code(p: Promise<unknown>): Promise<string> {
  try {
    await p;
  } catch (err) {
    if (err instanceof AccountError) return err.code;
    throw err;
  }
  return "ok";
}

function syncCode(fn: () => unknown): string {
  try {
    fn();
  } catch (err) {
    if (err instanceof AccountError) return err.code;
    throw err;
  }
  return "ok";
}

test("registration: an account from nothing but a passkey; the options ask for what the design says", async () => {
  const { service, device } = setup();
  const start = await service.registerOptions("c1");
  const o = start.options as { rp: { id: string; name: string }; user: { id: string; name: string }; attestation: string; authenticatorSelection: { residentKey: string }; excludeCredentials: unknown[]; challenge: string };
  assert.equal(o.rp.id, RP_ID);
  assert.equal(o.attestation, "none", "no attestation: the server does not learn the kind of authenticator");
  assert.equal(o.authenticatorSelection.residentKey, "required", "discoverable, so that sign-in needs no name");
  assert.ok(Buffer.from(o.challenge, "base64url").length >= 16);
  assert.equal(Buffer.from(o.user.id, "base64url").length, 16, "the user handle is 16 random bytes");
  assert.equal(service.store.stats().accounts, 0, "nothing is stored before the authenticator answered");

  const done = await service.registerVerify("c1", start.flow, device.create(start.options));
  assert.ok(done.token && done.token.length >= 40);
  assert.equal(done.view.displayName, o.user.name, "the generated name is the one the passkey was labelled with");
  assert.equal(done.view.nameChosen, false);
  assert.equal(done.view.passkeys.length, 1);
  assert.equal(done.view.passkeys[0].current, true);
  assert.equal(done.view.singlePasskey, true);
  assert.equal(done.view.ownership.length, 10, "the ten standard characters");
  assert.deepEqual(service.store.stats(), { accounts: 1, bots: 0, passkeys: 1, matches: 0, schema: 4 });

  // What the database holds for the passkey: the id, the public key, a counter, two dates. Nothing about a device.
  const columns = (service.store.db.prepare("PRAGMA table_info(passkey)").all() as { name: string }[]).map((c) => c.name);
  assert.deepEqual(columns, ["credential_id", "account_id", "public_key", "counter", "label", "created_at", "last_used_day"]);
  service.close();
});

test("sign-in: the passkey opens its account; a second sign-in on the same session renews it in place", async () => {
  const { service, device, clock } = setup();
  const { name } = await register(service, device);
  const token = await login(service, device);
  assert.ok(token);
  const s = service.require(token);
  assert.equal(service.view(s).displayName, name);
  clock.now += 20 * 60_000;
  const again = await login(service, device, "c1", token);
  assert.equal(again, null, "same account, live session: kept, no new token");
  // A sign-in, however recent, is no licence for a sensitive action: each one needs its own confirmation.
  assert.equal(await code(service.addPasskeyOptions(service.require(token), undefined)), "confirmationRequired");
  assert.deepEqual(Object.keys(service.view(service.require(token)).session), ["expiresIn"]);
  service.close();
});

test("refused: a response made for another origin (registration and sign-in)", async () => {
  const { service, device } = setup();
  const phish = new SoftAuthenticator({ origin: "https://play.example.org.evil.test", rpId: RP_ID });
  const start = await service.registerOptions("c1");
  assert.equal(await code(service.registerVerify("c1", start.flow, phish.create(start.options))), "registrationFailed");
  assert.equal(service.store.stats().accounts, 0);

  await register(service, device);
  device.origin = "https://evil.test";
  const l = await service.loginOptions("c1");
  assert.equal(await code(service.loginVerify("c1", l.flow, device.get(l.options), null)), "authFailed");
  // http instead of https on the right host is another origin too.
  device.origin = "http://play.example.org";
  const l2 = await service.loginOptions("c1");
  assert.equal(await code(service.loginVerify("c1", l2.flow, device.get(l2.options), null)), "authFailed");
  service.close();
});

test("refused: a response for another relying party", async () => {
  const { service, device } = setup();
  const other = new SoftAuthenticator({ origin: ORIGIN, rpId: "other.example" });
  const start = await service.registerOptions("c1");
  assert.equal(await code(service.registerVerify("c1", start.flow, other.create(start.options))), "registrationFailed");
  await register(service, device);
  device.rpId = "other.example";
  const l = await service.loginOptions("c1");
  assert.equal(await code(service.loginVerify("c1", l.flow, device.get(l.options), null)), "authFailed");
  service.close();
});

test("refused: a challenge used twice, a replayed response, an expired challenge", async () => {
  const { service, device, clock } = setup();
  await register(service, device);

  // The same ceremony handle a second time: its challenge was spent by the first use, good or bad.
  const l = await service.loginOptions("c1");
  const answer = device.get(l.options);
  assert.ok((await service.loginVerify("c1", l.flow, answer, null)).token);
  assert.equal(await code(service.loginVerify("c1", l.flow, answer, null)), "authFailed");

  // A recorded answer presented under a fresh ceremony: signed over the old challenge.
  const fresh = await service.loginOptions("c1");
  assert.equal(await code(service.loginVerify("c1", fresh.flow, answer, null)), "authFailed");
  // ... and that failed attempt spent the fresh challenge as well.
  assert.equal(await code(service.loginVerify("c1", fresh.flow, device.get(fresh.options), null)), "authFailed");

  // A registration ceremony's handle cannot be used to sign in, and the other way round.
  const reg = await service.registerOptions("c1");
  assert.equal(await code(service.loginVerify("c1", reg.flow, device.get(reg.options), null)), "authFailed");

  // Too late.
  const late = await service.loginOptions("c1");
  clock.now += 5 * 60_000 + 1;
  assert.equal(await code(service.loginVerify("c1", late.flow, device.get(late.options), null)), "authFailed");
  const lateReg = await service.registerOptions("c2");
  const lateAnswer = new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID }).create(lateReg.options);
  clock.now += 5 * 60_000 + 1;
  assert.equal(await code(service.registerVerify("c2", lateReg.flow, lateAnswer)), "registrationFailed");
  assert.equal(service.ceremonies.waiting, 0, "nothing is left waiting");
  service.close();
});

test("refused: a signature counter that went backwards (a cloned authenticator)", async () => {
  const { service } = setup();
  const device = new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID, counting: true });
  await register(service, device);
  await login(service, device);
  await login(service, device);
  const cred = Array.from(device.credentials.values())[0];
  assert.equal(service.store.passkey(Array.from(device.credentials.keys())[0])?.counter, 2);
  cred.signCount = 0; // the clone starts over
  const l = await service.loginOptions("c1");
  assert.equal(await code(service.loginVerify("c1", l.flow, device.get(l.options), null)), "authFailed");
  assert.equal(service.store.passkey(Array.from(device.credentials.keys())[0])?.counter, 2, "the stored counter is untouched");
  // The same counter again is refused as well.
  cred.signCount = 1;
  const l2 = await service.loginOptions("c1");
  assert.equal(await code(service.loginVerify("c1", l2.flow, device.get(l2.options), null)), "authFailed");
  service.close();
});

test("refused: a foreign key, an unknown credential, another account's handle; all look the same from outside", async () => {
  const { service, device } = setup();
  await register(service, device);
  const failures: string[] = [];

  // The right credential id, signed with a key that is not the registered one.
  const a = await service.loginOptions("c1");
  failures.push(await code(service.loginVerify("c1", a.flow, device.get(a.options, { signWith: strangerKey() }), null)));

  // A passkey the server has never seen.
  const stranger = new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID });
  const sr = await service.registerOptions("c9");
  stranger.create(sr.options); // made, never sent
  const b = await service.loginOptions("c1");
  failures.push(await code(service.loginVerify("c1", b.flow, stranger.get(b.options), null)));

  // A second account's passkey claiming to be the first account.
  const second = new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID });
  await register(service, second, "c2");
  const secondCred = Array.from(second.credentials.values())[0];
  secondCred.userHandle = Array.from(device.credentials.values())[0].userHandle;
  const c = await service.loginOptions("c1");
  failures.push(await code(service.loginVerify("c1", c.flow, second.get(c.options), null)));

  // Garbage.
  const d = await service.loginOptions("c1");
  failures.push(await code(service.loginVerify("c1", d.flow, { id: "x", rawId: "x", type: "public-key", response: {} }, null)));
  const e = await service.loginOptions("c1");
  failures.push(await code(service.loginVerify("c1", e.flow, "nonsense", null)));
  failures.push(await code(service.loginVerify("c1", "no-such-flow", device.get(e.options), null)));

  assert.deepEqual(failures, new Array(6).fill("authFailed"), "one answer for every failure: nothing tells whether an account exists");
  service.close();
});

test("refused: an authenticator without user verification when the operator requires it; accepted when preferred", async () => {
  const strict = setup({ userVerification: "required" });
  const weak = new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID, userVerified: false });
  const s = await strict.service.registerOptions("c1");
  assert.equal(await code(strict.service.registerVerify("c1", s.flow, weak.create(s.options))), "registrationFailed");
  strict.service.close();
  const lax = setup();
  const t = await lax.service.registerOptions("c1");
  assert.ok((await lax.service.registerVerify("c1", t.flow, weak.create(t.options))).token);
  lax.service.close();
});

test("sessions: a token ends after its lifetime, on sign-out, and never works on another server", async () => {
  const { service, device, clock } = setup();
  const { token } = await register(service, device);
  assert.equal(syncCode(() => service.require(token)), "ok");
  assert.equal(syncCode(() => service.require(token + "x")), "notSignedIn");
  assert.equal(syncCode(() => service.require(null)), "notSignedIn");
  const other = setup();
  assert.equal(syncCode(() => other.service.require(token)), "notSignedIn", "a token is bound to the server that issued it");
  other.service.close();

  clock.now += 12 * 3600_000 - 1000;
  assert.equal(syncCode(() => service.require(token)), "ok");
  clock.now += 1000;
  assert.equal(syncCode(() => service.require(token)), "notSignedIn", "expired");

  const again = await login(service, device);
  assert.ok(again);
  assert.ok(service.logout(again));
  assert.equal(syncCode(() => service.require(again)), "notSignedIn");
  service.close();
});

test("room tickets: valid once, for a minute, and only while the session lives", async () => {
  const { service, device, clock } = setup();
  const { token, name } = await register(service, device);
  const s = service.require(token);
  const t1 = service.ticket(s);
  assert.equal(t1.expiresIn, 60);
  const who = service.redeemTicket(t1.ticket);
  assert.equal(who?.displayName, name);
  assert.equal(service.redeemTicket(t1.ticket), null, "a ticket works once");
  assert.equal(service.redeemTicket("made-up"), null);

  const t2 = service.ticket(s);
  clock.now += 60_001;
  assert.equal(service.redeemTicket(t2.ticket), null, "expired");

  const t3 = service.ticket(s);
  service.logout(token);
  assert.equal(service.redeemTicket(t3.ticket), null, "the session it came from has ended");
  service.close();
});

test("a second passkey: added after a confirmation, usable for sign-in; a lost one can be removed, the last one cannot", async () => {
  const { service, device } = setup();
  const { token } = await register(service, device);
  const s = service.require(token);
  const backup = new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID });

  assert.equal(await code(service.addPasskeyOptions(s, undefined)), "confirmationRequired", "seconds after registering, the cookie alone still adds nothing");
  const add = await service.addPasskeyOptions(s, await confirmAction(service, s, device, "addPasskey"));
  assert.equal((add.options as { excludeCredentials: unknown[] }).excludeCredentials.length, 1, "the existing passkey is excluded");
  const view = await service.addPasskeyVerify(s, add.flow, backup.create(add.options), "key in the drawer");
  assert.equal(view.passkeys.length, 2);
  assert.equal(view.singlePasskey, false);
  assert.equal(view.passkeys.find((p) => !p.current)?.label, "key in the drawer");

  // The same authenticator answer cannot be booked twice, and a ceremony belongs to the session that started it.
  assert.equal(await code(service.addPasskeyVerify(s, add.flow, backup.create(add.options), "")), "registrationFailed");
  const thief = new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID });
  const { token: thiefToken } = await register(service, thief, "c2");
  const mine = await service.addPasskeyOptions(s, await confirmAction(service, s, device, "addPasskey"));
  assert.equal(await code(service.addPasskeyVerify(service.require(thiefToken), mine.flow, thief.create(mine.options), "")), "registrationFailed");
  assert.equal(service.store.passkeys(service.require(thiefToken).accountId).length, 1);

  // The backup signs in to the same account.
  const backupToken = await login(service, backup, "c3");
  assert.ok(backupToken);
  const bs = service.require(backupToken);
  assert.equal(bs.accountId, s.accountId);

  // From the backup's session the first passkey (the lost device) is removed; its sessions end with it.
  const firstId = Array.from(device.credentials.keys())[0];
  const backupId = Array.from(backup.credentials.keys())[0];
  const forBackup = await confirmAction(service, bs, backup, "removePasskey", backupId);
  assert.equal(syncCode(() => service.removePasskey(bs, backupId, forBackup)), "currentPasskey", "not the one this session uses");
  const forNobody = await confirmAction(service, bs, backup, "removePasskey", "someone-elses");
  assert.equal(syncCode(() => service.removePasskey(bs, "someone-elses", forNobody)), "unknownPasskey");
  const ts = service.require(thiefToken);
  const thiefs = await confirmAction(service, ts, thief, "removePasskey", firstId);
  assert.equal(syncCode(() => service.removePasskey(ts, firstId, thiefs)), "unknownPasskey", "another account cannot remove it, confirmed or not");
  assert.equal(syncCode(() => service.removePasskey(bs, firstId, undefined)), "confirmationRequired");
  const removed = service.removePasskey(bs, firstId, await confirmAction(service, bs, backup, "removePasskey", firstId));
  assert.equal(removed.view.passkeys.length, 1);
  assert.equal(removed.ended.length, 1, "the session opened with the removed passkey ended");
  assert.equal(syncCode(() => service.require(token)), "notSignedIn");
  const l = await service.loginOptions("c1");
  assert.equal(await code(service.loginVerify("c1", l.flow, device.get(l.options), null)), "authFailed", "the removed passkey opens nothing");

  // One passkey left: it cannot be removed by any path.
  assert.equal(service.store.removePasskey(bs.accountId, backupId), "last");
  service.close();
});

test("limits: registrations per caller and per server, sign-in attempts per caller; closed registration", async () => {
  const { service, clock } = setup({ limits: { register: { limit: 2, windowMs: 3600_000 }, registerGlobal: { limit: 3, windowMs: 3600_000 }, login: { limit: 6, windowMs: 300_000 } } });
  const make = async (caller: string): Promise<string> => {
    const start = await service.registerOptions(caller);
    return code(service.registerVerify(caller, start.flow, new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID }).create(start.options)));
  };
  assert.equal(await make("a"), "ok");
  // A failed ceremony does not use up a registration.
  const bad = await service.registerOptions("a");
  assert.equal(await code(service.registerVerify("a", bad.flow, new SoftAuthenticator({ origin: "https://evil.test", rpId: RP_ID }).create(bad.options))), "registrationFailed");
  assert.equal(await make("a"), "ok");
  assert.equal(await make("a"), "rateLimited", "third account from one caller within the hour");
  assert.equal(await make("b"), "ok");
  assert.equal(await make("c"), "rateLimited", "fourth account on the server within the hour");
  assert.equal(service.store.stats().accounts, 3);

  // Sign-in ceremonies: six starts or finishes per five minutes for caller "z".
  for (let i = 0; i < 6; i++) await service.loginOptions("z");
  let retry = 0;
  try {
    await service.loginOptions("z");
  } catch (err) {
    assert.ok(err instanceof AccountError);
    assert.equal(err.code, "rateLimited");
    retry = err.retryAfter ?? 0;
  }
  assert.ok(retry > 0 && retry <= 300);
  clock.now += 300_001;
  assert.equal(await code(service.loginOptions("z")), "ok", "the window passed");
  service.close();

  const closed = setup({ registration: "closed" });
  assert.equal(await code(closed.service.registerOptions("a")), "registrationClosed");
  closed.service.close();
});

test("configuration: unsafe origins and relying-party ids are refused at start", () => {
  const bad = (rpId: string, origins: string[]): void => {
    assert.throws(() => new AccountService({ rpId, origins }), Error, `${rpId} ${origins.join(",")}`);
  };
  bad("example.org", ["http://play.example.org"]); // no https
  bad("example.org", ["https://example.com"]); // outside the relying party
  bad("example.org", ["https://notexample.org"]);
  bad("example.org", ["https://play.example.org/path"]);
  bad("example.org", []);
  bad("127.0.0.1", ["http://127.0.0.1:8787"]); // passkeys cannot be bound to an address
  bad("Example.org", ["https://example.org"]);
  const ok = new AccountService({ rpId: "localhost", origins: ["http://localhost:8787"] });
  ok.close();
  const sub = new AccountService({ rpId: "example.org", origins: ["https://example.org", "https://play.example.org:8443"] });
  sub.close();
});
