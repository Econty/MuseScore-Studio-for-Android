// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <charconv>
#include <unordered_map>

#include "global/serialization/json.h"
#include "score_playback.h"

namespace muse::android {
// Keep desktop plugin state untouched. Older ports only stored gain, mute and solo.
struct ProjectMixer {
    std::unordered_map<uint64_t, MixerTrackSettings> strips;
    std::unordered_map<uint64_t, int> presets;
};

inline ByteArray writeProjectMixer(const ProjectMixer& tracks)
{
    JsonObject root;
    for (const auto& [part, track] : tracks.strips) {
        JsonObject settings;
        settings.set("volume", double(track.volume)).set("mute", track.muted).set("solo", track.solo);
        settings.set("balance", double(track.balance));
        for (size_t i = 0; i < track.sends.size(); ++i) {
            settings.set("send" + std::to_string(i), double(track.sends[i]));
            settings.set("active" + std::to_string(i), track.sendActive[i]);
        }
        for (size_t i = 0; i < track.fx.size(); ++i) {
            settings.set("fx" + std::to_string(i), int(track.fx[i]));
            const auto& vst=track.vst3[i];
            if (isVst3(track.fx[i]) && vst.package) {
                JsonObject v,values;
                v.set("package",double(*vst.package)).set("class",vst3ClassHex(vst.classId));
                for(const auto& [id,value]:vst.values) values.set(std::to_string(id),value);
                settings.set("vst"+std::to_string(i),v.set("parameters",values));
            }
            if(const auto kind=nativeFxKind(track.fx[i])) {
                const auto defaults=nativeFxDefaults(*kind);
                const auto metadata=nativeFxParameters(*kind);
                for(size_t j=0;j<metadata.size();++j) {
                    const auto value=validNativeFxValue(*kind,j,track.nativeFx[i][j]);
                    if(value!=defaults[j])settings.set("nf"+std::to_string(i)+"_"+std::to_string(j),double(value));
                }
            }
            for (size_t j=0;j<track.reverb[i].size();++j) {
                if (track.reverb[i][j]!=reverbDefaults[j])
                    settings.set("rv"+std::to_string(i)+"_"+std::to_string(j),double(track.reverb[i][j]));
            }
        }
        if (const auto it = tracks.presets.find(part); it != tracks.presets.end()) {
            settings.set("preset", it->second);
        }
        root.set(std::to_string(part), settings);
    }
    return JsonDocument(root).toJson(JsonDocument::Format::Compact);
}

inline ProjectMixer readProjectMixer(const ByteArray& data)
{
    ProjectMixer result;
    if (data.empty() || data.size() > 1024 * 1024) {
        return result;
    }
    const auto doc = JsonDocument::fromJson(data);
    if (!doc.isObject()) {
        return result;
    }
    const auto root = doc.rootObject();
    for (const auto& key : root.keys()) {
        uint64_t part = 0;
        const auto end = key.data() + key.size();
        const auto parsed = std::from_chars(key.data(), end, part);
        const auto value = root.value(key);
        if (parsed.ec != std::errc() || parsed.ptr != end || !value.isObject()) {
            continue;
        }
        const auto settings = value.toObject();
        const auto volume = settings.value("volume");
        const auto mute = settings.value("mute");
        const auto solo = settings.value("solo");
        if (volume.isNumber() && volume.toDouble() >= 0 && volume.toDouble() <= 4 && mute.isBool() && solo.isBool()) {
            auto& strip = result.strips[part];
            strip = { float(volume.toDouble()), mute.toBool(), solo.toBool() };
            const auto balance = settings.value("balance");
            if (balance.isNumber() && std::abs(balance.toDouble()) <= 1.) {
                strip.balance = float(balance.toDouble());
            }
            for (size_t i = 0; i < strip.sends.size(); ++i) {
                const auto amount = settings.value("send" + std::to_string(i));
                const auto active = settings.value("active" + std::to_string(i));
                if (amount.isNumber() && amount.toDouble() >= 0. && amount.toDouble() <= 1.) {
                    strip.sends[i] = float(amount.toDouble());
                }
                if (active.isBool()) {
                    strip.sendActive[i] = active.toBool();
                }
            }
            for (size_t i = 0; i < strip.fx.size(); ++i) {
                const auto slot = settings.value("fx" + std::to_string(i));
                if (slot.isNumber() && slot.toDouble()>=0 && slot.toDouble()<=int(MixerFx::DelayBypassed)
                    &&std::floor(slot.toDouble())==slot.toDouble()&&validMixerEffect(slot.toInt())) {
                    selectMixerEffect(strip,i,MixerFx(slot.toInt()));
                }
                if(const auto kind=nativeFxKind(strip.fx[i])) {
                    const auto parameters=nativeFxParameters(*kind);
                    for(size_t j=0;j<parameters.size();++j) {
                        const auto value=settings.value("nf"+std::to_string(i)+"_"+std::to_string(j));
                        if(value.isNumber())strip.nativeFx[i][j]=validNativeFxValue(*kind,j,float(value.toDouble()));
                    }
                }
                if(isVst3(strip.fx[i])) {
                    const auto vst=settings.value("vst"+std::to_string(i));
                    auto& target=strip.vst3[i];
                    if(vst.isObject()) {
                        const auto v=vst.toObject();
                        const auto package=v.value("package"),cid=v.value("class");
                        auto id=cid.isString()?vst3ClassFromHex(cid.toStdString()):std::nullopt;
                        if(id&&package.isNumber()&&package.toDouble()>=0&&package.toDouble()<=2147483647.
                            &&std::floor(package.toDouble())==package.toDouble()) {
                            target.package=uint32_t(package.toDouble());target.classId=*id;
                            const auto params=v.value("parameters");
                            if(params.isObject()) {
                                const auto obj=params.toObject();
                                for(const auto& key:obj.keys()) {
                                    uint32_t pid=0;auto result=std::from_chars(key.data(),key.data()+key.size(),pid);
                                    const auto val=obj.value(key);
                                    if(target.values.size()>=512)break;
                                    if(result.ec==std::errc()&&result.ptr==key.data()+key.size()&&val.isNumber()
                                       &&val.toDouble()>=0.&&val.toDouble()<=1.) target.values[pid]=val.toDouble();
                                }
                            }
                        }
                    }
                    if(!target.package)strip.fx[i]=MixerFx::Empty;
                }
                for (size_t j=0;j<strip.reverb[i].size();++j) {
                    auto v=settings.value("rv"+std::to_string(i)+"_"+std::to_string(j));
                    if (v.isNumber()) strip.reverb[i][j]=validReverbValue(j,float(v.toDouble()));
                }
            }
            const auto preset = settings.value("preset");
            if (preset.isNumber() && preset.toDouble() >= 0 && preset.toDouble() < 16384 * 128) {
                result.presets[part] = preset.toInt();
            }
        }
    }
    return result;
}
}
