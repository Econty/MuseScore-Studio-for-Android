// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "score_palettes.h"
#include "score_session.h"

namespace muse::android {
// Isolated, undoable scratch document. Never issue a preview command against
// the user's ScoreSession; never push a temporary command onto its undo stack.
class PaletteDragPreview
{
public:
    const ScoreSession* score() const { return m_applied ? m_preview.get() : nullptr; }
    const std::optional<MeasureLocation>& placement() const { return m_placement; }
    void reset()
    {
        m_preview.reset();
        m_element = nullptr;
        m_target.reset();
        m_placement.reset();
        m_applied = m_attempted = false;
    }
    void clearTarget()
    {
        if (m_applied && m_preview) m_preview->undoRedo(true);
        m_applied = false;
        m_target.reset();
        m_placement.reset();
    }

    bool update(const ScoreSession& source, const ScorePalettes::CellPtr& cell,
                size_t page, const PointF& point, double radius)
    {
        if (!cell || !cell->element || !source.canChangeLayout()) { reset(); return false; }
        if (cell.get() != m_element || source.paintRevision() != m_revision) {
            reset();
            m_element = cell.get();
            m_revision = source.paintRevision();
        }
        const auto target = source.itemBoundsAt(page, point, radius);
        if (!target) { clearTarget(); return false; }
        if (m_target && m_page == page && *m_target == *target) return m_applied;
        clearTarget();
        m_page = page;
        m_target = target;
        if (!m_attempted) {
            m_attempted = true;
            auto scratch = std::make_unique<ScoreSession>();
            const auto bytes = source.saveScore(false);
            if (!bytes.empty() && scratch->openScore("Palette drag preview.mscz", bytes)
                && scratch->switchPart(source.activePart())) {
                scratch->setLayoutMode(source.layoutMode());
                if (scratch->showsInvisible() != source.showsInvisible()) scratch->toggleShowInvisible();
                if (scratch->showsUnprintable() != source.showsUnprintable()) scratch->toggleShowUnprintable();
                for (const auto mark : {ScoreDisplayMark::Frames, ScoreDisplayMark::PageMargins, ScoreDisplayMark::IrregularMeasures, ScoreDisplayMark::SoundFlags}) {
                    if (scratch->showsMark(mark) != source.showsMark(mark)) scratch->toggleShowMark(mark);
                }
                m_preview = std::move(scratch);
            }
        }
        if (!m_preview) return false;
        // Use the exact same hit-selection command as release. A serialized
        // preview with incompatible geometry must not misrepresent a drop.
        const auto scratchTarget = m_preview->itemBoundsAt(page, point, radius);
        if (!scratchTarget || std::hypot(scratchTarget->center().x() - target->center().x(), scratchTarget->center().y() - target->center().y()) > 1.
            || !m_preview->selectItem(page, point, radius)) return false;
        m_applied = m_preview->applyPaletteElement(*cell->element, &m_placement);
        if (!m_applied) m_placement.reset();
        return m_applied;
    }
private:
    std::unique_ptr<ScoreSession> m_preview;
    const ScorePalettes::Cell* m_element = nullptr;
    std::optional<RectF> m_target;
    std::optional<MeasureLocation> m_placement;
    size_t m_page = 0;
    uint64_t m_revision = 0;
    bool m_attempted = false, m_applied = false;
};
}
