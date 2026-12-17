// The client side of sensitive actions: each one is confirmed through the confirmation ceremony that is bound to
// the account and to that action, carries the one-time confirmation it got, and is not sent at all if the
// confirmation fails. Never through a general sign-in. The server and the browser's passkey interface are stand-ins.
import assert from "node:assert/strict";
import { test } from "node:test";
import { addPasskey, deleteAccount, helloFields, removePasskey } from "../src/account/account.ts";
import { AccountApiFailure } from "../src/account/api.ts";

interface Call {
  path: string;
  body: unknown;
}

/** A stand-in server: answers by path, records every call. */
function standIn(answers: Record<string, (n: number) => { status: number; body: unknown }>): { calls: Call[]; dialogs: string[]; restore: () => void } {
  const calls: Call[] = [];
  const dialogs: string[] = [];
  const counts = new Map<string, number>();
  const realFetch = globalThis.fetch;
  globalThis.fetch = (async (input: unknown, init?: { body?: string }) => {
    const path = String(input);
    calls.push({ path, body: init?.body ? JSON.parse(init.body) : undefined });
    const n = (counts.get(path) ?? 0) + 1;
    counts.set(path, n);
    const a = answers[path]?.(n) ?? { status: 404, body: { error: "notFound" } };
    return new Response(JSON.stringify(a.body), { status: a.status, headers: { "content-type": "application/json" } });
  }) as typeof fetch;
  // The browser's passkey dialogs: whatever the options were, some passkey answers.
  const buf = (...n: number[]): ArrayBuffer => new Uint8Array(n).buffer;
  const credentials = {
    get: async () => {
      dialogs.push("get");
      return { id: "AQID", rawId: buf(1, 2, 3), type: "public-key", response: { clientDataJSON: buf(1), authenticatorData: buf(2), signature: buf(3), userHandle: null } };
    },
    create: async () => {
      dialogs.push("create");
      return { id: "BAUG", rawId: buf(4, 5, 6), type: "public-key", response: { clientDataJSON: buf(7), attestationObject: buf(8) } };
    },
  };
  const had = Object.getOwnPropertyDescriptor(globalThis.navigator, "credentials");
  Object.defineProperty(globalThis.navigator, "credentials", { value: credentials, configurable: true });
  return {
    calls,
    dialogs,
    restore: () => {
      globalThis.fetch = realFetch;
      if (had) Object.defineProperty(globalThis.navigator, "credentials", had);
      else delete (globalThis.navigator as unknown as { credentials?: unknown }).credentials;
    },
  };
}

const START = { status: 200, body: { flow: "flow-1", options: { challenge: "AQID", allowCredentials: [{ id: "AQID", type: "public-key" }] } } };
const CONFIRMED = { status: 200, body: { confirmation: "one-time-token", expiresIn: 120 } };

test("deleting: confirmed for exactly that action first, and the deletion carries the confirmation", async () => {
  const s = standIn({ "/api/confirm/options": () => START, "/api/confirm/verify": () => CONFIRMED, "/api/account/delete": () => ({ status: 200, body: {} }) });
  try {
    await deleteAccount();
    assert.deepEqual(
      s.calls.map((c) => c.path),
      ["/api/confirm/options", "/api/confirm/verify", "/api/account/delete"],
    );
    assert.deepEqual(s.calls[0].body, { action: "deleteAccount" });
    assert.deepEqual(s.calls[2].body, { confirm: "delete", confirmation: "one-time-token" });
    assert.deepEqual(s.dialogs, ["get"]);
  } finally {
    s.restore();
  }
});

test("a refused confirmation: the action is never sent, and no sign-in is attempted", async () => {
  const s = standIn({
    "/api/confirm/options": () => START,
    // The person picked the passkey of another account: the server refuses.
    "/api/confirm/verify": () => ({ status: 401, body: { error: "authFailed" } }),
    "/api/account/delete": () => ({ status: 200, body: {} }),
    "/api/passkeys/remove": () => ({ status: 200, body: {} }),
  });
  try {
    await assert.rejects(deleteAccount(), (err: unknown) => err instanceof AccountApiFailure && err.code === "authFailed");
    await assert.rejects(removePasskey("lost-one"), (err: unknown) => err instanceof AccountApiFailure && err.code === "authFailed");
    const paths = s.calls.map((c) => c.path);
    assert.deepEqual(paths, ["/api/confirm/options", "/api/confirm/verify", "/api/confirm/options", "/api/confirm/verify"]);
    assert.equal(paths.some((p) => p.startsWith("/api/login/")), false, "confirmation never goes through a general sign-in");
  } finally {
    s.restore();
  }
});

test("removing a passkey: the confirmation names the passkey; adding one: confirm with an old passkey, then create the new", async () => {
  const s = standIn({
    "/api/confirm/options": () => START,
    "/api/confirm/verify": () => CONFIRMED,
    "/api/passkeys/remove": () => ({ status: 200, body: { displayName: "Neo", passkeys: [] } }),
    "/api/passkeys/options": () => ({ status: 200, body: { flow: "flow-2", options: { challenge: "AQID", user: { id: "BAUG", name: "Neo", displayName: "Neo" } } } }),
    "/api/passkeys/verify": () => ({ status: 200, body: { displayName: "Neo" } }),
  });
  try {
    assert.equal((await removePasskey("lost-one")).displayName, "Neo");
    assert.deepEqual(s.calls[0].body, { action: "removePasskey", id: "lost-one" });
    assert.deepEqual(s.calls[2], { path: "/api/passkeys/remove", body: { id: "lost-one", confirmation: "one-time-token" } });

    s.calls.length = 0;
    s.dialogs.length = 0;
    await addPasskey("drawer");
    assert.deepEqual(
      s.calls.map((c) => c.path),
      ["/api/confirm/options", "/api/confirm/verify", "/api/passkeys/options", "/api/passkeys/verify"],
    );
    assert.deepEqual(s.calls[0].body, { action: "addPasskey" });
    assert.deepEqual(s.calls[2].body, { confirmation: "one-time-token" });
    assert.equal((s.calls[3].body as { label: string; flow: string }).label, "drawer");
    assert.deepEqual(s.dialogs, ["get", "create"], "two dialogs: an existing passkey confirms, then the new one is made");
  } finally {
    s.restore();
  }
});

test("the hello of a connection: a guest and a server without accounts make no request that can fail", async () => {
  const none = standIn({ "/api/session": () => ({ status: 200, body: { accounts: false, signedIn: false } }) });
  try {
    assert.deepEqual(await helloFields(), {});
    assert.deepEqual(none.calls.map((c) => c.path), ["/api/session"]);
  } finally {
    none.restore();
  }
  const guest = standIn({ "/api/session": () => ({ status: 200, body: { accounts: true, signedIn: false } }) });
  try {
    assert.deepEqual(await helloFields(), {});
    assert.deepEqual(guest.calls.map((c) => c.path), ["/api/session"], "no ticket is asked for, so nothing answers 401");
  } finally {
    guest.restore();
  }
  const account = standIn({ "/api/session": () => ({ status: 200, body: { accounts: true, signedIn: true } }), "/api/ticket": () => ({ status: 200, body: { ticket: "t-1", expiresIn: 60 } }) });
  try {
    assert.deepEqual(await helloFields(), { ticket: "t-1" });
  } finally {
    account.restore();
  }
});
