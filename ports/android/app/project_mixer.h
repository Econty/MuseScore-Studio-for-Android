// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <charconv>
#include <unordered_map>

#include "global/serialization/json.h"
#include "score_playback.h"

namespace muse::android {
// The native mixer has one gain per part. Keep desktop instrument/effect chains intact.
using ProjectMixer = std::unordered_map<uint64_t, MixerTrackSettings>;

inline ByteArray writeProjectMixer(const ProjectMixer& tracks)
{
    JsonObject root;
    for (const auto& [part, track] : tracks) {
        JsonObject settings;
        settings.set("volume", double(track.volume)).set("mute", track.muted).set("solo", track.solo);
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
        if (volume.isNumber() && volume.toDouble() >= 0 && volume.toDouble() <= 1 && mute.isBool() && solo.isBool()) {
            result[part] = { float(volume.toDouble()), mute.toBool(), solo.toBool() };
        }
    }
    return result;
}
}
