// SPDX-License-Identifier: GPL-3.0-only
#include "../app/project_mixer.h"
#include "../app/effect_knob_geometry.h"
#include "../app/mixer_reset_gesture.h"
#include <cassert>
#include <iostream>
using namespace muse;
using namespace muse::android;
int main()
{
    static_assert(int(MixerFx::Empty)==0&&int(MixerFx::Reverb)==1&&int(MixerFx::Bypassed)==2
                  &&int(MixerFx::Vst3)==3&&int(MixerFx::Vst3Bypassed)==4);
    for(const auto effect:nativeMixerEffects) {
        const auto kind=*nativeFxKind(effect);
        const auto count=nativeFxParameters(kind).size();
        const auto novice=visibleEffectParameters(kind,EffectMode::Novice,count);
        const auto amateur=visibleEffectParameters(kind,EffectMode::Amateur,count);
        const auto pro=visibleEffectParameters(kind,EffectMode::Professional,count);
        assert(!novice.empty()&&novice.size()<amateur.size()&&amateur.size()<pro.size()&&pro.size()==count);
        for(auto index:novice)assert(std::find(amateur.begin(),amateur.end(),index)!=amateur.end());
        for(auto index:amateur)assert(std::find(pro.begin(),pro.end(),index)!=pro.end());
    }
    assert(visibleEffectParameters({},EffectMode::Novice,25).size()==4);
    assert(visibleEffectParameters({},EffectMode::Amateur,25).size()==12);
    assert(visibleEffectParameters({},EffectMode::Professional,25).size()==25);
    for(double width:{180.,250.,320.,500.,760.}) {
        const auto grid=effectKnobGrid(width,25);
        assert(grid.columns>0&&grid.cellWidth*grid.columns<=width+.01&&grid.height>=effectKnobCellHeight);
    }
    assert(effectKnobDragValue(3.,0.,0.,0.,10.,.5)==3.);
    assert(effectKnobDragValue(3.,25.,-25.,0.,10.,.5)>3.);
    assert(effectKnobDragValue(3.,-1000.,0.,0.,10.,.5)==0.);
    MixerResetGesture gesture;
    const auto tap=[&](int index,int64_t t) {
        gesture.pointerDown();gesture.arm(4,index,10.,10.,t);return gesture.release(10.,10.,t+10000000);
    };
    assert(!tap(0,0));assert(!tap(1,100000000));assert(tap(1,200000000));
    assert(!tap(2,300000000));
    gesture.pointerDown();gesture.arm(4,2,10.,10.,400000000);gesture.move(40.,40.);
    assert(!gesture.release(40.,40.,450000000));
    ProjectMixer project;
    for(size_t n=0;n<nativeMixerEffects.size();++n) {
        auto& strip=project.strips[UINT64_C(9007199254740993)+n];
        const auto fx=nativeMixerEffects[n];
        const auto kind=*nativeFxKind(fx);
        const auto params=nativeFxParameters(kind);
        assert(selectMixerEffect(strip,0,fx)&&strip.nativeFx[0]==nativeFxDefaults(kind));
        assert(selectMixerEffect(strip,1,MixerFx::Reverb));
        assert(selectMixerEffect(strip,2,fx));
        for(size_t i=0;i<params.size();++i)
            strip.nativeFx[0][i]=validNativeFxValue(kind,i,params[i].min);
        const auto chosen=strip.nativeFx[0];
        assert(selectMixerEffect(strip,0,toggleEffect(fx))&&!activeEffect(strip.fx[0]));
        assert(nativeFxKind(strip.fx[0])==kind&&strip.nativeFx[0]==chosen);
        assert(selectMixerEffect(strip,0,fx)&&activeEffect(fx)&&strip.nativeFx[0]==chosen);
        assert(strip.nativeFx[2]==nativeFxDefaults(kind));
        if(n%2==0)selectMixerEffect(strip,0,toggleEffect(fx));
        assert(!selectMixerEffect(strip,mixerSlots,fx));
        assert(!selectMixerEffect(strip,1,MixerFx(255))&&strip.fx[1]==MixerFx::Reverb);
    }
    const auto restored=readProjectMixer(writeProjectMixer(project));
    assert(restored.strips==project.strips);
    const auto legacy=readProjectMixer(ByteArray(R"({"42":{"volume":1,"mute":false,"solo":false,"fx0":1,"fx1":2}})"));
    assert(legacy.strips.at(42).fx[0]==MixerFx::Reverb&&legacy.strips.at(42).fx[1]==MixerFx::Bypassed);
    const auto bad=readProjectMixer(ByteArray(R"({"42":{"volume":1,"mute":false,"solo":false,"fx0":5,"nf0_0":999999,"nf0_1":-999999,"nf0_2":"bogus","fx1":255,"fx2":5.5}})"));
    const auto& strip=bad.strips.at(42);
    assert(strip.nativeFx[0][0]==nativeFxParameters(NativeFxKind::Equalizer)[0].max);
    assert(strip.nativeFx[0][1]==nativeFxParameters(NativeFxKind::Equalizer)[1].min);
    assert(strip.nativeFx[0][2]==nativeFxDefaults(NativeFxKind::Equalizer)[2]);
    assert(strip.fx[1]==MixerFx::Empty&&strip.fx[2]==MixerFx::Empty);
    auto changed=strip;
    assert(selectMixerEffect(changed,0,MixerFx::Delay)&&changed.nativeFx[0]==nativeFxDefaults(NativeFxKind::Delay));
    assert(selectMixerEffect(changed,0,MixerFx::Empty)&&changed.nativeFx[0]==NativeFxValues{});
    std::cout<<"Native FX: stable slots, bypass, defaults, project JSON and invalid bounds passed\n";
}
