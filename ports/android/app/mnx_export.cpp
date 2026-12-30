// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"
#include <algorithm>
#include "importexport/mnx/internal/export/mnxexporter.h"
#include "log.h"

namespace muse::android {
ByteArray ScoreSession::exportMnx(bool beams, bool rests, int indent) const
{
    if (!m_score) return {};
    try {
        mu::iex::mnxio::MnxExporter writer(m_score, beams, rests);
        if (!writer.exportMnx()) return {};
        // Native adapter of NotationMnxWriter: retain upstream no-line-break
        // option and the 0–8 indentation setting; no fake format conversion.
        const auto text = writer.mnxDocument().root()->dump(std::clamp(indent, -1, 8));
        return ByteArray(reinterpret_cast<const uint8_t*>(text.data()), text.size());
    } catch (const std::exception& ex) {
        LOGE() << ex.what();
        return {};
    }
}
}
