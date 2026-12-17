// OPAL's ultimate announcement: her illustration cropped to face and crest, lilac on the plate's edge, and her
// emblem beside the title: a still oval with one highlight in place of SUDO's turning spinner.
import type { CutInLook } from "../sudoFx/cutIn.ts";

const CSS = `
.opal-look .sudo-cutin-spin {
  animation: none;
  width: 24px;
  border-radius: 50%;
  border: 2px solid var(--cutin-accent, #ffb482);
  background: radial-gradient(ellipse 30% 22% at 36% 30%, #ffffff 0, rgba(255, 255, 255, 0) 100%), linear-gradient(160deg, rgba(255, 255, 255, 0.5), rgba(255, 255, 255, 0.08));
  box-sizing: border-box;
}
.opal-look .sudo-cutin-spin svg {
  display: none;
}
`;

export const OPAL_CUT_IN: CutInLook = {
  artUrl: () => new URL("../../../../../art/characters/splash/opal.png", import.meta.url).href,
  tag: "OPAL // PERFECTION DOESN'T AGE",
  accent: "#d9ccff",
  focus: "50% 8%",
  style: { className: "opal-look", css: CSS },
};
