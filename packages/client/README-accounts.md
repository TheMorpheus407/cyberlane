# Accounts in the client

Status 2026-11-17. The browser side of accounts, tiers, party and queue (`docs/accounts.md`): a module of its own
(`src/account/`), a try-out page for it, and since this date its wiring into the game's lobby, connection and
match end. `src/game/` is untouched: nothing in the match view knows about accounts.

## Files

```
src/account/api.ts          the server's account interface (/api/*) as functions; texts for its refusals
src/account/webauthn.ts     server options <-> navigator.credentials: base64url and buffers, nothing else
src/account/account.ts      register(), signIn(), confirm(action), addPasskey(), removePasskey(), deleteAccount(),
                            helloFields()
src/account/matchmaking.ts  Matchmaking: party, queue and result messages folded into one state; needs only a send()
src/account/panel.ts        mountAccountPanel(): the interface, as a page ("page") or for the game's lobby ("lobby")
src/account/account.css     its styles, scoped under .acc-panel
src/account/demo.ts, demo.css, ../../account.html     the try-out page
scripts/cdp.ts              headless Chromium over the DevTools protocol, virtual authenticators (shared by the runs)
scripts/vite.account.config.ts    builds the try-out page into out/account-demo (the game's build is untouched)
scripts/account-demo.ts     npm run accounts:demo
scripts/account-smoke.ts    npm run accounts:smoke   (the try-out page)
scripts/smoke-accounts.ts   npm run smoke:accounts   (the game itself; also the second half of npm run smoke)
test/account.test.ts, test/account-confirm.test.ts   what needs no browser
```

The module keeps nothing in `localStorage` or `sessionStorage` and never sees the session token: the session is a
`HttpOnly` cookie the browser attaches to same-origin requests by itself.

## What a player sees in the game

1. **As a guest**, the lobby is what it was: a name, create a room, join by code. Below the name there is an
   account card that says what an account is for and, in plain words, that an account is its passkey and nothing
   else, so a lost passkey without a second one loses the account for good. On a server without accounts the card
   is not there at all.
2. **Create account with a passkey** or **Sign in with a passkey**: one browser dialog, no form. The connection is
   opened again with a ticket; the name field then shows the account's name as the server holds it and is locked
   (the name is changed in the account card).
3. **With an account** the lobby shows: who is signed in; the tier per ranked mode once a ranked match was played;
   a warning while the account has a single passkey; the queue with party (create, join by a six-letter code,
   leave), the mode, "Find a match" and "Stop searching"; the Operative for queue matches; and, folded away, the
   name, the passkeys (add, label, remove), rating and history, the data download, deletion.
4. **Find a match**: the search is shown with its wait and how many are waiting. When the matchmaker has made the
   match, the match view opens directly; there is no room to set up.
5. **At the end** the match view's end screen appears as always, and over it what the match did: "Victory." or
   "Defeat.", "Tier: Silver to Gold." or "Tier: Gold.", and if the player had left, that leaving counts as a defeat.
6. **Back to lobby** leaves the queue room; the lobby shows the new tier, the last result next to the queue, and the
   search can start again.
7. **Sign out** closes the account's connection; the page connects again as a guest. Signing in brings name and
   tier back.
8. **Adding a passkey, removing one and deleting the account** each ask for one of the account's passkeys first,
   every time (`confirm(action)`), so adding shows two dialogs. The card says so.

**When the Operative is chosen.** In a free room it is chosen in the room, before the host starts, as before. A
queue match has no such moment: the matchmaker seats the players and starts at once, and a pick phase after that
would add a second wait and a way to back out after seeing the opponents. So for queue matches the Operative is
chosen in the lobby, before the search; the choice is kept in this browser (the same key the room picker uses),
told to the server on every connection, and locked while a search runs. Without a choice the server assigns one.

## How it is wired

