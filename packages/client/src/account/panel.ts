// The account panel: register, sign in, the account overview (name, passkeys, tiers, ownership, history, export,
// deletion) and, when it is given a Matchmaking, party and queue. Plain DOM, no framework; every text from the
// server is written as text, never as markup. Styles: account.css.
import type { AccountServerInfo, AccountView } from "@cyberlane/protocol";
import { addPasskey, deleteAccount, register, removePasskey, signIn } from "./account.ts";
import { accountApi, failureText } from "./api.ts";
import type { Matchmaking, MatchmakingState } from "./matchmaking.ts";
import { resultText } from "./matchmaking.ts";
import { PasskeyCancelled, passkeysSupported } from "./webauthn.ts";

/** What the panel says about losing passkeys. It is shown before an account is made and next to the passkey list. */
export const RECOVERY_NOTICE =
  "Your account is its passkey and nothing else. This server knows no e-mail address, no password and no name of yours, so there is no reset and no support desk that could let you back in: if every passkey of the account is lost, the account is lost for good. Add a second passkey on another device or a security key, and keep it somewhere else.";

export interface AccountPanelOptions {
  /**
   * "page" (default): every card in a column, for a page of its own. "lobby": for the game's lobby: a short card
   * (who is signed in, tiers, the single-passkey warning), the queue, and everything else folded away; nothing at
   * all on a server without accounts.
   */
  layout?: "page" | "lobby";
  /** Queue and party controls are shown when this is given. */
  matchmaking?: Matchmaking;
  /** Called whenever the signed-in account changes: after sign-in, sign-out, deletion, a new name. */
  onAccount?: (account: AccountView | null) => void;
}

export interface AccountPanel {
  /** Reads the account again from the server and redraws. */
  refresh(): Promise<void>;
  account(): AccountView | null;
  destroy(): void;
}

type Child = Node | string | null | undefined | false;

function h<K extends keyof HTMLElementTagNameMap>(tag: K, props: Record<string, string | boolean | (() => void)> = {}, ...children: Child[]): HTMLElementTagNameMap[K] {
  const el = document.createElement(tag);
  for (const [k, v] of Object.entries(props)) {
    if (typeof v === "function") el.addEventListener(k, v);
    else if (typeof v === "boolean") {
      if (v) el.setAttribute(k, "");
    } else el.setAttribute(k, v);
  }
  for (const c of children) if (c !== null && c !== undefined && c !== false) el.append(c);
  return el;
}

