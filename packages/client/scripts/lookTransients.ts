interface LookPage {
  eval<T>(expression: string): Promise<T>;
  size(width: number, height: number): Promise<void>;
  key(code: string, key: string, keyCode: number, event?: "keyDown" | "keyUp"): Promise<void>;
  mouse(type: "mouseMoved", x: number, y: number): Promise<void>;
}

const game = "window.__cyber.game()";

const selectors = [
  ".hud-top", ".hud-tools", ".abar", ".audio-sub", ".audio-threat", ".audio-edge", ".hud-toast.show",
  ".move-guide", ".first-program-guide", ".first-cast-guide", ".lane-guide-caption", ".abar-tip",
  ".lane-guide-follow", ".hud-banner.show", ".hud-relay", ".feed-row", ".shop-window", ".hud-board", ".game-menu",
  ".hud-help", ".recap", ".hud-result",
];

const surfaces = ["shop-window", "hud-board", "game-menu", "hud-help", "recap", "hud-result"];
const permanent = ["hud-top", "hud-tools", "abar"];

interface Frame {
  visible: { kind: string; text: string }[];
  overlaps: [string, string][];
}

const geometry = `(() => {
  const nodes = [...document.querySelectorAll(${JSON.stringify(selectors.join(","))})].flatMap((node) => {
    const rect = node.getBoundingClientRect();
    if (!rect.width || !rect.height || getComputedStyle(node).visibility === "hidden" ||
        node.checkVisibility && !node.checkVisibility({ opacityProperty: true, visibilityProperty: true })) return [];
    return [{ kind: node.classList[0], text: node.textContent.trim().slice(0, 160), rect }];
  });
  return {
    visible: nodes.map(({ kind, text }) => ({ kind, text })),
    overlaps: nodes.flatMap(({ kind, rect }, i) => nodes.slice(i + 1).flatMap(({ kind: other, rect: r }) =>
      Math.min(rect.right, r.right) > Math.max(rect.left, r.left) &&
      Math.min(rect.bottom, r.bottom) > Math.max(rect.top, r.top) ? [[kind, other]] : [])),
  };
})()`;

