// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "draw/painter.h"

namespace muse::android::windowTheme {
// MuseScore Studio's light theme (src/app/configs/light.cfg).
inline const draw::Color background("#F5F5F6");
inline const draw::Color secondary("#E6E9ED");
inline const draw::Color stroke("#CED1D4");
inline const draw::Color title("#111132");
inline const draw::Color accent("#70AFEA");
inline const draw::Color link("#0B69BF");

inline void frame(draw::Painter& painter, const RectF& bounds, bool lifted = false)
{
    for (int depth = 4; depth > 0; --depth) {
        const double spread = depth * (lifted ? 3. : 2.);
        painter.fillRect(bounds.padded(spread).translated(0., lifted ? 6. : 3.), draw::Color(0, 0, 0, lifted ? 13 : 7));
    }
    painter.fillRect(bounds, stroke);
    painter.fillRect(bounds.adjusted(1., 1., -1., -1.), background);
}
}
