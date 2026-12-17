const SOFTWARE_PIXEL_RATIO = 0.75;
const MAX_PIXEL_RATIO = 2;

export function viewportModel(width: number, height: number, devicePixelRatio: number, software: boolean) {
  const w = Math.max(1, width);
  const h = Math.max(1, height);
  const pixelRatio = software ? SOFTWARE_PIXEL_RATIO : Math.min(devicePixelRatio, MAX_PIXEL_RATIO);
  return {
    width: w, height: h, aspect: w / h, pixelRatio,
    bufferWidth: Math.floor(w * pixelRatio), bufferHeight: Math.floor(h * pixelRatio),
  };
}
