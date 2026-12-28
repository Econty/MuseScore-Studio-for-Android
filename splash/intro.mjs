// SPDX-License-Identifier: GPL-3.0-only
// The actual native C++ v64 simulation and shaders are compiled to WASM/WebGL.
// Web Audio plays the same native synthesized string PCM, only after a gesture.
import {SplashGestures} from './gestures.mjs?v=64-touch4';
const intro=document.querySelector('#site-intro');
const canvas=intro.querySelector('canvas'), brand=intro.querySelector('.intro-brand');
const logo=brand.querySelector('img');
const replay=document.querySelector('[data-replay-intro]');
const theme=matchMedia('(prefers-color-scheme: dark)');
const reduced=matchMedia('(prefers-reduced-motion: reduce)');
// Native splash_init / splash_theme take a LIGHT flag, not a DARK flag.
const nativeLight=()=>theme.matches?0:1;
const content=[...document.querySelectorAll('body > header,body > main,body > footer,body > .skip')];
let enginePromise, active=null;
const boot=window.__museStartup;
function clearStartupGate(){
  if(boot)clearTimeout(boot.timer);
  document.documentElement.classList.remove('intro-pending');
}
const seed=()=>globalThis.crypto?.getRandomValues(new Uint32Array(1))[0] || (Math.random()*4294967295)>>>0;
const smooth=(a,b,x)=>{x=Math.max(0,Math.min(1,(x-a)/(b-a)));return x*x*(3-2*x)};
const eventTime=e=>Number.isFinite(e.timeStamp)?e.timeStamp:performance.now();
const safeClose=ctx=>{if(ctx&&ctx.state!=='closed')ctx.close().catch(()=>{})};
function flushPending(run){
  if(active!==run||run.audio?.state!=='running'||!run.pendingPluck)return;
  const pending=run.pendingPluck;run.pendingPluck=null;
  pluck(run,false,0,pending.pan,pending.quiet);
}
function unlock(run){
  if(!run.audio){
    const AC=window.AudioContext||window.webkitAudioContext;
    if(!AC)return;
    try{
      run.audio=new AC();run.master=run.audio.createDynamicsCompressor();
      run.master.threshold.value=-18;run.master.ratio.value=4;run.master.connect(run.audio.destination);
      run.audio.addEventListener?.('statechange',()=>flushPending(run));
    }catch{return}
  }
  // On mobile the activation may be granted at pointerup/touchend rather
  // than pointerdown. Retry inside those trusted events, not from a timer.
  if(run.audio.state==='running')flushPending(run);
  else if(run.audio.state!=='closed')run.audio.resume().then(()=>flushPending(run)).catch(()=>{});

}
function pluck(run,flight,rank,pan,quiet=false){
  if(!run.engine)return;
  if(run.audio?.state!=='running'){
    // Keep just one note for a first gesture, never a queue of silent notes.
    if(!flight)run.pendingPluck={pan,quiet};
    return;
  }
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
  source.buffer=buffer;gain.gain.value=(flight?(rank%12===0?.082:.032):(quiet?.14:.31))*(.8+Math.random()*.2);
  source.connect(gain);
  if(run.audio.createStereoPanner){const p=run.audio.createStereoPanner();p.pan.value=Math.max(-.85,Math.min(.85,pan));gain.connect(p);p.connect(run.master)}
  else gain.connect(run.master);
  source.start();
}
function finish(run,focus=false){
  if(active!==run)return;
  active=null;cancelAnimationFrame(run.raf);clearTimeout(run.timeout);clearTimeout(run.logoTimer);
  if(run.engine){try{run.engine._splash_close()}catch{}}
  safeClose(run.audio);run.buffers.clear();
  brand.style.opacity='';intro.classList.remove('rendering');intro.hidden=true;
  document.documentElement.classList.remove('intro-open');
  clearStartupGate();
  content.forEach(el=>el.inert=false);
  if(run.flying)document.documentElement.classList.add('intro-revealed');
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
  run.flying=true;run.gesture.cancel();run.contact=null;clearTimeout(run.logoTimer);brand.classList.add('departing');
  run.engine._splash_fly();
  // A failsafe only after an explicit triple tap, never during idle play.
  run.timeout=setTimeout(()=>finish(run),15000);
}
function frame(now,run){
  if(active!==run)return;
  if(document.hidden){run.prev=0;run.raf=requestAnimationFrame(t=>frame(t,run));return}
  if(!run.prev){run.prev=now}
  // 60 Hz desktop, 30 Hz on touch devices and when the last frame is expensive.
  const min=run.slow||matchMedia('(pointer: coarse)').matches?30:15;
  if(now-run.prev<min){run.raf=requestAnimationFrame(t=>frame(t,run));return}
  dimensions(run);
  const dt=Math.min(.1,(now-run.prev)/1000);
  run.prev=now;run.sceneTime+=dt;
  const before=performance.now();
  let status;
  try{
    // Recheck the live moving ribbons beneath a stationary held finger.
    // No repeated notes when there is no contact or while flight is active.
    if(!run.flying&&run.gesture.press&&!run.gesture.press.logo&&run.contact){
      const c=run.contact,hit=run.engine._splash_pointer(c.x,c.y,1);
      if(hit&&now-run.lastPluck>=240){
        pluck(run,false,0,(c.x/canvas.width-.5)*1.4,true);run.lastPluck=now;
      }
    }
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
  if(active)return;
  if(reduced.matches||(!isReplay&&(location.hash||boot?.expired))){clearStartupGate();return}
  if(boot){boot.claimed=true;clearTimeout(boot.timer)}
  document.documentElement.classList.remove('intro-revealed');
  const run={replay:isReplay,engine:null,audio:null,buffers:new Map(),lastNote:-1,raf:0,prev:0,lastPluck:0,lastMove:null,pendingPluck:null,contact:null,sceneTime:0,gesture:new SplashGestures(),logoTimer:0,flying:false,slow:false};
  active=run;intro.hidden=false;
  brand.classList.remove('departing');brand.style.opacity='1';
  document.documentElement.classList.add('intro-open');clearStartupGate();content.forEach(el=>el.inert=true);
  if(isReplay)unlock(run);
  canvas.focus({preventScroll:true});
  // The static landing page always stays available even if WASM loading,
  // hardware acceleration, shader compilation or graphics context fails.
  run.timeout=setTimeout(()=>finish(run),15000);
  try{
    enginePromise??=import('./engine.mjs').then(m=>m.default());
    const engine=await enginePromise;
    if(active!==run)return;
    dimensions(run);
    if(!engine._splash_init(canvas.width,canvas.height,nativeLight(),seed())){finish(run);return}
    run.engine=engine;
    if(engine._splash_draw(0,canvas.width,canvas.height)<0){finish(run);return}
    intro.classList.add('rendering');brand.style.opacity='0';
    clearTimeout(run.timeout);run.timeout=0;
    run.raf=requestAnimationFrame(t=>frame(t,run));
  }catch(e){console.warn('WebGL startup unavailable',e);enginePromise=null;finish(run)}
}
function restart(run){
  if(active!==run||run.flying||!run.engine)return;
  // Keep the unlocked AudioContext and recreate the native scene with a new seed.
  try{
    run.engine._splash_close();dimensions(run);
    if(!run.engine._splash_init(canvas.width,canvas.height,nativeLight(),seed())){finish(run);return}
    run.sceneTime=0;run.prev=0;run.gesture.cancel();brand.style.opacity='0';
  }catch(e){finish(run)}
}
function registerTap(run,count,onLogo=false,pointerType='mouse'){
  if(count>=3){flight(run);return}
  if(onLogo&&count===1)run.logoTimer=setTimeout(()=>restart(run),pointerType==='touch'?470:360);
}
function emitPluck(run,x,force,e){
  const now=performance.now(),last=run.lastMove;
  if(force||((now-run.lastPluck)>65&&(!last||Math.hypot(e.clientX-last.x,e.clientY-last.y)>10))){
    pluck(run,false,0,(x/canvas.width-.5)*1.4);run.lastPluck=now;run.lastMove={x:e.clientX,y:e.clientY};

  }
}
function pointer(e,kind){
  const run=active;if(!run||run.flying||!run.engine)return;
  const g=run.gesture,r=canvas.getBoundingClientRect();
  const x=(e.clientX-r.left)*canvas.width/r.width,y=(e.clientY-r.top)*canvas.height/r.height;
  if(kind===0){
    clearTimeout(run.logoTimer);unlock(run);
    if(e.pointerType==="mouse"&&e.button!==0)return;
    if(!e.isPrimary){g.cancel();run.contact=null;run.engine._splash_pointer(x,y,2);return}
    const b=logo.getBoundingClientRect(),onLogo=e.clientX>=b.left&&e.clientX<=b.right&&e.clientY>=b.top&&e.clientY<=b.bottom&&run.sceneTime>.7;
    if(g.down(e.pointerId,e.clientX,e.clientY,eventTime(e),onLogo,e.pointerType)&&!onLogo){
      run.contact={x,y};
      if(run.engine._splash_pointer(x,y,0))emitPluck(run,x,true,e);
    }
  }else if(kind===1){
    if(g.press&&g.press.id!==e.pointerId)return;
    if(g.move(e.pointerId,e.clientX,e.clientY)&&g.press.logo)return;
    if(g.press||e.pointerType==='mouse'){
      if(g.press)run.contact={x,y};
      const hit=run.engine._splash_pointer(x,y,1);
      if(hit)emitPluck(run,x,false,e);
      else if(!g.press)run.engine._splash_pointer(x,y,2);
    }
  }else if(kind===2){
    // A trusted touch release unlocks WebAudio even after a long hold.
    if(e.isPrimary)unlock(run);
    if(g.press?.id===e.pointerId){
      run.contact=null;
      const {count,logo:onLogo}=g.up(e.pointerId,e.clientX,e.clientY,eventTime(e));
      run.engine._splash_pointer(x,y,2);
      registerTap(run,count,onLogo,e.pointerType);
    }
  }else{
    g.cancel();run.contact=null;clearTimeout(run.logoTimer);run.engine._splash_pointer(x,y,2);
  }
}
canvas.addEventListener('pointerdown',e=>{
  if(e.isPrimary)canvas.setPointerCapture?.(e.pointerId);
  pointer(e,0)
});
canvas.addEventListener('pointermove',e=>pointer(e,1));
canvas.addEventListener('pointerup',e=>pointer(e,2));
canvas.addEventListener('touchend',()=>{if(active)unlock(active)},{passive:true});
canvas.addEventListener('pointercancel',e=>pointer(e,3));
canvas.addEventListener('pointerleave',e=>{if(active?.gesture.leave(e.pointerType))pointer(e,3)});
canvas.addEventListener('webglcontextlost',e=>{e.preventDefault();if(active)finish(active)});
if(replay){replay.hidden=false;replay.addEventListener('click',()=>start(true))}
document.addEventListener('keydown',e=>{
  if(!active)return;
  if(e.key==='Tab'){e.preventDefault();canvas.focus()}
  else if((e.key==='Enter'||e.key===' ')&&!e.repeat){
    e.preventDefault();unlock(active);clearTimeout(active.logoTimer);
    if(active.engine&&!active.flying)registerTap(active,active.gesture.tap(performance.now()));
  }
});
document.addEventListener('visibilitychange',()=>{if(active)active.prev=0});
theme.addEventListener('change',()=>active?.engine?._splash_theme(nativeLight()));
reduced.addEventListener('change',()=>{if(reduced.matches&&active)finish(active)});
start();
