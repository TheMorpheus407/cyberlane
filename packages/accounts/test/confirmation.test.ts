// A sensitive action (adding a passkey, removing one, deleting the account) needs a confirmation of its own, every
// time: a passkey ceremony bound to the session, the account and that one action. There is no window after a
// sign-in in which the session cookie alone is enough.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { AccountSession } from "../src/index.ts";
import { AccountError, AccountService } from "../src/index.ts";
import { confirmAction, SoftAuthenticator } from "./authenticator.ts";

const ORIGIN = "https://play.example.org";
const RP_ID = "example.org";

async function setup(): Promise<{ service: AccountService; clock: { now: number }; device: SoftAuthenticator; token: string; s: AccountSession }> {
  const clock = { now: Date.UTC(2026, 10, 17, 12) };
  const service = new AccountService({ rpId: RP_ID, origins: [ORIGIN], clock: () => clock.now });
  const device = new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID });
  const start = await service.registerOptions("c1");
  const token = (await service.registerVerify("c1", start.flow, device.create(start.options))).token as string;
  return { service, clock, device, token, s: service.require(token) };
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

test("a session, however fresh, does none of the three actions without a confirmation", async () => {
  const { service, s, device } = await setup();
  const own = Array.from(device.credentials.keys())[0];
  // Registered a moment ago: under the old ten-minute window all of this would have gone through.
  for (const bad of [undefined, null, "", "made-up", 42, "x".repeat(200)]) {
    assert.equal(await code(service.addPasskeyOptions(s, bad)), "confirmationRequired");
    assert.equal(await code(() => service.removePasskey(s, own, bad)), "confirmationRequired");
    assert.equal(await code(() => service.deleteAccount(s, bad)), "confirmationRequired");
  }
  assert.equal(service.store.stats().accounts, 1);
  assert.equal(service.store.stats().passkeys, 1);
  // Actions that are not sensitive need none.
  assert.equal(await code(() => service.setName(s, "Trinity")), "ok");
  assert.equal(await code(() => service.ticket(s)), "ok");
  assert.equal(await code(() => service.exportData(s)), "ok");
  service.close();
});

test("a confirmation works once, for the action it was made for, from the session that made it, for two minutes", async () => {
  const { service, s, device, clock } = await setup();
  const backup = new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID });

  // Once: one confirmation starts one passkey ceremony; the second start needs a new one.
  const c1 = await confirmAction(service, s, device, "addPasskey");
  const add = await service.addPasskeyOptions(s, c1);
  assert.equal(await code(service.addPasskeyOptions(s, c1)), "confirmationRequired", "used");
  const view = await service.addPasskeyVerify(s, add.flow, backup.create(add.options), "backup");
  assert.equal(view.passkeys.length, 2);
  const backupId = Array.from(backup.credentials.keys())[0];

  // For its action: a confirmation for adding a passkey deletes nothing and removes nothing ...
  const c2 = await confirmAction(service, s, device, "addPasskey");
  assert.equal(await code(() => service.deleteAccount(s, c2)), "confirmationRequired");
  // ... and the attempt spent it: it does not add a passkey afterwards either.
  assert.equal(await code(service.addPasskeyOptions(s, c2)), "confirmationRequired");
  const c3 = await confirmAction(service, s, device, "deleteAccount");
  assert.equal(await code(() => service.removePasskey(s, backupId, c3)), "confirmationRequired");
  assert.equal(service.store.stats().accounts, 1);

  // For its target: confirming the removal of one passkey does not remove another.
  const third = new SoftAuthenticator({ origin: ORIGIN, rpId: RP_ID });
  const add3 = await service.addPasskeyOptions(s, await confirmAction(service, s, device, "addPasskey"));
  await service.addPasskeyVerify(s, add3.flow, third.create(add3.options), "third");
  const thirdId = Array.from(third.credentials.keys())[0];
  const forThird = await confirmAction(service, s, device, "removePasskey", thirdId);
  assert.equal(await code(() => service.removePasskey(s, backupId, forThird)), "confirmationRequired");
  assert.equal(service.store.passkeys(s.accountId).length, 3);

  // From its session: another session of the same account cannot use it, and neither can it use the other's.
  const l = await service.loginOptions("c2");
  const otherToken = (await service.loginVerify("c2", l.flow, backup.get(l.options), null)).token as string;
  const other = service.require(otherToken);
  const mine = await confirmAction(service, s, device, "removePasskey", thirdId);
  assert.equal(await code(() => service.removePasskey(other, thirdId, mine)), "confirmationRequired");
  assert.equal(await code(() => service.removePasskey(s, thirdId, mine)), "confirmationRequired", "and that attempt spent it");

  // For two minutes.
  const late = await confirmAction(service, s, device, "removePasskey", thirdId);
  clock.now += 120_001;
  assert.equal(await code(() => service.removePasskey(s, thirdId, late)), "confirmationRequired");
  const inTime = await confirmAction(service, s, device, "removePasskey", thirdId);
  clock.now += 119_000;
  assert.equal(await code(() => service.removePasskey(s, thirdId, inTime)), "ok");
  assert.equal(service.store.passkeys(s.accountId).length, 2);

  // A confirmation ends with its session.
  const doomed = await confirmAction(service, other, backup, "deleteAccount");
  service.logout(otherToken);
  assert.equal(await code(() => service.deleteAccount(other, doomed)), "notSignedIn");
  assert.equal(service.store.stats().accounts, 1);

  // Any passkey of the account may confirm (here the backup confirms from the first session), none of another.
  assert.equal(await code(() => service.deleteAccount(s, undefined)), "confirmationRequired");
  const byBackup = await confirmAction(service, s, backup, "deleteAccount");
  service.deleteAccount(s, byBackup);
  assert.equal(service.store.stats().accounts, 0);
  service.close();
});

test("what can be confirmed is a closed list, and a removal names its passkey", async () => {
  const { service, s } = await setup();
  for (const action of ["rename", "", "login", undefined, null, 7, "deleteaccount", "__proto__"]) assert.equal(await code(service.confirmOptions(s, action, undefined)), "badRequest", String(action));
  assert.equal(await code(service.confirmOptions(s, "removePasskey", undefined)), "badRequest", "which passkey?");
  assert.equal(await code(service.confirmOptions(s, "removePasskey", 5)), "badRequest");
  assert.equal(await code(service.confirmOptions(s, "deleteAccount", "some-id")), "badRequest", "a deletion has no target");
  assert.equal(await code(service.confirmOptions(s, "addPasskey", "some-id")), "badRequest");
  assert.equal(service.ceremonies.waiting, 0, "nothing was started");
  service.close();
});
