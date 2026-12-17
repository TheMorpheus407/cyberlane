// The browser side of sharing a build order: saving a text as a file, picking or dropping a file, and the
// clipboard. Every text that comes in is handed on as text; what it means is share.ts.
import { SHARE_EXTENSION, SHARE_MAX_CHARS } from "./share.ts";

export function downloadText(fileName: string, text: string): void {
  const url = URL.createObjectURL(new Blob([text], { type: "application/json" }));
  const link = document.createElement("a");
  link.href = url;
  link.download = fileName;
  link.hidden = true;
  document.body.append(link);
  link.click();
  link.remove();
  URL.revokeObjectURL(url);
}

/** The text of a file, or null for one too large to be a build order (it is not read at all). */
async function textOf(file: File): Promise<string | null> {
  return file.size > SHARE_MAX_CHARS ? null : file.text();
}

const TOO_LARGE = "That file is too large to be a build order.";

/** Opens the file picker. `taken` gets the file's text, `refused` a message; neither if the player cancels. */
export function pickFile(taken: (text: string) => void, refused: (message: string) => void): void {
  const input = document.createElement("input");
  input.type = "file";
  input.accept = `${SHARE_EXTENSION},.json,application/json`;
  input.addEventListener("change", () => {
    const file = input.files?.[0];
    if (file) void textOf(file).then((text) => (text === null ? refused(TOO_LARGE) : taken(text)));
  });
  input.click();
}

/**
 * Makes an element take a dropped build-order file (or dropped text). While something is dragged over it the
 * element carries the class `is-drop`.
 */
export function acceptDrop(target: HTMLElement, taken: (text: string) => void, refused: (message: string) => void): void {
  let depth = 0;
  const mark = (on: boolean): void => void target.classList.toggle("is-drop", on);
  target.addEventListener("dragenter", (event) => {
    event.preventDefault();
    depth++;
    mark(true);
  });
  target.addEventListener("dragover", (event) => {
    event.preventDefault();
    if (event.dataTransfer) event.dataTransfer.dropEffect = "copy";
  });
  target.addEventListener("dragleave", () => {
    depth = Math.max(0, depth - 1);
    if (depth === 0) mark(false);
  });
  target.addEventListener("drop", (event) => {
    event.preventDefault();
    event.stopPropagation();
    depth = 0;
    mark(false);
    const file = event.dataTransfer?.files[0];
    if (file) {
      void textOf(file).then((text) => (text === null ? refused(TOO_LARGE) : taken(text)));
      return;
    }
    const text = event.dataTransfer?.getData("text/plain") ?? "";
    if (text) taken(text);
    else refused("Nothing that could be read was dropped. Drop a build-order file.");
  });
}

/** False when the browser refuses the clipboard (no permission, no secure context). */
export async function copyText(text: string): Promise<boolean> {
  try {
    await navigator.clipboard.writeText(text);
    return true;
  } catch {
    return false;
  }
}

/** The clipboard's text, or null when the browser refuses to hand it out. */
export async function pasteText(): Promise<string | null> {
  try {
    return await navigator.clipboard.readText();
  } catch {
    return null;
  }
}
