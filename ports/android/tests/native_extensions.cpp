// SPDX-License-Identifier: GPL-3.0-only
#include "../app/native_extensions.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>

using namespace muse::android;

int main()
{
    using Result = NativeExtensionLibrary::InstallResult;
    const std::string spell = "MuseScore Android Extension 1\r\nSpell pitches\r\nspell-pitches\r\n";
    const std::string clean = "MuseScore Android Extension 2\nClean engraving\nreset-beams\nregroup-rhythms\n";
    assert(parseNativeExtension(spell)->commands == std::vector { NativeExtensionCommand::SpellPitches });
    assert(parseNativeExtension(clean)->commands.size() == 2);
    assert(!parseNativeExtension("MuseScore Android Extension 1\nBad\nreset-beams\nspell-pitches\n"));
    assert(!parseNativeExtension("MuseScore Android Extension 2\nBad\n"));
    assert(!parseNativeExtension("MuseScore Android Extension 2\n../Bad\nreset-beams\n"));
    assert(!parseNativeExtension("MuseScore Android Extension 2\nBad\nreset-beams\nexec\n"));
    assert(!parseNativeExtension("MuseScore Android Extension 2\nBad\nreset-beams\n\n"));
    assert(!parseNativeExtension("MuseScore Android Extension 2\nBad\n" + std::string(513, 'x')));
    auto excessive = std::string("MuseScore Android Extension 2\nToo many\n");
    for (int i = 0; i < 9; ++i) {
        excessive += "reset-beams\n";
    }
    assert(!parseNativeExtension(excessive));
    assert(!parseNativeExtensionRegistry("MuseScore Android Extension Library 1\n1|a|reset-beams|\n"));
    assert(!parseNativeExtensionRegistry("MuseScore Android Extension Library 1\n1|a|reset-beams\n0|a|spell-pitches\n"));
    assert(!parseNativeExtensionRegistry("MuseScore Android Extension Library 1\n1|a|exec\n"));

    const auto temp = std::filesystem::temp_directory_path()
                      / ("muse-native-extension-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(temp);
    const auto legacy = temp / "imported.msplugin";
    const auto registry = temp / "extensions.cfg";
    std::ofstream(legacy) << spell;
    NativeExtensionLibrary library(registry);
    assert(library.load(legacy));
    assert(library.entries().size() == 1 && library.entries()[0].enabled);
    assert(library.install(clean) == Result::Installed);
    assert(library.entries().size() == 2 && !library.entries()[1].enabled);
    assert(library.toggle(1));
    NativeExtensionLibrary restarted(registry);
    assert(restarted.load(legacy));
    assert(restarted.entries() == library.entries());
    assert(restarted.entries()[1].enabled);
    assert(restarted.install("MuseScore Android Extension 2\nClean engraving\nspell-pitches\n") == Result::Replaced);
    assert(restarted.entries().size() == 2 && restarted.entries()[1].commands.size() == 1 && !restarted.entries()[1].enabled);
    assert(restarted.remove(0));
    assert(restarted.remove(0));
    NativeExtensionLibrary empty(registry);
    assert(empty.load(legacy));
    assert(empty.entries().empty()); // Removed legacy extension must not return.
    for (size_t i = 0; i < maxInstalledExtensions; ++i) {
        assert(empty.install("MuseScore Android Extension 1\nPlugin " + std::to_string(i) + "\nspell-pitches\n") == Result::Installed);
    }
    assert(empty.install(clean) == Result::Full);
    assert(!empty.toggle(maxInstalledExtensions));
    assert(!empty.remove(maxInstalledExtensions));
    const auto oldEntries = empty.entries();
    std::filesystem::remove(registry);
    std::filesystem::create_directory(registry); // Simulate failed atomic replacement.
    assert(!empty.toggle(0) && empty.entries() == oldEntries);
    std::filesystem::remove(registry);
    std::ofstream(registry) << "corrupt";
    NativeExtensionLibrary corrupt(registry);
    assert(!corrupt.load(legacy) && !corrupt.loaded());
    assert(corrupt.install(clean) == Result::StorageError);
    std::filesystem::remove_all(temp);
    std::cout << "Native extension parser, migration, persistent install/enable/replace/remove and corruption checks passed\n";
}
