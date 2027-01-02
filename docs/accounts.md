# Accounts, rating and matchmaking

Status 2026-11-16. This is the part of milestone M7 that gives a server identity: anonymous
passkey accounts, ownership records, a rough rating per mode and automation level, and a queue that makes matches
from it (spec v3, sections 5 and 10). Code: `packages/accounts` (the library), `packages/server/src/api.ts` and
`queue.ts` (HTTP interface and queues), `packages/protocol/src/account.ts` (shared shapes),
`packages/client/src/account/` (browser module and a try-out page). Everything marked *(default)* was set here;
the list is in section 10.

## 1. What exists

- An account is a passkey and nothing else. Creating one asks for nothing: no e-mail, no password, no name.
- A second passkey can be added as a backup and a lost one removed. There is no other way back into an account, and
  the interface says so before an account is made and next to the passkey list.
- After a passkey ceremony the browser holds a short-lived session cookie. A WebSocket connection proves its
  account with a one-time ticket in its first message. Guests keep playing in rooms for free play, unrated.
- Per account the server keeps a display name (generated, or chosen from a checked set of characters), a rating per
  mode and automation level, ownership records, and a short match history. It keeps no IP address and nothing about
  a device.
- Queue matches are rated, teams as a whole, bots included. Only the level "fully scripted" is ranked (a tier is
  shown, a ladder exists); the other levels are rated for matchmaking alone.
- One queue per mode; similar strength first, a search that widens with the wait, bots of fitting strength on free
  seats, even teams, invited groups kept together.
- Every server keeps its own accounts in one SQLite file. Commands for migration, backup, restore and housekeeping.
- A server started without `--accounts-db` behaves exactly as before.

## 2. How registration, sign-in and entering a room work

**Registration.** The page calls `POST /api/register/options`. The server makes a challenge, a fresh account id (16
random bytes, also the WebAuthn user handle) and a generated name, and keeps them in memory for five minutes under
a handle. Nothing is written to the database. The browser runs `navigator.credentials.create` with these options
(discoverable credential required, attestation "none"), and the page posts the authenticator's answer with the
handle to `POST /api/register/verify`. The server takes the pending ceremony out of memory (so its challenge can
never be used twice), lets the library verify the answer against the expected challenge, origin and relying-party
id, and only then inserts the account, its passkey and its standard characters in one transaction and sets the
session cookie.

**Sign-in.** `POST /api/login/options` returns a challenge without any credential list; the authenticator offers
the passkeys it holds for this domain. `POST /api/login/verify` looks the credential up by its id, checks that the
user handle the authenticator names is the account the credential is stored for, and lets the library verify
signature, origin, relying-party id, challenge and signature counter against the stored public key. Every failure
answers `401 {"error":"authFailed"}`, whatever its cause. A sign-in on a browser that already has a live session of
the same account renews that session in place. A sign-in with another account's passkey switches the browser to
that account; that is what a sign-in is for. The verification runs against the counter read when it started; the
sign-in counts only if, in one transaction afterwards, the passkey still exists, still belongs to the account and
its stored counter is still below the new one.

**Session.** 32 random bytes in a cookie: `HttpOnly`, `SameSite=Strict`, `Path=/`, and under https `Secure` with
the `__Host-` prefix. It lasts 12 hours *(default)*. The server keeps only the SHA-256 of the token, in memory;
a restart signs everybody out, and a token means nothing to another server. A session ends by sign-out, by the
removal of the passkey it was opened with, by the deletion of its account, by a newer session taking its place
(at most 8 per account) or by its time running out. Whatever ends it, the ceremonies it started and its tickets end
in the same step, and the connections opened with it are told (below). Every action of the account interface asks
whether its session is still alive when it starts and again after every wait: a request's body is read to its end
before the session is looked up, and after the library has verified an answer the session is asked once more
before anything is written.

**Confirmation of sensitive actions.** Adding a passkey, removing one and deleting the account each need a
confirmation of their own, every time. Being signed in is not enough, however recently: an account has no recovery,
so nothing that can take it away or open it to somebody else rides on a cookie alone. The page asks
`POST /api/confirm/options {action, id?}` (`id`: the passkey to remove); the ceremony is bound to the session, the
account and the action, and names that account's passkeys, so the browser offers only those.
`POST /api/confirm/verify` accepts an answer only from a passkey of that account and from the session that started
the ceremony, and returns a confirmation: 32 random bytes that work once, for two minutes *(default)*, for that
action (and that passkey) from that session. The action carries it; the server spends it on the first look, whether
it fits or not. Anything else, another account's passkey included, is `401 authFailed`: nobody is signed in, the
cookie is untouched, nothing is confirmed, and the page does not send the action. A confirmation never sets a
cookie, is kept only as a SHA-256 in memory, and ends with its session. Adding a passkey therefore shows two
dialogs: an existing passkey confirms, then the new one is created.


**Entering a room.** The page asks `POST /api/ticket` for a room ticket (32 random bytes, 60 seconds, one use) and
sends it as `ticket` in the `hello` of its WebSocket connection. The server redeems it and from then on knows the
connection by the account: the name shown is the account's name from the database, whatever `name` the hello
carried. Without a ticket the connection is a guest's, as before. A ticket travels in a message body; neither it
nor the session token ever appears in an address or a log line. An account has one live connection: a newer one
takes over the older one's place in a room (a reload, a second tab), and the older one is closed.

A connection is an account's only while the account session it was opened with is alive. When that session is
signed out, loses its passkey, is pushed out by a newer one or its account is deleted, the connection is closed
(code 4001). When the session's time runs out, the connection goes on as a guest's: it keeps its room and its seat
(a match is not thrown away because twelve hours passed, and its result is still booked for the account that was
seated and told to that connection), and it loses the account's standing, its party and its search; the client
gets a `welcome` without `account`. The server learns of an ended session at once through the session store,
checks on every message that the session behind the connection is alive, checks on every `hello` that the account
still exists, and once a minute looks at every connected account again.

**What the client claims and what the server knows.**

