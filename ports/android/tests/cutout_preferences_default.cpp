// SPDX-License-Identifier: GPL-3.0-only
#include "../app/interface_preferences.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <cstdlib>

int main()
{
    using namespace muse::android;
    auto dir = std::filesystem::temp_directory_path() / "muse-prefs-default-XXXXXX";
    auto pathString = dir.string();
    assert(mkdtemp(pathString.data()));
    auto prefs = std::filesystem::path(pathString) / "preferences";
    assert(InterfacePreferences{}.cutoutMode == 0);
    assert(loadInterfacePreferences(prefs).cutoutMode == 0);
    for (int mode : {0, 1, 2}) {
        InterfacePreferences p; p.cutoutMode = mode;
        assert(saveInterfacePreferences(prefs, p));
        assert(loadInterfacePreferences(prefs).cutoutMode == mode);
    }
    std::ifstream f(prefs); std::string line; std::getline(f, line); f.close();
    // A v13 preferences file contains every prior value but no explicit mode.
    assert(line.starts_with("14 ") && line.ends_with(" 2"));
    { std::ofstream out(prefs); out << "13" << line.substr(2, line.size() - 4) << '\n'; }
    assert(loadInterfacePreferences(prefs).cutoutMode == 0);
    { std::ofstream out(prefs); out << line.substr(0, line.size()-1) << "9\n"; }
    assert(loadInterfacePreferences(prefs).cutoutMode == 0);
    std::filesystem::remove(prefs);
    std::filesystem::remove(pathString);
}
