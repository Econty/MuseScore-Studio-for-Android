// SPDX-License-Identifier: GPL-3.0-only
// The actual native C++ v64 simulation and shaders are compiled to WASM/WebGL.
// Web Audio plays the same native synthesized string PCM, only after a gesture.
const intro=document.querySelector('#site-intro');
const canvas=intro.querySelector('canvas'), brand=intro.querySelector('.intro-brand');
const skip=intro.querySelector('.intro-skip'), hint=intro.querySelector('.intro-hint');
const replay=document.querySelector('[data-replay-intro]');
const theme=matchMedia('(prefers-color-scheme: dark)');
const reduced=matchMedia('(prefers-reduced-motion: reduce)');
const content=[...document.querySelectorAll('body > header,body > main,body > footer,body > .skip')];
let enginePromise, active=null;
const seed=()=>globalThis.crypto?.getRandomValues(new Uint32Array(1))[0] || (Math.random()*4294967295)>>>0;
const smooth=(a,b,x)=>{x=Math.max(0,Math.min(1,(x-a)/(b-a)));return x*x*(3-2*x)};
const safeClose=ctx=>{if(ctx&&ctx.state!=='closed')ctx.close().catch(()=>{})};
function unlock(run){
  if(!run.audio){
    const AC=window.AudioContext||window.webkitAudioContext;
    if(!AC)return;
    try{
      run.audio=new AC();run.master=run.audio.createDynamicsCompressor();
      run.master.threshold.value=-18;run.master.ratio.value=4;run.master.connect(run.audio.destination);
    }catch{return}
  }
  if(run.audio.state==='suspended')run.audio.resume().catch(()=>{});
}
function pluck(run,flight,rank,pan){
  if(!run.engine||run.audio?.state!=='running')return;
  const accent=[0,2,3,5,7,8,10,13];
  let note=flight&&rank%12===0?accent[Math.floor(Math.random()*accent.length)]:3+Math.floor(Math.random()*12);
  if(note===run.lastNote)note=3+(note-3+1+Math.floor(Math.random()*11)+12)%12;
  run.lastNote=note;
  const variant=Math.floor(Math.random()*2),key=note*2+variant;
  let buffer=run.buffers.get(key);
  if(!buffer){
    const len=run.engine._splash_pcm_size(note,seed()), offset=run.engine._splash_pcm_data()>>1;
    buffer=run.audio.createBuffer(1,len,24000);
    const pcm=run.engine.HEAP16, channel=buffer.getChannelData(0);
    for(let i=0;i<len;i++)channel[i]=pcm[offset+i]/32768;
    run.buffers.set(key,buffer);
  }
  const source=run.audio.createBufferSource(), gain=run.audio.createGain();
  source.buffer=buffer;gain.gain.value=(flight?(rank%12===0?.082:.032):.31)*(.8+Math.random()*.2);
  source.connect(gain);
  if(run.audio.createStereoPanner){const p=run.audio.createStereoPanner();p.pan.value=Math.max(-.85,Math.min(.85,pan));gain.connect(p);p.connect(run.master)}
  else gain.connect(run.master);
  source.start();
}
function finish(run,focus=false){
  if(active!==run)return;
  active=null;cancelAnimationFrame(run.raf);clearTimeout(run.timeout);
  if(run.engine){try{run.engine._splash_close()}catch{}}
  safeClose(run.audio);run.buffers.clear();
  brand.style.opacity='';intro.classList.remove('rendering');intro.hidden=true;
  document.documentElement.classList.remove('intro-open');
  content.forEach(el=>el.inert=false);
  if(run.replay)replay?.focus({preventScroll:true});
  else if(focus)document.querySelector('main h1')?.focus({preventScroll:true});
}
function dimensions(run){
  const w=Math.max(1,canvas.clientWidth),h=Math.max(1,canvas.clientHeight);
  // A hard pixel budget and DPR cap protect mobile fill rate; native scene
  // coordinates use backing-store pixels and remain responsive on rotation.
  const d=Math.min(devicePixelRatio||1,1.65,Math.sqrt(1500000/(w*h)));
  const W=Math.max(1,Math.round(w*d)),H=Math.max(1,Math.round(h*d));
  if(canvas.width!==W||canvas.height!==H){
    canvas.width=W;canvas.height=H;
    if(run.engine)run.engine._splash_resize(W,H);
  }
}
function flight(run){
  if(!run.engine||run.flying)return;
  run.flying=true;brand.classList.add('departing');
  run.engine._splash_fly();
}
function frame(now,run){
  if(active!==run)return;
  if(document.hidden){finish(run);return}
  if(!run.start){run.start=now;run.prev=now}
  // 60 Hz desktop, 30 Hz on touch devices and when the last frame is expensive.
  const min=run.slow||matchMedia('(pointer: coarse)').matches?30:15;
  if(now-run.prev<min){run.raf=requestAnimationFrame(t=>frame(t,run));return}
  dimensions(run);
  const dt=Math.min(.1,(now-run.prev)/1000);
  run.prev=now;run.sceneTime+=dt;
  if(!run.flying&&((now-run.start>2600&&now-run.lastInteraction>1700&&!run.pressed)||now-run.start>5700))flight(run);
  const before=performance.now();
  let status;
  try{
    status=run.engine._splash_draw(dt,canvas.width,canvas.height);
    const front=run.engine._splash_brand_alpha();
    brand.style.opacity=front*smooth(.28,1.15,run.sceneTime);
    brand.querySelectorAll("p").forEach(p=>p.style.opacity=smooth(.89,1.68,run.sceneTime));
    let rank;
    while((rank=run.engine._splash_departure())>=0)pluck(run,true,rank,.68*Math.sin(rank*.47));
  }catch(e){console.warn('Splash animation unavailable',e);finish(run);return}
  run.slow=performance.now()-before>18||run.slow;
  if(status!==0){finish(run);return}
  run.raf=requestAnimationFrame(t=>frame(t,run));
}
async function start(isReplay=false){
  if(active||reduced.matches)return;
  if(!isReplay&&(location.hash||document.hidden))return;
  const run={replay:isReplay,engine:null,audio:null,buffers:new Map(),lastNote:-1,raf:0,start:0,prev:0,lastPluck:0,lastMove:null,sceneTime:0,lastInteraction:0,pressed:false,flying:false,slow:false};
  active=run;intro.hidden=false;
  brand.classList.remove('departing');brand.style.opacity='1';
  document.documentElement.classList.add('intro-open');content.forEach(el=>el.inert=true);
  if(isReplay){unlock(run);skip.focus({preventScroll:true})}
  else skip.focus({preventScroll:true});
  // The static landing page always stays available even if WASM loading,
  // hardware acceleration, shader compilation or graphics context fails.
  run.timeout=setTimeout(()=>finish(run),2200);
  try{
    enginePromise??=import('./engine.mjs').then(m=>m.default());
    const engine=await enginePromise;
    if(active!==run)return;
    dimensions(run);
    if(!engine._splash_init(canvas.width,canvas.height,theme.matches?1:0,seed())){finish(run);return}
    run.engine=engine;
    if(engine._splash_draw(0,canvas.width,canvas.height)<0){finish(run);return}
    intro.classList.add('rendering');brand.style.opacity='0';
    clearTimeout(run.timeout);run.timeout=setTimeout(()=>finish(run),15000);
    run.raf=requestAnimationFrame(t=>frame(t,run));
  }catch(e){console.warn('WebGL startup unavailable',e);enginePromise=null;finish(run)}
}
function pointer(e,kind){
  const run=active;if(!run||run.flying)return;
  const r=canvas.getBoundingClientRect();
  if(kind===0){run.pressed=true;run.lastInteraction=performance.now();unlock(run)}
  else if(kind===2){run.pressed=false;run.lastInteraction=performance.now()}
  else if(e.buttons)run.lastInteraction=performance.now();
  if(!run.engine)return;
  const x=(e.clientX-r.left)*canvas.width/r.width,y=(e.clientY-r.top)*canvas.height/r.height;
  const hit=run.engine._splash_pointer(x,y,kind);
  if(hit&&kind!==2&&(kind===0||e.buttons)){
    const now=performance.now(),last=run.lastMove;
    if(kind===0||((now-run.lastPluck)>65&&(!last||Math.hypot(e.clientX-last.x,e.clientY-last.y)>10))){
      pluck(run,false,0,(x/canvas.width-.5)*1.4);run.lastPluck=now;run.lastMove={x:e.clientX,y:e.clientY};
      if(kind===0&&run.audio?.state==='suspended')run.audio.resume().then(()=>{if(active===run)pluck(run,false,0,(x/canvas.width-.5)*1.4)}).catch(()=>{});
    }
  }
}
canvas.addEventListener('pointerdown',e=>{canvas.setPointerCapture?.(e.pointerId);pointer(e,0)});
canvas.addEventListener('pointermove',e=>pointer(e,1));
for(const ev of ['pointerup','pointercancel','pointerleave'])canvas.addEventListener(ev,e=>pointer(e,2));
canvas.addEventListener('webglcontextlost',e=>{e.preventDefault();if(active)finish(active)});
skip.addEventListener('click',()=>{if(active)finish(active,true)});
if(replay){replay.hidden=false;replay.addEventListener('click',()=>start(true))}
document.addEventListener('keydown',e=>{
  if(!active)return;
  if(e.key==='Escape'){e.preventDefault();finish(active,true)}
  else if(e.key==='Tab'){e.preventDefault();skip.focus()}
});
document.addEventListener('visibilitychange',()=>{if(document.hidden&&active)finish(active)});
theme.addEventListener('change',()=>active?.engine?._splash_theme(theme.matches?1:0));
reduced.addEventListener('change',()=>{if(reduced.matches&&active)finish(active)});
start();
