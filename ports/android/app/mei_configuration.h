// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "importexport/mei/imeiconfiguration.h"

namespace muse::android {
class MeiConfiguration final : public mu::iex::mei::IMeiConfiguration
{
public:
    bool meiImportLayout() const override { return m_importLayout; }
    void setMeiImportLayout(bool value) override { m_importLayout = value; m_importChanged.send(value); }
    async::Channel<bool> meiImportLayoutChanged() const override { return m_importChanged; }
    bool meiExportLayout() const override { return m_exportLayout; }
    void setMeiExportLayout(bool value) override { m_exportLayout = value; }
    bool meiUseMuseScoreIds() const override { return m_useMuseScoreIds; }
    void setMeiUseMuseScoreIds(bool value) override { m_useMuseScoreIds = value; }

private:
    bool m_importLayout = true;
    bool m_exportLayout = true;
    bool m_useMuseScoreIds = false;
    async::Channel<bool> m_importChanged;
};
}
