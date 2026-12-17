import { viewportModel } from "./viewportModel.ts";

type Viewport = ReturnType<typeof viewportModel>;

export function watchViewport(
  root: HTMLElement, software: boolean, draw: (viewport: Viewport) => void, syncPointer: () => void,
): () => void {
  let previous: Viewport | undefined;
  const update = (): void => {
    const viewport = viewportModel(root.clientWidth, root.clientHeight, window.devicePixelRatio, software);
    if (viewport.width !== previous?.width || viewport.height !== previous.height || viewport.pixelRatio !== previous.pixelRatio) {
      draw(viewport);
      previous = viewport;
    }
    syncPointer();
  };
  const events = new AbortController();
  window.addEventListener("resize", update, { signal: events.signal });
  document.addEventListener("fullscreenchange", update, { signal: events.signal });
  // The fullscreen event can precede the final size of the match surface.
  const observer = new ResizeObserver(update);
  observer.observe(root);
  update();
  return () => {
    events.abort();
    observer.disconnect();
  };
}
