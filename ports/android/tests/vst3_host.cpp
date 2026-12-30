// SPDX-License-Identifier: GPL-3.0-only
#include "../app/vst3_host.h"
#include "../app/mixer_engine.h"
#include "../app/project_mixer.h"
#include <cassert>
#include <iostream>
using namespace muse::android;
int main(int argc,char** argv){
    assert(argc==3);
    Vst3ManifestModule spec{argv[1],std::filesystem::file_size(argv[1]),argv[2]};
    auto wrong=spec;wrong.sha256=std::string(64,'0');
    assert(!Vst3Module::open(wrong));
    wrong=spec;wrong.bytes++;assert(!Vst3Module::open(wrong));
    auto module=Vst3Module::open(spec);assert(module);
    auto classes=module->classes();assert(classes.size()==1&&classes[0].name=="Synthetic Gain");
    auto fx=module->effect(classes[0],48000,256);assert(fx);
    auto p=fx->parameters();assert(p.size()==1&&p[0].id==42&&p[0].name==u"Gain");
    assert(fx->set(42,.25));
    std::array<float,512> sample;sample.fill(.5f);
    assert(fx->process(sample));
    for(auto v:sample)assert(v==.125f);
    assert(fx->set(42,.8));sample.fill(.5f);assert(fx->process(sample));
    for(auto v:sample)assert(v==.4f);
    // Route the fixture through the actual native mixer slot and persisted IDs.
    MixerEngine mixer;
    std::array<MixerTrackSettings,1+mixerBusCount> tracks{};
    tracks[0].sendActive={};
    tracks[0].fx[0]=MixerFx::Vst3;
    auto& saved=tracks[0].vst3[0];saved.package=17;saved.classId=classes[0].id;saved.name=classes[0].name;saved.resolved=module;
    saved.values[42]=.25;
    ProjectMixer project;project.strips[11]=tracks[0];
    const auto restored=readProjectMixer(writeProjectMixer(project));
    const auto& r=restored.strips.at(11).vst3[0];
    assert(r.package==saved.package&&r.classId==saved.classId&&r.values==saved.values&&!r.resolved);
    std::array<float,MixerEngine::block> left,right;left.fill(.5f);right.fill(.25f);
    std::array<int16_t,MixerEngine::block*2> stereo{};
    auto process=[&]{
        mixer.configure(1,tracks);mixer.begin();mixer.add(0,left.data(),right.data(),left.size());mixer.finish(stereo,{},nullptr);
    };
    process();assert(stereo[0]==4096&&stereo[1]==2048);
    saved.values[42]=.5;process();assert(stereo[0]==8192&&stereo[1]==4096);
    tracks[0].fx[0]=MixerFx::Vst3Bypassed;process();assert(stereo[0]==16384&&stereo[1]==8192);
    tracks[0].fx[0]=MixerFx::Vst3;process();assert(stereo[0]==8192);
    module.reset();assert(fx->process(sample));fx.reset();
    std::cout<<"VST3 verified ELF, class discovery, parameter queue, DSP process and module lifetime PASS\n";
}
