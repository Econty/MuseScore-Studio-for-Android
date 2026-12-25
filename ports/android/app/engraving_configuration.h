// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>

#include "engraving/iengravingconfiguration.h"

namespace muse::android {
class EngravingConfiguration final : public mu::engraving::IEngravingConfiguration
{
public:
    explicit EngravingConfiguration(const io::path_t& dataPath) : m_dataPath(dataPath) {}

    io::path_t appDataPath() const override { return m_dataPath; }
    io::path_t defaultStyleFilePath() const override { return m_defaultStyle; }
    void setDefaultStyleFilePath(const io::path_t& path) override
    {
        m_defaultStyle = path;
        m_defaultStyleChanged.send(path);
    }
    async::Channel<io::path_t> defaultStyleFilePathChanged() const override { return m_defaultStyleChanged; }
    io::path_t partStyleFilePath() const override { return m_partStyle; }
    void setPartStyleFilePath(const io::path_t& path) override
    {
        m_partStyle = path;
        m_partStyleChanged.send(path);
    }
    async::Channel<io::path_t> partStyleFilePathChanged() const override { return m_partStyleChanged; }

    SizeF defaultPageSize() const override { return SizeF(210. / 25.4, 297. / 25.4); }
    // The port stages and registers this same desktop icon font before score
    // creation. LayoutBreak and IndicatorIcon require actual font bounds to
    // enter the page BSP tree and be drawn or hit-tested.
    bool canLayoutIcons() const override { return true; }
    String iconsFontFamily() const override { return u"MusescoreIcon"; }

    draw::Color defaultColor() const override { return draw::Color::BLACK; }
    draw::Color scoreInversionColor() const override { return draw::Color(220, 220, 220); }
    draw::Color lassoColor() const override { return "#00323200"; }
    draw::Color warningColor() const override { return "#808000"; }
    draw::Color warningSelectedColor() const override { return "#565600"; }
    draw::Color criticalColor() const override { return draw::Color::RED; }
    draw::Color criticalBackgroundColor() const override { return draw::Color::RED; }
    draw::Color criticalSelectedColor() const override { return "#8B0000"; }
    draw::Color thumbnailBackgroundColor() const override { return draw::Color::WHITE; }
    draw::Color noteBackgroundColor() const override { return draw::Color::WHITE; }
    draw::Color fontPrimaryColor() const override { return draw::Color::BLACK; }
    draw::Color voiceColor(mu::engraving::voice_idx_t voice) const override
    {
        return voice < m_voiceColors.size() ? m_voiceColors[voice] : m_voiceColors.front();
    }
    double guiScaling() const override { return 1.; }
    draw::Color selectionColor(mu::engraving::voice_idx_t voice, bool visible, bool unlinked) const override
    {
        auto color = unlinked ? unlinkedColor() : voiceColor(voice);
        if (!visible) {
            color.applyTint(.6f);
        }
        return color;
    }
    void setSelectionColor(mu::engraving::voice_idx_t voice, draw::Color color) override
    {
        if (voice < m_voiceColors.size()) {
            m_voiceColors[voice] = color;
            m_selectionColorChanged.send(voice, color);
        }
    }
    async::Channel<mu::engraving::voice_idx_t, draw::Color> selectionColorChanged() const override
    {
        return m_selectionColorChanged;
    }

    bool dynamicsApplyToAllVoices() const override { return m_dynamicsAllVoices; }
    void setDynamicsApplyToAllVoices(bool value) override
    {
        m_dynamicsAllVoices = value;
        m_dynamicsChanged.send(value);
    }
    async::Channel<bool> dynamicsApplyToAllVoicesChanged() const override { return m_dynamicsChanged; }
    bool autoUpdateFretboardDiagrams() const override { return m_autoUpdateFretboards; }
    void setAutoUpdateFretboardDiagrams(bool value) override
    {
        m_autoUpdateFretboards = value;
        m_fretboardsChanged.send(value);
    }
    async::Channel<bool> autoUpdateFretboardDiagramsChanged() const override { return m_fretboardsChanged; }

    draw::Color formattingColor() const override { return "#C31989"; }
    async::Channel<draw::Color> formattingColorChanged() const override { return m_formattingChanged; }
    draw::Color invisibleColor() const override { return "#808080"; }
    async::Channel<draw::Color> invisibleColorChanged() const override { return m_invisibleChanged; }
    draw::Color unlinkedColor() const override { return "#FF9300"; }
    async::Channel<draw::Color> unlinkedColorChanged() const override { return m_unlinkedChanged; }
    draw::Color frameColor() const override { return "#A0A0A4"; }
    async::Channel<draw::Color> frameColorChanged() const override { return m_frameChanged; }
    draw::Color scoreGreyColor() const override { return "#A0A0A4"; }
    draw::Color highlightSelectionColor(mu::engraving::voice_idx_t voice) const override
    {
        auto color = voiceColor(voice);
        color.applyTint(.35f);
        return color;
    }

    const DebuggingOptions& debuggingOptions() const override { return m_debugging; }
    void setDebuggingOptions(const DebuggingOptions& options) override
    {
        m_debugging = options;
        m_debuggingChanged.notify();
    }
    async::Notification debuggingOptionsChanged() const override { return m_debuggingChanged; }
    bool isAccessibleEnabled() const override { return false; }
    bool doNotSaveEIDsForBackCompat() const override { return m_legacyIds; }
    void setDoNotSaveEIDsForBackCompat(bool value) override { m_legacyIds = value; }
    bool allowReadingImagesFromOutsideMscz() const override { return false; }
    bool guitarProImportExperimental() const override { return false; }
    bool negativeFretsAllowed() const override { return false; }
    void setGuitarProMultivoiceEnabled(bool value) override { m_multiVoice = value; }
    bool guitarProMultivoiceEnabled() const override { return m_multiVoice; }
    bool minDistanceForPartialSkylineCalculated() const override { return false; }
    bool specificSlursLayoutWorkaround() const override { return false; }
    bool preferSameStringForTranspose() const override { return m_sameString; }
    void setPreferSameStringForTranspose(bool value) override { m_sameString = value; }
    int maxScaledImageDim() const override { return m_maxImageDim; }
    void setMaxScaledImageDim(int value) override { m_maxImageDim = value; }

private:
    io::path_t m_dataPath;
    io::path_t m_defaultStyle;
    io::path_t m_partStyle;
    async::Channel<io::path_t> m_defaultStyleChanged;
    async::Channel<io::path_t> m_partStyleChanged;
    std::array<draw::Color, 5> m_voiceColors { "#0065BF", "#007F00", "#C53F00", "#C31989", "#6038FC" };
    async::Channel<mu::engraving::voice_idx_t, draw::Color> m_selectionColorChanged;
    async::Channel<bool> m_dynamicsChanged;
    async::Channel<bool> m_fretboardsChanged;
    async::Channel<draw::Color> m_formattingChanged;
    async::Channel<draw::Color> m_invisibleChanged;
    async::Channel<draw::Color> m_unlinkedChanged;
    async::Channel<draw::Color> m_frameChanged;
    DebuggingOptions m_debugging;
    async::Notification m_debuggingChanged;
    bool m_dynamicsAllVoices = true;
    bool m_autoUpdateFretboards = true;
    bool m_legacyIds = false;
    bool m_multiVoice = false;
    bool m_sameString = false;
    int m_maxImageDim = 4096;
};
}
