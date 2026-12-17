// The account interface of a server: JSON over HTTPS under /api/, next to the WebSocket of the match server.
// These are the shapes both sides share. The session itself is a HttpOnly cookie the page never sees; a WebSocket
// connection proves its account with a one-time ticket in its `hello` (messages.ts).
//
//   GET  /api/info                 -> AccountServerInfo               public. A server without accounts answers
//                                                                     `{accounts: false}` here and 404 elsewhere
//   GET  /api/session              -> SessionStatus                   public; never an error status, so that a
//                                                                     page can ask without a failed request
//   POST /api/register/options     -> CeremonyStart                   starts a registration (no input)
//   POST /api/register/verify      {flow, response} -> AccountView    creates the account, signs in
//   POST /api/login/options        -> CeremonyStart
//   POST /api/login/verify         {flow, response} -> AccountView    signs in (also renews a signed-in session)
//   POST /api/logout               -> {}
//   GET  /api/account              -> AccountView
//   POST /api/account/name         {name} -> AccountView
//   GET  /api/account/export       -> the account's data as a JSON download
//   POST /api/confirm/options      {action, id?} -> CeremonyStart     confirmation of one sensitive action by the
//                                                                     signed-in account (`id`: the passkey to remove)
//   POST /api/confirm/verify       {flow, response} -> Confirmation   only a passkey of that account counts; it
//                                                                     never signs in or switches the account
//   POST /api/account/delete       {confirm: "delete", confirmation} -> {}
//   POST /api/passkeys/options     {confirmation} -> CeremonyStart
//   POST /api/passkeys/verify      {flow, response, label?} -> AccountView
//   POST /api/passkeys/label       {id, label} -> AccountView
//   POST /api/passkeys/remove      {id, confirmation} -> AccountView
//
// The three sensitive actions (adding a passkey, removing one, deleting the account) each need a `confirmation`
// of their own, every time: a token from a passkey ceremony that was started for exactly that action by the same
// session. It works once and for two minutes. Without a good one the answer is `confirmationRequired`.
//   POST /api/ticket               -> RoomTicket
//   GET  /api/account/presets      -> PresetLibrary                   the account's build-order presets (presets.ts)
//   POST /api/account/presets      {library} -> PresetLibrary         replaces them; out of shape or over a limit
//                                                                     is `badRequest`
//   GET  /api/ladder?mode=<id>     -> Ladder                          public, ranked modes only
//
// Every failure is `{error: AccountApiErrorCode}` with a matching HTTP status. Sign-in failures all look the same.
#include "protocol/account.h"
