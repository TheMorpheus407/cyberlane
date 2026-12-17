// The parts of the account module that need no browser: the byte conversions around the passkey ceremonies and the
// folding of queue and party messages into one state.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { ClientMessage } from "@cyberlane/protocol";
import { Matchmaking, resultText } from "../src/account/matchmaking.ts";
import { assertionToJSON, base64urlFromBytes, bytesFromBase64url, creationOptionsFromJSON, registrationToJSON, requestOptionsFromJSON } from "../src/account/webauthn.ts";

const bytes = (...n: number[]): ArrayBuffer => new Uint8Array(n).buffer;

test("base64url: bytes to text and back, without padding and without + or /", () => {
  for (const sample of [[], [0], [255], [251, 255, 190], [1, 2, 3, 4, 5], Array.from({ length: 64 }, (_, i) => (i * 37) % 256)]) {
    const text = base64urlFromBytes(new Uint8Array(sample).buffer);
    assert.match(text, /^[A-Za-z0-9_-]*$/);
    assert.deepEqual(Array.from(new Uint8Array(bytesFromBase64url(text))), sample);
    assert.equal(text, Buffer.from(sample).toString("base64url"));
  }
  // A view into a larger buffer converts only its own bytes.
  const big = new Uint8Array([9, 9, 1, 2, 3, 9]);
  assert.equal(base64urlFromBytes(big.subarray(2, 5)), Buffer.from([1, 2, 3]).toString("base64url"));
});

test("options from the server become what navigator.credentials wants", () => {
  const creation = creationOptionsFromJSON({
    challenge: "AQID",
    rp: { id: "example.org", name: "Cyberlane" },
    user: { id: "BAUG", name: "QuietRelay0001", displayName: "QuietRelay0001" },
    pubKeyCredParams: [{ type: "public-key", alg: -7 }],
    excludeCredentials: [{ id: "BwgJ", type: "public-key" }],
    attestation: "none",
  });
  assert.deepEqual(Array.from(new Uint8Array(creation.challenge as ArrayBuffer)), [1, 2, 3]);
  assert.deepEqual(Array.from(new Uint8Array(creation.user.id as ArrayBuffer)), [4, 5, 6]);
  assert.equal(creation.user.name, "QuietRelay0001");
  assert.deepEqual(Array.from(new Uint8Array(creation.excludeCredentials?.[0].id as ArrayBuffer)), [7, 8, 9]);
  assert.equal(creation.rp.id, "example.org");
  assert.equal(creation.attestation, "none");

  const request = requestOptionsFromJSON({ challenge: "AQID", rpId: "example.org", userVerification: "preferred" });
  assert.deepEqual(Array.from(new Uint8Array(request.challenge as ArrayBuffer)), [1, 2, 3]);
  assert.deepEqual(request.allowCredentials, [], "no credential list: the authenticator offers what it holds");
  assert.equal(request.rpId, "example.org");
});

test("the authenticator's answers become the JSON the server verifies", () => {
  const reg = registrationToJSON({ id: "AQID", rawId: bytes(1, 2, 3), type: "public-key", authenticatorAttachment: "platform", response: { clientDataJSON: bytes(10), attestationObject: bytes(20, 21) }, getClientExtensionResults: () => ({}) });
  assert.deepEqual(reg, { id: "AQID", rawId: "AQID", type: "public-key", authenticatorAttachment: "platform", clientExtensionResults: {}, response: { clientDataJSON: "Cg", attestationObject: "FBU" } });
  const auth = assertionToJSON({ id: "AQID", rawId: bytes(1, 2, 3), type: "public-key", response: { clientDataJSON: bytes(10), authenticatorData: bytes(30), signature: bytes(40, 41), userHandle: bytes(4, 5, 6) } });
  assert.deepEqual(auth.response, { clientDataJSON: "Cg", authenticatorData: "Hg", signature: "KCk", userHandle: "BAUG" });
  const noHandle = assertionToJSON({ id: "AQID", rawId: bytes(1, 2, 3), type: "public-key", response: { clientDataJSON: bytes(10), authenticatorData: bytes(30), signature: bytes(40), userHandle: null } });
  assert.equal("userHandle" in (noHandle.response as object), false);
});

test("matchmaking: the server's messages fold into one state, the controls send the right messages", () => {
  const sent: ClientMessage[] = [];
  const m = new Matchmaking((msg) => sent.push(msg));
  let changes = 0;
  m.onChange(() => changes++);

  assert.equal(m.handle({ t: "welcome", v: 2, token: "t", name: "Neo", modes: [], account: true }), false);
  assert.equal(m.state.account, true);
  m.createParty();
  assert.equal(m.handle({ t: "party", party: { code: "ABCDEF", members: [{ name: "Neo", leader: true }], isLeader: true } }), true);
  assert.equal(m.state.party?.code, "ABCDEF");
  m.joinParty(" abcdef ");
  m.search("2v2");
  assert.equal(m.handle({ t: "queue", queue: { mode: "2v2", waited: 3, waiting: 2, botsAfter: 20 } }), true);
  assert.equal(m.state.queue?.waited, 3);
  // A refusal that concerns the queue is kept as text; other errors are not this module's business.
  assert.equal(m.handle({ t: "error", code: "partyTooLarge" }), true);
  assert.match(m.state.error ?? "", /larger than a team/);
  assert.equal(m.handle({ t: "error", code: "badCommand" }), false);
  // A match was found: the search ends; later the result arrives.
  m.handle({ t: "queue", queue: null });
  assert.equal(m.state.queue, null);
  assert.equal(m.handle({ t: "result", result: { mode: "2v2", ranked: true, outcome: "win", left: false, tierBefore: "Unplaced", tierAfter: "Silver" } }), true);
  assert.equal(m.state.result?.outcome, "win");
  m.cancel();
  m.leaveParty();
  // A new search clears the old result.
  m.search("1v1");
  assert.equal(m.state.result, null);
  // The connection dropped: nothing of party and search survives on the server, so nothing is shown.
  m.handle({ t: "party", party: { code: "ABCDEF", members: [], isLeader: true } });
  m.disconnected();
  assert.deepEqual({ account: m.state.account, party: m.state.party, queue: m.state.queue }, { account: false, party: null, queue: null });

  assert.deepEqual(sent, [
    { t: "party", op: "create" },
    { t: "party", op: "join", code: "ABCDEF" },
    { t: "queue", mode: "2v2" },
    { t: "unqueue" },
    { t: "party", op: "leave" },
    { t: "queue", mode: "1v1" },
  ]);
  assert.ok(changes > 8);
});

test("result texts: a tier, never a number", () => {
  assert.equal(resultText({ mode: "2v2", ranked: true, outcome: "win", left: false, tierBefore: "Unplaced", tierAfter: "Silver" }), "Victory. Tier: Unplaced to Silver.");
  assert.equal(resultText({ mode: "2v2", ranked: true, outcome: "loss", left: true, tierBefore: "Gold", tierAfter: "Gold" }), "Defeat. You left before the end, which counts as a defeat. Tier: Gold.");
  assert.equal(resultText({ mode: "4v4-human", ranked: false, outcome: "draw", left: false, tierBefore: null, tierAfter: null }), "A draw.");
  assert.equal(resultText({ mode: "1v1", ranked: true, outcome: "aborted", left: false, tierBefore: "Gold", tierAfter: "Gold" }), "The match was aborted; your rating is unchanged. Tier: Gold.");
});
