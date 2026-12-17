import assert from "node:assert/strict";

interface FullscreenPage {
  send<T>(method: string, params?: Record<string, unknown>): Promise<T>;
  eval<T>(expression: string): Promise<T>;
  waitFor(expression: string, ms: number, what: string): Promise<boolean>;
  clickEl(selector: string): Promise<boolean>;
  key(code: string, key: string, keyCode: number): Promise<void>;
}

const shopOpen = "!document.querySelector('.shop').classList.contains('hidden')";
const fullscreen = "document.fullscreenElement?.id === 'game'";
const settingsButton = '.hud-tool[aria-label^="Settings"]';
const escape = ["Escape", "Escape", 27] as const;
const shopKey = ["KeyP", "p", 80] as const;
const noMenu = "!document.querySelector('.game-menu')";

interface Layout {
  viewport: [number, number];
  root: { width: number; height: number };
  canvas: Layout["root"];
  hud: Layout["root"];
  shop: Layout["root"];
  panel: Layout["root"];
  framebuffer: [number, number];
  aspect: number;
  pixelRatio: number;
  pointer: Layout["root"];
}

export async function lookFullscreen(
  page: FullscreenPage, shot: (name: string) => Promise<void>, width: number, height: number, baseline: boolean,
): Promise<unknown> {
  const wait = async (expression: string, label: string): Promise<void> => {
    assert(await page.waitFor(expression, 6000, label), label);
  };
  const click = (selector: string) => page.eval(`document.querySelector(${JSON.stringify(selector)}).click()`);
  const clickFullscreen = async (): Promise<void> => {
    if (baseline) await click(".game-fullscreen");
    else assert(await page.clickEl(".game-fullscreen"), "fullscreen control is clickable");
  };
  const dimensions = (w: number, h: number) => page.send("Emulation.setDeviceMetricsOverride", {
    width: w, height: h, deviceScaleFactor: 1, mobile: false,
  });
  const snapshot = (name: string) => page.eval<Layout>(`(async () => {
    await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)));
    const box = selector => {
      const { x, y, width, height } = document.querySelector(selector).getBoundingClientRect();
      return { x, y, width, height };
    };
    const game = window.__cyber.game();
    const canvas = document.querySelector(".game-canvas");
    return {
      viewport: [innerWidth, innerHeight],
      root: box("#game"), canvas: box(".game-canvas"), hud: box(".hud"),
      shop: box(".shop"), panel: box(".character-panel"), controls: box(".hud-operative"),
      framebuffer: [canvas.width, canvas.height], aspect: game.rig.camera.aspect,
      pixelRatio: game.renderer.getPixelRatio(),
      pointer: game.input.state.bounds,
      hudFont: getComputedStyle(document.querySelector(".hud")).fontSize,
    };
  })()`).then(async value => {
    await shot(name);
    return value;
  });
  const keyboardAvailable = await page.eval<boolean>(`(() => {
    const keyboard = navigator.keyboard;
    if (!keyboard?.lock || !keyboard.unlock) return false;
    const lock = keyboard.lock.bind(keyboard);
    const unlock = keyboard.unlock.bind(keyboard);
    window.__lookKeyboard = { locks: [], unlocks: 0 };
    keyboard.lock = async codes => {
      await lock(codes);
      window.__lookKeyboard.locks.push(codes);
    };
    keyboard.unlock = () => {
      unlock();
      window.__lookKeyboard.unlocks++;
    };
    return true;
  })()`);

  await page.key(...shopKey);
  await wait(shopOpen, "windowed shop opens");
  const before = await snapshot("20-windowed-shop-before");
  await page.key(...escape);
  assert(await page.clickEl(settingsButton), "settings control is clickable");
  await clickFullscreen();
  await wait(fullscreen, "match settings enter fullscreen");
  await dimensions(width + 320, height + 120);
  await page.key(...shopKey);
  await wait(shopOpen, "fullscreen shop opens");
  const expanded = await snapshot("21-fullscreen-shop");
  await dimensions(width, height);
  const fullscreenAtWindowSize = await snapshot("22-fullscreen-shop-window-size");
  await page.eval("document.exitFullscreen()");
  await wait(`!(${fullscreen})`, "script leaves fullscreen with shop open");
  const after = await snapshot("23-windowed-shop-after");

  if (!baseline) {
    assert.deepEqual(after, before, "shop, HUD, renderer and pointer return to the windowed layout");
    assert.deepEqual(fullscreenAtWindowSize, before, "equal dimensions give the same layout in fullscreen");
    assert.deepEqual(expanded.viewport, [width + 320, height + 120]);
    for (const box of [expanded.root, expanded.hud, expanded.shop, expanded.panel, expanded.canvas, expanded.pointer]) {
      assert.deepEqual([box.width, box.height], expanded.viewport);
    }
    assert.deepEqual(expanded.framebuffer, expanded.viewport.map(size => Math.floor(size * expanded.pixelRatio)));
    assert.equal(expanded.aspect, expanded.canvas.width / expanded.canvas.height);
    if (keyboardAvailable) {
      assert.deepEqual(await page.eval("window.__lookKeyboard"), { locks: [["Escape"]], unlocks: 1 });
    }
    const closed = `!(${shopOpen}) && ${noMenu} && !document.activeElement?.closest('.shop')`;
    await page.key(...escape);
    await wait(closed, "Escape closes the shop alone");
    await page.key(...escape);
    await clickFullscreen();
    await wait(fullscreen, "fullscreen re-enters from settings");
    await page.key(...shopKey);
    await wait(shopOpen, "shop reopens");
    await page.key(...escape);
    await wait(`${closed} && ${fullscreen}`, "Escape closes the shop while staying fullscreen");
    await page.key(...escape);
    await wait(`document.querySelector('.game-menu') && ${fullscreen}`, "Escape opens settings while staying fullscreen");
    await shot("24-fullscreen-settings");
    await page.eval("document.querySelector('.game-fullscreen').scrollIntoView({ block: 'end' })");
    await shot("26-fullscreen-settings-controls");
    await page.key(...escape);
    await page.eval("document.exitFullscreen()");
    const openEditor = async (): Promise<void> => {
      await page.key(...shopKey);
      await wait(shopOpen, "shop is open for editing");
      await click(".editor-link");
      await page.eval("document.querySelector('.shop-new')?.click()");
      await wait("document.querySelector('.ed-name')?.getClientRects().length", "advanced editor is visible");
    };
    for (const [code, key, keyCode] of [escape, shopKey]) {
      await openEditor();
      await click('.ed-add-btn[aria-haspopup="menu"]');
      await wait("document.querySelector('.ed-menu-item')", "editor block menu is open");
      await page.eval("document.querySelector('.ed-menu-item').focus({ preventScroll: true })");
      await wait("document.querySelector('.ed-menu-item:focus')", "editor block menu owns focus");
      await page.key(code, key, keyCode);
      await wait(closed, `${code} closes the shop from a nested editor menu`);
      await openEditor();
      await wait("!document.querySelector('.ed-menu')", "the closed shop dismisses its editor menu");
      await page.eval("document.querySelector('.ed-name').focus()");
      await wait("document.querySelector('.ed-name:focus')", "editor name field owns focus");
      if (code === "Escape") await shot("25-windowed-editor-after");
      await page.key(code, key, keyCode);
      await wait(closed, `${code} closes the shop from a focused editor input`);
    }
  }
  const keyboard = keyboardAvailable ? await page.eval("window.__lookKeyboard") : null;
  return { before, expanded, fullscreenAtWindowSize, after, keyboard };
}
