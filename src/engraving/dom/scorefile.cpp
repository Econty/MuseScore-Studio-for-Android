/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <cmath>

#include "io/file.h"
#include "io/fileinfo.h"
#include "global/defer.h"

#include "draw/painter.h"

#include "../editing/editstyle.h"
#include "rendering/paintoptions.h"
#include "style/style.h"

#include "engravingitem.h"
#include "mscore.h"
#include "page.h"
#include "score.h"

#include "log.h"

using namespace mu;
using namespace muse::io;
using namespace muse::draw;
using namespace mu::engraving;

namespace mu::engraving {
//---------------------------------------------------------
// linkMeasures
//---------------------------------------------------------

void Score::linkMeasures(Score* score)
{
    MeasureBase* mbMaster = score->first();
    for (MeasureBase* mb = first(); mb; mb = mb->next()) {
        if (!mb->isMeasure()) {
            continue;
        }
        while (mbMaster && !mbMaster->isMeasure()) {
            mbMaster = mbMaster->next();
        }
        if (!mbMaster) {
            LOGD("Measures in MasterScore and Score are not in sync.");
            break;
        }
        mb->linkTo(mbMaster);
        mbMaster = mbMaster->next();
    }
}

//---------------------------------------------------------
//   createThumbnail
//---------------------------------------------------------

std::shared_ptr<Pixmap> Score::createThumbnail()
{
    TRACEFUNC;

    const LayoutMode mode = layoutMode();
    DEFER {
        if (layoutMode() != mode) {
            setLayoutMode(mode);
            doLayout();
        }
    };
    switchToPageMode();

    if (pages().empty()) {
        return {};
    }
    const RectF fr = pages().front()->pageBoundingRect();
    const double longestEdge = std::max(fr.width(), fr.height());
    if (!fr.isValid() || !std::isfinite(longestEdge)) {
        return {};
    }
    const double mag = 512.0 / longestEdge;
    const int w = std::max(1, int(std::lround(fr.width() * mag)));
    const int h = std::max(1, int(std::lround(fr.height() * mag)));

    int dpm = lrint(DPMM * 1000.0);

    auto pixmap = imageProvider()->createPixmap(w, h, dpm, configuration()->thumbnailBackgroundColor());
    if (!pixmap || pixmap->isNull()) {
        return {};
    }
    auto painterProvider = imageProvider()->painterForImage(pixmap);
    if (!painterProvider) {
        return {};
    }
    Painter p(painterProvider, "thumbnail");

    p.setAntialiasing(true);
    p.scale(mag, mag);
    print(&p, 0);
    return p.endDraw() ? pixmap : nullptr;
}

//---------------------------------------------------------
//   loadStyle
//---------------------------------------------------------

bool Score::loadStyle(muse::io::IODevice& dev, bool ign, bool overlap)
{
    TRACEFUNC;

    bool success = false;
    if (!dev.open(IODevice::ReadOnly)) {
        LOGE() << "The style data is not available.";
        return false;
    }

    MStyle st = style();
    if (st.read(&dev, ign)) {
        undo(new ChangeStyle(this, st, overlap));
        success = true;
    } else {
        LOGE() << "The style data is not compatible with this version of MuseScore Studio.";
    }

    dev.close();
    return success;
}

//---------------------------------------------------------
//   saveStyle
//---------------------------------------------------------

bool Score::saveStyle(const String& name)
{
    String ext(u".mss");
    FileInfo info(name);

    if (info.suffix().isEmpty()) {
        info = FileInfo(info.filePath() + ext);
    }
    File f(info.filePath());
    if (!f.open(IODevice::WriteOnly)) {
        LOGE() << "Failed open style file: " << info.filePath();
        return false;
    }

    bool ok = style().write(&f);
    if (!ok) {
        LOGE() << "Failed write style file: " << info.filePath();
        return false;
    }

    return true;
}

//---------------------------------------------------------
//   print
//---------------------------------------------------------

void Score::print(Painter* painter, int pageNo)
{
    m_printing  = true;
    MScore::pdfPrinting = true;

    rendering::PaintOptions opt;
    opt.isPrinting = true;

    Page* page = pages().at(pageNo);
    RectF fr  = page->pageBoundingRect();

    std::vector<EngravingItem*> ell = page->items(fr);
    std::sort(ell.begin(), ell.end(), elementLessThan);
    for (const EngravingItem* e : ell) {
        if (!e->visible()) {
            continue;
        }
        painter->save();
        painter->translate(e->pagePos());
        renderer()->drawItem(e, painter, opt);
        painter->restore();
    }
    MScore::pdfPrinting = false;
    m_printing = false;
}
}