| The client says | The server decides |
|---|---|
| a ceremony handle and the authenticator's answer | whether the answer verifies against the challenge it issued and the key it stored |
| a cookie | which account and which passkey the session belongs to, and whether it is still alive |
| a ticket | the account and its name |
| a name in `hello` | used for guests only, sanitised; ignored for accounts |
| "queue me for 2v2" | the rating it queues with, the team, the seat, the opponents, the bots |
| commands during the match | every command is checked by the rules core, as before |
| nothing about results | the result is the one the server's own match ended with |

## 3. Data

One SQLite file. Times are unix seconds (`_at`) or days (`_day`) where a day is precise enough.

| Table | Columns | Notes |
|---|---|---|
| `account` | `id`, `kind` (player, bot), `display_name`, `name_key` (unique), `name_chosen`, `created_day`, `last_seen_day` | The id is random and says nothing. Bots are rating identities (`bot:<type>`) without passkeys |
| `passkey` | `credential_id`, `account_id`, `public_key` (COSE), `counter`, `label`, `created_at`, `last_used_day` | The label is the owner's own note. No AAGUID, no transports, no backup flags, no attestation |
| `rating` | `account_id`, `mode`, `level` (human, base, noMovement, full), `mu`, `sigma`, `matches`, `wins`, `losses`, `draws`, `updated_day` | One row per account, mode and level, written when a match is booked |
| `match` | `id`, `mode`, `level`, `map`, `ranked`, `outcome` (finished, aborted), `winner`, `ended_at`, `duration_s` | Only matches made by the queue |
| `match_player` | `match_id`, `seat`, `team`, `account_id`, `is_bot`, `result`, `left_early`, `mu_before`, `sigma_before`, `mu_after`, `sigma_after` | The short history. On deletion of an account its seat keeps team and result and loses the link and the numbers |
| `entitlement` | `id`, `account_id`, `kind` (character, skin, item), `item`, `source` (standard, grant, purchase), `receipt_id`, `acquired_day`, `revoked_at` | Unique per account, kind and item. A purchased entry must point to a receipt |
| `receipt` | `id`, `account_id`, `provider`, `provider_ref` (unique per provider), `status` (paid, refunded, revoked), `amount_minor`, `currency`, `created_at`, `detail` | Empty today; no payment exists. It outlives its account without the link, because accounting records have their own retention |
| `preset_library` | `account_id`, `data` (JSON), `updated_at` | The account's build-order presets as one checked document (`docs/build-orders.md`); read and replaced through `GET` and `POST /api/account/presets`, part of the export, deleted with the account |
| `schema_migration` | `version`, `name`, `applied_at` | |

**Ownership.** Every account gets the ten standard characters as rows with the source "standard" (`lux, hush,
magpie, halo, afk, oma, opal, volty, mvp, sudo`; the ids are configuration, and HALO's rename will be a new id plus
a migration). When the standard set grows, an account receives the newcomers at its next sign-in. `grant` adds an
entry without a purchase; `recordPurchase` writes a receipt and what it bought in one transaction and refuses a
provider reference it has seen. Neither is reachable from outside yet. A test holds that the tables carry a purchase.

**Not in the database, by construction:** IP addresses, user agents, authenticator make or model, e-mail, real
names, session tokens, tickets, challenges. A test reads the column list of `passkey` to keep it that way.

**In memory only, expiring:** pending ceremonies (5 minutes), sessions (12 hours), tickets (60 seconds), and the
attempt counters. A counter is kept per rule and per caller; the caller is an HMAC of the address (IPv4 whole, IPv6
by its /64) under a key that is random per process and never stored, so the counters cannot be turned back into
addresses and are gone after a restart.

**Rights of the person.** `GET /api/account/export` downloads everything the database holds about the account as
JSON, including the rating numbers that the interface otherwise does not show. `POST /api/account/delete` removes
the account, its passkeys, ratings and ownership rows, cuts the link from its seats in other players' match rows
and from receipts, ends its sessions and closes its connections. Renaming is the correction of the only free text.

**Retention** *(defaults)*: match history 180 days (daily housekeeping in the running server, or `prune`);
accounts until their owner deletes them, with an optional deletion after N days without a sign-in
(`--inactive-days`, off by default). Backups are the operator's to rotate.

**Erasure journal.** A deleted account must stay deleted when an older backup is restored. Every deletion appends
a line to `<database>.erasures`: the time and the SHA-256 of the account id. The id is random and no longer exists
anywhere else, so the line identifies nobody; it only lets `restore` find the row in an old copy and delete it
again. `prune --erasure-days N` drops lines older than the backup retention.

## 4. Library and database

**WebAuthn: `@simplewebauthn/server` 14.1.0, MIT.** It verifies registration and authentication answers (client
data, origin, relying-party id hash, challenge, flags, COSE keys, signatures for EdDSA, ES256 and RS256, the
signature counter). Reasons: it is the usual choice for WebAuthn on Node; it is widely used and
maintained (this release is from 2026-11-06); it is written in TypeScript and runs on Node 22 or newer without a
native build; its interface maps one to one onto the four steps of the two ceremonies. It brings 24 packages of its
own (ASN.1 and X.509 parsing, CBOR), all under MIT, BSD-3-Clause, Apache-2.0 or 0BSD. The server writes no
cryptography of its own: it generates random bytes with `node:crypto`, hashes tokens, and passes everything else to
the library. The software authenticator in the tests signs with `node:crypto` and is test code only.

Only `packages/accounts` depends on the library; `sim` stays without dependencies.

**Database: the built-in `node:sqlite` of Node 22.** Checked on this Node (22.23.4, SQLite 3.53.3): it loads
without a flag, supports STRICT tables, foreign keys, WAL, `VACUUM INTO` and BLOBs, and needs no native add-on and
no service. It is still marked experimental in Node 22 and prints one warning per process; the code uses its small
core only (`DatabaseSync`, `prepare`, `run`, `get`, `all`, `exec`), and every statement lives in two files
(`db.ts`, `store.ts`). It is synchronous, which fits: account writes are few, short, and outside the tick loop (a
match is booked once, after its last tick, in one transaction). The alternatives were `better-sqlite3` (a native
add-on and one more dependency for the same engine) and PostgreSQL (the usual database for an official server at
scale, but a service of its own, which this design excludes and a community server should not
need). If the official server outgrows one file, `store.ts` is the seam.

