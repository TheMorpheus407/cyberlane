# @cyberlane/accounts

Anonymous passkey accounts, ownership records, ratings and matchmaking for one Cyberlane server. A library without
HTTP or WebSockets of its own: `packages/server` puts the account interface (`src/api.ts`) and the queues
(`src/queue.ts`) on top of it. What it does and why, the data model, the rules of rating and matchmaking, the
threat overview and the operator's guide are in `docs/accounts.md`; this file says where things are.

Dependencies: `@simplewebauthn/server` 14.1.0 (MIT) for every WebAuthn check, `node:sqlite` and `node:crypto` from
Node 22, and `@cyberlane/protocol` for the shapes it shares with the client (types only).

## Layout

```
src/config.ts       what an operator can set, defaults, and the checks that refuse unsafe origins at start
src/db.ts           the schema as numbered migrations; open, migrate, backup, restore; the erasure journal
src/store.ts        every statement that reads or writes account rows: accounts, passkeys, names, ownership,
                    ratings, booking a match, export, deletion, housekeeping
src/names.ts        display names: allowed characters, uniqueness key, reserved words, generated names
src/passkeys.ts     the four ceremony steps around the library; challenges in memory, expiring, single-use
src/sessions.ts     session tokens and one-time room tickets, in memory only
src/limiter.ts      attempt counters per caller (a keyed hash of the address), in memory only
src/rating.ts       Weng-Lin rating for teams, the rules for leavers and aborted matches, tiers, automation levels
src/matchmaking.ts  the pure matchmaker: tickets, windows, team split, bot fill
src/service.ts      AccountService: all of the above behind one object, with the API's error codes
src/cli.ts          npm run accounts -- <status|migrate|backup|verify|restore|prune|reset-name|delete-account>
test/authenticator.ts   a software authenticator (ES256, attestation "none") that can be told to misbehave
```

## Using it

```ts
import { AccountService } from "@cyberlane/accounts";

const accounts = new AccountService({ dbPath: "accounts.db", rpId: "example.org", origins: ["https://play.example.org"] });
const start = await accounts.registerOptions(caller);            // -> { flow, options } for navigator.credentials.create
const signedIn = await accounts.registerVerify(caller, start.flow, answerFromBrowser);   // -> { token, view, ... }
const session = accounts.require(tokenFromCookie);               // throws AccountError("notSignedIn")
const ticket = accounts.ticket(session);                         // one-time, for the hello of a WebSocket
const who = accounts.redeemTicket(ticket.ticket);                // { accountId, displayName, sessionRef } | null
const changes = accounts.recordMatch(report);                    // books a match the server played, once
```

`caller` is `accounts.limiter.callerKey(address)`. The server starts all of this with
`startServer({ accounts: { ... } })` or `node packages/server/src/main.ts --accounts-db <file> --origin <https://host>`.

## Tests

```
node --test packages/accounts/test/*.test.ts
```

39 tests: ceremonies against the software authenticator and their refusals, the database (migrations, backup,
restore, export, deletion), the rating and the matchmaker at staged histories and queues, the commands. They need
no network and no browser.
