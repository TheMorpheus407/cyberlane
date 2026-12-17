// Sound settings panel: mix presets, 5 volume buses, announcer selector + preview, mono & visual accessibility.
// Shared identically between the Lobby Sound tile and the in-match Esc Settings menu.
import type { Settings } from "../settings.ts";
import { saveSettings } from "../settings.ts";
import {
  ANNOUNCER_VOICES,
  MIX_PRESETS,
  SUBTITLE_SCALES,
  parseAnnouncerVoice,
  parseMixPreset,
  parseSubtitleScale,
  type AnnouncerVoice,
} from "./settingsModel.ts";

export interface SoundPanelActions {
  onChange(settings: Settings): void;
  onPreviewAnnouncer?(voice: AnnouncerVoice): void;
}

const SLIDERS: [keyof Settings, string, string][] = [
  ["masterVolume", "Master", "snd-master"],
  ["sfxVolume", "Effects", "snd-sfx"],
  ["announcerVolume", "Announcer", "snd-announcer"],
  ["voiceVolume", "Voices", "snd-voice"],
  ["musicVolume", "Music", "snd-music"],
];

function toggleRow(labelText: string, cls: string, checked: boolean, onToggle: (next: boolean) => void): HTMLLabelElement {
  const row = document.createElement("label");
  row.className = `snd-toggle ${cls}`;
  const input = document.createElement("input");
  input.type = "checkbox";
  input.checked = checked;
  input.addEventListener("change", () => onToggle(input.checked));
  row.append(input, labelText);
  return row;
}

export function soundPanel(settings: Settings, handler: ((s: Settings) => void) | SoundPanelActions): HTMLElement {
  const actions: SoundPanelActions = typeof handler === "function" ? { onChange: handler } : handler;
  const commit = (): void => {
    saveSettings(settings);
    actions.onChange(settings);
  };

  const box = document.createElement("div");
  box.className = "sound-panel";

  // Mute all switch
  box.appendChild(
    toggleRow("Mute all sound", "snd-mute", settings.muted, (v) => {
      settings.muted = v;
      commit();
    }),
  );

  // Mix preset selector
  const presetRow = document.createElement("label");
  presetRow.className = "snd-select-row snd-preset";
  const presetName = document.createElement("span");
  presetName.className = "snd-name";
  presetName.textContent = "Mix preset";
  const presetSel = document.createElement("select");
  presetSel.dataset.sound = "preset";
  for (const p of MIX_PRESETS) {
    const opt = document.createElement("option");
    opt.value = p.value;
    opt.textContent = p.label;
    opt.title = p.note;
    presetSel.appendChild(opt);
  }
  presetSel.value = settings.mixPreset;
  presetSel.addEventListener("change", () => {
    settings.mixPreset = parseMixPreset(presetSel.value);
    commit();
  });
  presetRow.append(presetName, presetSel);
  box.appendChild(presetRow);

  // 5 calibrated bus volume sliders
  for (const [key, label, cls] of SLIDERS) {
    const row = document.createElement("label");
    row.className = `snd-row ${cls}`;
    const name = document.createElement("span");
    name.className = "snd-name";
    name.textContent = label;
    const input = document.createElement("input");
    input.type = "range";
    input.min = "0";
    input.max = "100";
    input.step = "1";
    input.value = String(Math.round((settings[key] as number) * 100));
    const value = document.createElement("span");
    value.className = "snd-value";
    value.textContent = `${input.value}%`;
    input.addEventListener("input", () => {
      (settings as unknown as Record<string, number>)[key] = Number(input.value) / 100;
      value.textContent = `${input.value}%`;
      commit();
    });
    row.append(name, input, value);
    box.appendChild(row);
  }

  // Announcer voice selector + Preview button (all 3 candidates selectable!)
  const annSec = document.createElement("div");
  annSec.className = "snd-section";
  const annRow = document.createElement("div");
  annRow.className = "snd-select-row snd-announcer-voice";
  const annName = document.createElement("span");
  annName.className = "snd-name";
  annName.textContent = "Announcer";
  const annSel = document.createElement("select");
  annSel.dataset.sound = "announcer";
  for (const v of ANNOUNCER_VOICES) {
    const opt = document.createElement("option");
    opt.value = v.value;
    opt.textContent = v.label;
    annSel.appendChild(opt);
  }
  annSel.value = settings.announcer;
  annSel.addEventListener("change", () => {
    settings.announcer = parseAnnouncerVoice(annSel.value);
    commit();
  });
  const previewBtn = document.createElement("button");
  previewBtn.type = "button";
  previewBtn.className = "snd-preview ghost";
  previewBtn.textContent = "Preview";
  previewBtn.addEventListener("click", () => actions.onPreviewAnnouncer?.(settings.announcer));
  annRow.append(annName, annSel, previewBtn);
  annSec.appendChild(annRow);
  annSec.appendChild(
    toggleRow("More lines (figures speak on every occasion, not only after a take-down)", "snd-more-lines", settings.moreLines, (v) => {
      settings.moreLines = v;
      commit();
    }),
  );
  box.appendChild(annSec);

  // Accessibility & Visual Equivalents section
  const a11y = document.createElement("div");
  a11y.className = "snd-section";
  const head = document.createElement("span");
  head.className = "snd-heading";
  head.textContent = "Accessibility";
  a11y.appendChild(head);

  a11y.appendChild(
    toggleRow("Mono audio downmix", "snd-mono", settings.monoAudio, (v) => {
      settings.monoAudio = v;
      commit();
    }),
  );
  a11y.appendChild(
    toggleRow("Subtitles (announcer & voices)", "snd-subtitles", settings.subtitles, (v) => {
      settings.subtitles = v;
      commit();
    }),
  );

  const scaleRow = document.createElement("label");
  scaleRow.className = "snd-select-row snd-sub-scale";
  const scaleName = document.createElement("span");
  scaleName.className = "snd-name";
  scaleName.textContent = "Text size";
  const scaleSel = document.createElement("select");
  scaleSel.dataset.sound = "subtitle-scale";
  for (const s of SUBTITLE_SCALES) {
    const opt = document.createElement("option");
    opt.value = String(s.value);
    opt.textContent = s.label;
    scaleSel.appendChild(opt);
  }
  scaleSel.value = String(settings.subtitleScale);
  scaleSel.addEventListener("change", () => {
    settings.subtitleScale = parseSubtitleScale(scaleSel.value);
    commit();
  });
  scaleRow.append(scaleName, scaleSel);
  a11y.appendChild(scaleRow);

  a11y.appendChild(
    toggleRow("Visual threat & direction cues", "snd-visual-cues", settings.visualCues, (v) => {
      settings.visualCues = v;
      commit();
    }),
  );
  box.appendChild(a11y);

  return box;
}
