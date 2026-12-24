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
                if (slot.isNumber() && slot.toDouble() >= 0 && slot.toDouble() <= int(MixerFx::Bypassed)) {
                    strip.fx[i] = MixerFx(slot.toInt());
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
