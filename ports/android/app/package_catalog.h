// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "interface_language.h"
#include "sound_packs.h"

namespace muse::android {
enum class PackageKind : uint8_t { Sound, Language };

// Persisted language enum and original sound-pack index are separate domains.
struct PackageId {
    PackageKind kind;
    size_t index;
    bool operator==(const PackageId&) const = default;
};

struct LanguagePackage {
    InterfaceLanguage language;
    const char* locale;
    const char* filename;
    uint64_t bytes;
    const char* sha256;
};
#include "localization_generated/release_language_packages.inc"

inline constexpr unsigned packageCatalogSchema = 1;
inline constexpr std::string_view packageOrigin = "https://raw.githubusercontent.com/Econty/MuseScore-Studio-for-Android/refs/tags/";
inline constexpr uint64_t maxPackageBytes = 128ULL * 1024 * 1024;

struct PackageSpec {
    PackageId id;
    std::string_view filename;
    std::string_view version;       // User-facing package content version.
    std::string_view remoteTag;     // Empty means not configured for network.
    std::string_view sha256;
    uint64_t bytes;
    std::string_view locale;        // Empty for a soundfont.
};

constexpr bool safePackageComponent(std::string_view value)
{
    if (value.empty() || value.size() > 128 || value=="." || value=="..") return false;
    for (char c : value) {
        if (!(c>='A' && c<='Z') && !(c>='a' && c<='z') && !(c>='0' && c<='9')
            && c!='_' && c!='-' && c!='.' && c!='@') return false;
    }
    return true;
}

constexpr bool validPackage(const PackageSpec& pack)
{
    if (!safePackageComponent(pack.filename) || !safePackageComponent(pack.version)
        || (!pack.remoteTag.empty() && !safePackageComponent(pack.remoteTag))
        || !pack.bytes || pack.bytes > maxPackageBytes || pack.sha256.size()!=64)
        return false;
    for (char c : pack.sha256) if (!((c>='0' && c<='9') || (c>='a' && c<='f'))) return false;
    if (pack.id.kind==PackageKind::Sound)
        return pack.locale.empty() && pack.filename.ends_with(".sf3");
    if (pack.id.kind!=PackageKind::Language || !safePackageComponent(pack.locale)
        || pack.bytes>4*1024*1024 || !pack.filename.ends_with(".mlp")) return false;
    return pack.filename.substr(0,pack.filename.size()-4)==pack.locale;
}

inline constexpr std::optional<PackageSpec> packageSpec(PackageId id)
{
    if (id.kind==PackageKind::Sound && id.index<soundPackCount) {
        const auto& p=soundPacks[id.index];
        return PackageSpec{id,p.filename,soundPackRelease,soundPackRelease,p.sha256,p.bytes,{}};
    }
    if (id.kind==PackageKind::Language) {
        for (const auto& p:languagePackages) {
            if (size_t(p.language)==id.index)
                return PackageSpec{id,p.filename,languagePackageVersion,languagePackageRemoteTag,p.sha256,p.bytes,p.locale};
        }
    }
    return {};
}

constexpr bool validPackageCatalog()
{
    for (size_t i=0;i<soundPackCount;++i) {
        auto p=packageSpec({PackageKind::Sound,i});
        if (!p || !validPackage(*p)) return false;
    }
    for (size_t i=0;i<std::size(languagePackages);++i) {
        const auto& lang=languagePackages[i];
        if (lang.language==InterfaceLanguage::System || lang.language==InterfaceLanguage::English || lang.language==InterfaceLanguage::Russian)
            return false;
        auto p=packageSpec({PackageKind::Language,size_t(lang.language)});
        if (!p || !validPackage(*p)) return false;
        for (size_t j=0;j<i;++j)
            if (languagePackages[j].language==lang.language || std::string_view(languagePackages[j].locale)==lang.locale) return false;
    }
    return true;
}
static_assert(validPackageCatalog());

inline std::vector<PackageId> allPackages(PackageKind kind)
{
    std::vector<PackageId> ids;
    if (kind==PackageKind::Sound)
        for (size_t i=0;i<soundPackCount;++i) ids.push_back({kind,i});
    if (kind==PackageKind::Language)
        for (const auto& p:languagePackages) ids.push_back({kind,size_t(p.language)});
    return ids;
}

// Use the original sound location to keep existing downloaded audio
// libraries. Locale packs live in an independent schema/fingerprint cache.
inline std::filesystem::path packagePath(const std::filesystem::path& appRoot, PackageId id)
{
    const auto pack=packageSpec(id);
    if (!pack || !validPackage(*pack)) return {};
    if (id.kind==PackageKind::Sound)
        return appRoot/"sounds"/soundPackRelease/std::string(pack->filename);
    return appRoot/"localization"/languagePackageFingerprint/std::string(pack->filename);
}

inline std::optional<std::string> packageUrl(const PackageSpec& spec)
{
    if (!validPackage(spec) || spec.remoteTag.empty()) return {};
    return std::string(packageOrigin)+std::string(spec.remoteTag)+"/"+std::string(spec.filename);
}

inline bool languageOffered(InterfaceLanguage lang)
{
    return lang==InterfaceLanguage::System || lang==InterfaceLanguage::English || lang==InterfaceLanguage::Russian
        || packageSpec({PackageKind::Language,size_t(lang)}).has_value();
}

inline std::vector<InterfaceLanguage> offeredLanguages()
{
    std::vector<InterfaceLanguage> result;
    for(int i=0;i<interfaceLanguageCount;++i)
        if(languageOffered(InterfaceLanguage(i)))result.push_back(InterfaceLanguage(i));
    return result;
}
inline InterfaceLanguage nextOfferedLanguage(InterfaceLanguage current,int step)
{
    const auto codes=offeredLanguages();
    const auto position=std::find(codes.begin(),codes.end(),current);
    const int index=position==codes.end()?0:int(position-codes.begin());
    return codes[(index+(step<0?int(codes.size())-1:1))%codes.size()];
}

// Deduplicate stable IDs, reject invalid components, and count exact download bytes.
struct PackageSelection {
    std::vector<PackageId> items;
    uint64_t bytes = 0;
};
inline std::optional<PackageSelection> packageSelection(const std::vector<PackageId>& items)
{
    PackageSelection plan;
    for (auto id:items) {
        auto spec=packageSpec(id);
        if (!spec || !validPackage(*spec)) return {};
        if (std::find(plan.items.begin(),plan.items.end(),id)!=plan.items.end()) continue;
        plan.items.push_back(id);
        plan.bytes+=spec->bytes;
    }
    return plan;
}
}
