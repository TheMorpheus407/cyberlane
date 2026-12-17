// The WebAuthn ceremonies. All cryptographic checking is done by @simplewebauthn/server; this file keeps the
// challenges (in memory, expiring, usable once) and says what is expected: which origin, which relying-party id,
// which challenge, which stored key.
import { generateKeyPairSync, randomBytes } from "node:crypto";
import type { AuthenticationResponseJSON, RegistrationResponseJSON } from "@simplewebauthn/server";
import { generateAuthenticationOptions, generateRegistrationOptions, verifyAuthenticationResponse, verifyRegistrationResponse } from "@simplewebauthn/server";
import { decodeAttestationObject } from "@simplewebauthn/server/helpers";
import type { SensitiveAction } from "@cyberlane/protocol";
import type { AccountsConfig } from "./config.ts";

/** COSE algorithm ids offered and accepted: EdDSA, ES256, RS256. */
const ALGORITHMS = [-8, -7, -257];

/**
 * register: a new account. addPasskey: a further passkey for a signed-in account. login: a sign-in, by whichever
 * account the chosen passkey belongs to. confirm: the re-confirmation of one particular session of one particular
 * account before a sensitive action; it never signs anybody in.
 */
export type CeremonyPurpose = "register" | "login" | "addPasskey" | "confirm";

/** The actions that need a confirmation of their own, each time (packages/protocol/src/account.ts). */
export type { SensitiveAction };
export const SENSITIVE_ACTIONS: readonly SensitiveAction[] = ["addPasskey", "removePasskey", "deleteAccount"];

interface Pending {
  purpose: CeremonyPurpose;
  challenge: string;
  expiresAt: number;
  /** register: the id the new account will get. addPasskey, confirm: the account the ceremony belongs to. */
  accountId: string | null;
  /** register: the generated name the passkey was labelled with. */
  name: string | null;
  /** addPasskey, confirm: the session that started the ceremony. Only that session can finish it. */
  sessionRef: string | null;
  /** confirm: the one action this confirmation is for, and for removing a passkey, which one. */
  action: SensitiveAction | null;
  target: string | null;
}

export interface NewCredential {
  credentialId: string;
  publicKey: Uint8Array;
  counter: number;
}

export interface StoredCredential {
  credentialId: string;
  accountId: string;
  publicKey: Uint8Array;
  counter: number;
}

export type CeremonyFailure = "unknownFlow" | "expired" | "wrongPurpose" | "malformed" | "attestation" | "unknownCredential" | "wrongAccount" | "verification";

export class CeremonyError extends Error {
  readonly failure: CeremonyFailure;
  constructor(failure: CeremonyFailure, message?: string) {
    super(message ?? failure);
    this.failure = failure;
  }
}

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

/** The outer shape of a credential as the browser serialises it. The library checks everything inside. */
function looksLikeCredential(v: unknown): v is { id: string; rawId: string; type: string; response: Record<string, unknown> } {
  return isRecord(v) && typeof v.id === "string" && v.id.length > 0 && v.id.length <= 1366 && /^[A-Za-z0-9_-]+$/.test(v.id) && typeof v.rawId === "string" && v.type === "public-key" && isRecord(v.response);
}

/**
 * A public key that belongs to no passkey, in COSE form (ES256). An answer that names a credential the server does
 * not know is verified against it, so that it costs the same signature check as an answer for a known credential.
 * The private half is thrown away at once: nothing can ever verify against this key.
 */
function decoyPublicKey(): Uint8Array {
  const jwk = generateKeyPairSync("ec", { namedCurve: "P-256" }).publicKey.export({ format: "jwk" }) as { x: string; y: string };
  // The fixed CBOR frame of an EC2 P-256 key: {1: 2, 3: -7, -1: 1, -2: x, -3: y}.
  return new Uint8Array(Buffer.concat([Buffer.from([0xa5, 0x01, 0x02, 0x03, 0x26, 0x20, 0x01, 0x21, 0x58, 0x20]), Buffer.from(jwk.x, "base64url"), Buffer.from([0x22, 0x58, 0x20]), Buffer.from(jwk.y, "base64url")]));
}

/**
 * The attestation statement of a registration answer is looked at before the library's verifier runs. The server
 * asks for no attestation and accepts only the two statements that carry no certificate:
 *   "none"    what a browser sends when none was asked for;
 *   "packed"  without a certificate chain: self attestation, a signature by the new key itself, which a browser is
 *             allowed to pass through unchanged.
 * Everything else ("packed" with a chain, "fido-u2f", "tpm", "android-key", "android-safetynet", "apple") would
 * make the library validate a certificate chain, which can include fetching a revocation list or metadata over
 * the network. Such an answer is refused here, so the server never contacts anybody because of a registration.
 */