export async function captureTransientStates(page: LookPage, shot: (name: string) => Promise<void>) {
  const onboarding = await page.eval<boolean>(`(() => {
    const g = ${game}, bridge = g.matchAudio, view = bridge.cuesView, feedback = g.hud.feedback;
    const sync = view.sync.bind(view);
    const drawMessage = feedback.drawMessage.bind(feedback);
    const drawBanner = feedback.drawBanner.bind(feedback);
    const drawObjectives = g.hud.objectives.bind(g.hud);
    view.sync = feedback.drawMessage = feedback.drawBanner = () => {};
    const cues = new bridge.cues.constructor();
    const move = g.moveGuide?.view;
    if (!move) throw new Error("A fresh profile must show the move guide");
    const drawMove = move.draw.bind(move);
    let staged = {};
    g.hud.objectives = (view, rules) => drawObjectives(staged.relay ? {
      ...view, objectives: [{ type: "relay", owner: view.team }],
    } : view, rules);
    move.draw = (anchor, camera, width, height) => drawMove(staged.guide && anchor, {
      toScreen: () => ({ x: width / 2, y: height - 151, visible: true }),
    }, width, height);
    if (g.firstProgramGuide && g.firstCastGuide && g.laneGuide) {
      const purchase = g.firstProgramGuide.view, cast = g.firstCastGuide, lane = g.laneGuide.view;
      const drawPurchase = purchase.draw.bind(purchase);
      const drawCast = cast.draw.bind(cast);
      const drawLane = lane.draw.bind(lane);
      purchase.draw = () => drawPurchase(!!staged.purchase);
      cast.draw = () => drawCast(staged.cast ? { key: "R", column: 3 } : null);
      lane.draw = (_marks, self, camera, width, height, key, ...rest) => drawLane(
        staged.lane ? [{ x: -1, y: 0, direction: { x: 1, y: 0 } }] : null, self, {
          toScreen: (x, h) => ({ x: width / 2 + (x === self.x ? -200 : x + 1),
            y: height * (staged.lane === "crowded" ? .71 : .43) - h * 10,
            visible: staged.lane !== "offscreen" }),
        }, width, height, key, ...rest);
    }
    window.stageTransientLook = (state) => {
      staged = state;
      cues.clear();
      const now = bridge.host.audio.currentTime;
      if (state.announcer) cues.pushSubtitle(now, "MERIDIAN", "The Relay is online. Your team controls the lower lane.", "announcer", 6);
      if (state.voice) cues.pushSubtitle(now, "HUSH", "Let us be gentle with each other… as far as the rules allow.", "voice", 6);
      if (state.combat || state.relay) {
        cues.setThreats({ structureLock: true, coreUnderFire: true, hardControl: "stunned" });
      }
      if (state.combat) {
        cues.pushEdgeCue(now, null, 0, 0, "Ambush", "danger");
        cues.pushEdgeCue(now, { x: 0, y: -10 }, 0, 0, "Structure lock", "danger");
        cues.pushEdgeCue(now, { x: 0, y: 10 }, 0, 0, "Core under fire", "warn");
        cues.pushEdgeCue(now, { x: 0, y: 20 }, 0, 0, "Objective", "objective");
      }
      if (state.edges || state.combat) {
        cues.pushEdgeCue(now, { x: -10, y: 0 }, 0, 0, "Ambush", "danger");
        cues.pushEdgeCue(now, { x: 10, y: 0 }, 0, 0, "Objective", "objective");
      }
      if (state.edges) cues.pushEdgeCue(now, { x: -20, y: 0 }, 0, 0, "Structure lock", "warn");
      const settings = { ...g.settings, subtitles: true, visualCues: true, subtitleScale: state.scale || 1 };
      if (cues.presentation) sync(cues.presentation(now, settings));
      else sync(now, cues, settings);
      g.bar.hovered = state.tip ? 0 : -1;
      drawMessage(state.toast || "", true);
      drawBanner(state.combat ? { text: "Your team took the Wrecker: its mech joins the bottom lane", team: g.match.team, priority: 2 } : null);
      while (feedback.feed.firstElementChild) feedback.remove(feedback.feed.firstElementChild);
      if (state.combat) for (let i = 0; i < 4; i++) {
        feedback.kill({
          attacker: { name: "Long player name for Allies", team: "A", figure: "hush" },
          victim: { name: "Long player name for Rivals", team: "B", figure: "hush" },
          assists: i + 1,
        }, g.match.team);
      }
    };
    return g.match.map.id === "backstreet";
  })()`);

  const frames: Record<string, Frame> = {};
  const failures: string[] = [];
  const dense = { announcer: true, voice: true, combat: true, guide: true, toast: "Q empty · Return to base to buy", scale: 2 };
  const sizes = [[1920, 1080], [1280, 720]];
  const captureAt = (height: number) => async (label: string, state: object | null, expected: string[], modal = false) => {
    if (state) await page.eval(`window.stageTransientLook(${JSON.stringify(state)})`);
    await page.eval("new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)))");
    const name = `30-${height}-${label}`;
    const frame = await page.eval<Frame>(geometry);
    frames[name] = frame;
    await shot(name);
    const transient = (kind: string) => !surfaces.includes(kind) && !permanent.includes(kind);
    const covered = label === "result" ? permanent : [];
    const overlaps = frame.overlaps.filter(([a, b]) => (transient(a) || transient(b)) && !covered.includes(a) && !covered.includes(b));
    if (overlaps.length) failures.push(`${name}: ${JSON.stringify(overlaps)}`);
    const kinds = frame.visible.map(({ kind }) => kind);
    for (const kind of expected) {
      if (kind.startsWith("!") && kinds.includes(kind.slice(1))) failures.push(`${name}: unexpected ${kind.slice(1)}`);
      else if (!kind.startsWith("!") && !kinds.includes(kind)) failures.push(`${name}: missing ${kind}`);
    }
    if (modal && kinds.some(transient)) failures.push(`${name}: transient content visible over modal`);
  };

  for (const [width, height] of sizes) {
    await page.size(width, height);
    const capture = captureAt(height);

    await page.eval(`${game}.toggleShop(true)`);
    const refund = await page.eval<{ x: number; y: number } | null>(`(() => {
      const r = document.querySelector('[data-focus="prog-splitfire-down"]')?.getBoundingClientRect();
      return r?.width ? { x: r.x + r.width / 2, y: r.y + r.height / 2 } : null;
    })()`);
    if (refund) await page.mouse("mouseMoved", refund.x, refund.y);
    await capture("shop-voice", { voice: true }, ["shop-window"], true);
    await capture("shop-combat", dense, ["shop-window"], true);
    await page.eval(`${game}.toggleShop(false)`);
    await page.mouse("mouseMoved", width * .7, height * .7);

    await capture("move-voice", { voice: true, guide: true }, ["move-guide", "audio-sub"]);
    await capture("move-toast", { voice: true, guide: true, toast: "Needle ready in 3s" }, ["move-guide", "audio-sub", "hud-toast"]);
    await capture("combat", dense, ["audio-threat", "hud-banner", "audio-edge", "feed-row", "audio-sub", "hud-toast", "move-guide"]);
    await page.key("Tab", "Tab", 9, "keyDown");
    await capture("scoreboard", null, ["hud-board"], true);
    await page.key("Tab", "Tab", 9, "keyUp");
    await capture("return-to-match", null, ["hud-banner", "audio-sub", "feed-row"]);
    await page.key("Escape", "Escape", 27);
    await capture("settings", dense, ["game-menu"], true);
    await page.key("Escape", "Escape", 27);
    await page.eval("document.querySelector('.hud-help-button').click()");
    await capture("controls", dense, ["hud-help"], true);
    await page.key("Escape", "Escape", 27);
    await capture("side-cues", { edges: true, announcer: true, scale: 1.5 }, ["audio-edge", "audio-sub"]);
    await capture("program-tip", { tip: true, toast: "Needle ready in 3s" }, ["abar-tip", "hud-toast"]);
    await capture("program-tip-waits", { tip: true, announcer: true }, ["audio-sub", "!abar-tip"]);
    if (!onboarding) {
      await capture("relay-yields", { relay: true, ...dense }, ["hud-banner", "audio-threat", "!hud-relay"]);
      await capture("relay-returns", { relay: true }, ["hud-relay", "audio-threat", "!hud-banner"]);
    }
    if (onboarding) {
      await capture("move-before-buy", { guide: true, purchase: true, voice: true }, ["move-guide", "audio-sub", "!first-program-guide"]);
      await capture("first-purchase", { purchase: true, voice: true, toast: "Buy in base · P" }, ["first-program-guide", "audio-sub", "hud-toast"]);
      await capture("first-cast", { cast: true, guide: true, tip: true, voice: true, toast: "Needle ready in 3s" }, ["first-cast-guide", "audio-sub", "hud-toast", "!move-guide"]);
      await capture("ground-guide", { lane: "ground", voice: true }, ["lane-guide-caption", "audio-sub"]);
      await capture("lane-follow", { lane: "offscreen", voice: true }, ["lane-guide-follow", "audio-sub"]);
      await capture("ground-guide-yields", { ...dense, guide: false, lane: "crowded" }, ["lane-guide-follow", "audio-sub"]);
    }
  }
  await page.eval(`(() => {
    const g = ${game};
    g.hud.showEnd({ ...g.latest, winner: g.match.team });
    document.querySelector(".hud-result-details").open = true;
  })()`);
  for (const [width, height] of sizes) {
    await page.size(width, height);
    await captureAt(height)("result", { announcer: true, scale: 2, combat: true }, ["hud-result", "audio-sub", "!hud-banner", "!feed-row"]);
  }
  return { frames, failures };
}
