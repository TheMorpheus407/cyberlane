// A software authenticator for the tests: it answers WebAuthn options the way a browser with a platform passkey
// would (ES256, attestation "none"), without a browser. It is the counterpart the server's checks are run against,
// so it can also be told to misbehave: answer for another origin, another relying party, with a stale counter, or
// with a key that is not the registered one. Test code only; the server never signs anything.
import type { KeyObject } from "node:crypto";
import { createHash, generateKeyPairSync, randomBytes, sign } from "node:crypto";

function b64(data: Uint8Array | string): string {
  return Buffer.from(data).toString("base64url");
}

function sha256(data: Uint8Array | string): Buffer {
  return createHash("sha256").update(data).digest();
}

// --- the little CBOR this needs: small integers, byte strings, text strings, maps -------------------------------

function head(major: number, n: number): Buffer {
  if (n < 24) return Buffer.from([(major << 5) | n]);
  if (n < 256) return Buffer.from([(major << 5) | 24, n]);
  return Buffer.from([(major << 5) | 25, n >> 8, n & 255]);
}

type Cbor = number | string | Uint8Array | Cbor[] | Map<number | string, Cbor>;

function cbor(v: Cbor): Buffer {
  if (typeof v === "number") return v >= 0 ? head(0, v) : head(1, -1 - v);
  if (typeof v === "string") return Buffer.concat([head(3, Buffer.byteLength(v)), Buffer.from(v)]);
  if (Array.isArray(v)) return Buffer.concat([head(4, v.length), ...v.map((x) => cbor(x))]);
  if (v instanceof Map) return Buffer.concat([head(5, v.size), ...Array.from(v, ([k, x]) => Buffer.concat([cbor(k), cbor(x)]))]);
  return Buffer.concat([head(2, v.length), Buffer.from(v)]);
}

export interface SoftCredential {
  id: Buffer;
  privateKey: KeyObject;
  userHandle: Buffer;
  rpId: string;
  signCount: number;
}

export interface AuthenticatorOptions {
  /** Origin written into the client data (what the browser would report). */
  origin: string;
  /** Relying-party id the authenticator hashes into its data. */
  rpId: string;
  /** Whether the authenticator claims to have verified its user. */
  userVerified?: boolean;
  /** A counting authenticator raises its signature counter with every use; most passkeys always report 0. */
  counting?: boolean;
}

export class SoftAuthenticator {
  readonly credentials = new Map<string, SoftCredential>();
  origin: string;
  rpId: string;
  userVerified: boolean;
  counting: boolean;

  constructor(options: AuthenticatorOptions) {
    this.origin = options.origin;
    this.rpId = options.rpId;
    this.userVerified = options.userVerified ?? true;
    this.counting = options.counting ?? false;
  }

  private flags(attested: boolean): number {
    return 0x01 | (this.userVerified ? 0x04 : 0) | (attested ? 0x40 : 0);
  }

  private counter(c: SoftCredential): Buffer {
    const b = Buffer.alloc(4);
    b.writeUInt32BE(c.signCount);
    return b;
  }

