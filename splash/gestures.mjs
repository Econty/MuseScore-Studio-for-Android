// SPDX-License-Identifier: GPL-3.0-only
// Match native_activity.cpp: <320ms press, <15 CSS px travel,
// no more than 345ms between taps, all three within 650ms.
export class SplashGestures {
  constructor(){this.taps=[];this.press=null}
  down(id,x,y,at,logo=false){
    if(this.press!==null){this.cancel();return false}
    this.press={id,x,y,at,logo,moved:false};return true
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
    if(p.moved||at-p.at>=320||Math.hypot(x-p.x,y-p.y)>=15){
      this.taps=[];return {count:0,logo:false}
    }
    return {count:this.tap(at),logo:p.logo};
  }
  tap(at){
    if(this.taps.length&&at-this.taps.at(-1)>345)this.taps=[];
    this.taps=this.taps.filter(t=>at-t<=650);
    this.taps.push(at);
    return this.taps.length;
  }
  cancel(){this.press=null;this.taps=[]}
}
