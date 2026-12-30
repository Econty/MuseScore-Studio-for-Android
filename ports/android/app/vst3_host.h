// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#ifdef __ANDROID__
#include <jni.h>
#endif
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace muse::android {
// Optional Linux x86_64 and Android arm64-v8a host. No module binaries are distributed.
// Caller supplies an audited manifest entry (not user-provided arbitrary paths).
struct Vst3ManifestModule {
    std::filesystem::path path;
    uint64_t bytes;
    std::string sha256;
#ifdef __ANDROID__
    JNIEnv* digestEnv=nullptr; // synchronous open() only; not retained
#endif
};
struct Vst3Class {
    std::array<char,16> id{};
    std::string name;
};
struct Vst3Parameter {
    uint32_t id;
    std::u16string name, units;
    double initial, value;
    int steps;
    bool writable;
};
class Vst3Module : public std::enable_shared_from_this<Vst3Module> {
public:
    class Effect;
    static std::shared_ptr<Vst3Module> open(const Vst3ManifestModule&);
    ~Vst3Module();
    std::vector<Vst3Class> classes() const;
    std::unique_ptr<Effect> effect(const Vst3Class&, double sampleRate, size_t maxBlock);
private:
    struct State;
    std::unique_ptr<State> m;
    Vst3Module();
};
class Vst3Module::Effect {
public:
    ~Effect();
    std::vector<Vst3Parameter> parameters() const;
    // Controller/main-thread calls; caller serializes with process.
    bool set(uint32_t id, double normalized);
    std::u16string display(uint32_t id,double normalized) const;
    bool process(std::span<float> interleaved);
private:
    friend class Vst3Module;
    struct State;
    std::unique_ptr<State> m;
    Effect();
};
}
