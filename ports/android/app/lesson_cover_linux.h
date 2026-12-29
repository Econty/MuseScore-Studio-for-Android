// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <curl/curl.h>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>
#include "lesson_cover_cache.h"

namespace muse::android::lessonCover {
inline FetchResult fetchLinux(const std::string& url, std::vector<uint8_t>& bytes,
                              const auto& cancelled)
{
    bytes.clear();
    // No allocation or C++ exception crosses the C write callback.
    bytes.reserve(maxBytes-1);
    static const auto initialized = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (initialized != CURLE_OK) return FetchResult::Unavailable;
    auto* raw = curl_easy_init();
    if (!raw) return FetchResult::Unavailable;
    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(raw, curl_easy_cleanup);
    using Cancel = std::remove_cvref_t<decltype(cancelled)>;
    struct State { std::vector<uint8_t>& bytes; const Cancel& cancel; bool oversize = false; };
    State state { bytes, cancelled };
    curl_easy_setopt(raw, CURLOPT_URL, url.c_str());
    curl_easy_setopt(raw, CURLOPT_FOLLOWLOCATION, 0L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(raw, CURLOPT_PROTOCOLS_STR, "https");
#else
    curl_easy_setopt(raw, CURLOPT_PROTOCOLS, long(CURLPROTO_HTTPS));
#endif
    curl_easy_setopt(raw, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(raw, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(raw, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(raw, CURLOPT_CONNECTTIMEOUT_MS, 8000L);
    curl_easy_setopt(raw, CURLOPT_TIMEOUT_MS, 12000L);
    curl_easy_setopt(raw, CURLOPT_ACCEPT_ENCODING, "identity");
    curl_easy_setopt(raw, CURLOPT_HTTP_CONTENT_DECODING, 0L);
    curl_easy_setopt(raw, CURLOPT_MAXFILESIZE_LARGE, curl_off_t(maxBytes-1));
    curl_easy_setopt(raw, CURLOPT_WRITEDATA, &state);
    curl_easy_setopt(raw, CURLOPT_WRITEFUNCTION, +[](char* data, size_t unit, size_t count, void* user) -> size_t {
        auto& s = *static_cast<State*>(user);
        const size_t length = unit * count;
        if (s.cancel()) return 0;
        if (length >= maxBytes - s.bytes.size()) { s.oversize = true; return 0; }
        s.bytes.insert(s.bytes.end(), data, data + length);
        return length;
    });
    curl_easy_setopt(raw, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(raw, CURLOPT_XFERINFODATA, &state);
    curl_easy_setopt(raw, CURLOPT_XFERINFOFUNCTION, +[](void* user,curl_off_t,curl_off_t,curl_off_t,curl_off_t)->int {
        return static_cast<State*>(user)->cancel() ? 1 : 0;
    });
    const auto result = curl_easy_perform(raw);
    long code = 0;
    curl_easy_getinfo(raw, CURLINFO_RESPONSE_CODE, &code);
    if (cancelled()) return FetchResult::Cancelled;
    if (state.oversize || result == CURLE_FILESIZE_EXCEEDED) return FetchResult::Unavailable;
    if (code == 403 || code == 408 || code == 429 || code >= 500 || code == 0) return FetchResult::Retry;
    if (code != 200) return FetchResult::Unavailable;
    return result == CURLE_OK && !bytes.empty() ? FetchResult::Complete : FetchResult::Retry;
}
}
