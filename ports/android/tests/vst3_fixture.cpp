// SPDX-License-Identifier: GPL-3.0-only
// Test-only original synthetic stereo gain processor. Never packaged.
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/ivstparameterchanges.h>
#include <pluginterfaces/vst/vstspeaker.h>
#include <cstring>
#include <algorithm>
using namespace Steinberg;
using namespace Steinberg::Vst;
static const TUID cid=INLINE_UID(0x01234567,0x89abcdef,0x11223344,0x55667788);
static bool eq(const TUID a,const TUID b){return !memcmp(a,b,16);}
class Gain final:public IComponent,public IAudioProcessor,public IEditController {
    uint32 refs=1; double gain=1,control=1;
public:
    tresult PLUGIN_API queryInterface(const TUID id,void** out) override {
        if(eq(id,INLINE_UID_OF(IComponent))||eq(id,INLINE_UID_OF(FUnknown)))*out=static_cast<IComponent*>(this);
        else if(eq(id,INLINE_UID_OF(IAudioProcessor)))*out=static_cast<IAudioProcessor*>(this);
        else if(eq(id,INLINE_UID_OF(IEditController)))*out=static_cast<IEditController*>(this);
        else {*out=nullptr;return kNoInterface;}addRef();return kResultOk;
    }
    uint32 PLUGIN_API addRef() override {return ++refs;}
    uint32 PLUGIN_API release() override {const auto n=--refs;if(!n)delete this;return n;}
    tresult PLUGIN_API initialize(FUnknown*) override{return kResultOk;}
    tresult PLUGIN_API terminate() override{return kResultOk;}
    tresult PLUGIN_API getControllerClassId(TUID) override{return kResultFalse;}
    tresult PLUGIN_API setIoMode(IoMode) override{return kResultOk;}
    int32 PLUGIN_API getBusCount(MediaType type,BusDirection) override{return type==kAudio?1:0;}
    tresult PLUGIN_API getBusInfo(MediaType,BusDirection,int32,BusInfo&) override{return kResultOk;}
    tresult PLUGIN_API getRoutingInfo(RoutingInfo&,RoutingInfo&) override{return kNotImplemented;}
    tresult PLUGIN_API activateBus(MediaType,BusDirection,int32,TBool) override{return kResultOk;}
    tresult PLUGIN_API setActive(TBool) override{return kResultOk;}
    tresult PLUGIN_API setState(IBStream*) override{return kNotImplemented;}
    tresult PLUGIN_API getState(IBStream*) override{return kNotImplemented;}
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement* i,int32 ni,SpeakerArrangement* o,int32 no) override{
        return ni==1&&no==1&&*i==SpeakerArr::kStereo&&*o==SpeakerArr::kStereo?kResultTrue:kResultFalse;
    }
    tresult PLUGIN_API getBusArrangement(BusDirection,int32,SpeakerArrangement& a) override{a=SpeakerArr::kStereo;return kResultOk;}
    tresult PLUGIN_API canProcessSampleSize(int32 s) override{return s==kSample32?kResultTrue:kResultFalse;}
    uint32 PLUGIN_API getLatencySamples() override{return 0;}
    tresult PLUGIN_API setupProcessing(ProcessSetup&) override{return kResultOk;}
    tresult PLUGIN_API setProcessing(TBool) override{return kResultOk;}
    tresult PLUGIN_API process(ProcessData& d) override{
        if(d.inputParameterChanges)for(int32 i=0;i<d.inputParameterChanges->getParameterCount();++i){
            auto* q=d.inputParameterChanges->getParameterData(i);
            if(q&&q->getParameterId()==42&&q->getPointCount()){int32 off;q->getPoint(q->getPointCount()-1,off,gain);}
        }
        for(int ch=0;ch<2;++ch)for(int i=0;i<d.numSamples;++i)d.outputs[0].channelBuffers32[ch][i]=float(gain)*d.inputs[0].channelBuffers32[ch][i];
        return kResultOk;
    }
    uint32 PLUGIN_API getTailSamples() override{return 0;}
    tresult PLUGIN_API setComponentState(IBStream*) override{return kNotImplemented;}
    int32 PLUGIN_API getParameterCount() override{return 1;}
    tresult PLUGIN_API getParameterInfo(int32 i,ParameterInfo& p) override{
        if(i)return kResultFalse;p={};p.id=42;p.defaultNormalizedValue=1;
        p.flags=ParameterInfo::kCanAutomate;std::copy_n(u"Gain",5,p.title);return kResultOk;
    }
    tresult PLUGIN_API getParamStringByValue(ParamID,ParamValue,String128) override{return kNotImplemented;}
    tresult PLUGIN_API getParamValueByString(ParamID,TChar*,ParamValue&) override{return kNotImplemented;}
    ParamValue PLUGIN_API normalizedParamToPlain(ParamID,ParamValue v) override{return v;}
    ParamValue PLUGIN_API plainParamToNormalized(ParamID,ParamValue v) override{return v;}
    ParamValue PLUGIN_API getParamNormalized(ParamID) override{return control;}
    tresult PLUGIN_API setParamNormalized(ParamID id,ParamValue v) override{if(id!=42)return kResultFalse;control=v;return kResultOk;}
    tresult PLUGIN_API setComponentHandler(IComponentHandler*) override{return kResultOk;}
    IPlugView* PLUGIN_API createView(FIDString) override{return nullptr;}
};
class Factory final:public IPluginFactory {
public:
    tresult PLUGIN_API queryInterface(const TUID id,void** out) override{
        if(eq(id,INLINE_UID_OF(IPluginFactory))||eq(id,INLINE_UID_OF(FUnknown))){*out=this;return kResultOk;}*out=nullptr;return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override{return 1;}
    uint32 PLUGIN_API release() override{return 1;}
    tresult PLUGIN_API getFactoryInfo(PFactoryInfo*) override{return kResultOk;}
    int32 PLUGIN_API countClasses() override{return 1;}
    tresult PLUGIN_API getClassInfo(int32 i,PClassInfo* p) override{
        if(i)return kResultFalse;*p=PClassInfo(cid,PClassInfo::kManyInstances,kVstAudioEffectClass,"Synthetic Gain");return kResultOk;
    }
    tresult PLUGIN_API createInstance(FIDString id,FIDString iface,void** out) override{
        if(!eq(id,cid)){*out=nullptr;return kResultFalse;}
        auto* p=new Gain;auto r=p->queryInterface(iface,out);p->release();return r;
    }
};
extern "C" bool ModuleEntry(void*){return true;}
extern "C" bool ModuleExit(){return true;}
extern "C" IPluginFactory* GetPluginFactory(){static Factory f;return &f;}