function refuseCertificateAttestation(response: Record<string, unknown>): void {
  const raw = response.attestationObject;
  if (typeof raw !== "string" || raw.length === 0 || raw.length > 64 * 1024 || !/^[A-Za-z0-9_-]+$/.test(raw)) throw new CeremonyError("malformed");
  let fmt: unknown;
  let statement: { size?: unknown; get(key: string): unknown };
  try {
    const decoded = decodeAttestationObject(new Uint8Array(Buffer.from(raw, "base64url")));
    fmt = decoded.get("fmt");
    statement = decoded.get("attStmt") as unknown as { size?: unknown; get(key: string): unknown };
    if (typeof statement?.get !== "function") throw new Error("no statement");
  } catch {
    throw new CeremonyError("malformed");
  }
  if (fmt === "none" && statement.size === 0) return;
  if (fmt === "packed" && statement.get("x5c") === undefined && statement.get("ecdaaKeyId") === undefined) return;
  throw new CeremonyError("attestation");
}

export class Ceremonies {
  private readonly pending = new Map<string, Pending>();
  private readonly cfg: AccountsConfig;
  private readonly decoy = decoyPublicKey();
  /** How often the library was asked to verify an answer (registration or assertion). Read by tests. */
  verifications = 0;

  constructor(cfg: AccountsConfig) {
    this.cfg = cfg;
  }

  get waiting(): number {
    return this.pending.size;
  }

  private open(p: Omit<Pending, "expiresAt">, now: number): string {
    this.sweep(now);
    while (this.pending.size >= this.cfg.maxPendingCeremonies) {
      const first = this.pending.keys().next();
      if (first.done) break;
      this.pending.delete(first.value);
    }
    const flow = randomBytes(18).toString("base64url");
    this.pending.set(flow, { ...p, expiresAt: now + this.cfg.challengeTtlMs });
    return flow;
  }

  /** Takes a ceremony out of the store. Whatever happens next, its challenge cannot be used a second time. */
  private close(flow: unknown, purpose: CeremonyPurpose, now: number): Pending {
    if (typeof flow !== "string" || flow.length > 64) throw new CeremonyError("unknownFlow");
    const p = this.pending.get(flow);
    if (!p) throw new CeremonyError("unknownFlow");
    this.pending.delete(flow);
    if (p.expiresAt <= now) throw new CeremonyError("expired");
    if (p.purpose !== purpose) throw new CeremonyError("wrongPurpose");
    return p;
  }

  sweep(now: number): void {
    for (const [flow, p] of this.pending) if (p.expiresAt <= now) this.pending.delete(flow);
  }

  /** A session ended: the ceremonies it started (a further passkey, a confirmation) end with it. */
  cancelSession(sessionRef: string): void {
    for (const [flow, p] of this.pending) if (p.sessionRef === sessionRef) this.pending.delete(flow);
  }

  /** Options for creating a passkey: for a new account, or (with `exclude`) a further one for an existing account. */
  async beginRegistration(input: { purpose: "register" | "addPasskey"; accountId: string; name: string; exclude: string[]; sessionRef: string | null }, now: number): Promise<{ flow: string; options: Record<string, unknown> }> {
    const options = await generateRegistrationOptions({
      rpName: this.cfg.rpName,
      rpID: this.cfg.rpId,
      // The account id is the user handle. WebAuthn wants a name for the list in the passkey manager; it gets the
      // display name, which says nothing about the person.
      userID: new Uint8Array(Buffer.from(input.accountId, "base64url")),
      userName: input.name,
      userDisplayName: input.name,
      timeout: this.cfg.challengeTtlMs,
      // No attestation: the server does not learn which product the authenticator is.
      attestationType: "none",
      excludeCredentials: input.exclude.map((id) => ({ id })),
      // A discoverable credential, so that signing in needs no name and the server never has to list credentials.
      authenticatorSelection: { residentKey: "required", requireResidentKey: true, userVerification: this.cfg.userVerification },
      supportedAlgorithmIDs: ALGORITHMS,
    });
    const flow = this.open({ purpose: input.purpose, challenge: options.challenge, accountId: input.accountId, name: input.name, sessionRef: input.sessionRef, action: null, target: null }, now);
    return { flow, options: options as unknown as Record<string, unknown> };
  }

