// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "interface_language.h"
#include "sound_packs.h"

namespace muse::android {
enum class PackageKind : uint8_t { Sound, Language, Vst3 };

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
#include "localization_generated/legacy_v68_language_packages.inc"

// Only maintainer-reviewed, redistributable standalone native VST3 ELF files.
struct Vst3Package {
    size_t id;
    const char* label;
    const char* filename;
    const char* version;
    const char* remoteTag;
    const char* sha256;
    uint64_t bytes;
    const char* platform;
    const char* abi;
    const char* license;
    const char* licenseUrl;
};
#include "vst3_package_catalog.inc"

#if defined(MUSE_VST3_HOST) && defined(__linux__) && defined(__x86_64__) && !defined(__ANDROID__)
inline constexpr bool vst3HostEnabled=true;
inline constexpr std::string_view vst3HostPlatform="linux",vst3HostAbi="x86_64";
#elif defined(MUSE_VST3_HOST) && defined(MUSE_ANDROID_VST3_SIDELOAD) && defined(__ANDROID__) && defined(__aarch64__)
inline constexpr bool vst3HostEnabled=true;
inline constexpr std::string_view vst3HostPlatform="android",vst3HostAbi="arm64-v8a";
#else
inline constexpr bool vst3HostEnabled=false;
inline constexpr std::string_view vst3HostPlatform="",vst3HostAbi="";
#endif
constexpr bool vst3TargetCompatible(std::string_view platform, std::string_view abi) {
    return vst3HostEnabled && platform==vst3HostPlatform && abi==vst3HostAbi;
}

inline constexpr unsigned packageCatalogSchema = 2;
inline constexpr std::string_view packageOrigin = "https://raw.githubusercontent.com/Econty/MuseScore-Studio-for-Android/refs/tags/";
inline constexpr uint64_t maxPackageBytes = 128ULL * 1024 * 1024;

struct PackageSpec {
    PackageId id;
    std::string_view filename;
    std::string_view version;       // User-facing package content version.
    std::string_view remoteTag;     // Empty means not configured for network.
    std::string_view sha256;
    uint64_t bytes;
    std::string_view locale;        // Empty for a soundfont or a VST3 module.
    std::string_view platform = {};
    std::string_view abi = {};
    std::string_view license = {};  // SPDX identifier or LicenseRef-…
    std::string_view licenseUrl = {};
    std::string_view label = {}; // plugin's published product name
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

constexpr bool validPackageMetadata(const PackageSpec& pack)
{
    if (!safePackageComponent(pack.filename) || !safePackageComponent(pack.version)
        || (!pack.remoteTag.empty() && !safePackageComponent(pack.remoteTag))
        || !pack.bytes || pack.bytes > maxPackageBytes || pack.sha256.size()!=64)
        return false;
    for (char c : pack.sha256) if (!((c>='0' && c<='9') || (c>='a' && c<='f'))) return false;
    if (pack.id.kind==PackageKind::Vst3) {
        return pack.locale.empty() && pack.filename.ends_with(".vst3")
            && safePackageComponent(pack.platform) && safePackageComponent(pack.abi)
            && ((pack.platform=="linux" && pack.abi=="x86_64")
                ||(pack.platform=="android" && pack.abi=="arm64-v8a"))
            && safePackageComponent(pack.license) && pack.licenseUrl.starts_with("https://")
            && pack.licenseUrl.size()>8 && pack.licenseUrl.find_first_of("\r\n\t ")==std::string_view::npos
            && !pack.label.empty() && pack.bytes>=64;
    }
    if (!pack.platform.empty() || !pack.abi.empty() || !pack.license.empty()
        || !pack.licenseUrl.empty() || !pack.label.empty()) return false;
    if (pack.id.kind==PackageKind::Sound)
        return pack.locale.empty() && pack.filename.ends_with(".sf3");
    if (pack.id.kind!=PackageKind::Language || !safePackageComponent(pack.locale)
        || pack.bytes>4*1024*1024 || !pack.filename.ends_with(".mlp")) return false;
    return pack.filename.substr(0,pack.filename.size()-4)==pack.locale;
}

constexpr bool validPackage(const PackageSpec& pack)
{
    return validPackageMetadata(pack) && (pack.id.kind!=PackageKind::Vst3 || vst3TargetCompatible(pack.platform,pack.abi));
}

inline constexpr std::optional<PackageSpec> packageSpec(PackageId id)
{
    if (id.kind==PackageKind::Vst3) {
        for (const auto& p:vst3Packages) {
            if (p.id==id.index && vst3TargetCompatible(p.platform,p.abi))
                return PackageSpec{id,p.filename,p.version,p.remoteTag,p.sha256,p.bytes,{},
                                   p.platform,p.abi,p.license,p.licenseUrl,p.label};
        }
    }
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
        if (lang.language==InterfaceLanguage::System || lang.language==InterfaceLanguage::English)
            return false;
        auto p=packageSpec({PackageKind::Language,size_t(lang.language)});
        if (!p || !validPackage(*p)) return false;
        for (size_t j=0;j<i;++j)
            if (languagePackages[j].language==lang.language || std::string_view(languagePackages[j].locale)==lang.locale) return false;
    }
    for (size_t i=0;i<vst3Packages.size();++i) {
        const auto& p=vst3Packages[i];
        if (p.id>2147483647u) return false;
        for(size_t j=0;j<i;++j)
            if(vst3Packages[j].id==p.id ||
               (std::string_view(vst3Packages[j].filename)==p.filename &&
                std::string_view(vst3Packages[j].platform)==p.platform &&
                std::string_view(vst3Packages[j].abi)==p.abi))return false;
        PackageSpec spec{{PackageKind::Vst3,p.id},p.filename,p.version,p.remoteTag,p.sha256,p.bytes,{},
                         p.platform,p.abi,p.license,p.licenseUrl,p.label};
        if(!validPackageMetadata(spec)||spec.remoteTag.empty())return false;
        if(vst3TargetCompatible(p.platform,p.abi)&&!packageSpec(spec.id))return false;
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
    if (kind==PackageKind::Vst3)
        for (const auto& p:vst3Packages)
            if(auto spec=packageSpec({kind,p.id}); spec&&validPackage(*spec)) ids.push_back({kind,p.id});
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
    if (id.kind==PackageKind::Vst3)
        return appRoot/"vst3"/std::string(pack->platform)/std::string(pack->abi)/std::string(pack->filename);
    return appRoot/"localization"/languagePackageFingerprint/std::string(pack->filename);
}

// Keep the previous published locale catalog immutable. Its exact digest
// authenticates existing app-owned v68 downloads during the update; the
// Components manager still uses the latest packageSpec/packagePath.
inline constexpr std::optional<PackageSpec> legacyV68LanguagePackageSpec(PackageId id)
{
    if(id.kind!=PackageKind::Language)return {};
    for(const auto& p:legacyV68LanguagePackages)if(size_t(p.language)==id.index)
        return PackageSpec{id,p.filename,legacyV68LanguagePackageVersion,legacyV68LanguagePackageRemoteTag,p.sha256,p.bytes,p.locale};
    return {};
}
inline std::filesystem::path legacyV68LanguagePackagePath(const std::filesystem::path& appRoot,PackageId id)
{
    auto spec=legacyV68LanguagePackageSpec(id);
    if(!spec||!validPackage(*spec))return {};
    return appRoot/"localization"/legacyV68LanguagePackageFingerprint/std::string(spec->filename);
}

inline std::optional<std::string> packageUrl(const PackageSpec& spec)
{
    if (!validPackage(spec) || spec.remoteTag.empty()) return {};
    return std::string(packageOrigin)+std::string(spec.remoteTag)+"/"+std::string(spec.filename);
}

inline bool languageOffered(InterfaceLanguage lang)
{
    return lang==InterfaceLanguage::System || lang==InterfaceLanguage::English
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
