// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "importexport/musicxml/imusicxmlconfiguration.h"

namespace muse::android {
class MusicXmlConfiguration final : public mu::iex::musicxml::IMusicXmlConfiguration
{
public:
    bool importBreaks() const override { return m_importBreaks; }
    void setImportBreaks(bool value) override { m_importBreaks = value; m_breaksChanged.send(value); }
    async::Channel<bool> importBreaksChanged() const override { return m_breaksChanged; }
    bool importLayout() const override { return m_importLayout; }
    void setImportLayout(bool value) override { m_importLayout = value; m_layoutChanged.send(value); }
    async::Channel<bool> importLayoutChanged() const override { return m_layoutChanged; }
    bool exportLayout() const override { return m_exportLayout; }
    void setExportLayout(bool value) override { m_exportLayout = value; }
    bool exportMu3Compat() const override { return m_legacyExport; }
    void setExportMu3Compat(bool value) override { m_legacyExport = value; }
    MusicXmlExportBreaksType exportBreaksType() const override { return m_exportBreaks; }
    void setExportBreaksType(MusicXmlExportBreaksType value) override { m_exportBreaks = value; }
    bool exportInvisibleElements() const override { return m_exportInvisible; }
    void setExportInvisibleElements(bool value) override { m_exportInvisible = value; }
    bool needUseDefaultFont() const override { return m_fontOverride.value_or(m_defaultFont); }
    void setNeedUseDefaultFont(bool value) override { m_defaultFont = value; m_fontChanged.send(needUseDefaultFont()); }
    void setNeedUseDefaultFontOverride(std::optional<bool> value) override { m_fontOverride = value; }
    async::Channel<bool> needUseDefaultFontChanged() const override { return m_fontChanged; }
    bool needAskAboutApplyingNewStyle() const override { return m_askAboutStyle; }
    void setNeedAskAboutApplyingNewStyle(bool value) override { m_askAboutStyle = value; m_askChanged.send(value); }
    async::Channel<bool> needAskAboutApplyingNewStyleChanged() const override { return m_askChanged; }
    bool inferTextType() const override { return m_textOverride.value_or(m_inferTextType); }
    void setInferTextType(bool value) override { m_inferTextType = value; m_textChanged.send(inferTextType()); }
    void setInferTextTypeOverride(std::optional<bool> value) override { m_textOverride = value; }
    async::Channel<bool> inferTextTypeChanged() const override { return m_textChanged; }

private:
    bool m_importBreaks = true;
    bool m_importLayout = true;
    bool m_exportLayout = true;
    bool m_legacyExport = false;
    bool m_exportInvisible = false;
    bool m_defaultFont = false;
    bool m_askAboutStyle = false;
    bool m_inferTextType = false;
    MusicXmlExportBreaksType m_exportBreaks = MusicXmlExportBreaksType::All;
    std::optional<bool> m_fontOverride;
    std::optional<bool> m_textOverride;
    async::Channel<bool> m_breaksChanged;
    async::Channel<bool> m_layoutChanged;
    async::Channel<bool> m_fontChanged;
    async::Channel<bool> m_askChanged;
    async::Channel<bool> m_textChanged;
};
}