- **`src/net.ts`.** Every `hello` is preceded by `helloFields()`: it asks `GET /api/session` (which never fails)
  and, only if an account is signed in, `POST /api/ticket`, and the hello carries the ticket. Messages sent before
  the hello went out are held back and follow it. `welcome.account` and `welcome.name` are kept as `net.account`
  and `net.serverName`. A close with code 4001 (signed out, or the account connected elsewhere) stops the automatic
  reconnect and sets `net.displaced`; `reconnect()` opens a new connection; `syncAccount(signedIn)` does so when the
  page's sign-in state and the connection disagree. A guest renames with a second hello as before.
- **`src/main.ts`.** One `Matchmaking` sends through `net` and is fed every message. A `result` message fills the
  banner over the end screen (`.match-result`) and makes the lobby read the account again. `leaveGame()` sends
  `leave` if the room is a queue room. A dropped connection clears party and search. A `welcome` without `account`
  while the page thinks it is signed in makes the lobby read the account again (the session ran out).
  `window.__cyber` has `matchmaking` and `account` for the automated run.
- **`src/lobby.ts`.** The account panel is mounted once into an element that every render puts back into the home
  screen (`layout: "lobby"`); its `onAccount` calls `net.syncAccount`. The name row shows "account" or "guest".
  `renderQueueFigure` is the Operative choice for queue matches. A room with `kind === "queue"` gets a view of its
  own (no code, no host controls, no seat buttons, the result, "Back to the lobby"). Seats show the tier in ranked
  rooms and "account" for players the server knows by an account. The stored Operative is sent on every `welcome`.
- **`src/style.css`.** The panel in the lobby's colours, the banner, the tier on a seat; the lobby box scrolls when
  it is taller than the window.
- **`scripts/dev.ts`.** The match server starts with accounts against `tmp/accounts-dev.db` (ignored by git), Vite
  proxies `/api` next to `/ws`, on a fixed port (5173, `CYBERLANE_DEV_PORT`). Open `http://localhost:5173`, not
  `127.0.0.1`: a passkey is bound to a domain name. `CYBERLANE_GUESTS=1` starts without accounts as before.
- **Server** (`packages/server/src/server.ts`): a `figure` message outside a room is kept on the session.

## Trying it

```
npm run dev               # the game with accounts: http://localhost:5173
npm run accounts:demo     # the try-out page alone: http://localhost:8788/account.html
npm run smoke             # the guest run of the game, then the account run
npm run smoke:accounts    # the account run alone (SMOKE_BUILD=0 reuses the build in dist)
npm run accounts:smoke    # the try-out page
```

## The automated runs

**The game** (`npm run smoke:accounts`, 24 checks). Headless Chromium with a
virtual authenticator, a server with accounts on a copy of the content with fragile structures, the match clock at
30 times real time, placement matches set to 1 so that a tier appears after one match. The run: the lobby as a
guest (name field open, the recovery notice, no queue); create an account (name from the server, name field locked,
single-passkey warning, one `HttpOnly` cookie); choose an Operative; enter the 1v1 queue, leave it, enter again;
land in the match against a bot with the chosen Operative; the result with the change of tier over the end screen;
back to the lobby with the tier; sign out (a guest again); sign in (name and tier back); a clean console; a server
log without names or addresses.

**The try-out page** (`npm run accounts:smoke`, 31 checks): everything the account card can do, including a second
passkey on a second authenticator (two dialogs: the first authenticator confirms, the second creates), removing the
first, the data download, a queue match, and deleting the account after a confirmation.

## Limits

- Run in headless Chromium only. Firefox and Safari implement the same WebAuthn calls but were not run. No real
  authenticator hardware was used.
- The account run plays one 1v1 against a bot with a player who does nothing. A party, a match between two people
  and a victory are covered by the server's tests, not by a browser.
- The account card is English and plain; it takes the lobby's colours but not yet the game's look.
- The lobby is long with an account (card, queue, Operative choice, rooms) and scrolls on a small window.
- `window.confirm` asks before deleting an account; the game will want its own dialog.
- The ladder (`GET /api/ladder`) is not shown anywhere in the game.
- The Operative choice does not look at ownership: every account owns the standard ten, and there is nothing else
  to own yet.
- If the ticket for a connection cannot be fetched, the player is connected as a guest and the lobby offers
  "Connect as account"; it does not retry by itself.
