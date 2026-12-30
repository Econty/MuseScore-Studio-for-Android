// SPDX-License-Identifier: GPL-3.0-only
#include "vst3_host.h"
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/ivsthostapplication.h>
#include <pluginterfaces/vst/ivstparameterchanges.h>
#include <pluginterfaces/vst/vstspeaker.h>
#ifdef __ANDROID__
#include <android/dlext.h>
#include <android/log.h>
#include <tuple>
#else
#include <openssl/evp.h>
#endif
#include "vst3_elf.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <elf.h>

namespace muse::android {
using namespace Steinberg;
using namespace Steinberg::Vst;
namespace {
template<class T> void release(T*& obj) { if(obj) { obj->release(); obj=nullptr; } }
bool eq(const TUID a,const TUID b) { return !std::memcmp(a,b,16); }
template<class T> T* query(FUnknown* obj,const TUID id) {
    T* p=nullptr;
    return obj&&obj->queryInterface(id,reinterpret_cast<void**>(&p))==kResultOk ? p : nullptr;
}
inline std::u16string text(const TChar* p,size_t limit=128) {
    std::u16string s;
    for(size_t i=0;i<limit&&p[i];++i)s+=char16_t(p[i]);
    return s;
}
inline std::string ascii(const char* p,size_t n) { return std::string(p,strnlen(p,n)); }
#ifdef __ANDROID__
// java.security.MessageDigest is a supported Android platform API; Android's
// private libcrypto is intentionally not linked. The same file descriptor is
// used for hashing and dynamic linking.
bool androidHashMatches(JNIEnv* env,int fd,uint64_t size,const std::string& expected) {
    if(!env||expected.size()!=64||env->PushLocalFrame(12)<0) {
        if(env&&env->ExceptionCheck())env->ExceptionClear();
        return false;
    }
    const auto finish=[&](bool ok){if(env->ExceptionCheck()){env->ExceptionClear();ok=false;}env->PopLocalFrame(nullptr);return ok;};
    const auto cls=env->FindClass("java/security/MessageDigest");
    if(!cls||env->ExceptionCheck())return finish(false);
    const auto create=env->GetStaticMethodID(cls,"getInstance","(Ljava/lang/String;)Ljava/security/MessageDigest;");
    const auto update=env->GetMethodID(cls,"update","([BII)V");
    const auto digest=env->GetMethodID(cls,"digest","()[B");
    if(!create||!update||!digest||env->ExceptionCheck())return finish(false);
    const auto algorithm=env->NewStringUTF("SHA-256");
    const auto hash=algorithm?env->CallStaticObjectMethod(cls,create,algorithm):nullptr;
    const auto block=env->NewByteArray(32768);
    if(!hash||!block||env->ExceptionCheck())return finish(false);
    std::array<jbyte,32768> buf{};uint64_t offset=0;
    while(offset<size) {
        const auto n=pread(fd,buf.data(),std::min<uint64_t>(buf.size(),size-offset),off_t(offset));
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return finish(false);
        env->SetByteArrayRegion(block,0,jsize(n),buf.data());
        if(env->ExceptionCheck())return finish(false);
        env->CallVoidMethod(hash,update,block,0,jint(n));
        if(env->ExceptionCheck())return finish(false);
        offset+=uint64_t(n);
    }
    const auto output=static_cast<jbyteArray>(env->CallObjectMethod(hash,digest));
    if(!output||env->ExceptionCheck()||env->GetArrayLength(output)!=32)return finish(false);
    std::array<jbyte,32> bytes{};
    env->GetByteArrayRegion(output,0,32,bytes.data());
    if(env->ExceptionCheck())return finish(false);
    constexpr char digits[]="0123456789abcdef";
    for(size_t i=0;i<bytes.size();++i) {
        const auto c=uint8_t(bytes[i]);
        if(expected[i*2]!=digits[c>>4]||expected[i*2+1]!=digits[c&15])return finish(false);
    }
    return finish(true);
}
#endif
bool verify(int fd,const Vst3ManifestModule& spec) {
    struct stat st{};
    if(fd<0||fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||uint64_t(st.st_size)!=spec.bytes
      ||spec.bytes>128ULL*1024*1024||spec.sha256.size()!=64)return false;
#ifdef __ANDROID__
    if ((st.st_mode&0222)!=0 || !vst3ElfCompatible(fd,true,spec.bytes)) return false;
    return androidHashMatches(spec.digestEnv,fd,spec.bytes,spec.sha256);
#else
    if (!vst3ElfCompatible(fd,false,spec.bytes)) return false;
    auto ctx=std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)>(EVP_MD_CTX_new(),EVP_MD_CTX_free);
    if(!ctx||EVP_DigestInit_ex(ctx.get(),EVP_sha256(),nullptr)!=1)return false;
    std::array<unsigned char,32768> buf{}; uint64_t offset=0;
    while(offset<spec.bytes) {
        const auto n=pread(fd,buf.data(),std::min<uint64_t>(buf.size(),spec.bytes-offset),offset);
        if(n<=0||EVP_DigestUpdate(ctx.get(),buf.data(),size_t(n))!=1)return false;
        offset+=uint64_t(n);
    }
    unsigned char result[EVP_MAX_MD_SIZE]; unsigned length=0;
    if(EVP_DigestFinal_ex(ctx.get(),result,&length)!=1||length!=32)return false;
    std::string hex; constexpr char digits[]="0123456789abcdef";
    for(unsigned i=0;i<length;++i) {hex+=digits[result[i]>>4];hex+=digits[result[i]&15];}
    return hex==spec.sha256;
#endif
}
class Host final : public IHostApplication {
public:
    tresult PLUGIN_API queryInterface(const TUID iid,void** out) override {
        if(eq(iid,INLINE_UID_OF(IHostApplication))||eq(iid,INLINE_UID_OF(FUnknown))) {*out=this;addRef();return kResultOk;}
        *out=nullptr;return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override {return 1;}
    uint32 PLUGIN_API release() override {return 1;}
    tresult PLUGIN_API getName(String128 name) override {
        constexpr char16_t n[]=u"MuseScore Studio native port";
        std::fill_n(name,128,TChar(0));std::copy_n(n,std::size(n),name);return kResultOk;
    }
    tresult PLUGIN_API createInstance(TUID,TUID,void** obj) override {*obj=nullptr;return kNoInterface;}
};
struct Queue final : IParamValueQueue {
    ParamID id=0; ParamValue value=0; int32 offset=0; bool filled=false;
    tresult PLUGIN_API queryInterface(const TUID iid,void** out) override {
        if(eq(iid,INLINE_UID_OF(IParamValueQueue))||eq(iid,INLINE_UID_OF(FUnknown))) {*out=this;return kResultOk;}
        *out=nullptr;return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override {return 1;}
    uint32 PLUGIN_API release() override {return 1;}
    ParamID PLUGIN_API getParameterId() override {return id;}
    int32 PLUGIN_API getPointCount() override {return filled?1:0;}
    tresult PLUGIN_API getPoint(int32 i,int32& position,ParamValue& v) override {
        if(i||!filled)return kInvalidArgument;position=offset;v=value;return kResultOk;
    }
    tresult PLUGIN_API addPoint(int32 position,ParamValue v,int32& i) override {offset=position;value=v;filled=true;i=0;return kResultOk;}
};
struct Changes final : IParameterChanges {
    std::array<Queue,512> queues{}; int32 count=0;
    tresult PLUGIN_API queryInterface(const TUID iid,void** out) override {
        if(eq(iid,INLINE_UID_OF(IParameterChanges))||eq(iid,INLINE_UID_OF(FUnknown))) {*out=this;return kResultOk;}
        *out=nullptr;return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override {return 1;}
    uint32 PLUGIN_API release() override {return 1;}
    int32 PLUGIN_API getParameterCount() override {return count;}
    IParamValueQueue* PLUGIN_API getParameterData(int32 i) override {return i>=0&&i<count?&queues[i]:nullptr;}
    IParamValueQueue* PLUGIN_API addParameterData(const ParamID& id,int32& i) override {
        for(i=0;i<count;++i)if(queues[i].id==id)return &queues[i];
        if(count>=int32(queues.size()))return nullptr;
        auto& q=queues[count++];q.id=id;q.filled=false;return &q;
    }
};
struct Handler final : IComponentHandler {
    Changes& changes;
    explicit Handler(Changes& data):changes(data){}
    tresult PLUGIN_API queryInterface(const TUID iid,void** out) override {
        if(eq(iid,INLINE_UID_OF(IComponentHandler))||eq(iid,INLINE_UID_OF(FUnknown))) {*out=this;return kResultOk;}
        *out=nullptr;return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override {return 1;}
    uint32 PLUGIN_API release() override {return 1;}
    tresult PLUGIN_API beginEdit(ParamID) override {return kResultOk;}
    tresult PLUGIN_API endEdit(ParamID) override {return kResultOk;}
    tresult PLUGIN_API performEdit(ParamID id,ParamValue v) override {
        if(!std::isfinite(v)||v<0||v>1)return kInvalidArgument;
        int32 i=0;
        if(auto* q=changes.addParameterData(id,i))return q->addPoint(0,v,i);
        return kResultFalse;
    }
    tresult PLUGIN_API restartComponent(int32) override {return kNotImplemented;}
};

}
struct Vst3Module::State {
    void* so=nullptr; int fd=-1;
    bool initialized=false; bool (*exit)()=nullptr; IPluginFactory* factory=nullptr; Host host;
    ~State() {release(factory); if(initialized&&exit)exit(); if(so)dlclose(so);if(fd>=0)close(fd);}
};
Vst3Module::Vst3Module():m(std::make_unique<State>()){}
Vst3Module::~Vst3Module()=default;
std::shared_ptr<Vst3Module> Vst3Module::open(const Vst3ManifestModule& spec) {
    if(spec.path.extension()!=".vst3")return {};
    auto module=std::shared_ptr<Vst3Module>(new Vst3Module);
    auto& s=*module->m;
    s.fd=::open(spec.path.c_str(),O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if(!verify(s.fd,spec))return {};
    // Same inode verified and loaded. The approved store contains only standalone ELF modules.
#ifdef __ANDROID__
    android_dlextinfo info{};
    info.flags=ANDROID_DLEXT_USE_LIBRARY_FD;
    info.library_fd=s.fd;
    s.so=android_dlopen_ext(spec.path.c_str(),RTLD_LOCAL|RTLD_NOW,&info);
    if(!s.so) {
        const auto* detail=dlerror();
        __android_log_print(ANDROID_LOG_ERROR,"MuseScoreVst3","Unable to load approved Android module: %s",detail?detail:"unknown");
        return {};
    }
#else
    const std::string fdPath="/proc/self/fd/"+std::to_string(s.fd);
    s.so=dlopen(fdPath.c_str(),RTLD_LOCAL|RTLD_NOW);
    if(!s.so)return {};
#endif
    auto init=reinterpret_cast<bool(*)(void*)>(dlsym(s.so,"ModuleEntry"));
    s.exit=reinterpret_cast<bool(*)()>(dlsym(s.so,"ModuleExit"));
    auto get=reinterpret_cast<IPluginFactory*(*)()>(dlsym(s.so,"GetPluginFactory"));
    if(!init||!s.exit||!get||!init(s.so))return {};
    s.initialized=true;s.factory=get();
    return s.factory?module:nullptr;
}
std::vector<Vst3Class> Vst3Module::classes() const {
    std::vector<Vst3Class> out;
    auto* f=m->factory;
    for(int32 i=0;i<std::clamp(f->countClasses(),0,1024);++i) {
        PClassInfo c{};
        if(f->getClassInfo(i,&c)!=kResultOk||ascii(c.category,sizeof(c.category))!=kVstAudioEffectClass
            || c.cardinality!=PClassInfo::kManyInstances)continue;
        Vst3Class item;std::memcpy(item.id.data(),c.cid,16);item.name=ascii(c.name,sizeof(c.name));out.push_back(std::move(item));
    }
    return out;
}
struct Vst3Module::Effect::State {
    std::shared_ptr<Vst3Module> module;
    IComponent* component=nullptr; IAudioProcessor* processor=nullptr; IEditController* controller=nullptr;
    bool initialized=false, controllerInitialized=false, active=false, processing=false;
    size_t block=0;
    Changes changes;
    Handler handler{changes};
    std::array<std::vector<float>,2> in,out;
    ~State() {
        if(processing)processor->setProcessing(false);
        if(active)component->setActive(false);
        if(controller)controller->setComponentHandler(nullptr);
        if(controllerInitialized)controller->terminate();
        release(controller);release(processor);
        if(initialized)component->terminate();release(component);
    }
};
Vst3Module::Effect::Effect():m(std::make_unique<State>()){}
Vst3Module::Effect::~Effect()=default;
std::unique_ptr<Vst3Module::Effect> Vst3Module::effect(const Vst3Class& clazz,double rate,size_t block) {
    if(rate<8000||rate>192000||!block||block>8192)return {};
    auto e=std::unique_ptr<Effect>(new Effect);
    auto& s=*e->m;
    // Own the module across DSP life. Created only via shared_ptr open().
    s.module=shared_from_this();
    auto* f=m->factory;
    if(f->createInstance(clazz.id.data(),INLINE_UID_OF(IComponent),reinterpret_cast<void**>(&s.component))!=kResultOk||!s.component)return {};
    if(s.component->initialize(&m->host)!=kResultOk)return {};
    s.initialized=true;
    s.processor=query<IAudioProcessor>(s.component,INLINE_UID_OF(IAudioProcessor));
    if(!s.processor||s.processor->canProcessSampleSize(kSample32)!=kResultTrue)return {};
    if(s.component->getBusCount(kAudio,kInput)!=1||s.component->getBusCount(kAudio,kOutput)!=1)return {};
    SpeakerArrangement stereo=SpeakerArr::kStereo;
    if(s.processor->setBusArrangements(&stereo,1,&stereo,1)!=kResultTrue)return {};
    s.controller=query<IEditController>(s.component,INLINE_UID_OF(IEditController));
    if(!s.controller) {
        TUID cid{};
        if(s.component->getControllerClassId(cid)==kResultOk
            &&f->createInstance(cid,INLINE_UID_OF(IEditController),reinterpret_cast<void**>(&s.controller))==kResultOk&&s.controller) {
            if(s.controller->initialize(&m->host)!=kResultOk)release(s.controller);
            else s.controllerInitialized=true;
        }
    }
    if(s.controller&&s.controller->setComponentHandler(&s.handler)!=kResultOk)return {};
    ProcessSetup setup{kRealtime,kSample32,int32(block),rate};
    if(s.processor->setupProcessing(setup)!=kResultOk)return {};
    if(s.component->activateBus(kAudio,kInput,0,true)!=kResultOk||s.component->activateBus(kAudio,kOutput,0,true)!=kResultOk)return {};
    if(s.component->setActive(true)!=kResultOk)return {};
    s.active=true;
    if(s.processor->setProcessing(true)!=kResultOk)return {};
    s.processing=true;s.block=block;
    if(s.processor->getLatencySamples()!=0)return {};
    for(auto& channel:s.in)channel.resize(block);
    for(auto& channel:s.out)channel.resize(block);
    return e;
}
std::vector<Vst3Parameter> Vst3Module::Effect::parameters() const {
    std::vector<Vst3Parameter> out;
    if(auto* c=m->controller)for(int32 i=0;i<std::clamp(c->getParameterCount(),0,512);++i) {
        ParameterInfo p{};
        if(c->getParameterInfo(i,p)!=kResultOk)continue;
        out.push_back({p.id,text(p.title),text(p.units),p.defaultNormalizedValue,c->getParamNormalized(p.id),p.stepCount,
                      !(p.flags&ParameterInfo::kIsReadOnly)});
    }
    return out;
}
std::u16string Vst3Module::Effect::display(uint32_t id,double value) const {
    String128 buffer{};
    if(m->controller&&m->controller->getParamStringByValue(id,value,buffer)==kResultOk)return text(buffer);
    return {};
}
bool Vst3Module::Effect::set(uint32_t id,double value) {
    if(!m->controller||!std::isfinite(value)||value<0||value>1)return false;
    // Deliver both controller update and processor queue.
    const auto params=parameters();
    if (std::none_of(params.begin(),params.end(),[&](const auto& p){return p.id==id&&p.writable;})) return false;
    int32 index=0;
    if(auto* queue=m->changes.addParameterData(id,index)) {
        if(m->controller->setParamNormalized(id,value)!=kResultOk)return false;
        return queue->addPoint(0,value,index)==kResultOk;
    }
    return false;
}
bool Vst3Module::Effect::process(std::span<float> samples) {
    auto& s=*m;const size_t frames=samples.size()/2;
    if(samples.size()%2||!frames||frames>s.block)return false;
    float* src[]={s.in[0].data(),s.in[1].data()};float* dst[]={s.out[0].data(),s.out[1].data()};
    for(size_t i=0;i<frames;++i)for(size_t ch=0;ch<2;++ch)src[ch][i]=samples[i*2+ch];
    AudioBusBuffers input,output;input.numChannels=output.numChannels=2;input.channelBuffers32=src;output.channelBuffers32=dst;
    ProcessData data;data.processMode=kRealtime;data.symbolicSampleSize=kSample32;data.numSamples=int32(frames);
    data.numInputs=data.numOutputs=1;data.inputs=&input;data.outputs=&output;data.inputParameterChanges=&s.changes;
    const auto result=s.processor->process(data);s.changes.count=0;
    if(result!=kResultOk)return false;
    for(size_t i=0;i<frames;++i)for(size_t ch=0;ch<2;++ch)samples[i*2+ch]=std::isfinite(dst[ch][i])?dst[ch][i]:0.f;
    return true;
}
}

#ifdef __ANDROID__
// Keep the verified native implementation in sideload packages even if the
// reviewed download catalog is currently empty. The anchor is hidden and is
// retained only by the linker, never invoked from Java or application UI.
extern "C" __attribute__((used, visibility("hidden"))) const void* muse_android_vst3_host_anchor()
{
    using M = muse::android::Vst3Module;
    static constexpr auto api = std::tuple { &M::open, &M::classes, &M::effect,
        &M::Effect::parameters, &M::Effect::set, &M::Effect::display, &M::Effect::process };
    return &api;
}
#endif
