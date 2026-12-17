import type { Tab } from "./cdp.ts";

export async function beginContactAudit(tab: Tab, scene: string): Promise<void> {
  await tab.eval(`(() => {
    const g=window.__cyber.game(), scene=${JSON.stringify(scene)}, frames=[], original=g.holo.draw;
    const first=g.perf.frames, baseline={...g.vfx.counts};
    const samples=[], contacts=[], damage=g.combat.damage, play=g.audio.play, cues=[], meters=[];
    g.audio.play=function(request) {
      const before=g.audio.played[request.id]??0;
      const result=play.call(this,request);
      if(request.targetKey && (g.audio.played[request.id]??0)>before) {
        cues.push({id:request.id,frame:g.perf.frames-first,wall:Date.now(),target:request.targetKey});
      }
      return result;
    };
    g.combat.damage=function(event,body,...args) {
      const result=damage.call(this,event,body,...args);
      const p=g.rig.toScreen(body.x,1.1,body.y,g.width,g.height);
      contacts.push({tick:event.tick,program:event.program,renderTick:g.renderTick,sourceDistance:g.lastPos.has(event.attacker)?Math.hypot(body.x-g.lastPos.get(event.attacker).x,body.y-g.lastPos.get(event.attacker).y):null,amount:event.amount,maxIntegrity:body.maxIntegrity,source:event.attacker,target:event.target,
        sourceKind:g.lastPos.get(event.attacker)?.kind,targetKind:body.kind,ownSource:event.attacker===g.latest.self.id,critical:event.critical??false,
        ownTarget:event.target===g.latest.self.id,kind:event.sourceKind,frame:g.perf.frames-first,wall:Date.now(),x:p.x,y:p.y,visible:p.visible});
      return result;
    };
    let running=true, lastLine=-1, lastWindup=-1, firstPath=-1;
    const result={}, flightFrames=[], plateSamples={drawn:0,shopOverlap:0,maxOffset:{operative:0,structure:0,other:0}};
    const addBar=g.bars.add;
    g.bars.add=function(x,h,y,width,height,...args){
      const row=this.n;
      addBar.call(this,x,h,y,width,height,...args);
      if(this.n===row || (g.perf.frames-first)%12!==0)return;
      const p=g.rig.toScreen(x,h,y,g.width,g.height);
      if(!p.visible)return;
      const opts=args.at(-1), kind=opts?.segments?"operative":opts?.key>=1e6?"structure":"other";
      const ppm=Math.abs(g.rig.toScreen(x+1,h,y,g.width,g.height).x-p.x);
      p.x+=this.offset.getX(row)*g.width/2;
      const dy=-this.offset.getY(row)*g.height/2;
      plateSamples.maxOffset[kind]=Math.max(plateSamples.maxOffset[kind],Math.abs(dy));
      const hw=(this.size.getX(row)+0.09)*ppm/2, hh=(this.size.getY(row)+0.09)*ppm/2;
      const shop=document.querySelector(".hud-tools")?.getBoundingClientRect();
      plateSamples.drawn++;
      if(shop && p.x+hw>shop.left && p.x-hw<shop.right && p.y+dy+hh>shop.top && p.y+dy-hh<shop.bottom)plateSamples.shopOverlap++;
    };
    const note=(name)=>{if(result[name]===undefined)result[name]=g.perf.frames-first;};
    if(scene==="eight") g.holo.draw=function(s,style) {
      if(s.kind==="line" && style.color!==0xff4f9a) {
        const frame=g.perf.frames-first;
        samples.push({frame,tick:+g.renderTick.toFixed(2),progress:style.progress??null});
        if(style.progress!==undefined) { lastWindup=frame; firstPath=-1; }
        else if(lastWindup>=0 && firstPath<0) {
          firstPath=frame; frames.push({windup:lastWindup, flight:firstPath, blankFrames:Math.max(0,frame-lastLine-1)});
        }
        lastLine=frame;
      }
      return original.call(this,s,style);
    };
    const track=()=>{
      if(!running)return;
      if(scene==="duel" && contacts.length && Date.now()-contacts.at(-1).wall<240) {
        const particles=g.vfx.live.map(p=>({shape:p.shape,delay:p.delay,age:+(g.vfx.now-p.born).toFixed(3)}));
        const shots=[...g.units.visuals].filter(([id,v])=>v.e.kind==="projectile").map(([id,v])=>({id,owner:v.e.sourceId,x:v.x,y:v.y}));
        const ip=g.timeline.at(g.renderTick);
        const bracket=[ip.a,ip.b].filter(Boolean).map(v=>({tick:v.tick,shots:v.entities.filter(e=>e.kind==="projectile").map(e=>[e.id,e.targetId,e.x]),hits:v.events.filter(e=>e.type==="damage").map(e=>[e.tick,e.attacker,e.target])}));
        flightFrames.push({frame:g.perf.frames-first,particles,shots,bracket,predicted:g.attackPred.shots.map(s=>({id:s.projectile,target:s.target,hit:s.hitTick})),renderTick:g.renderTick});
      }
      const hp=document.querySelector(".hud-meter.integrity .hud-meter-value")?.textContent;
      if(hp && hp!==meters.at(-1)?.hp)meters.push({frame:g.perf.frames-first,hp,wall:Date.now()});
      if(scene==="gate") {
        if((g.vfx.counts.structureDown??0)>(baseline.structureDown??0)) note("contact");
        if(document.querySelector(".hud-structure.down .hud-structure-time")) note("timer");
        if(/Gate down/i.test(document.querySelector(".hud-banner")?.textContent??""))note("banner");
        if(result.contact!==undefined && !document.querySelector("[data-threat=structure_lock]"))note("lockCleared");
      }
      if(scene==="wrecker") {
        if(/Wrecker joins you/i.test(document.querySelector(".audio-subtitles")?.textContent??""))note("subtitle");
        if((g.vfx.counts.wrecker??0)>(baseline.wrecker??0))note("defeat");
        if((g.vfx.counts.wreckerLanding??0)>(baseline.wreckerLanding??0))note("landing");
      }
      requestAnimationFrame(track);
    };
    requestAnimationFrame(track);
    window.stopContactAudit=()=>{running=false; g.holo.draw=original; g.combat.damage=damage; g.audio.play=play; g.bars.add=addBar; return {scene,firstFrame:first,frames:result,handoffs:frames,samples,cues,contacts,meters,flightFrames,plateSamples};};
  })()`);
}

export function endContactAudit(tab: Tab): Promise<unknown> {
  return tab.eval("window.stopContactAudit ? (()=>{const r=window.stopContactAudit();delete window.stopContactAudit;return r})() : null");
}
