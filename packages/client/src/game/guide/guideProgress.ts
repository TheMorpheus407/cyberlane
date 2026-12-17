function guideProgress(key: string) {
  let completedHere = false;
  return {
    completed(): boolean {
      if (completedHere) return true;
      try {
        return localStorage.getItem(key) === "1";
      } catch {
        return false;
      }
    },
    complete(): void {
      completedHere = true;
      try {
        localStorage.setItem(key, "1");
      } catch {
        // The current page can remember the step when browser storage is blocked.
      }
    },
  };
}

export const moveGuideProgress = guideProgress("cyberlane.guide.move.v1");
export const firstCastProgress = guideProgress("cyberlane.guide.firstCast.v1");