export function mountAccountPanel(root: HTMLElement, options: AccountPanelOptions = {}): AccountPanel {
  let info: AccountServerInfo | null = null;
  let infoLoaded = false;
  /** Lobby layout: whether the folded part (name, passkeys, history, data) is open. */
  let moreOpen = false;
  let account: AccountView | null = null;
  let loaded = false;
  let busy = false;
  let message: { text: string; kind: "error" | "ok" } | null = null;
  let mm: MatchmakingState | null = options.matchmaking?.state ?? null;
  let destroyed = false;
  let queueMode = "";
  // Inputs keep their text across redraws.
  const drafts = { name: "", label: "", party: "" };

  options.matchmaking?.onChange((state) => {
    mm = state;
    draw();
  });

  function setAccount(view: AccountView | null): void {
    const changed = (account?.displayName ?? null) !== (view?.displayName ?? null) || (account === null) !== (view === null);
    account = view;
    if (changed) options.onAccount?.(view);
  }

  /** Runs an action with the buttons disabled and shows what went wrong, if anything. */
  async function run(action: () => Promise<void>, done?: string): Promise<void> {
    if (busy) return;
    busy = true;
    message = null;
    draw();
    try {
      await action();
      if (done) message = { text: done, kind: "ok" };
    } catch (err) {
      message = err instanceof PasskeyCancelled ? null : { text: failureText(err), kind: "error" };
    } finally {
      busy = false;
      draw();
    }
  }

  function button(label: string, action: string, onClick: () => void, extra: { danger?: boolean; disabled?: boolean } = {}): HTMLButtonElement {
    return h("button", { type: "button", "data-action": action, class: extra.danger ? "acc-danger" : "", disabled: busy || extra.disabled === true, click: onClick }, label);
  }

  /** Links to the operator's privacy notice and identification, if the server names them. */
  function legalLinks(): HTMLElement | null {
    const links: [string, string | null | undefined][] = [
      ["Privacy notice", info?.links?.privacy],
      ["Operator (Impressum)", info?.links?.imprint],
    ];
    // Only https addresses and paths on this server become links, whatever the server sent.
    const shown = links.filter((l): l is [string, string] => typeof l[1] === "string" && (/^https:\/\//.test(l[1]) || /^\/(?!\/)/.test(l[1])));
    if (shown.length === 0) return null;
    return h("p", { class: "acc-small", "data-text": "legal-links" }, ...shown.flatMap(([text, href], i) => [i > 0 ? " · " : "", h("a", { href, target: "_blank", rel: "noopener noreferrer" }, text)]));
  }

  function signedOut(): HTMLElement {
    const supported = passkeysSupported();
    return h(
      "section",
      { class: "acc-card", "data-view": "signed-out" },
      h("h2", {}, "Account"),
      h("p", {}, "You can play without an account as a guest in rooms for free play. An account keeps a rating, your ownership records and a match history, and lets you use the queue."),
      h("p", { class: "acc-notice", "data-text": "recovery" }, RECOVERY_NOTICE),
      !supported && h("p", { class: "acc-error" }, "This browser or this address cannot use passkeys (they need https, or localhost for development)."),
      h(
        "div",
        { class: "acc-row" },
        info?.registration !== "closed" && button("Create account with a passkey", "register", () => void run(async () => setAccount(await register())), { disabled: !supported }),
        button("Sign in with a passkey", "sign-in", () => void run(async () => setAccount(await signIn())), { disabled: !supported }),
      ),
      info?.registration === "closed" && h("p", {}, "This server does not take new accounts at the moment."),
      h("p", { class: "acc-small" }, `Creating an account asks for nothing. The server stores the passkey's public key, a generated name you can change, and what you play. Passkeys of this server are bound to ${info?.rpId ?? "its address"} and do not work on another server.`),
      legalLinks(),
    );
  }

  function nameCard(a: AccountView): HTMLElement {
    const input = h("input", { type: "text", maxlength: "16", placeholder: "3 to 16 characters", "data-input": "name", "aria-label": "Display name" });
    input.value = drafts.name;
    input.addEventListener("input", () => (drafts.name = input.value));
    return h(
      "section",
      { class: "acc-card" },
      h("h2", {}, "Name"),
      h("p", {}, h("strong", { "data-text": "display-name" }, a.displayName), a.nameChosen ? "" : " (generated; you can pick your own)"),
      h(
        "div",
        { class: "acc-row" },
        input,
        button("Change name", "set-name", () =>
          void run(async () => {
            setAccount(await accountApi.setName(drafts.name));
            drafts.name = "";
          }, "Name changed."),
        ),
      ),
      h("p", { class: "acc-small" }, "Letters, digits and single spaces, dots, dashes or underscores. The name is shown to other players. It is not needed to sign in."),
    );
  }

  function passkeyCard(a: AccountView): HTMLElement {
    const label = h("input", { type: "text", maxlength: "24", placeholder: "a note for yourself, e.g. phone", "data-input": "passkey-label", "aria-label": "Note for the new passkey" });
    label.value = drafts.label;
    label.addEventListener("input", () => (drafts.label = label.value));
    return h(
      "section",
      { class: "acc-card" },
      h("h2", {}, "Passkeys"),
      a.singlePasskey && h("p", { class: "acc-warning", "data-text": "single-passkey" }, "This account has one passkey. If it is lost, the account is lost."),
      h("p", { class: "acc-notice" }, RECOVERY_NOTICE),
      h(
        "ul",
        { class: "acc-list", "data-list": "passkeys" },
        ...a.passkeys.map((p, i) =>
          h(
            "li",
            {},
            h("span", {}, `${p.label || `Passkey ${i + 1}`}${p.current ? " (signed in with this one)" : ""}`),
            h("span", { class: "acc-small" }, `added ${p.createdOn}${p.lastUsedOn ? `, last used ${p.lastUsedOn}` : ""}`),
            !p.current &&
              button("Remove", "remove-passkey", () => void run(async () => setAccount(await removePasskey(p.id)), "The passkey was removed. It no longer opens this account."), { danger: true }),
          ),
        ),
      ),
      h(
        "div",
        { class: "acc-row" },
        label,
        button("Add a passkey on this device", "add-passkey", () =>
          void run(async () => {
            setAccount(await addPasskey(drafts.label));
            drafts.label = "";
          }, "The passkey was added."),
        ),
      ),
      h(
        "p",
        { class: "acc-small", "data-text": "confirm-note" },
        "Adding a passkey, removing one and deleting the account each ask for one of the account's passkeys first, every time; being signed in is not enough. Adding therefore shows two dialogs: an existing passkey confirms, then the new one is created. To add a passkey on another device, sign in there with a passkey that is synced to it or use a security key, then add one here. To remove a lost passkey, sign in with another one.",
      ),
    );
  }

  function recordCard(a: AccountView): HTMLElement {
    const ranked = a.ratings.filter((r) => r.ranked);
    const characters = a.ownership.filter((o) => o.kind === "character").map((o) => o.item);
    const other = a.ownership.filter((o) => o.kind !== "character");
    return h(
      "section",
      { class: "acc-card" },
      h("h2", {}, "Rating"),
      ranked.length === 0
        ? h("p", {}, "No ranked matches yet. Only the fully scripted modes are ranked; the other modes are rated for matchmaking only and show no tier.")
        : h(
            "ul",
            { class: "acc-list", "data-list": "ratings" },
            ...ranked.map((r) => h("li", {}, h("span", {}, `${r.mode}: `), h("strong", {}, r.tier ?? ""), h("span", { class: "acc-small" }, `${r.matches} match(es), ${r.wins} won, ${r.losses} lost${r.draws ? `, ${r.draws} drawn` : ""}`))),
          ),
      h("p", { class: "acc-small" }, `A tier is a rough statement, not a number${info ? `: ${info.placementTier} for the first ${info.placementMatches} matches, then ${info.tiers.join(", ")}` : ""}.`),
      h("h2", {}, "Ownership"),
      h("p", { "data-text": "characters" }, `Characters: ${characters.join(", ") || "none"}`),
      other.length > 0 && h("p", {}, `Also: ${other.map((o) => `${o.item} (${o.kind})`).join(", ")}`),
      h("h2", {}, "Recent matches"),
      a.history.length === 0
        ? h("p", {}, "None yet.")
        : h(
            "ul",
            { class: "acc-list", "data-list": "history" },
            ...a.history.map((m) => h("li", {}, `${m.endedOn} ${m.mode} on ${m.map}: ${m.outcome === "aborted" && m.result === "none" ? "aborted" : m.result}${m.leftEarly ? " (left early)" : ""}, ${Math.round(m.durationSeconds / 60)} min${m.ranked ? ", ranked" : ""}`)),
          ),
    );
  }

  function dataCard(): HTMLElement {
    return h(
      "section",
      { class: "acc-card" },
      h("h2", {}, "Your data"),
      h("p", {}, "Everything this server stores about the account as one file, and the way to delete all of it."),
      h(
        "div",
        { class: "acc-row" },
        h("a", { href: accountApi.exportUrl, download: "cyberlane-account.json", "data-action": "export", class: "acc-button" }, "Download my data"),
        button(
          "Delete account",
          "delete-account",
          () => {
            if (!window.confirm("Delete this account for good? Rating, ownership records and history go with it, and the passkeys stop working here. This cannot be undone.")) return;
            void run(async () => {
              await deleteAccount();
              setAccount(null);
            }, "The account was deleted.");
          },
          { danger: true },
        ),
        button("Sign out", "sign-out", () =>
          void run(async () => {
            await accountApi.logout();
            setAccount(null);
          }),
        ),
      ),
      legalLinks(),
    );
  }

  function queueCard(state: MatchmakingState): HTMLElement {
    const queues = info?.queues ?? [];
    if (queueMode === "" && queues.length > 0) queueMode = queues[0].mode;
    const select = h("select", { "data-input": "queue-mode", "aria-label": "Mode", disabled: state.queue !== null }, ...queues.map((q) => h("option", { value: q.mode, selected: q.mode === queueMode }, `${q.mode} (${q.teamSize} per team${q.ranked ? ", ranked" : ", not ranked"})`)));
    select.addEventListener("change", () => (queueMode = select.value));
    const code = h("input", { type: "text", maxlength: "6", placeholder: "party code", "data-input": "party-code", "aria-label": "Party code" });
    code.value = drafts.party;
    code.addEventListener("input", () => (drafts.party = code.value));
    const m = options.matchmaking as Matchmaking;
    const leader = state.party === null || state.party.isLeader;
    return h(
      "section",
      { class: "acc-card", "data-view": "queue" },
      h("h2", {}, "Queue"),
      !state.account && h("p", { class: "acc-warning" }, "This connection is not signed in. Reconnect after signing in."),
      state.party
        ? h(
            "div",
            {},
            h("p", {}, "Party ", h("strong", { "data-text": "party-code" }, state.party.code), ": ", h("span", { "data-text": "party-members" }, state.party.members.map((x) => `${x.name}${x.leader ? " (leader)" : ""}`).join(", "))),
            h("div", { class: "acc-row" }, button("Leave party", "party-leave", () => m.leaveParty())),
          )
        : h(
            "div",
            { class: "acc-row" },
            button("Create a party", "party-create", () => m.createParty(), { disabled: state.queue !== null }),
            code,
            button("Join", "party-join", () => m.joinParty(drafts.party), { disabled: state.queue !== null }),
          ),
      h(
        "div",
        { class: "acc-row" },
        select,
        state.queue
          ? button("Stop searching", "queue-cancel", () => m.cancel())
          : button(leader ? "Find a match" : "The leader starts the search", "queue-search", () => m.search(queueMode), { disabled: !leader || !state.account || queues.length === 0 }),
      ),
      state.queue &&
        h(
          "p",
          { "data-text": "queue-status" },
          `Searching ${state.queue.mode}: ${state.queue.waited} s, ${state.queue.waiting} waiting. ${state.queue.botsAfter >= 0 ? `Free seats go to bots after ${state.queue.botsAfter} s.` : "This server fills no seats with bots."}`,
        ),
      state.result && h("p", { class: "acc-result", "data-text": "match-result" }, `Last match: ${resultText(state.result)}`),
      state.error && h("p", { class: "acc-error", "data-text": "queue-error" }, state.error),
      h("p", { class: "acc-small" }, "A party stays on one team. The search starts with players of similar strength and widens while you wait. Leaving a queue match before it ends counts as a defeat."),
    );
  }

  /** The lobby's short form of the account: who is signed in, the tiers, and the warning that matters most. */
  function headerCard(a: AccountView): HTMLElement {
    const ranked = a.ratings.filter((r) => r.ranked);
    return h(
      "section",
      { class: "acc-card", "data-view": "account-header" },
      h("h2", {}, "Account"),
      h("p", {}, "Signed in as ", h("strong", { "data-text": "display-name" }, a.displayName), a.nameChosen ? "" : " (a generated name; change it below)"),
      h(
        "p",
        { "data-text": "tiers" },
        ranked.length === 0 ? "No ranked matches yet. A tier appears here after your first ranked match." : ranked.map((r) => `${r.mode}: ${r.tier ?? ""} (${r.matches} match${r.matches === 1 ? "" : "es"})`).join(" · "),
      ),
      a.singlePasskey &&
        h("p", { class: "acc-warning", "data-text": "single-passkey" }, "This account has one passkey and no other way back in. If that passkey is lost, the account is lost for good. Add a second passkey below."),
      h(
        "div",
        { class: "acc-row" },
        button("Sign out", "sign-out", () =>
          void run(async () => {
            await accountApi.logout();
            setAccount(null);
          }),
        ),
      ),
    );
  }

  function draw(): void {
    if (destroyed) return;
    const lobby = options.layout === "lobby";
    const parts: Child[] = [];
    if (!loaded) parts.push(lobby ? null : h("p", {}, "Loading ..."));
    else if (!info) parts.push(lobby ? null : h("section", { class: "acc-card", "data-view": "no-accounts" }, h("h2", {}, "Account"), h("p", {}, "This server keeps no accounts. You play as a guest.")));
    else if (!account) parts.push(signedOut());
    else if (lobby) {
      parts.push(headerCard(account));
      if (options.matchmaking && mm) parts.push(queueCard(mm));
      const more = h("details", { class: "acc-more", "data-view": "account-more" }, h("summary", {}, "Name, passkeys, history and your data"), nameCard(account), passkeyCard(account), recordCard(account), dataCard());
      more.open = moreOpen;
      more.addEventListener("toggle", () => (moreOpen = more.open));
      parts.push(more);
    } else {
      parts.push(nameCard(account));
      if (options.matchmaking && mm) parts.push(queueCard(mm));
      parts.push(passkeyCard(account), recordCard(account), dataCard());
    }
    if (message) parts.unshift(h("p", { class: message.kind === "error" ? "acc-error" : "acc-ok", role: "status", "data-text": "message" }, message.text));
    root.replaceChildren(h("div", { class: "acc-panel", "data-busy": busy ? "1" : "0", "data-signed-in": account ? "1" : "0" }, ...parts));
  }

  async function refresh(): Promise<void> {
    try {
      if (!infoLoaded) {
        // Null on a server that keeps no accounts.
        info = await accountApi.info();
        infoLoaded = true;
      }
      setAccount(info ? await accountApi.account() : null);
    } catch (err) {
      message = { text: failureText(err), kind: "error" };
    }
    loaded = true;
    draw();
  }

  draw();
  void refresh();
  return {
    refresh,
    account: () => account,
    destroy: () => {
      destroyed = true;
      root.replaceChildren();
    },
  };
}
