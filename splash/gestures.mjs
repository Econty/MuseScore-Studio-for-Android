// SPDX-License-Identifier: GPL-3.0-only
// Match native_activity.cpp: <320ms press, <15 CSS px travel,
// no more than 345ms between mouse taps, all three within 650ms.
// Touch allows a modest latency tolerance for browser event delivery.
export class SplashGestures {
  constructor(){this.taps=[];this.press=null}
  down(id,x,y,at,logo=false,pointerType="mouse"){
    if(this.press!==null){this.cancel();return false}
    this.press={id,x,y,at,logo,pointerType,moved:false};return true
  }
  move(id,x,y){
    if(!this.press||this.press.id!==id)return false;
    if(Math.hypot(x-this.press.x,y-this.press.y)>15){
      this.press.moved=true;this.taps=[];
    }
    return true;
  }
  up(id,x,y,at){
    const p=this.press;
    if(!p||p.id!==id)return {count:0,logo:false};
    this.press=null;
    if(p.moved||at-p.at>=(p.pointerType==="touch"?420:320)||Math.hypot(x-p.x,y-p.y)>=15){
      this.taps=[];return {count:0,logo:false}
    }
    return {count:this.tap(at,p.pointerType),logo:p.logo};
  }
  tap(at,pointerType="mouse"){
    const touch=pointerType==="touch",gap=touch?450:345,total=touch?900:650;
    if(this.taps.length&&at-this.taps.at(-1)>gap)this.taps=[];
    this.taps=this.taps.filter(t=>at-t<=total);
    this.taps.push(at);
    return this.taps.length;
  }
  // Non-hovering pointers dispatch pointerout/pointerleave automatically
  // after every pointerup (and implicit capture release). This is not a
  // cancellation: resetting at this point discards every mobile tap.
  leave(pointerType){
    if(pointerType!=="mouse"||this.press)return false;
    this.cancel();return true;
  }
  cancel(){this.press=null;this.taps=[]}
}
