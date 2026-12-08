// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "global/icryptographichash.h"

namespace muse::android {
class ScoreImageHash final : public ICryptographicHash
{
public:
    ByteArray hash(const ByteArray& data, Algorithm algorithm) const override;
};
}
