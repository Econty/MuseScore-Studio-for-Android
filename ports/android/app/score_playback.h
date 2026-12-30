// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "reverb_parameters.h"
#include "native_fx.h"

#include <array>
#include <memory>
#include <map>
#include <optional>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace muse::android {
struct NoteEvent {
    double seconds;
    size_t channel;
    int pitch;
    int velocity;
};

struct PlaybackEvent {
    enum class Type { Note, Control, Program, PitchBend };

    double seconds;
    size_t channel;
    Type type;
    int dataA;
    int dataB = 0;
    float tuningCents = 0.f;
};

struct PlaybackChannel {
    int bank = 0;
    int program = 0;
    int volume = 100;
    int pan = 64;
    int reverb = 0;
    int chorus = 0;
    size_t track = 0;
};

struct PlaybackBeat {
    double seconds;
    double length;
    int index;
    int beatsPerMeasure;
};

struct ScorePlayback {
    std::vector<PlaybackBeat> beats;
    std::vector<std::string> trackNames;
    std::vector<PlaybackChannel> channels;
    std::vector<PlaybackEvent> events;
    std::vector<uint64_t> trackIds;
    double durationSeconds = 0.;
};

struct PlaybackLoop {
    double startSeconds;
    double endSeconds;

    bool isValid() const { return startSeconds >= 0. && std::isfinite(endSeconds) && endSeconds - startSeconds >= .05; }
};

// Mixer strips follow the part tracks. Keep reserved channels out of the score's part map.
enum class MixerBus : size_t { Metronome, Reverb, Aux, Master, Count };
inline constexpr size_t mixerBusCount = size_t(MixerBus::Count);
inline constexpr size_t mixerSlots = 4;
inline constexpr uint64_t mixerBusId(size_t bus) { return UINT64_MAX - bus; }

// Keep legacy numbers 0..4 stable in project files. Each native effect has
// an adjacent bypass value; bypass never changes its type or parameters.
enum class MixerFx : uint8_t {
    Empty=0,Reverb=1,Bypassed=2,Vst3=3,Vst3Bypassed=4,
    Equalizer=5,EqualizerBypassed=6,Compressor=7,CompressorBypassed=8,
    Limiter=9,LimiterBypassed=10,Chorus=11,ChorusBypassed=12,Delay=13,DelayBypassed=14
};
inline bool isVst3(MixerFx fx) { return fx==MixerFx::Vst3||fx==MixerFx::Vst3Bypassed; }
inline std::optional<NativeFxKind> nativeFxKind(MixerFx fx)
{
    switch(fx){
    case MixerFx::Equalizer:case MixerFx::EqualizerBypassed:return NativeFxKind::Equalizer;
    case MixerFx::Compressor:case MixerFx::CompressorBypassed:return NativeFxKind::Compressor;
    case MixerFx::Limiter:case MixerFx::LimiterBypassed:return NativeFxKind::Limiter;
    case MixerFx::Chorus:case MixerFx::ChorusBypassed:return NativeFxKind::Chorus;
    case MixerFx::Delay:case MixerFx::DelayBypassed:return NativeFxKind::Delay;
    default:return {};
    }
}
inline bool isNativeFx(MixerFx fx) {return nativeFxKind(fx).has_value();}
inline constexpr std::array nativeMixerEffects {MixerFx::Equalizer,MixerFx::Compressor,MixerFx::Limiter,MixerFx::Chorus,MixerFx::Delay};
inline const char16_t* nativeMixerEffectName(MixerFx fx)
{
    const auto kind=nativeFxKind(fx);
    if(!kind)return u"No effect";
    switch(*kind) {
    case NativeFxKind::Equalizer:return u"Equalizer";
    case NativeFxKind::Compressor:return u"Compressor";
    case NativeFxKind::Limiter:return u"Limiter";
    case NativeFxKind::Chorus:return u"Chorus";
    case NativeFxKind::Delay:return u"Delay";
    }
    return u"No effect";
}
inline bool validMixerEffect(int fx) {return fx>=int(MixerFx::Empty)&&fx<=int(MixerFx::DelayBypassed);}
inline bool activeEffect(MixerFx fx) {
    return fx==MixerFx::Reverb||fx==MixerFx::Vst3
           || (isNativeFx(fx)&&int(fx)%2==1);
}
inline MixerFx toggleEffect(MixerFx fx) {
    switch(fx){case MixerFx::Reverb:return MixerFx::Bypassed;case MixerFx::Bypassed:return MixerFx::Reverb;
    case MixerFx::Vst3:return MixerFx::Vst3Bypassed;case MixerFx::Vst3Bypassed:return MixerFx::Vst3;
    default:return isNativeFx(fx)?MixerFx(int(fx)+(activeEffect(fx)?1:-1)):fx;}
}
class Vst3Module;
using Vst3ClassId = std::array<char,16>;
struct MixerVst3Settings {
    std::optional<uint32_t> package;
    Vst3ClassId classId {};
    std::map<uint32_t,double> values;
    // Resolved in the native UI from an approved SHA-256 manifest, never via
    // a path from the score file. Portable project storage excludes this.
    std::shared_ptr<Vst3Module> resolved;
    std::string name;
    bool operator==(const MixerVst3Settings&) const = default;
};
inline std::string vst3ClassHex(const Vst3ClassId& id) {
    constexpr char digits[]="0123456789abcdef"; std::string result;
    for(unsigned char c:id){result+=digits[c>>4];result+=digits[c&15];} return result;
}
inline std::optional<Vst3ClassId> vst3ClassFromHex(std::string_view hex) {
    if(hex.size()!=32)return {};
    auto digit=[](char c){ return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1; };
    Vst3ClassId id{};
    for(size_t i=0;i<id.size();++i){int a=digit(hex[i*2]),b=digit(hex[i*2+1]);if(a<0||b<0)return {};id[i]=char(a*16+b);}
    return id;
}
struct MixerTrackSettings {
    float volume = 1.f;
    bool muted = false;
    bool solo = false;
    float balance = 0.f;
    std::array<float, 2> sends { .3f, 0.f };
    std::array<bool, 2> sendActive { true, false };
    std::array<MixerFx, mixerSlots> fx {};
    std::array<ReverbValues, mixerSlots> reverb { reverbDefaults, reverbDefaults, reverbDefaults, reverbDefaults };
    std::array<MixerVst3Settings,mixerSlots> vst3;
    std::array<NativeFxValues,mixerSlots> nativeFx {};
    bool operator==(const MixerTrackSettings&) const = default;
};

// A type change initializes metadata defaults; toggling bypass or reselecting
// the same native type preserves the user's values. Other effects are untouched.
inline bool selectMixerEffect(MixerTrackSettings& track,size_t slot,MixerFx effect)
{
    if(slot>=mixerSlots||!validMixerEffect(int(effect)))return false;
    const auto old=nativeFxKind(track.fx[slot]);
    const auto next=nativeFxKind(effect);
    if(next!=old)track.nativeFx[slot]=next?nativeFxDefaults(*next):NativeFxValues{};
    track.fx[slot]=effect;
    if(!isVst3(effect))track.vst3[slot]={};
    return true;
}

inline MixerTrackSettings mixerBusDefaults(size_t bus)
{
    MixerTrackSettings result;
    result.sendActive = {};
    if (bus == size_t(MixerBus::Reverb)) {
        result.fx[0] = MixerFx::Reverb;
    }
    return result;
}
}
