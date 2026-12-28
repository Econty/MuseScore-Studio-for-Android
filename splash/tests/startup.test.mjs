import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
import os from 'node:os';
import path from 'node:path';
import {fileURLToPath,pathToFileURL} from 'node:url';
const source=fileURLToPath(new URL('../',import.meta.url));
const temp=fs.mkdtempSync(path.join(os.tmpdir(),'muse-splash-test-'));
for(const name of ['intro.mjs','gestures.mjs'])fs.copyFileSync(path.join(source,name),path.join(temp,name));
fs.writeFileSync(path.join(temp,'engine.mjs'),'export default async()=>({\n _splash_init(w,h,light){test.init=light;return 1},\n _splash_draw(){return test.finished?1:0},_splash_close(){},_splash_resize(){},_splash_theme(light){test.theme=light},\n _splash_pointer(){return 1},_splash_fly(){test.flies++},_splash_brand_alpha(){return 1},_splash_departure(){return -1},\n _splash_pcm_size(){return 4},_splash_pcm_data(){return 0},HEAP16:new Int16Array([100,200,300,0])\n});\n');
globalThis.test={flies:0,init:null,theme:null,finished:false,notes:0,allowAudio:false};
class El {
 constructor(){this.handlers={};this.style={};const classes=new Set();this.classList={add:c=>classes.add(c),remove:c=>classes.delete(c),contains:c=>classes.has(c)};this.width=640;this.height=360;this.clientWidth=640;this.clientHeight=360;this.hidden=true}
 addEventListener(t,h){this.handlers[t]=h}
 dispatch(t,e={}){this.handlers[t]?.(e)}
 focus(){} setPointerCapture(){} getBoundingClientRect(){return {left:0,top:0,width:640,height:360,right:640,bottom:360}}
 querySelectorAll(){return []}
}
const canvas=new El(),brand=new El(),intro=new El(),logo=new El(),root=new El(),site=new El();
logo.getBoundingClientRect=()=>({left:20,top:20,right:180,bottom:60});
brand.querySelector=()=>logo;intro.querySelector=s=>s==='canvas'?canvas:brand;
const dark=new El();dark.matches=false;const reduced=new El();reduced.matches=false;
globalThis.matchMedia=s=>s.includes('dark')?dark:reduced;
globalThis.document={hidden:false,querySelector:s=>s==='#site-intro'?intro:null,querySelectorAll:()=>[site],documentElement:root,addEventListener(){}};
globalThis.location={hash:''};globalThis.devicePixelRatio=1;
class MockAudio extends El{
 constructor(){super();this.state='suspended';this.destination={};}
 resume(){if(!test.allowAudio)return new Promise(()=>{});this.state='running';this.dispatch('statechange');return Promise.resolve()}
 createDynamicsCompressor(){return {threshold:{},ratio:{},connect(){}}}
 createBuffer(){return {getChannelData:()=>new Float32Array(4)}}
 createBufferSource(){return {connect(){},start(){test.notes++}}}
 createGain(){return {gain:{},connect(){}}}
 createStereoPanner(){return {pan:{},connect(){}}}
 close(){this.state='closed';return Promise.resolve()}
}
globalThis.window={AudioContext:MockAudio};
const html=fs.readFileSync(path.join(source,'../ru/index.html'),'utf8');
const bootCode=html.match(/<script>\s*(\(\(\)=>\{if\(location.hash[\s\S]*?)<\/script>/)[1];
// evaluate the actual first-paint script (not a copy)
vm.runInThisContext(bootCode);assert(root.classList.contains('intro-pending'));
let frameCB;globalThis.requestAnimationFrame=f=>{frameCB=f;return 1};globalThis.cancelAnimationFrame=()=>{};
await import(pathToFileURL(path.join(temp,'intro.mjs')).href);
for(let i=0;i<50&&test.init===null;i++)await new Promise(r=>setTimeout(r,5));
assert.equal(test.init,1);assert(root.classList.contains('intro-open'));assert(!root.classList.contains('intro-pending'));assert.equal(site.inert,true);assert.equal(intro.hidden,false);
let t=performance.now()+10;
function frame(ms){t+=ms;const f=frameCB;f(t)}
function down(id,at){canvas.dispatch('pointerdown',{pointerType:'touch',isPrimary:true,pointerId:id,clientX:480,clientY:170,timeStamp:at,buttons:1})}
function up(id,at){const e={pointerType:'touch',isPrimary:true,pointerId:id,clientX:480,clientY:170,timeStamp:at,buttons:0};canvas.dispatch('pointerup',e);canvas.dispatch('pointerleave',e);canvas.dispatch('touchend')}
down(1,1000);frame(30);frame(300);assert.equal(test.notes,0,'OS policy blocks first hold until trusted release');
test.allowAudio=true;up(1,1550);await Promise.resolve();assert.equal(test.notes,1,'first long hold unlocks pending note on release');
down(2,2000);assert.equal(test.notes,2,'subsequent held press plucks immediately');
frame(300);frame(300);assert(test.notes>=4,'stationary hold retriggers on live ribbon');
up(2,2600);let notes=test.notes;frame(300);frame(300);assert.equal(test.notes,notes,'released finger stops repeated plucks');
assert.equal(test.flies,0);assert.equal(intro.hidden,false);assert.equal(site.inert,true);
for(let i=0;i<3;i++){down(3+i,3000+i*250);up(3+i,3050+i*250)}
assert.equal(test.flies,1);assert(root.classList.contains('intro-open'));assert.equal(site.inert,true);
test.finished=true;frame(300);assert.equal(intro.hidden,true);assert.equal(site.inert,false);assert(!root.classList.contains('intro-open'));assert(root.classList.contains('intro-revealed'));console.log('PASS: first-paint gate, native-touch release audio activation, held contact sound, release, triple tap and reveal lifecycle');fs.rmSync(temp,{recursive:true,force:true});process.exit(0)
