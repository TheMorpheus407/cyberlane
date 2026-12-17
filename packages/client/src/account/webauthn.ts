// The browser side of the passkey ceremonies: the server's options (JSON) go into navigator.credentials, the
// authenticator's answer comes back as JSON. No cryptography happens here; this only moves bytes between their
// text form (base64url) and the buffers the browser's interface wants.

export function bytesFromBase64url(text: string): ArrayBuffer {
  const b64 = text.replace(/-/g, "+").replace(/_/g, "/") + "=".repeat((4 - (text.length % 4)) % 4);
  const raw = atob(b64);
  const out = new Uint8Array(raw.length);
  for (let i = 0; i < raw.length; i++) out[i] = raw.charCodeAt(i);
  return out.buffer;
}

export function base64urlFromBytes(data: ArrayBuffer | ArrayBufferView): string {
  const bytes = data instanceof ArrayBuffer ? new Uint8Array(data) : new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
  let raw = "";
  for (const b of bytes) raw += String.fromCharCode(b);
  return btoa(raw).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
}

type Json = Record<string, unknown>;

/** The options of POST /api/register/options or /api/passkeys/options, ready for navigator.credentials.create. */
export function creationOptionsFromJSON(json: Json): PublicKeyCredentialCreationOptions {
  const user = json.user as { id: string; name: string; displayName: string };
  const exclude = (json.excludeCredentials as { id: string; type: string; transports?: string[] }[] | undefined) ?? [];
  return {
    ...(json as unknown as PublicKeyCredentialCreationOptions),
    challenge: bytesFromBase64url(json.challenge as string),
    user: { ...user, id: bytesFromBase64url(user.id) },
    excludeCredentials: exclude.map((c) => ({ id: bytesFromBase64url(c.id), type: "public-key" as const })),
  };
}

/** The options of POST /api/login/options, ready for navigator.credentials.get. */
export function requestOptionsFromJSON(json: Json): PublicKeyCredentialRequestOptions {
  const allow = (json.allowCredentials as { id: string }[] | undefined) ?? [];
  return {
    ...(json as unknown as PublicKeyCredentialRequestOptions),
    challenge: bytesFromBase64url(json.challenge as string),
    allowCredentials: allow.map((c) => ({ id: bytesFromBase64url(c.id), type: "public-key" as const })),
  };
}

interface CredentialLike {
  id: string;
  rawId: ArrayBuffer;
  type: string;
  authenticatorAttachment?: string | null;
  response: object;
  getClientExtensionResults?: () => unknown;
}

function envelope(c: CredentialLike, response: Json): Json {
  return {
    id: c.id,
    rawId: base64urlFromBytes(c.rawId),
    type: c.type,
    authenticatorAttachment: c.authenticatorAttachment ?? undefined,
    clientExtensionResults: c.getClientExtensionResults ? c.getClientExtensionResults() : {},
    response,
  };
}

/** What navigator.credentials.create returned, as the JSON the server's verify step takes. */
export function registrationToJSON(c: CredentialLike): Json {
  const r = c.response as { clientDataJSON: ArrayBuffer; attestationObject: ArrayBuffer };
  return envelope(c, { clientDataJSON: base64urlFromBytes(r.clientDataJSON), attestationObject: base64urlFromBytes(r.attestationObject) });
}

/** What navigator.credentials.get returned, as the JSON the server's verify step takes. */
export function assertionToJSON(c: CredentialLike): Json {
  const r = c.response as { clientDataJSON: ArrayBuffer; authenticatorData: ArrayBuffer; signature: ArrayBuffer; userHandle: ArrayBuffer | null };
  const out: Json = { clientDataJSON: base64urlFromBytes(r.clientDataJSON), authenticatorData: base64urlFromBytes(r.authenticatorData), signature: base64urlFromBytes(r.signature) };
  if (r.userHandle && r.userHandle.byteLength > 0) out.userHandle = base64urlFromBytes(r.userHandle);
  return envelope(c, out);
}

/** Thrown when the person closed the browser's passkey dialog or it timed out. Not an error to report loudly. */
export class PasskeyCancelled extends Error {
  constructor() {
    super("The passkey dialog was closed.");
  }
}

/** Thrown when this authenticator already holds a passkey of the account (adding it twice). */
export class PasskeyAlreadyRegistered extends Error {
  constructor() {
    super("This device already holds a passkey of the account.");
  }
}

export function passkeysSupported(): boolean {
  return typeof window !== "undefined" && window.isSecureContext && typeof window.PublicKeyCredential === "function" && typeof navigator.credentials?.create === "function";
}

function translate(err: unknown): Error {
  if (err instanceof DOMException) {
    if (err.name === "NotAllowedError" || err.name === "AbortError") return new PasskeyCancelled();
    if (err.name === "InvalidStateError") return new PasskeyAlreadyRegistered();
    if (err.name === "SecurityError") return new Error("Passkeys of this server only work on the address the server was set up for.");
  }
  return err instanceof Error ? err : new Error("The passkey could not be used.");
}

export async function createPasskey(options: Json): Promise<Json> {
  let cred: Credential | null;
  try {
    cred = await navigator.credentials.create({ publicKey: creationOptionsFromJSON(options) });
  } catch (err) {
    throw translate(err);
  }
  if (!cred) throw new PasskeyCancelled();
  return registrationToJSON(cred as unknown as CredentialLike);
}

export async function getPasskey(options: Json): Promise<Json> {
  let cred: Credential | null;
  try {
    cred = await navigator.credentials.get({ publicKey: requestOptionsFromJSON(options) });
  } catch (err) {
    throw translate(err);
  }
  if (!cred) throw new PasskeyCancelled();
  return assertionToJSON(cred as unknown as CredentialLike);
}
