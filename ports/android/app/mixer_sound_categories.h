// SPDX-License-Identifier: GPL-3.0-only
// MS Basic category order and bank/program assignments adapted from
// src/playback/qml/MuseScore/Playback/msbasicpresetscategories.h (GPL-3.0).
// The port retains previously selectable expressive variants; upstream 4.7
// currently hides them. Detuned Saw and its expressive variant (20/81,21/81)
// were already in the port's verified soundfont and belong in Synth / Lead.
#pragma once
#include <array>
#include <algorithm>
#include <span>
#include <string_view>
#include <cstddef>
namespace muse::android {
struct MixerPreset {
    int bank, program;
    const char* name;
    constexpr int code() const { return bank * 128 + program; }
};
inline constexpr MixerPreset mixerPresets[] {
#include "mixer_presets.inc"
};
enum class MixerSoundGroup { Root, Pipe, Reed, Brass, Vocal, Piano, Organ, Guitar, Bass, Strings, World, Synth, Lead, Pad, Effects, SoundEffects, Chromatic, Mixed, Drumsets, StandardKits, RoomKits, PowerKits, ElectronicKits, TR808Kits, JazzKits, BrushKits, OrchestraKits, MarchingKits, Count };
struct MixerCategory {
    MixerSoundGroup id, parent;
    const char16_t* name;
    const char16_t* instrumentAlias; // existing translation key; English uses original desktop label
    std::span<const int> programs;
};
inline constexpr int mixerGroupPipe[] { 72, 2248, 73, 2249, 74, 2250, 75, 2251, 76, 2252, 77, 2253, 78, 2254, 79, 2255 };
inline constexpr int mixerGroupReed[] { 64, 2240, 65, 2241, 66, 2242, 67, 2243, 68, 2244, 69, 2245, 70, 2246, 71, 2247 };
inline constexpr int mixerGroupBrass[] { 56, 2232, 57, 2233, 58, 2234, 59, 2235, 60, 2236, 61, 2237, 1085, 2365, 62, 2238, 1086, 2366, 63, 2239, 1087, 2367 };
inline constexpr int mixerGroupVocal[] { 52, 2228, 53, 2229, 54, 2230 };
inline constexpr int mixerGroupPiano[] { 0, 1024, 1, 2, 3, 4, 1028, 5, 1029, 6, 1030, 7 };
inline constexpr int mixerGroupOrgan[] { 16, 2192, 1040, 2320, 17, 2193, 1041, 2321, 18, 2194, 19, 2195, 1043, 2323, 20, 2196, 21, 2197, 1045, 2325, 22, 2198, 23, 2199 };
inline constexpr int mixerGroupGuitar[] { 24, 1048, 25, 1049, 2073, 26, 1050, 27, 28, 1052, 29, 30, 1054, 31, 1055 };
inline constexpr int mixerGroupBass[] { 32, 33, 34, 35, 36, 37, 38, 1062, 39, 1063 };
inline constexpr int mixerGroupStrings[] { 40, 2216, 1064, 2344, 41, 2217, 42, 2218, 43, 2219, 44, 2220, 2604, 2732, 3244, 3372, 3884, 4012, 5164, 5292, 6444, 6572, 45, 2605, 3245, 3885, 5165, 6445, 46, 47, 48, 2224, 1072, 2608, 2736, 3248, 3376, 3888, 4016, 5168, 5296, 6448, 6576, 49, 2225, 2609, 2737, 3249, 3377, 3889, 4017, 5169, 5297, 6449, 6577, 50, 2226, 1074, 2354, 51, 2227 };
inline constexpr int mixerGroupWorld[] { 104, 105, 106, 107, 1131, 108, 109, 110, 2286, 111, 2287 };
inline constexpr int mixerGroupLead[] { 80, 2256, 1104, 2384, 81, 2257, 82, 2258, 83, 2259, 84, 2260, 85, 2261, 86, 2262, 87, 2263, 2641, 2769 };
inline constexpr int mixerGroupPad[] { 88, 89, 2265, 90, 2266, 91, 2267, 92, 2268, 93, 2269, 94, 2270, 95, 2271 };
inline constexpr int mixerGroupEffects[] { 96, 97, 2273, 98, 99, 2275, 100, 101, 2277, 102, 2278, 103, 2279 };
inline constexpr int mixerGroupSoundEffects[] { 120, 121, 122, 123, 124, 125, 126, 127 };
inline constexpr int mixerGroupChromatic[] { 8, 9, 10, 11, 12, 13, 14, 1038, 15 };
inline constexpr int mixerGroupMixed[] { 55, 112, 113, 114, 115, 243, 1139, 116, 1140, 117, 1141, 118, 1142, 119 };
inline constexpr int mixerGroupStandardKits[] { 16384, 16385, 16386, 16387, 16388, 16389, 16390, 16391 };
inline constexpr int mixerGroupRoomKits[] { 16392, 16393, 16394, 16395, 16396, 16397, 16398, 16399 };
inline constexpr int mixerGroupPowerKits[] { 16400, 16401, 16402, 16403 };
inline constexpr int mixerGroupElectronicKits[] { 16408 };
inline constexpr int mixerGroupTR808Kits[] { 16409 };
inline constexpr int mixerGroupJazzKits[] { 16416, 16417, 16418, 16419, 16420 };
inline constexpr int mixerGroupBrushKits[] { 16424, 16425, 16426 };
inline constexpr int mixerGroupOrchestraKits[] { 16432 };
inline constexpr int mixerGroupMarchingKits[] { 16440, 16441, 16442, 16443, 16479, 16480 };
inline constexpr MixerCategory mixerCategories[] {
    { MixerSoundGroup::Pipe, MixerSoundGroup::Root, u"Pipe", u"Pipes", mixerGroupPipe },
    { MixerSoundGroup::Reed, MixerSoundGroup::Root, u"Reed", u"Reeds", mixerGroupReed },
    { MixerSoundGroup::Brass, MixerSoundGroup::Root, u"Brass", u"Brass", mixerGroupBrass },
    { MixerSoundGroup::Vocal, MixerSoundGroup::Root, u"Vocal", u"Vocals", mixerGroupVocal },
    { MixerSoundGroup::Piano, MixerSoundGroup::Root, u"Piano", u"Pianos", mixerGroupPiano },
    { MixerSoundGroup::Organ, MixerSoundGroup::Root, u"Organ", u"Organs", mixerGroupOrgan },
    { MixerSoundGroup::Guitar, MixerSoundGroup::Root, u"Guitar", u"Guitars", mixerGroupGuitar },
    { MixerSoundGroup::Bass, MixerSoundGroup::Root, u"Bass", u"Basses", mixerGroupBass },
    { MixerSoundGroup::Strings, MixerSoundGroup::Root, u"Strings", u"Strings", mixerGroupStrings },
    { MixerSoundGroup::World, MixerSoundGroup::Root, u"World", u"Ethnic instruments", mixerGroupWorld },
    { MixerSoundGroup::Synth, MixerSoundGroup::Root, u"Synth", u"Synths", {} },
    { MixerSoundGroup::Lead, MixerSoundGroup::Synth, u"Lead", u"Synth leads", mixerGroupLead },
    { MixerSoundGroup::Pad, MixerSoundGroup::Synth, u"Pad", u"Synth pads", mixerGroupPad },
    { MixerSoundGroup::Effects, MixerSoundGroup::Synth, u"Effects", u"Synth effects", mixerGroupEffects },
    { MixerSoundGroup::SoundEffects, MixerSoundGroup::Root, u"Sound effects", u"Sound effects", mixerGroupSoundEffects },
    { MixerSoundGroup::Chromatic, MixerSoundGroup::Root, u"Percussion (chromatic)", u"Chromatic percussion", mixerGroupChromatic },
    { MixerSoundGroup::Mixed, MixerSoundGroup::Root, u"Percussion (mixed)", u"Mixed Percussion", mixerGroupMixed },
    { MixerSoundGroup::Drumsets, MixerSoundGroup::Root, u"Drumsets", u"Drum kits", {} },
    { MixerSoundGroup::StandardKits, MixerSoundGroup::Drumsets, u"Standard kits", nullptr, mixerGroupStandardKits },
    { MixerSoundGroup::RoomKits, MixerSoundGroup::Drumsets, u"Room kits", nullptr, mixerGroupRoomKits },
    { MixerSoundGroup::PowerKits, MixerSoundGroup::Drumsets, u"Power kits", nullptr, mixerGroupPowerKits },
    { MixerSoundGroup::ElectronicKits, MixerSoundGroup::Drumsets, u"Electronic kits", nullptr, mixerGroupElectronicKits },
    { MixerSoundGroup::TR808Kits, MixerSoundGroup::Drumsets, u"TR-808 kits", nullptr, mixerGroupTR808Kits },
    { MixerSoundGroup::JazzKits, MixerSoundGroup::Drumsets, u"Jazz kits", nullptr, mixerGroupJazzKits },
    { MixerSoundGroup::BrushKits, MixerSoundGroup::Drumsets, u"Brush kits", nullptr, mixerGroupBrushKits },
    { MixerSoundGroup::OrchestraKits, MixerSoundGroup::Drumsets, u"Orchestra kits", nullptr, mixerGroupOrchestraKits },
    { MixerSoundGroup::MarchingKits, MixerSoundGroup::Drumsets, u"Marching kits", nullptr, mixerGroupMarchingKits },
};
constexpr const MixerCategory* mixerCategory(MixerSoundGroup id)
{
    for (const auto& group : mixerCategories) if (group.id == id) return &group;
    return nullptr;
}
constexpr const MixerPreset* mixerPreset(int code)
{
    for (const auto& preset : mixerPresets) if (preset.code() == code) return &preset;
    return nullptr;
}
constexpr bool mixerGroupContains(MixerSoundGroup id, int code)
{
    const auto* group = mixerCategory(id);
    if (!group) return false;
    for (int p : group->programs) if (p == code) return true;
    for (const auto& child : mixerCategories)
        if (child.parent == id && mixerGroupContains(child.id, code)) return true;
    return false;
}
constexpr bool validMixerCategories()
{
    // Compare sorted code sets in O(n log n), avoiding the Android NDK
    // Clang's default constexpr evaluation limit on the full preset catalog.
    std::array<int, std::size(mixerPresets)> expected{}, actual{};
    for(size_t i=0;i<expected.size();++i)expected[i]=mixerPresets[i].code();
    size_t i=0;
    for(const auto& group:mixerCategories)for(int code:group.programs) {
        if(i>=actual.size())return false;
        actual[i++]=code;
    }
    if(i!=actual.size())return false;
    std::sort(expected.begin(),expected.end());
    std::sort(actual.begin(),actual.end());
    return expected==actual&&std::adjacent_find(expected.begin(),expected.end())==expected.end();
}
static_assert(validMixerCategories());
}