## 5. Rating

**Method.** The Bayesian approximation of Weng and Lin ("A Bayesian Approximation Method for Online Ranking", JMLR
2011), Bradley-Terry form with full pairing; it is the method behind the OpenSkill libraries. Every account has a
mean `mu` and an uncertainty `sigma` per mode and level, starting at 25 and 25/3. A team's strength is the sum of
its members' means, its variance the sum of their variances; the team's result moves every member, each in
proportion to the member's own share of the team's variance. Implemented from the paper in `rating.ts` (about
forty lines of arithmetic); a test holds the published reference value.

**Why this one.** It rates teams as a whole, which Elo and Glicko do not without an invented rule. It carries an
uncertainty, so a new account moves fast, an old one slowly, and the matchmaker can tell "new" from "average". It
is a closed formula that can be checked by hand. It is free to use; TrueSkill, which it approximates, is patented.

**Numbers** *(defaults)*: `beta` 25/6 (between two well-known ratings, one beta of difference is about a 67 % chance in a 1v1), `tau` 25/300
added to every variance before a match so that a rating never freezes, variance floor factor 0.0001.

**What is rated.** Only matches the queue made and the server played. All of them update ratings, for every level.
Bots are rated like players, one identity per bot type and mode. A bot type that sits on several seats of one match
is rated once (mean of its seats' changes).

**Rules for matches that do not end normally.**

- A match that ends with a destroyed Core counts for everybody as it ended. Two Cores falling in the same tick is
  a draw.
- Whoever gave up the seat before the end (left the room, or stayed disconnected past the 60-second reconnect
  grace) is rated as a loser, also if the team won without them. The others are rated on the real result.
  Coming back before the end clears this.
- An aborted match (server stopped, internal error, every person gone) changes no rating, except that a person who
  had left before the abort is rated as having lost against the other team. Bots gain nothing from an abort.
- A match is booked once: history and ratings in one transaction keyed by the match id.

**What is shown.** A tier, never a number. The tier is read from the cautious estimate `mu - 2 * sigma`:
"Unplaced" for the first 5 matches, then Bronze (below 14), Silver, Gold (from 19), Platinum (from 24), Diamond
(from 29) *(defaults; names and bounds are configuration)*. Tiers are shown for ranked modes only. The ladder
(`GET /api/ladder?mode=`) lists placed players of a ranked mode by that estimate, with names and tiers.

**Staged histories** (`packages/accounts/test/rating.test.ts`):

| History | Result |
|---|---|
| Two new players, one wins | 27.6352 / 22.3648, uncertainty 8.0655: the published values of the method |
| A new account of true strength 35 plays thirty 1v1 against settled opponents at 25 | wins at least 24; mean above 31; uncertainty falls with every match, from 8.33 to below 4.5; the first match moves it more than four times as far as the last |
| Twelve hidden skills from 10 to 44, 1,500 2v2 matches with random partners | rank correlation between skill and rating above 0.95; best and worst more than 20 apart; every uncertainty between 0.8 and 3; the field's mean stays at 25 ± 1.5 |
| 35 + 15 against 25 + 25, equal uncertainties | the model sees 50 %; both winners gain the same amount, both losers lose that amount: the strong player is not paid for carrying, the weak one not punished |
| A favourite (above 90 %) wins or loses | losing costs more than eight times what winning pays |
| A veteran and a newcomer on one team | their changes are in the ratio of their variances; the newcomer's uncertainty falls clearly, the veteran's hardly |
| Three bot types of fixed strength 22, 27, 31 in 4,000 2v2 matches next to 40 changing players | the bots end in the right order with gaps of 5 ± 2.5 and 4 ± 2.5; after the first 1,000 matches each bot's rating stays in a band narrower than 6, early and late means agree within 1.5, uncertainty settles between 0.5 and 2 |
| One bot type on three seats of one match | rated once, slightly down for two losses and a win |
| A member leaves a match the team wins | the leaver loses exactly what a loser of that match loses, the one who stayed gets the win |
| The same match aborted | only the leaver's rating changes |

## 6. Matchmaking

`packages/accounts/src/matchmaking.ts` is a pure function from the waiting tickets, the usable bots and the time to
the matches to start; `packages/server/src/queue.ts` calls it once per second for every queue that has tickets.

1. A ticket is one account or one party. A party is an invited group: one account opens it and gets a code of six
   letters, others join with the code, the leader starts the search. A party is never split and plays on one team.
   It cannot be larger than a team of the mode.
2. A ticket's strength is the mean of its members' rating means.
3. Every ticket has a window around its strength: 2.5 at the start, plus 0.25 per second waited, at most 12.5
   *(defaults)*. Two tickets may meet if their strengths differ by no more than the wider of their two windows.
   Between settled ratings a gap of 2.5 is about a 59 % match in a 1v1, a gap of 12.5 about 87 %. Nobody is ever
   matched further away than that.
4. The ticket that has waited longest is served first and takes the closest tickets that still fit into two teams.
5. If seats stay free, the match waits for people until its oldest ticket has waited 20 seconds *(default)*; then
   bots take the free seats. An operator can turn bots off; then a match starts only when every seat has a person.
6. Teams: among all ways to put the tickets on two teams, the one with the most even number of people per team,
   and among those the one with the smallest difference in summed strength.
7. Bots: the bot types of the mode's default roster and the Program bots, each with its own rating in that mode.
   A free seat gets the bot whose rating brings the two sums closest together; a type already in the match is
   taken again only if no other is within 2 of it.
8. A queue match plays in a room of its own kind: seats and bots are fixed, nobody is host, nobody else can enter
   by its code, and it cannot be restarted. After the match the players get a `result` message.
9. A search and a party need a live connection: both end when it drops. A queued account cannot open or join a
   room, and an account in a room cannot queue.

Rooms for free play are untouched: any guest or account opens one, picks seats and bots, and nothing is rated.

Staged queues (`packages/accounts/test/matchmaking.test.ts`): close pairs meet at once and nobody crosses a gap of
9; a gap of 8 is bridged after one side waited 22 seconds; 20 apart never meet; the longest wait is served first;
a lone player gets the bot nearest in strength after 20 seconds and none before; of two unequal players in a 2v2
the weaker one gets the stronger bot; 30, 28, 22, 20 split into 30 + 20 against 28 + 22; eight mixed players split
into sums at most 1 apart; a pair stays whole whatever that does to the balance; a group of three and a pair land
on different teams of four; two groups of three face each other with one bot each.

## 7. Community servers: what an operator decides

Every server keeps its own accounts and ratings. Nothing is shared between servers and nothing is sent anywhere.

**The domain.** A passkey is bound to the relying-party id, a domain name, and works on that domain and its
subdomains only. This is what WebAuthn is for (a page on another domain cannot ask for the passkey), and it has
consequences:

- Choose a domain you will keep, before the first account exists. Use a domain you own, not a hoster's shared one.
- `--origin` is the exact web address players open (`https://play.example.org`); several can be given. By default
  the relying-party id is the host of the first origin. Naming the registrable domain instead
  (`--rp-id example.org`) lets you move the game between subdomains later by changing `--origin` alone.
- Moving the machine, the hoster or the IP address changes nothing as long as the domain stays.
- Changing the relying-party id makes every existing passkey useless on the new one. The accounts are still in the
  database, but nobody can open them. This software has no migration for that (section 11). If you must move, keep
  the old address running and tell your players.
- Passkeys need https. Plain http is accepted for `localhost` only, for development.
- A player's passkey for your server opens nothing on the official server or any other, and the other way round.

**What can be set.**

| Option of `packages/server/src/main.ts` | Meaning | Default |
|---|---|---|
| `--accounts-db <file>` | turns accounts on; the SQLite file (created if missing, migrated at start) | off |
| `--origin <https://host>` | web address of the game; required; repeatable | |
| `--rp-id <domain>` | the domain passkeys are bound to | host of the first origin |
| `--rp-name <text>` | name the browser and the passkey manager show | Cyberlane |
| `--server-name <text>` | shown in the client, written into exports | the relying-party id |
| `--privacy-url`, `--imprint-url` | links the account panel shows (https address or a path on the server) | none |
| `--registration open\|closed` | closed: existing accounts sign in, nobody can create one | open |
| `--user-verification preferred\|required` | required refuses authenticators that cannot verify their user (PIN, fingerprint) | preferred |
| `--trust-proxy` | the server is behind your own reverse proxy: take the caller's address from the last entry of `X-Forwarded-For` | off |
| `--queue-modes <id,id>` | modes that have a queue | every mode |
| `--rated-queue` | enables rated queues after every buyable block passes the balance hunt | off |
| `--no-queue-bots` | never fill seats with bots | bots fill |
| `--history-days <n>` | delete match history older than this; 0 keeps it | 180 |
| `--inactive-days <n>` | delete accounts not signed in for this long; 0 never | 0 |

The C++ match server (`cyberlane_server`, the one the game ships) has no accounts and no queues yet and refuses
every option of this table except `--origin` and `--trust-proxy` at start.

Set through `startServer({ accounts, queue })` only, with no command-line option yet: session and ticket lifetimes,
the attempt limits (5 new accounts per caller and hour, 300 per server and hour, 30 ceremonies per caller in five
minutes, 240 account requests per caller and minute, 5 renames per account and hour), the rating numbers, tier
names and bounds, the matchmaking numbers, the standard characters, the largest number of passkeys per account (8).

**Behind a reverse proxy.** Terminate TLS in front, forward `/ws` (WebSocket) and `/api/` to the server, and set
`--trust-proxy` only if that proxy is yours and overwrites `X-Forwarded-For`; otherwise every player counts as one
caller (the proxy's address), or a client could forge its own. Configure the proxy's own access log to your stated
retention: this software logs no address, but a proxy usually does. The exception is the C++ match server, which names
the address of a connection it refuses or closes for abuse (`native/server/README.md`, "What is logged").

**Backup and restore.**

```
npm run accounts -- status  --db accounts.db
npm run accounts -- backup  --db accounts.db --out backup-2026-11-16.db    # safe while the server runs
npm run accounts -- verify  --file backup-2026-11-16.db
npm run accounts -- restore --db accounts.db --from backup-2026-11-16.db   # server stopped
npm run accounts -- prune   --db accounts.db --history-days 180 --inactive-days 365 --erasure-days 30
npm run accounts -- reset-name     --db accounts.db --name <display name>  # an offensive name
npm run accounts -- delete-account --db accounts.db --name <display name>  # an erasure request made outside the game
npm run accounts -- migrate --db accounts.db                               # the server does this at start too
```

`backup` writes a consistent copy (SQLite's `VACUUM INTO`), checks its integrity and never overwrites. `restore`
checks the copy first, keeps the database that was in place next to it, migrates the copy to the current schema
and replays the erasure journal. A backup holds personal data: keep it encrypted, away from the game host, and no
longer than you say you do. Copy `accounts.db.erasures` off the host as well, and more often than the database:
without it a restore cannot know who asked to be deleted since the backup. Losing the database without a backup
loses every account; no player can recreate one, because the server's half of each passkey is gone.

**Migrations** are numbered and applied at start, each in a transaction. A database written by a newer server is
refused by an older one.

## 8. Protection

**Enforced, each with a test:**

- Every ceremony answer is verified by the library against the challenge the server issued, the configured origins
  and the relying-party id. A response made for another origin or another relying party is refused.
- A challenge is single-use and expires after five minutes. It is removed from memory before verification, so a
  second use fails even if the first one failed. A recorded response under a fresh ceremony fails on the challenge.
- A signature counter that does not increase is refused (a cloned authenticator); passkeys that always report 0
  are accepted, as the specification allows. The counter is committed against the stored value in a transaction
  after the verification, so two sign-ins with the same counter cannot both succeed however they overlap, the
  stored counter never moves backwards, and a passkey removed during the verification of its sign-in opens nothing.
- A foreign key, an unknown credential, a credential presented for another account, a malformed answer and an
  unknown handle all get the same `401 authFailed`. Registration never tells whether anything exists, and the
  sign-in options contain no credential list. An answer for an unknown credential goes through the same signature
  verification as one for a known credential (against a throw-away key), and the account check comes after the
  verification. This evens out the work; it is not a constant-time guarantee (section 11).
- A registration answer is accepted with the attestation statements "none" and "packed" without a certificate
  chain (self attestation) only. A statement that carries a chain is refused before the library looks at any
  certificate, so no revocation list or metadata is ever fetched.
- No action of the account interface outlives its session. The body of a request is read before the session is
  looked up, and the session is asked again after every wait. A request held open across a sign-out, a session
  that ran out, and a ceremony whose session ended all do nothing.
- A re-confirmation is bound to the session and account that ask for it. Another account's passkey confirms
  nothing, signs nobody in and switches nothing.
- A connection stops being an account's when its account session ends, for whatever reason (section 2).
- A match is booked whether or not its participants still have accounts: a deleted participant's seat is written
  without link and numbers, the others' ratings and history are written as usual. A booking counts as done only
  when the write succeeded and is tried again (five times) if the database refuses it.
- An erasure is on the disk (fsync of the journal line, and of the directory when the journal is new) before the
  account is deleted.
- Attempts are limited per caller and, for registration, per server; `429` with `Retry-After`. A failed ceremony
  does not use up a registration.
- The session token is in a `HttpOnly`, `SameSite=Strict` cookie (`Secure`, `__Host-` under https). The page's
  scripts cannot read it, which matters in a game that runs player scripts. Nothing is put into `localStorage`.
- Every `POST` needs an `Origin` header from the configured origins and a JSON content type; a `GET` marked as
  cross-site is refused; no CORS header is ever sent; every answer is `no-store`. Bodies are limited to 64 KiB.
- The WebSocket refuses pages from other origins. A ticket lasts 60 seconds and works once.
- Tokens and tickets are never in an address. The log contains no token, ticket, credential id, address or player
  name (a test searches it).
- Display names are ASCII letters, digits and single separators, 3 to 16 characters, unique without regard to
  case and separators, with a few reserved words. In a room a seat says whether its player is an account, so a
  guest who types an account's name is still marked as a guest.
- Configuration that would be unsafe is refused at start: an origin without https (except `localhost`), an origin
  outside the relying-party id, an IP address as relying-party id.
- Adding a passkey, removing one and deleting the account each need their own confirmation, every time: a passkey
  ceremony bound to the session, the account and the action, whose result works once, for two minutes, for that
  action (and that passkey) only. A session signed in a second ago does none of them without it. A ceremony started
  by one session cannot be finished by another and ends with its session; the last passkey and the passkey in use
  cannot be removed.

**Threat overview.**

| Threat | State | What could be done later |
|---|---|---|
| Phishing a credential on a look-alike site | Defended: there is no secret to type, and a passkey answers only for its domain | |
| Replaying a captured ceremony | Defended: single-use, expiring challenges | |
| Stealing the session with a script in the page | Defended for the cookie (`HttpOnly`). A script running in the page could still act as the player while the page is open | A strict Content-Security-Policy on the game page; keep player scripts in their worker without network access |
| A stolen session cookie (malware, a shared machine) | Limited: it works for at most 12 hours and until the owner signs out, and it reads the account, renames it, plays and queues as the account. It cannot add a passkey, remove one or delete the account: each of these needs a passkey confirmation of its own, every time, and the confirmation is returned only to the page that ran the ceremony. A request that was under way when the session ended does nothing | Bind the session to the device (Device Bound Session Credentials) once browsers offer it |
| Confirming a sensitive action with the wrong account's passkey (several accounts on one authenticator) | Defended: the confirmation is bound to the account, another account's passkey is refused and nothing is retried | |
| Requests from another site (CSRF), another site opening the socket | Defended: `SameSite=Strict`, Origin checks, JSON-only bodies, tickets | |
| Finding out whether an account or a passkey exists | Defended in what is answered: uniform answers, no lists. Reduced in how long it takes: unknown and known credentials go through the same signature check, but equal timing is not measured or promised. A credential id is 16 or more random bytes and is published nowhere, so there is little to probe. Display names are public by design | A fixed minimum answer time for sign-in failures |
| Guessing tokens, tickets, handles | Defended: 144 to 256 random bits, short lifetimes | |
| Flooding registration or sign-in | Limited per caller and per server; state in memory is capped | Proof of work or a waiting room at registration; limits at the reverse proxy |
| A cloned authenticator | Detected if the authenticator counts, also when original and clone sign in at the same moment; synced passkeys do not count | Tell the owner and offer to remove the passkey |
| A connection that stays an account's after sign-out, expiry or deletion | Defended: closed, or made a guest's on expiry (section 2) | |
| Deleting the own account to cancel a match's booking for the others | Defended: the match is booked around the deleted account | |
| An authenticator answer that makes the server fetch something (certificate revocation lists) | Defended: statements with a certificate chain are refused unread | |
| A server that learns who its players are | Reduced: no address, device, e-mail or name is stored. The operator still sees connections live, and a reverse proxy may log addresses | Operator guidance on proxy logs (section 7) |
| A stolen database or backup | The file holds public keys and pseudonymous play data, nothing that opens an account elsewhere or on this server | Encryption at rest is the operator's (disk or backup) |
| One person with many accounts (smurfs, ladder farming, dodging a reputation) | **Not defended.** An anonymous account costs nothing. Limits only slow mass creation | Placement matches before ladder entry (present: 5); fast-moving uncertainty for new accounts (present); optional proof of personhood or a paid entry are policy questions, not built |
| Arranged matches (win trading, throwing, queueing at the same moment to meet) | **Not defended.** The server only checks that the match was played by the rules | Do not match the same accounts repeatedly; flag unusual result patterns from the match history; ladder seasons |
| A script client that plays better than its owner in a mode that forbids scripts | **Not defended and not defendable** (spec section 5); this is why only "fully scripted" is ranked | |
| Leaving to dodge a loss | Defended by rule: leaving is a loss | A cooldown before the next search after leaving |
| Offensive names | Reduced by the character set and reserved words; `reset-name` for the operator | A report function and a word list are moderation features, not built |
| A malicious or careless operator of a community server | **Not defended**: that server's accounts and ratings are the operator's. A passkey for it works nowhere else, which limits the damage to that server | Say clearly in the client which server one is on |
| Losing every passkey | **Not recoverable, on purpose** | An optional recovery code would be a second secret to keep; not built |
| Loss of the database | Backup and restore commands; nothing automatic | Scheduled backups, restore drills |

## 9. Facts for the legal texts

No privacy notice, terms or operator identification are written here. What this implementation does, for whoever
writes them:

- **Stored per account:** a random account id; per passkey its credential id, public key, signature counter, an
  optional note typed by the owner, the creation time and the day of last use; a display name (generated or
  chosen); the day of creation and the day of last sign-in; per mode and automation level a rating (two numbers)
  and counts of matches, wins, losses and draws; ownership records; per queue match played: mode, map, team, seat,
  result, whether the player left early, the rating before and after, end time and duration.
- **Not stored:** e-mail, password, real name, date of birth, IP address, user agent, device or authenticator
  model, location. No biometric data reaches the server: fingerprint or face checks stay inside the authenticator.
- **Processed in memory only:** the caller's network address, as a keyed hash, for attempt limits of at most one
  hour; session tokens (12 hours); room tickets (60 seconds); pending passkey ceremonies (5 minutes).
- **On the person's device:** one cookie, `__Host-cl_session` (`cl_session` on a `localhost` development server),
  holding the session token; it is needed for the sign-in the person asked for. The passkey itself is kept by the
  person's authenticator or passkey provider, not by this software. The game client additionally keeps its
  connection token in `sessionStorage` and settings in `localStorage` (see `packages/client/README.md`).
- **Visible to other players:** the display name; in a room, whether a player has an account; in ranked queue
  rooms and on the ladder of ranked modes, the tier. Rating numbers are not shown to anybody; the account's owner
  gets them in the data export.
- **Automated processing:** the rating is computed from match results and decides whom the queue matches a player
  with and which tier is shown. Nothing else is decided automatically; there are no automatic bans.
- **Rights in the interface:** a copy of all data (export), deletion of the account, correction of the name.
- **Retention defaults:** match history 180 days; accounts until deleted by their owner, optionally after N days
  without a sign-in if the operator sets it; a deleted account leaves a hash of its random id in the erasure
  journal until the operator prunes it (recommended: the backup retention); backups as the operator rotates them.
- **Recipients:** none. The software contacts no third party: it makes no outgoing request of its own, and the one
  path in the WebAuthn library that could (fetching a certificate revocation list or authenticator metadata while
  checking an attestation certificate) is closed, because answers that carry a certificate chain are refused
  before that check (a test holds that nothing is fetched). Hosting, reverse proxy and backup storage are the
  operator's choices and belong in the notice.
- **Recovery:** losing all passkeys loses the account; the operator cannot restore access and cannot prove to whom
  an account belongs. A request for access or erasure can therefore be served through the signed-in account, or by
  display name through the operator's commands if the operator is satisfied the request is genuine.
- **Age:** no age is asked or checked.
- **Purchases:** none exist. The receipt table is empty and unused.
- **Operator identification:** nothing in the implementation; the panel links whatever `--imprint-url` and
  `--privacy-url` name.

## 10. Decisions taken here

1. Sessions are a cookie plus one-time room tickets, not a token handled by page scripts.
2. Session 12 hours, a confirmation for every sensitive action (good for two minutes, once), ticket 60 seconds,
   challenge 5 minutes.
3. No recovery code. Recovery is a second passkey and nothing else.
4. User verification is "preferred", not "required", so that security keys without a PIN can be used.
5. Nothing about the authenticator is stored, not even whether a passkey is synced; the owner's own note tells
   passkeys apart. The passkey in use cannot be removed; the last one cannot be removed.
6. Display names: ASCII, 3 to 16 characters, unique; a generated name of the form `QuietRelay4821` until one is
   chosen. No word filter.
7. A rating is kept per mode id and level. A mode id fixes its level today (`4v4-human` is a mode of its own), so
   the pair is redundant now and ready for modes that offer several levels.
8. The queue needs an account. Guests play in rooms for free play.
9. Every queue match is rated, also in levels that are not ranked; only ranked levels show a tier and have a ladder.
10. Leaving is a loss for the leaver; an aborted match changes nothing else; a draw is a draw.
11. Tiers: Unplaced for 5 matches, then five tiers on `mu - 2 * sigma` with bounds 14, 19, 24, 29.
12. Matchmaking numbers as in section 6; bots fill after 20 seconds; the map is drawn from the mode's maps.
13. Bots start unrated like everybody and find their rating by playing. Every bot type has one rating per mode.
14. An account has one live connection; a newer one takes the older one's seat.
15. Match history is kept 180 days; inactive accounts are not deleted unless the operator sets it.
16. The server log names no player and no address, except that the C++ match server names the address of a connection
    it refuses or closes for abuse (section 7, "Behind a reverse proxy"). The existing line "room created by <name>"
    now says "by an account" or "by a guest".
17. The protocol version is 2 (`hello.ticket`, `queue`, `unqueue`, `party`; `party`, `queue`, `result` from the
    server; room info carries the kind of room and whether a seat's player is an account).
18. The standard characters are written as rows per account, not implied.
19. Adding a passkey, removing one and deleting the account
    need a confirmation of their own every time: a ceremony bound to session, account and action whose result
    works once, for two minutes. There is no window after a sign-in in which the cookie alone is enough. A general
    sign-in is never used for it; a sign-in with another account's passkey still switches the account.
20. When an account session runs out, its connection becomes a guest's and keeps
    its seat; every other way a session ends closes the connection. A running match is booked for the account
    that was seated either way.
21. A participant deleted during a match counts for the others' ratings with the
    rating the match was made with; nothing is written for the deleted account.
22. Attestation statements: "none" and self-attested "packed" are accepted, every
    statement with a certificate chain is refused. Self attestation is accepted because a browser may pass it
    through although none was asked for; refusing it would lock those authenticators out.
23. A booking that fails in the database is retried with the matchmaker's ticks, up
    to five times.
24. *(In the game client.)* The Operative for a queue match is chosen in the lobby, before the search,
    and told to the server at once (a `figure` message outside a room is kept on the session). A queue match starts
    the moment the matchmaker has found it, with fixed seats; a pick phase after that would be a second wait and a
    chance to back out after seeing the opponents. Two players may bring the same Operative, as in free rooms; bots
    take the others. Without a choice the server assigns one.
25. *(2026-11-17)* At the end of a queue match the result with the change of tier is shown over the match view's end
    screen and stays in the lobby next to the queue until the next search. Going back to the lobby leaves the queue
    room; leaving while the match runs is offered in the room view with the words "counts as a defeat".
26. *(2026-11-17)* The game asks `GET /api/session` before it asks for a ticket or the account. That answer and
    `GET /api/info` never carry an error status, also for guests and on servers without accounts, so that playing as
    a guest leaves no failed request in the browser's console.
27. *(2026-11-17)* `npm run dev` runs with accounts against `tmp/accounts-dev.db` on a fixed port (5173) and has to
    be opened as `http://localhost:5173`; `CYBERLANE_GUESTS=1` starts it without accounts as before.
28. *(2026-11-17)* A connection closed with code 4001 is not reopened by the client on its own; the lobby offers a
    button. Otherwise two pages of one account would take the connection from each other for ever.

## 11. Not built, and known limits

- **No migration between relying-party ids** and no Related Origin Requests document. Changing the domain strands
  the accounts.
- **No configuration file.** Limits, lifetimes, tiers, rating and matchmaking numbers are options of `startServer`.
- **The game client is wired for the lobby only.** Sign-in, tier, party, queue, the result at the end of a match and
  the Operative for queue matches are in the game (`packages/client/README-accounts.md`). Not in the game yet: the
  ladder, ownership in the figure choice (every account owns the standard ten), a dialog of its own for deleting.
- **Script clients outside a browser have no ready-made way to hold an account.** Nothing in the interface needs a
  browser: a headless client can keep an ES256 key, answer the two ceremonies itself and send the server's origin
  (the software authenticator in `packages/accounts/test/authenticator.ts` does exactly that). `botclient` was not
  touched, so no such client ships. The bots that fill seats run inside the server and are rated as bot types.
- **Bots are not calibrated.** Each bot type starts at the default rating and learns from queue matches, so the
  first matches against bots on a new server are poorly matched. A command that plays bot-against-bot matches
  headless before opening would fix that.
- **No moderation tools** beyond `reset-name` and `delete-account`: no reports, no bans, no word filter.
- **No seasons, no decay of inactive ratings, no anti-collusion checks** (section 8).
- **The rating does not look at performance inside a match,** only at the result.
- **A party's strength is the plain mean** of its members; premade groups get no adjustment.
- **Booking a match is a synchronous write** (one transaction, milliseconds, with an fsync). On a server with many
  simultaneous matches this pauses the other matches' clocks for that moment. Moving the database to a worker is
  the remedy if it shows.
- **Sessions do not survive a restart** (by design), and a restart aborts running matches as before.
- **`node:sqlite` is experimental in Node 22** and prints a warning at start.
- **The name on a passkey in the person's passkey manager** is the generated name from the moment of creation; it
  is not updated when the account is renamed.
- **Spectators, replay viewer and hosting** of M7 are not part of this work.
- **Purchases:** tables only. No payment, no receipt delivery, no withdrawal flow.
- **One process.** Queues, sessions and limits live in the memory of the one server process.
- **No timing guarantee for sign-in failures.** Unknown and known credentials cost one signature verification each,
  but against keys of possibly different kinds, and a malformed answer or an unknown ceremony is refused earlier.
  Nothing was measured over a network.
- **The erasure journal's durability is written, not proven.** The lines are fsynced; a power cut was not staged.
- **A deleted account's id stays in the server's memory until its running match is booked** (the queue needs it to
  book the match for the others), and in the attempt counters for at most an hour. Neither reaches the disk.
- **Bookings waiting for a retry are lost if the server stops** before the retry; the match then has no record.
- **A connection whose account was deleted by the operator's command** is closed at the next sweep (within a
  minute); until then it cannot queue or open a party, and a `hello` makes it a guest's.

## 12. Tests

`npm test` runs them (Node test runner; servers on 127.0.0.1, port 0, in-memory databases, temporary directories).

- `packages/accounts/test/passkeys.test.ts`: registration and sign-in against a software authenticator; refused:
  wrong origin, wrong relying party, reused challenge, replayed response, expired challenge, counter going
  backwards, foreign key, unknown credential, another account's handle, garbage, missing user verification;
  session lifetime and sign-out; tickets; second passkey, removal rules; limits; unsafe configuration.
- `packages/accounts/test/store.test.ts`: migrations step by step with data, refusal of a newer schema, rollback
  of a failing step; backup, refusal of junk, restore with erasure replay; booking matches once; export and
  deletion down to "no column still holds the id"; housekeeping; ownership with a purchase; names.
- `packages/accounts/test/rating.test.ts`, `matchmaking.test.ts`, `cli.test.ts`: sections 5, 6 and 7.
- `packages/server/test/accounts.test.ts`: the HTTP interface (cookie attributes, origin and content-type checks,
  uniform sign-in failures, a log without secrets, name, passkeys, export, deletion, re-confirmation, limits) and
  the WebSocket (ticket, names, guests, one connection per account, origin check, a server without accounts).
- `packages/server/test/queue.test.ts`: two accounts and two bots find a 2v2 match, the server plays it to a
  destroyed Core, the ratings move as the method says, history and overview show it; a party stays on one team and
  a leaver is rated as a loser; an abandoned match is aborted, reconnecting keeps the seat, a stopping server books
  the running match as aborted.
- `packages/client/test/account.test.ts`: byte conversions of the ceremonies, queue and party state.
- `npm run accounts:smoke`: the try-out page once all the way through in headless Chromium with a virtual
  authenticator (`packages/client/README-accounts.md`).
- `packages/accounts/test/review.test.ts`, `packages/server/test/review.test.ts`,
  `packages/client/test/account-confirm.test.ts`: the regressions of section 13.

## 13. Hardening of sessions, sign-ins and bookings

Five weaknesses that the source allowed, and three suspected ones that were checked. Each is restaged by a test
that fails without its fix, and each fix is made at the cause.

| # | Weakness | Fix | Tests |
|---|---|---|---|
| 1 | A request held a session object it had looked up before waiting for its body; a session that was signed out meanwhile could still add a passkey or delete the account | The body is read before the session is looked up (all routes). Every service action asks whether its session is still in the store, unexpired, with its account and its passkey, at its start and again after every wait. A session's pending ceremonies and tickets end with it | accounts: "a session that was revoked while a request waited" (stale object, revocation during verification, ceremony dropped, expired session). server: "a request held open across a sign-out" (body held open across a sign-out, for adding a passkey, deleting, renaming, ticket, options) |
| 2 | Two sign-ins of one passkey verified at the same time both passed the counter check and both wrote the counter; a removed passkey could finish a sign-in | The sign-in is committed in a transaction after the verification: the passkey must still exist and belong to the account, and the new counter must exceed the stored one (zero and zero stays allowed) | accounts: "two sign-ins with the same counter", "a passkey removed during the verification" (same counter twice at once, lower counter finishing last, passkey removed and account deleted during verification) |
| 3 | A WebSocket kept its account after the account session expired or was evicted, and a later removal or deletion could miss it | The session store reports every ended session with its reason; the server closes the connection (revoked, evicted, deleted) or makes it a guest's (expired). Liveness is checked on every message and every `hello`, account existence on every `hello` and in the sweep | server: "a connection does not stay an account's" (expiry on a message and by the sweep, eviction, deletion by the operator's command) |
| 4 | Re-confirmation was a general sign-in; picking another account's passkey switched the browser to that account, and the pending deletion then deleted it | A confirmation ceremony bound to session and account (`/api/confirm/*`), listing the account's passkeys; any other passkey is refused and nothing changes. The client confirms through it and drops the action if it fails | accounts: "re-confirmation is bound to the account that asked". server: "re-confirmation over HTTP" (cookie unchanged, both accounts intact). client: `account-confirm.test.ts` (no sign-in call, no retry) |
| 5 | A participant who deleted the account during a queue match made the booking fail on a foreign key; the others lost rating and history, and the match was marked as booked | The queue keeps each seat's rating from the moment the match was made; the store books around accounts that no longer exist. "Booked" is set after the write succeeded; a failed write is retried | accounts: "a participant deleted before the booking". server: "an account deleted during a queue match", "a booking that fails in the database" (match played to the end, match aborted, database failing twice) |

| Suspected | Outcome | Tests |
|---|---|---|
| Unknown credential ids were refused before any cryptographic work | True. An unknown credential's answer is now verified against a throw-away key, and the account check runs after the verification. Equal timing is still not promised (section 11) | accounts: "an unknown passkey costs the server the same signature check" (counts the verifications) |
| A registration answer with a certificate chain could make the library fetch a revocation list | True as a path in the library; no request was observed. Statements with a chain are now refused before the library's verifier. Before the fix a junk chain was refused too, but inside the certificate parser; a valid chain was not built for the test | accounts: "attestation with a certificate chain is refused" (the verifier is not started, `fetch` is never called, self attestation and "none" still work) |
| The erasure journal was appended without fsync | True. The line is fsynced, the directory when the journal is new, and the pruned journal before it replaces the old one. A power cut was not staged | accounts: "the erasure journal is written through to the disk" (the syncs happen; content) |

Of the same kind, and fixed with them:

- The result of a queue match was sent only to the live connection of the account. A player whose session ran out
  during the match (now a guest on the seat) would have been rated without being told. The result now goes to the
  session on the seat, else the account's connection, else the connection that held the seat last (server test
  "a session that runs out during a queue match keeps the seat").
- A connection of an account deleted by the operator's command stayed an account's until the sweep. It can no
  longer queue or open a party (the queue checks that the account exists), and a `hello` makes it a guest's and
  drops the deleted account's name (same test).
- `addPasskeyOptions` and `confirmOptions` created their ceremony after a wait without asking the session again;
  they do now, and drop the ceremony if the session ended.
- Tickets of a session that ended by sign-out, removal of its passkey or expiry stayed in memory until they
  expired (they could not be redeemed). They are removed with the session.
- The account interface's `sessionsEnded` hand-over from each route to the server is gone; the server hears of
  every ended session from the session store, so no route can forget it.

**Confirmation of sensitive actions.** A fresh cookie is not enough for a sensitive action, so a stolen cookie
within minutes of a sign-in opens nothing: every such action needs its own confirmation (section 2, decision 19). Tests: `packages/accounts/test/confirmation.test.ts`
(no action without one, however fresh the session; once; bound to action, target and session; two minutes; ends with
the session; a closed list of actions), the HTTP tests in `packages/server/test/accounts.test.ts`, the client's
`account-confirm.test.ts`, and both browser runs (the try-out page adds a passkey with two dialogs, removes one and
deletes the account, each after a confirmation).
