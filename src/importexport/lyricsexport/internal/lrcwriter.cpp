/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "lrcwriter.h"

#include "lrcdata.h"

#include "io/file.h"
#include "types/ret.h"

#include "engraving/dom/masterscore.h"

using namespace muse;
using namespace muse::io;
using namespace mu::engraving;
using namespace mu::project;
using namespace mu::iex::lrcexport;

std::vector<INotationWriter::UnitType> LRCWriter::supportedUnitTypes() const
{
    return { UnitType::PER_PART };
}

bool LRCWriter::supportsUnitType(UnitType ut) const { return ut == UnitType::PER_PART; }

muse::Ret LRCWriter::write(notation::INotationPtr notation, muse::io::IODevice& device, const Options&)
{
    Score* score = notation->elements()->msScore();
    bool enhancedLrc = configuration()->lrcUseEnhancedFormat();

    return doWrite(score, &device, enhancedLrc);
}

bool LRCWriter::writeScore(mu::engraving::Score* score, const muse::io::path_t& path, bool enhancedLrc)
{
    File f(path);
    if (!f.open(IODevice::WriteOnly)) {
        return false;
    }

    bool res = doWrite(score, &f, enhancedLrc) && !f.hasError();
    f.close();

    return res;
}

muse::Ret LRCWriter::writeList(const notation::INotationPtrList&, muse::io::IODevice&, const Options&)
{
    return make_ret(Ret::Code::NotSupported);
}

void LRCWriter::writeMetadata(muse::io::IODevice* device, const engraving::Score* score) const
{
    const auto metadata = lrcMetadata(*score);
    if (!metadata.empty()) {
        device->write(metadata.toUtf8());
    }
}

muse::Ret LRCWriter::doWrite(mu::engraving::Score* score, muse::io::IODevice* device, bool enhancedLrc)
{
    writeMetadata(device, score);
    const auto lyrics = lrcLyrics(*score, enhancedLrc);
    if (!lyrics.empty()) {
        device->write(lyrics.toUtf8());
    }
    return make_ok();
}
