// The account interface of the server (packages/protocol/src/account.ts) as functions. Same origin only: the session
// is a HttpOnly cookie the browser attaches by itself; this code never sees, stores or sends a session token.
import type { AccountApiError, AccountApiErrorCode, AccountServerInfo, AccountView, CeremonyStart, Confirmation, Ladder, RoomTicket, SensitiveAction, SessionStatus } from "@cyberlane/protocol";

export class AccountApiFailure extends Error {
  readonly code: AccountApiErrorCode | "network";
  readonly status: number;
  readonly reason: AccountApiError["reason"];
  readonly retryAfter: number | undefined;

  constructor(code: AccountApiErrorCode | "network", status: number, reason?: AccountApiError["reason"], retryAfter?: number) {
    super(code);
    this.code = code;
    this.status = status;
    this.reason = reason;
    this.retryAfter = retryAfter;
  }
}

async function call<T>(method: "GET" | "POST", path: string, body?: unknown): Promise<T> {
  let res: Response;
  try {
    res = await fetch(path, {
      method,
      credentials: "same-origin",
      cache: "no-store",
      headers: method === "POST" ? { "content-type": "application/json" } : {},
      body: method === "POST" ? JSON.stringify(body ?? {}) : undefined,
    });
  } catch {
    throw new AccountApiFailure("network", 0);
  }
  let data: unknown = null;
  try {
    data = await res.json();
  } catch {
    // not JSON: handled below as an internal error
  }
  if (!res.ok) {
    const e = (data ?? {}) as Partial<AccountApiError>;
    throw new AccountApiFailure(e.error ?? "internal", res.status, e.reason, e.retryAfter);
  }
  return data as T;
}

export const accountApi = {
  /** The server's public account information, or null if this server keeps no accounts. */
  async info(): Promise<AccountServerInfo | null> {
    const info = await call<AccountServerInfo>("GET", "/api/info");
    return info.accounts === false ? null : info;
  },
  /**
   * Whether the server keeps accounts and whether this browser is signed in. The answer is never an error status,
   * so asking leaves no failed request behind for a guest.
   */
  status: (): Promise<SessionStatus> => call("GET", "/api/session"),
  /** The signed-in account, or null if nobody is signed in. */
  async account(): Promise<AccountView | null> {
    const status = await call<SessionStatus>("GET", "/api/session");
    if (!status.accounts || !status.signedIn) return null;
    try {
      return await call<AccountView>("GET", "/api/account");
    } catch (err) {
      if (err instanceof AccountApiFailure && err.code === "notSignedIn") return null;
      throw err;
    }
  },
  registerOptions: (): Promise<CeremonyStart> => call("POST", "/api/register/options"),
  registerVerify: (flow: string, response: unknown): Promise<AccountView> => call("POST", "/api/register/verify", { flow, response }),
  loginOptions: (): Promise<CeremonyStart> => call("POST", "/api/login/options"),
  loginVerify: (flow: string, response: unknown): Promise<AccountView> => call("POST", "/api/login/verify", { flow, response }),
  logout: (): Promise<unknown> => call("POST", "/api/logout"),
  /**
   * Confirmation of one sensitive action by the signed-in account (`id`: the passkey to remove). It never signs in
   * another account. The result is a token that the action must carry; it works once.
   */
  confirmOptions: (action: SensitiveAction, id?: string): Promise<CeremonyStart> => call("POST", "/api/confirm/options", id === undefined ? { action } : { action, id }),
  confirmVerify: (flow: string, response: unknown): Promise<Confirmation> => call("POST", "/api/confirm/verify", { flow, response }),
  setName: (name: string): Promise<AccountView> => call("POST", "/api/account/name", { name }),
  deleteAccount: (confirmation: string): Promise<unknown> => call("POST", "/api/account/delete", { confirm: "delete", confirmation }),
  passkeyOptions: (confirmation: string): Promise<CeremonyStart> => call("POST", "/api/passkeys/options", { confirmation }),
  passkeyVerify: (flow: string, response: unknown, label: string): Promise<AccountView> => call("POST", "/api/passkeys/verify", { flow, response, label }),
  passkeyLabel: (id: string, label: string): Promise<AccountView> => call("POST", "/api/passkeys/label", { id, label }),
  passkeyRemove: (id: string, confirmation: string): Promise<AccountView> => call("POST", "/api/passkeys/remove", { id, confirmation }),
  /** A one-time ticket for the `hello` of a WebSocket connection. Ask for it right before connecting. */
  ticket: (): Promise<RoomTicket> => call("POST", "/api/ticket"),
  ladder: (mode: string): Promise<Ladder> => call("GET", `/api/ladder?mode=${encodeURIComponent(mode)}`),
  /** Address of the data export; open it as a download (a plain link with the `download` attribute). */
  exportUrl: "/api/account/export",
};

/** What to tell the player for a failure. Sign-in failures are deliberately not explained further by the server. */
export function failureText(err: unknown): string {
  if (!(err instanceof AccountApiFailure)) return err instanceof Error ? err.message : "Something went wrong.";
  switch (err.code) {
    case "network":
      return "The server cannot be reached.";
    case "rateLimited":
      return `Too many attempts. Try again in ${err.retryAfter ? `${Math.ceil(err.retryAfter / 60)} minute(s)` : "a while"}.`;
    case "registrationClosed":
      return "This server does not take new accounts at the moment.";
    case "registrationFailed":
      return "The passkey could not be registered. Nothing was created.";
    case "authFailed":
      return "This passkey does not open an account on this server, or it is not a passkey of the account you are signed in to. Nothing was changed.";
    case "notSignedIn":
      return "You are not signed in (any more).";
    case "confirmationRequired":
      return "This needs a confirmation with your passkey, and the confirmation did not arrive or was too old. Nothing was changed.";
    case "nameInvalid":
      return err.reason === "length" ? "A name has 3 to 16 characters." : err.reason === "reserved" ? "This name is reserved." : "A name may contain letters, digits and single spaces, dots, dashes or underscores inside it.";
    case "nameTaken":
      return "Somebody already carries this name.";
    case "lastPasskey":
      return "The last passkey cannot be removed: nothing else opens the account. Delete the account instead if that is what you want.";
    case "currentPasskey":
      return "This is the passkey you are signed in with. Sign in with another one to remove it.";
    case "passkeyLimit":
      return "The account has the largest number of passkeys it can have.";
    default:
      return "The server could not do this.";
  }
}
