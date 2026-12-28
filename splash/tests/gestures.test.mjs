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
