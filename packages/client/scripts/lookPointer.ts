interface PointerPage {
  eval<T>(expression: string): Promise<T>;
  waitFor(expression: string, ms: number, what: string): Promise<boolean>;
  mouse(type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button?: "left" | "right" | "none"): Promise<void>;
  key(code: string, key: string, keyCode: number): Promise<void>;
  clickEl(selector: string): Promise<boolean>;
}

export async function lookPointer(page: PointerPage, shot: (name: string) => Promise<void>, scriptExpected: boolean): Promise<string[]> {
  const checks: string[] = [];
  const g = "window.__cyber.game()";
  const locked = "document.pointerLockElement?.classList.contains('game-canvas')";
  const shop = "!document.querySelector('.shop').classList.contains('hidden')";
  const cursor = "document.querySelector('.match-cursor')";
  const check = async (label: string, condition: string): Promise<void> => {
    if (!await page.waitFor(condition, 6000, label)) throw new Error(label);
    checks.push(label);
    console.log(`  ${label}`);
  };
  await page.clickEl(".lobby-quick");
  await check("Play starts a 1 vs 1 quick match", `window.__cyber.inGame && ${g}.match.modeId === '1v1' && ${g}.debug().tick > 3`);
  const autoLock = await page.eval<boolean>(locked);
  let x = 490;
  let y = 340;
  const click = async (button: "left" | "right" = "left"): Promise<void> => {
    await page.mouse("mousePressed", x, y, button);
    await page.mouse("mouseReleased", x, y, button);
  };
  if (!autoLock) {
    await page.mouse("mouseMoved", x, y);
    await click();
  }
  await check("The field captures the mouse and draws the cursor", `${locked} && !${cursor}.hidden`);
  if (autoLock) checks.push("Captured on match entry");
  await page.mouse("mouseMoved", x, y);
  const point = () => page.eval<{ x: number; y: number }>(`(() => { const r = ${cursor}.getBoundingClientRect(); return { x: r.x, y: r.y }; })()`);
  const move = async (toX: number, toY: number): Promise<void> => {
    const before = await point();
    x += toX - before.x;
    y += toY - before.y;
    await page.mouse("mouseMoved", x, y);
    await check(`Cursor reaches ${Math.round(toX)},${Math.round(toY)}`, `(() => { const r = ${cursor}.getBoundingClientRect(); return Math.abs(r.x - ${toX}) < 2 && Math.abs(r.y - ${toY}) < 2; })()`);
  };
  const moveTo = async (selector: string): Promise<void> => {
    const target = await page.eval<{ x: number; y: number }>(`(() => { const r = document.querySelector(${JSON.stringify(selector)}).getBoundingClientRect(); return { x: r.x + r.width / 2, y: r.y + r.height / 2 }; })()`);
    await move(target.x, target.y);
  };
  await move(600, 340);
  const presses = await page.eval<number>(`${g}.debug().presses[2]`);
  await click("right");
  await check("A locked right click reaches the field input", `${g}.debug().presses[2] === ${presses + 1}`);
  const camera = await page.eval<number>(`${g}.rig.focusX`);
  await move(await page.eval<number>("innerWidth - 1"), 340);
  await check("The virtual edge pans the camera", `Math.abs(${g}.rig.focusX - ${camera}) > 1`);
  await moveTo(".minimap");
  await click();
  await check("The virtual cursor clicks the minimap", `Math.abs(${g}.rig.focusX - ${g}.match.map.width / 2) < 3`);
  await moveTo(".abar-uplink");
  await check("The virtual cursor shows the Uplink tooltip", "document.querySelector('.abar-tip:not(.hidden)')?.textContent.includes('Uplink')");
  if (scriptExpected) {
    const chip = "document.querySelector('.hud-script:not(.hidden) .hud-script-chip')";
    await check("The match starts with a script chip", chip);
    await moveTo(".hud-script-chip");
    await click();
    await check("The virtual cursor opens the script chip", `${locked} && ${chip}.getAttribute('aria-expanded') === 'true'`);
    await moveTo('.script-panel button[aria-label="Close script controls"]');
    await click();
    await check("The virtual cursor closes Script controls", `${locked} && ${chip}.getAttribute('aria-expanded') === 'false'`);
  }
  await moveTo(".hud-help-button");
  await check("The drawn cursor is over the Controls button", `${locked} && document.querySelector('.hud-help-button[data-virtual-hover]')`);
  await shot("18-pointer-locked");
  await click();
  await check("The virtual cursor opens Controls", `${locked} && document.querySelector('.hud-help:not(.hidden)')`);
  await click();
  await check("The virtual cursor closes Controls", `${locked} && !document.querySelector('.hud-help:not(.hidden)')`);
  await moveTo(".hud-shop-button");
  await click();
  await check("The virtual HUD click opens the shop and releases the mouse", `${shop} && !document.pointerLockElement && ${cursor}.hidden`);
  await page.key("Escape", "Escape", 27);
  await check("Escape closes the shop", `!(${shop}) && !document.pointerLockElement`);
  await page.key("F11", "F11", 122);
  await check("F11 enters fullscreen and recaptures the mouse", `document.fullscreenElement?.id === 'game' && ${locked}`);
  await page.key("F11", "F11", 122);
  await check("F11 exits fullscreen with the cursor captured", `!document.fullscreenElement && ${locked}`);
  await page.eval("window.dispatchEvent(new Event('blur'))");
  await check("Loss of window focus releases Pointer Lock", "!document.pointerLockElement");
  await page.eval("window.dispatchEvent(new Event('focus'))");
  await check("The match is ready to capture after focus returns", "document.querySelector('.match-capture-hint:not([hidden])')");
  x = 490;
  y = 340;
  await page.mouse("mouseMoved", x, y);
  await check("The recapture click lands on the field", `document.elementFromPoint(${x}, ${y})?.matches('.game-canvas')`);
  await click();
  await check("The field recaptures when focus returns", locked);
  await page.key("Escape", "Escape", 27);
  await check("Escape releases Pointer Lock", "!document.pointerLockElement");
  if (!await page.eval<boolean>("!!document.querySelector('.game-menu')")) await page.key("Escape", "Escape", 27);
  await check("Match settings have a usable free cursor", "document.querySelector('.game-menu') && !document.pointerLockElement");
  await shot("19-match-settings");
  await page.clickEl(".game-fullscreen");
  await check("The fullscreen button takes the match fullscreen", "document.fullscreenElement?.id === 'game'");
  await page.key("F11", "F11", 122);
  await check("F11 exits fullscreen", "!document.fullscreenElement");
  await page.key("Escape", "Escape", 27);
  if (!await page.eval<boolean>("!!document.querySelector('.game-menu')")) await page.key("Escape", "Escape", 27);
  await check("Settings reopen after fullscreen", "document.querySelector('.game-menu')");
  await page.clickEl(".game-menu .menu-setting input[type=checkbox]");
  await page.key("Escape", "Escape", 27);
  await page.mouse("mouseMoved", x, y);
  await click();
  await check("Capture can be disabled during a match", "!document.pointerLockElement && JSON.parse(localStorage.getItem('cyberlane.settings.v1')).mouseCapture === false");
  return checks;
}
