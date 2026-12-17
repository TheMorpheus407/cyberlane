// Offline subframe sampling keeps fast tail sweeps visible from every camera.
import { spawn } from "node:child_process";
import { once } from "node:events";
import { writeFileSync } from "node:fs";
import { join } from "node:path";
import type { Tab } from "./cdp.ts";

interface Segment {
  clip: string;
  duration: number;
  shot: "orbit" | "bust" | "body";
}

export async function recordStageFilm(tab: Tab, output: string, four: boolean): Promise<void> {
  const clips = await tab.eval<Record<string, number>>("window.__STUDIO.durations");
  const names = ["run", "attack_ranged", "attack_ranged_2", "attack_ranged_3", "attack_melee", "attack_melee_2",
    "cast_line", "cast_cone", "cast_point", "cast_target", "dash", "cast_self", "channel", "hit", "uplink",
    "uplink_depart", "uplink_arrive"];
  const segments: Segment[] = four ? [] : [
    {clip:"idle",duration:4,shot:"orbit"}, {clip:"idle",duration:3.2,shot:"bust"},
    {clip:"idle",duration:1.2,shot:"body"},
  ];
  for (const clip of names) {
    if (!clips[clip]) throw new Error(`Missing clip ${clip}`);
    segments.push({clip,duration:clip==="run" ? clips[clip]*2 : clips[clip],shot:"body"});
  }
  if (process.env.SUDO_TRACK === "1") {
    const rows: unknown[] = [];
    let idleAge = 0;
    for (const seg of segments) {
      const count = Math.ceil(seg.duration*300);
      const block = await tab.eval<unknown[]>(`(()=>{
        const out=[];
        for(let f=0;f<${count};f++){
          const t=f/300;
          out.push(window.__STUDIO.filmFrame(${JSON.stringify(seg.clip)},t,${JSON.stringify(seg.shot)},
            ${four},false,t+${seg.clip==="idle" ? idleAge : 0},true));
        }
        return out;
      })()`);
      rows.push(...block);
      if (seg.clip==="idle") idleAge += count/300;
    }
    writeFileSync(join(output, four ? "four-screen.json" : "close-screen.json"), JSON.stringify(rows));
    return;
  }
  const input = ["-y","-loglevel","error","-f","image2pipe","-framerate","30","-vcodec","mjpeg","-i","pipe:0"];
  const encoding = ["-c:v","libx264","-threads","4","-preset","veryfast","-crf","19","-pix_fmt","yuv420p","-movflags","+faststart"];
  const firstFile = four ? "four_side_slow10x.mp4" : "close_showcase_slow10x.mp4";
  const outputs = [...encoding,join(output,firstFile)];
  if (!four) outputs.push("-vf","select='not(mod(n,10))',setpts=N/(30*TB)",...encoding,join(output,"close_showcase.mp4"));
  const ff = spawn("ffmpeg",[...input,...outputs],{stdio:["pipe","ignore","inherit"]});
  const done = once(ff,"close");
  const samples: {clip: string; shot: string; frames: number; unchanged: number}[] = [];
  try {
    let previousFrame = "";
    let idleAge = 0;
    for (const seg of segments) {
      console.log(firstFile, seg.clip, seg.shot);
      const frames = Math.ceil(seg.duration*300);
      let unchanged = 0;
      for(let i=0;i<frames;i++) {
        const t=i/300;
        const clipTime=seg.clip==="idle" ? idleAge+t : t;
        const encoded=await tab.eval<string>(`window.__STUDIO.filmFrame(${JSON.stringify(seg.clip)},${t},${JSON.stringify(seg.shot)},${four},false,${clipTime})`);
        if (encoded === previousFrame) unchanged++;
        previousFrame = encoded;
        if (!ff.stdin.write(Buffer.from(encoded,"base64"))) await once(ff.stdin,"drain");
        if (i > 0 && i % 150 === 0) {
          const lost = await tab.eval<boolean>("Boolean(window.__STUDIO.glInfo?.lost)");
          if (lost) throw new Error(`WebGL context lost during ${firstFile} (${seg.clip} frame ${i})!`);
          await new Promise((r) => setTimeout(r, 15));
        }
      }
      if (unchanged > 5) {
        throw new Error(`${firstFile} segment ${seg.clip} had ${unchanged}/${frames} unchanged frames (possible GL freeze)!`);
      }
      samples.push({clip:seg.clip,shot:seg.shot,frames,unchanged});
      if (seg.clip==="idle") idleAge += frames/300;
    }
    ff.stdin.end();
    const [status]=await done;
    if(status!==0) throw new Error(`Stage encoder exited ${status}`);
    writeFileSync(join(output,four ? "four-sampling.json" : "close-sampling.json"),
      JSON.stringify({sourceHz:300,playbackHz:30,samples},null,2));
  } finally {
    if (ff.exitCode===null) ff.kill();
  }
}
