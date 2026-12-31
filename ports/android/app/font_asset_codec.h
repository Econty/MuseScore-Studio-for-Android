// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <brotli/decode.h>
#include <cstdint>
#include <array>
#include <string>
#include <string_view>
#include <unordered_set>
#include <optional>
#include <memory>
#include <span>
#include <vector>

namespace muse::android {
inline std::optional<std::vector<uint8_t>> unpackFont(std::span<const uint8_t> packed)
{
    constexpr uint32_t maxFontBytes = 16U * 1024U * 1024U;
    if (packed.size() <= 8 || packed.size() > size_t(maxFontBytes) + 8 || packed[0] != 'B' || packed[1] != 'F' ||
        packed[2] != '0' || packed[3] != '1') return std::nullopt;
    const uint32_t size = uint32_t(packed[4]) | (uint32_t(packed[5]) << 8) |
            (uint32_t(packed[6]) << 16) | (uint32_t(packed[7]) << 24);
    if (!size || size > maxFontBytes) return std::nullopt;
    std::vector<uint8_t> output(size);
    std::unique_ptr<BrotliDecoderState, decltype(&BrotliDecoderDestroyInstance)> state(
        BrotliDecoderCreateInstance(nullptr, nullptr, nullptr), BrotliDecoderDestroyInstance);
    if (!state) return std::nullopt;
    size_t remainingInput = packed.size()-8, remainingOutput = output.size(), written = 0;
    const uint8_t* nextInput = packed.data()+8;
    uint8_t* nextOutput = output.data();
    if (BrotliDecoderDecompressStream(state.get(), &remainingInput, &nextInput,
            &remainingOutput, &nextOutput, &written) != BROTLI_DECODER_RESULT_SUCCESS ||
        remainingInput != 0 || remainingOutput != 0 || written != output.size()) return std::nullopt;
    return output;
}

inline uint32_t fontCrc(std::span<const uint8_t> bytes)
{
    static constexpr auto table = [] {
        std::array<uint32_t,256> t{};
        for (uint32_t i=0;i<256;++i) {
            uint32_t c=i;
            for (int bit=0;bit<8;++bit) c=(c>>1)^((c&1)?0xedb88320U:0);
            t[i]=c;
        }
        return t;
    }();
    uint32_t crc=0xffffffffU;
    for (uint8_t b:bytes) crc=table[(crc^b)&0xff]^(crc>>8);
    return crc^0xffffffffU;
}

// BFG1: count, then bounded (path length, raw byte length, CRC32, path)
// records, followed by a single standard Brotli stream. Validate the entire
// index against the expected logical asset manifest before emitting any font.
template<class Expected, class Sink>
bool unpackFontBundle(std::span<const uint8_t> packed, Expected&& expected, Sink&& sink)
{
    constexpr size_t cap=16U*1024U*1024U;
    if (packed.size()<7 || packed.size()>cap || packed[0]!='B' || packed[1]!='F' ||
        packed[2]!='G' || packed[3]!='1') return false;
    auto u16=[&](size_t p){return uint32_t(packed[p])|(uint32_t(packed[p+1])<<8);};
    auto u32=[&](size_t p){return u16(p)|(u16(p+2)<<16);};
    struct Entry { std::string path; uint32_t size; uint32_t crc; };
    const uint32_t count=u16(4);
    if (!count || count>64) return false;
    std::vector<Entry> entries;
    std::unordered_set<std::string> seen;
    size_t pos=6, total=0;
    for (uint32_t i=0;i<count;++i) {
        if (packed.size()-pos<10) return false;
        const uint32_t len=u16(pos), size=u32(pos+2), crc=u32(pos+6);
        pos+=10;
        if (!len || len>256 || len>packed.size()-pos || !size || size>cap-total) return false;
        std::string path(reinterpret_cast<const char*>(packed.data()+pos),len);
        pos+=len;
        if (!path.starts_with("fonts/") || !(path.ends_with(".ttf") || path.ends_with(".otf")) ||
            !seen.insert(path).second || !expected(path)) return false;
        total+=size;
        entries.push_back({std::move(path),size,crc});
    }
    if (pos>=packed.size()) return false;
    std::unique_ptr<BrotliDecoderState,decltype(&BrotliDecoderDestroyInstance)> state(
        BrotliDecoderCreateInstance(nullptr,nullptr,nullptr),BrotliDecoderDestroyInstance);
    if (!state) return false;
    size_t remainingInput=packed.size()-pos;
    const uint8_t* nextInput=packed.data()+pos;
    size_t written=0;
    for (size_t i=0;i<entries.size();++i) {
        const Entry& entry=entries[i];
        std::vector<uint8_t> output(entry.size);
        size_t remainingOutput=output.size();
        uint8_t* nextOutput=output.data();
        const auto result=BrotliDecoderDecompressStream(state.get(),&remainingInput,&nextInput,
                &remainingOutput,&nextOutput,&written);
        if (remainingOutput || fontCrc(output)!=entry.crc) return false;
        if (i+1==entries.size()) {
            if (result!=BROTLI_DECODER_RESULT_SUCCESS || remainingInput || written!=total) return false;
        } else if (result!=BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT) return false;
        if (!sink(entry.path,std::span<const uint8_t>(output))) return false;
    }
    return true;
}
}
