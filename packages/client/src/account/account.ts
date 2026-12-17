// The account actions a page offers, each one complete: ask the server for options, let the browser talk to the
// authenticator, hand the answer back. Nothing is asked of the person but the passkey itself.
import type { AccountView, SensitiveAction } from "@cyberlane/protocol";
import { accountApi } from "./api.ts";
import { createPasskey, getPasskey } from "./webauthn.ts";

/** Creates an account: no name, no e-mail, no password. The new account is signed in. */
export async function register(): Promise<AccountView> {
  const start = await accountApi.registerOptions();
  return accountApi.registerVerify(start.flow, await createPasskey(start.options));
}

/** Signs in with whatever passkey of this server the person picks in the browser's dialog. */
export async function signIn(): Promise<AccountView> {
  const start = await accountApi.loginOptions();
  return accountApi.loginVerify(start.flow, await getPasskey(start.options));
}

/**
 * Confirms one sensitive action of the signed-in account with one of its own passkeys and returns the one-time
 * confirmation that action must carry. This is not a sign-in: the server binds the ceremony to the session, the
 * account and the action, tells the browser which passkeys count, and refuses any other (the passkey of a second
 * account on the same authenticator, say) without signing anybody in. If it fails for any reason (a closed dialog,
 * another account's passkey), the caller's action is simply not sent.
 */
export async function confirm(action: SensitiveAction, id?: string): Promise<string> {
  const start = await accountApi.confirmOptions(action, id);
  return (await accountApi.confirmVerify(start.flow, await getPasskey(start.options))).confirmation;
}

/**
 * Adds a further passkey (a backup) to the signed-in account. Run it on the device that should hold the passkey.
 * The person is asked twice: first to confirm with a passkey the account already has, then to create the new one.
 */
export async function addPasskey(label: string): Promise<AccountView> {
  const start = await accountApi.passkeyOptions(await confirm("addPasskey"));
  return accountApi.passkeyVerify(start.flow, await createPasskey(start.options), label);
}

export async function removePasskey(id: string): Promise<AccountView> {
  return accountApi.passkeyRemove(id, await confirm("removePasskey", id));
}

export async function deleteAccount(): Promise<unknown> {
  return accountApi.deleteAccount(await confirm("deleteAccount"));
}

/**
 * The fields to add to the `hello` of a WebSocket connection so that the server knows the account: a fresh one-time
 * ticket, or nothing for a guest and on a server without accounts. Call it right before every hello (also on a
 * reconnect): a ticket lasts a minute and works once. A guest's call makes no request that fails.
 */
export async function helloFields(): Promise<{ ticket?: string }> {
  const status = await accountApi.status();
  if (!status.accounts || !status.signedIn) return {};
  return { ticket: (await accountApi.ticket()).ticket };
}