  async finishRegistration(flow: unknown, response: unknown, purpose: "register" | "addPasskey", now: number): Promise<{ accountId: string; name: string; sessionRef: string | null; credential: NewCredential }> {
    const p = this.close(flow, purpose, now);
    if (!looksLikeCredential(response)) throw new CeremonyError("malformed");
    refuseCertificateAttestation(response.response);
    let verified;
    this.verifications++;
    try {
      verified = await verifyRegistrationResponse({
        response: response as unknown as RegistrationResponseJSON,
        expectedChallenge: p.challenge,
        expectedOrigin: this.cfg.origins,
        expectedRPID: this.cfg.rpId,
        requireUserPresence: true,
        requireUserVerification: this.cfg.userVerification === "required",
        supportedAlgorithmIDs: ALGORITHMS,
      });
    } catch (err) {
      throw new CeremonyError("verification", err instanceof Error ? err.message : String(err));
    }
    if (!verified.verified || !verified.registrationInfo) throw new CeremonyError("verification");
    const c = verified.registrationInfo.credential;
    return {
      accountId: p.accountId as string,
      name: p.name as string,
      sessionRef: p.sessionRef,
      // Kept: id, public key, counter. Not kept: AAGUID, attestation, transports, backup flags (details of a device).
      credential: { credentialId: c.id, publicKey: new Uint8Array(c.publicKey), counter: c.counter },
    };
  }

  /**
   * Options for an assertion. A sign-in (`bind` absent) names no credential: the authenticator offers what it holds
   * for this domain. A confirmation is bound to the session and account that ask for it and names that account's
   * passkeys, so that the browser offers only those.
   */
  async beginAuthentication(now: number, bind?: { accountId: string; sessionRef: string; credentials: string[]; action: SensitiveAction; target: string | null }): Promise<{ flow: string; options: Record<string, unknown> }> {
    const options = await generateAuthenticationOptions({
      rpID: this.cfg.rpId,
      timeout: this.cfg.challengeTtlMs,
      userVerification: this.cfg.userVerification,
      allowCredentials: bind ? bind.credentials.map((id) => ({ id })) : undefined,
    });
    const flow = this.open({ purpose: bind ? "confirm" : "login", challenge: options.challenge, accountId: bind?.accountId ?? null, name: null, sessionRef: bind?.sessionRef ?? null, action: bind?.action ?? null, target: bind?.target ?? null }, now);
    return { flow, options: options as unknown as Record<string, unknown> };
  }

  /**
   * Verifies an assertion. Every answer that has the shape of one goes through one signature verification, whether
   * its credential is known or not, and is refused for the wrong account only afterwards. The counter in the
   * result was checked against the counter read at the start; the caller commits it against the counter stored
   * at the end (`AccountStore.commitAuthentication`), because another verification may have run in between.
   *
   * For a confirmation, `bound` tells which session asks; the ceremony must have been started by that session, and
   * the credential must belong to that session's account.
   */
  async finishAuthentication(
    flow: unknown,
    response: unknown,
    lookup: (credentialId: string) => StoredCredential | null,
    now: number,
    bound?: { accountId: string; sessionRef: string },
  ): Promise<{ accountId: string; credentialId: string; newCounter: number; action: SensitiveAction | null; target: string | null }> {
    const p = this.close(flow, bound ? "confirm" : "login", now);
    if (bound && (p.accountId !== bound.accountId || p.sessionRef !== bound.sessionRef)) throw new CeremonyError("wrongAccount");
    if (!looksLikeCredential(response)) throw new CeremonyError("malformed");
    const stored = lookup(response.id);
    let verified;
    let failure: string | null = null;
    this.verifications++;
    try {
      verified = await verifyAuthenticationResponse({
        response: response as unknown as AuthenticationResponseJSON,
        expectedChallenge: p.challenge,
        expectedOrigin: this.cfg.origins,
        expectedRPID: this.cfg.rpId,
        credential: stored ? { id: stored.credentialId, publicKey: new Uint8Array(stored.publicKey), counter: stored.counter } : { id: response.id, publicKey: new Uint8Array(this.decoy), counter: 0 },
        requireUserVerification: this.cfg.userVerification === "required",
      });
    } catch (err) {
      failure = err instanceof Error ? err.message : String(err);
    }
    if (!stored) throw new CeremonyError("unknownCredential");
    if (failure !== null) throw new CeremonyError("verification", failure);
    if (!verified?.verified) throw new CeremonyError("verification");
    // The authenticator names the account it made the passkey for. It must be the account the server holds it for.
    const handle = response.response.userHandle;
    if (handle !== undefined && handle !== null && handle !== stored.accountId) throw new CeremonyError("wrongAccount");
    // A confirmation counts only with a passkey of the account that asked for it.
    if (bound && stored.accountId !== bound.accountId) throw new CeremonyError("wrongAccount");
    return { accountId: stored.accountId, credentialId: stored.credentialId, newCounter: verified.authenticationInfo.newCounter, action: p.action, target: p.target };
  }
}
