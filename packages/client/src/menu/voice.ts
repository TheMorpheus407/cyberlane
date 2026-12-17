import type { FigureId } from "@cyberlane/protocol";
import { VOICE_URLS } from "../assets.ts";
import type { Settings } from "../settings.ts";
import { previewLine } from "./operativeModel.ts";

export class VoicePreview {
  private audio: HTMLAudioElement | null = null;

  play(id: FigureId, settings: Settings): void {
    this.stop();
    const line = previewLine(id, VOICE_URLS);
    if (!line) return;
    const audio = new Audio(VOICE_URLS[line]);
    this.audio = audio;
    this.apply(settings);
    void audio.play().catch(() => {
      if (this.audio === audio) this.stop();
    });
  }

  apply(settings: Settings): void {
    if (this.audio) {
      this.audio.muted = settings.muted;
      this.audio.volume = settings.masterVolume * settings.voiceVolume;
    }
  }

  stop(): void {
    this.audio?.pause();
    this.audio = null;
  }
}