  /**
   * navigator.credentials.create(): makes a key pair and returns the registration response as JSON.
   * `attestation` picks the statement: "none" (what a browser sends when none was asked for), "packed-self" (a
   * packed statement signed with the new key itself, which a browser may pass through), or statements that carry a
   * certificate chain ("packed-x5c", "fido-u2f"; the chain here is junk, it only has to be present).
   */
  create(options: Record<string, unknown>, attestation: "none" | "packed-self" | "packed-x5c" | "fido-u2f" = "none"): Record<string, unknown> {
    const user = options.user as { id: string };
    const { privateKey, publicKey } = generateKeyPairSync("ec", { namedCurve: "P-256" });
    const jwk = publicKey.export({ format: "jwk" }) as { x: string; y: string };
    const cred: SoftCredential = { id: randomBytes(16), privateKey, userHandle: Buffer.from(user.id, "base64url"), rpId: this.rpId, signCount: 0 };
    this.credentials.set(b64(cred.id), cred);
    const coseKey = cbor(
      new Map<number, Cbor>([
        [1, 2],
        [3, -7],
        [-1, 1],
        [-2, Buffer.from(jwk.x, "base64url")],
        [-3, Buffer.from(jwk.y, "base64url")],
      ]),
    );
    const idLength = Buffer.alloc(2);
    idLength.writeUInt16BE(cred.id.length);
    const authData = Buffer.concat([sha256(this.rpId), Buffer.from([this.flags(true)]), this.counter(cred), Buffer.alloc(16), idLength, cred.id, coseKey]);
    const clientDataJSON = JSON.stringify({ type: "webauthn.create", challenge: options.challenge, origin: this.origin, crossOrigin: false });
    const attStmt = new Map<string, Cbor>();
    if (attestation === "packed-self") {
      attStmt.set("alg", -7);
      attStmt.set("sig", sign("sha256", Buffer.concat([authData, sha256(clientDataJSON)]), privateKey));
    } else if (attestation !== "none") {
      if (attestation === "packed-x5c") attStmt.set("alg", -7);
      attStmt.set("sig", randomBytes(70));
      attStmt.set("x5c", [randomBytes(300)]);
    }
    const attestationObject = cbor(
      new Map<string, Cbor>([
        ["fmt", attestation === "none" ? "none" : attestation === "fido-u2f" ? "fido-u2f" : "packed"],
        ["attStmt", attStmt],
        ["authData", authData],
      ]),
    );
    return {
      id: b64(cred.id),
      rawId: b64(cred.id),
      type: "public-key",
      authenticatorAttachment: "platform",
      clientExtensionResults: {},
      response: { clientDataJSON: b64(clientDataJSON), attestationObject: b64(attestationObject), transports: ["internal"] },
    };
  }

  /**
   * navigator.credentials.get(): signs the challenge with a stored credential (the only one, or the one named).
   * `signWith` signs with another private key while still naming the stored credential (a forged answer).
   */
  get(options: Record<string, unknown>, choice: { credentialId?: string; signWith?: KeyObject } = {}): Record<string, unknown> {
    const id = choice.credentialId ?? Array.from(this.credentials.keys())[0];
    const cred = this.credentials.get(id);
    if (!cred) throw new Error("the authenticator holds no such credential");
    if (this.counting) cred.signCount++;
    const authData = Buffer.concat([sha256(this.rpId), Buffer.from([this.flags(false)]), this.counter(cred)]);
    const clientDataJSON = JSON.stringify({ type: "webauthn.get", challenge: options.challenge, origin: this.origin, crossOrigin: false });
    const signature = sign("sha256", Buffer.concat([authData, sha256(clientDataJSON)]), choice.signWith ?? cred.privateKey);
    return {
      id,
      rawId: id,
      type: "public-key",
      authenticatorAttachment: "platform",
      clientExtensionResults: {},
      response: { clientDataJSON: b64(clientDataJSON), authenticatorData: b64(authData), signature: b64(signature), userHandle: b64(cred.userHandle) },
    };
  }
}

/** What the helper below needs of the account service (structural, so that this file imports nothing of it). */
interface Confirming<S> {
  confirmOptions(s: S, action: unknown, target: unknown): Promise<{ flow: string; options: Record<string, unknown> }>;
  confirmVerify(s: S, flow: unknown, response: unknown): Promise<{ confirmation: string }>;
}

/**
 * Runs the confirmation ceremony for one sensitive action with the given authenticator and returns the one-time
 * confirmation the action must carry. `target` is the passkey to remove; `credentialId` picks the answering passkey.
 */
export async function confirmAction<S>(
  service: Confirming<S>,
  s: S,
  device: SoftAuthenticator,
  action: "addPasskey" | "removePasskey" | "deleteAccount",
  target?: string,
  credentialId?: string,
): Promise<string> {
  const start = await service.confirmOptions(s, action, target);
  return (await service.confirmVerify(s, start.flow, device.get(start.options, credentialId ? { credentialId } : {}))).confirmation;
}

/** A private key that belongs to no registered credential. */
export function strangerKey(): KeyObject {
  return generateKeyPairSync("ec", { namedCurve: "P-256" }).privateKey;
}
