import assert from 'node:assert/strict';
import {SplashGestures} from '../gestures.mjs';
const g=new SplashGestures();
function tap(t,dx=0,hold=30,logo=false){
 assert.equal(g.down(1,100,100,t,logo),true);
 if(dx)g.move(1,100+dx,100);
 return g.up(1,100+dx,100,t+hold);
}
assert.equal(tap(0).count,1);
assert.equal(tap(150).count,2);
assert.equal(tap(300).count,3);
g.cancel();
assert.equal(tap(1000).count,1);
assert.equal(tap(1400).count,1);
assert.equal(tap(1520,30).count,0);
assert.equal(tap(1700).count,1);
assert.equal(tap(1820,0,330).count,0);
assert.equal(tap(2300,0,30,true).logo,true);
assert.equal(tap(2400).count,2);
g.cancel();
assert.equal(tap(3000).count,1);
assert.equal(tap(3340).count,2);
assert.equal(tap(3680).count,2); // third is outside the 650ms total
g.cancel();
g.down(1,0,0,0);assert.equal(g.down(2,0,0,50),false);
assert.equal(g.up(1,0,0,100).count,0);
console.log('Native gesture thresholds passed: triple, slow, drag, hold, logo, multitouch');
// Reproduce Android Chrome: pointerup, implicit lostpointercapture, pointerout,
// pointerleave occur for EVERY touch, and the next finger has a new pointer ID.
g.cancel();
for(let i=0;i<3;i++){
 const t=4000+i*280,id=71+i;
 assert.equal(g.down(id,100+i*3,200,t,false,'touch'),true);
 assert.equal(g.up(id,100+i*3,200,t+45).count,i+1);
 assert.equal(g.leave('touch'),false);
 assert.equal(g.taps.length,i+1);
}
g.cancel();
for(let i=0;i<3;i++){
 const t=5000+i*400,id=81+i;
 assert(g.down(id,200,300,t,false,'touch'));
 assert.equal(g.up(id,200,300,t+90).count,i+1);g.leave('touch');
}
g.cancel();
g.down(93,0,0,7000,false,'touch');g.move(93,55,0);
assert.equal(g.up(93,55,0,7050).count,0);g.leave('touch');assert.equal(g.taps.length,0);
g.down(94,0,0,7100,false,'touch');g.cancel();assert.equal(g.up(94,0,0,7150).count,0);
assert.equal(g.tap(7300),1);assert.equal(g.leave('mouse'),true);assert.equal(g.taps.length,0);
console.log('Android pointerup → implicit pointerleave, changing pointer IDs, timing, drag & cancellation passed.');
