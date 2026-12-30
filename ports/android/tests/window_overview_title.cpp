// SPDX-License-Identifier: GPL-3.0-only
#include "../app/window_controls.h"
#include "draw/bufferedpaintprovider.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace muse;
using namespace muse::android;

int main(int argc, char** argv)
{
    assert(argc == 2);
    const std::filesystem::path assets(argv[1]);
    const auto readAsset = [&](const std::string& relative) {
        std::ifstream file(assets / relative, std::ios::binary);
        std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
        return bytes.empty() ? ByteArray{} : ByteArray(bytes.data(), bytes.size());
    };
    const auto init = initializeEngraving(readAsset, ".");
    assert(init);
    for (auto language : {InterfaceLanguage::English, InterfaceLanguage::Russian}) {
        // Russian is an optional language package, so use the real asset reader.
        assert(setInterfaceLanguage(language, "en", readAsset));
        const bool russian = language == InterfaceLanguage::Russian;
        const String expected = russian ? u"Окна и вкладки" : u"Windows & Tabs";
        assert(uiText(u"Windows & Tabs") == expected);
        for (double width : {320., 720., 1280.}) {
            auto provider = std::make_shared<draw::BufferedPaintProvider>();
            draw::Painter painter(provider, "Window overview");
            std::vector<EditorButton> buttons;
            const RectF screen(0., 0., width, 600.);
            const RectF panel(20., 20., width - 40., 560.);
            double tabs = 0., panels = 0.;
            drawWindowOverview(painter, buttons, screen, u"My score", {}, {}, tabs, panels, panel);
            painter.endDraw();
            const auto data = provider->drawData();
            assert(data);
            bool titleFound = false;
            bool leakedEnglish = false;
            const auto visit = [&](auto&& self, const draw::DrawData::Item& item) -> void {
                for (const auto& part : item.datas) {
                    for (const auto& text : part.texts) {
                        titleFound |= text.text == expected;
                        leakedEnglish |= russian && text.text == u"Windows & Tabs";
                    }
                }
                for (const auto& child : item.chilren) self(self, child);
            };
            visit(visit, data->item);
            assert(titleFound && !leakedEnglish);
        }
    }
    std::cout << "Window overview painted localized title in English/Russian at 320/720/1280 logical widths\n";
}
