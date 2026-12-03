// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <optional>
#include <span>

#include "engraving/dom/drumset.h"
#include "global/types/bytearray.h"

namespace muse::android {
inline constexpr size_t maxDrumsetFileSize = 1024 * 1024;

std::optional<mu::engraving::Drumset> readDrumset(const ByteArray& data);
ByteArray writeDrumset(const mu::engraving::Drumset& drumset);
std::span<const mu::engraving::NoteHeadGroup> drumHeadGroups();
const std::vector<mu::engraving::SymId>& drumHeadSymbols();
mu::engraving::SymId drumHeadSymbol(const mu::engraving::DrumInstrument& drum, mu::engraving::NoteHeadType duration);
void setDrumHeadGroup(mu::engraving::DrumInstrument& drum, mu::engraving::NoteHeadGroup group);
bool setDrumVariant(mu::engraving::DrumInstrument& drum, std::optional<size_t> index,
                    const mu::engraving::DrumInstrumentVariant& rule);
}
