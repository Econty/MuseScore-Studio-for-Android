// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// Qt-free MuseScore Studio cloud protocol. An approved native adapter must implement
// Transport, cryptographic PKCE generation, browser callbacks and secure token storage.
// This module never opens a socket, launches a browser, or accesses account credentials itself.

#include "global/thirdparty/picojson/picojson.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace muse::android::cloud {

enum class Error { None, Unconfigured, InvalidInput, NoSession, InvalidCallback, Unauthorized, NotOwner,
                   NotFound, Conflict, RateLimited, Network, InvalidResponse, Rejected };

template<typename T> struct Result {
    Error error = Error::None;
    std::optional<T> value;
    explicit operator bool() const { return error == Error::None && value.has_value(); }
    static Result fail(Error e) { return { e, std::nullopt }; }
    static Result ok(T data) { return { Error::None, std::move(data) }; }
};

struct MultipartField {
    std::string name, data, filename, contentType;
};
struct Request {
    std::string method, url;
    std::map<std::string, std::string> headers, form;
    std::vector<MultipartField> multipart;
    size_t maxResponseBytes = 2 * 1024 * 1024;
    bool followRedirects = false;
};
struct Response { int status = 0; std::string body; };

// Implementation contract: verified HTTPS, no redirects, bounded responses and timeouts,
// no request/response logging, and never forward Authorization to another origin.
class Transport
{
public:
    virtual ~Transport() = default;
    virtual Response send(const Request&) = 0;
};

struct Configuration {
    std::string registeredClientId, redirectUri, installationId;
    bool providerConfirmed = false, pkceS256Confirmed = false, bearerConfirmed = false;
    bool secureLogoutPostConfirmed = false;
};

struct Tokens { std::string access, refresh; };
struct Account { int64_t id = 0; std::string name; };
struct Score {
    int64_t id = 0, ownerId = 0, revision = 0;
    std::string title;
    int privacy = -1;
};
struct ScoresPage { int page = 0, pages = 0, total = 0; std::vector<Score> scores; };
struct UploadedScore { std::string permalink, editUrl; int64_t revision = 0; };

namespace detail {
inline bool unreserved(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
           || c == '-' || c == '_' || c == '.' || c == '~';
}
inline bool safeField(std::string_view text, size_t lo, size_t hi)
{
    return text.size() >= lo && text.size() <= hi && std::all_of(text.begin(), text.end(), unreserved);
}
inline std::string encode(std::string_view value)
{
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string s;
    for (unsigned char c : value) {
        if (unreserved(c)) s += char(c);
        else { s += '%'; s += hex[c >> 4]; s += hex[c & 15]; }
    }
    return s;
}
inline std::string query(std::string url, const std::map<std::string, std::string>& fields)
{
    char delim = '?';
    for (const auto& [k, v] : fields) {
        url += delim; delim = '&'; url += encode(k) + "=" + encode(v);
    }
    return url;
}
inline bool validRedirect(std::string_view uri)
{
    // Restrict to a registered native scheme or a localhost listener, and require an exact callback match.
    constexpr std::string_view loopback = "http://127.0.0.1:";
    constexpr std::string_view nativePrefix = "org.musescore.studio.androidport:/";
    if (uri.find_first_of("?#\n\r\t ") != std::string_view::npos) return false;
    if (uri.starts_with(nativePrefix)) return uri.size() > nativePrefix.size() && uri[nativePrefix.size()] != '/';
    if (!uri.starts_with(loopback)) return false;
    const auto slash = uri.find('/', loopback.size());
    if (slash == std::string_view::npos || slash + 1 == uri.size()) return false;
    const auto port = uri.substr(loopback.size(), slash - loopback.size());
    if (port.empty() || port.size() > 5) return false;
    unsigned n = 0;
    for (auto c : port) { if (c < '0' || c > '9') return false; n = n * 10 + unsigned(c - '0'); }
    return n > 0 && n <= 65535;
}
inline bool validToken(std::string_view s)
{
    return !s.empty() && s.size() <= 8192 && std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return c > 32 && c < 127;
    });
}
inline bool archive(const std::string& bytes)
{
    return bytes.size() >= 4 && bytes.size() <= 128u * 1024u * 1024u
           && bytes.compare(0, 4, "PK\003\004", 4) == 0;
}
inline Error responseError(int status)
{
    if (status >= 200 && status < 300) return Error::None;
    switch (status) {
    case 0: return Error::Network;
    case 401: return Error::Unauthorized;
    case 403: return Error::NotOwner;
    case 404: return Error::NotFound;
    case 409: case 412: return Error::Conflict;
    case 429: return Error::RateLimited;
    default: return Error::Rejected;
    }
}
inline std::optional<picojson::value> object(const std::string& bytes)
{
    picojson::value root; std::string err;
    auto end = picojson::parse(root, bytes.begin(), bytes.end(), &err);
    if (!err.empty() || !root.is<picojson::object>()
        || std::any_of(end, bytes.end(), [](char c) { return c != ' ' && c != '\t' && c != '\r' && c != '\n'; })) {
        return std::nullopt;
    }
    return root;
}
inline const picojson::value& field(const picojson::value& o, const std::string& k)
{
    static const picojson::value missing;
    return o.is<picojson::object>() && o.contains(k) ? o.get(k) : missing;
}
inline std::string string(const picojson::value& o, const std::string& k)
{
    const auto& v = field(o, k);
    return v.is<std::string>() ? v.get<std::string>() : std::string();
}
inline int64_t integer(const picojson::value& o, const std::string& k, int64_t fallback = -1)
{
    const auto& v = field(o, k);
    if (!v.is<double>()) return fallback;
    const auto n = v.get<double>();
    return std::isfinite(n) && n >= 0 && n <= 9007199254740991. && std::floor(n) == n ? int64_t(n) : fallback;
}
inline bool officialPage(std::string_view s) { return s.starts_with("https://musescore.com/"); }
inline bool sameState(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}
} // namespace detail

class Client
{
public:
    explicit Client(Transport& transport, Configuration config) : m_transport(transport), m_config(std::move(config)) {}
    ~Client() { forgetSession(); cancelAuthorization(); }
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    bool configured() const
    {
        return m_config.providerConfirmed && m_config.pkceS256Confirmed && m_config.bearerConfirmed
               && detail::safeField(m_config.registeredClientId, 1, 256)
               && detail::safeField(m_config.installationId, 16, 256)
               && detail::validRedirect(m_config.redirectUri);
    }
    bool signedIn() const { return m_account.has_value() && detail::validToken(m_tokens.access); }

    // Inputs must be generated by a platform CSPRNG and S256 PKCE; the caller never
    // supplies a password, cookie or another app's client identity. Browser opened by the adapter.
    Result<std::string> authorize(std::string state, std::string verifier, std::string challenge)
    {
        cancelAuthorization();
        if (!configured()) return Result<std::string>::fail(Error::Unconfigured);
        if (!detail::safeField(state, 32, 128) || !detail::safeField(verifier, 43, 128)
            || !detail::safeField(challenge, 43, 43)
            || challenge.find_first_of(".~") != std::string::npos) return Result<std::string>::fail(Error::InvalidInput);
        m_pendingState = std::move(state);
        m_verifier = std::move(verifier);
        return Result<std::string>::ok(detail::query("https://musescore.com/oauth/authorize", {
            { "client_id", m_config.registeredClientId }, { "redirect_uri", m_config.redirectUri },
            { "response_type", "code" }, { "state", m_pendingState }, { "code_challenge", std::move(challenge) },
            { "code_challenge_method", "S256" }, { "editor_source", "MuseScore Studio Android community port" }
        }));
    }

    void cancelAuthorization()
    {
        std::fill(m_pendingState.begin(), m_pendingState.end(), '\0');
        std::fill(m_verifier.begin(), m_verifier.end(), '\0');
        m_pendingState.clear(); m_verifier.clear();
    }

    // The platform verifies and parses one callback (reject duplicate query keys) and provides
    // the exact callback base URI, code and state, after stripping the query and fragment.
    Result<Account> completeAuthorization(std::string_view redirect, std::string_view state, std::string code)
    {
        if (!configured()) return Result<Account>::fail(Error::Unconfigured);
        if (m_pendingState.empty() || redirect != m_config.redirectUri || !detail::sameState(state, m_pendingState)
            || !detail::validToken(code)) {
            cancelAuthorization();
            return Result<Account>::fail(Error::InvalidCallback);
        }
        auto verifier = std::move(m_verifier);
        cancelAuthorization(); // one-use even if the token request fails
        auto req = request("POST", "/editor/v1/oauth/token", false);
        req.form = { { "client_id", m_config.registeredClientId }, { "grant_type", "authorization_code" },
                     { "code", std::move(code) }, { "redirect_uri", m_config.redirectUri }, { "code_verifier", std::move(verifier) } };
        auto t = parseTokens(send(req));
        if (!t) return Result<Account>::fail(t.error);
        return setSession(std::move(*t.value));
    }

    // The adapter may restore tokens only from its approved platform secure store.
    // A successful /me request is mandatory before declaring the native session signed in.
    Result<Account> setSession(Tokens tokens)
    {
        if (!configured()) return Result<Account>::fail(Error::Unconfigured);
        forgetSession();
        if (!detail::validToken(tokens.access) || !detail::validToken(tokens.refresh)) return Result<Account>::fail(Error::InvalidInput);
        m_tokens = std::move(tokens);
        auto r = getObject(request("GET", "/editor/v1/me"));
        if (!r) { forgetSession(); return Result<Account>::fail(r.error); }
        Account a { detail::integer(*r.value, "id"), detail::string(*r.value, "name") };
        if (a.id <= 0 || a.name.empty()) { forgetSession(); return Result<Account>::fail(Error::InvalidResponse); }
        m_account = a;
        return Result<Account>::ok(std::move(a));
    }

    Result<Account> refresh()
    {
        if (!signedIn()) return Result<Account>::fail(configured() ? Error::NoSession : Error::Unconfigured);
        auto req = request("POST", "/editor/v1/oauth/refresh", false);
        req.multipart.push_back({ "refresh_token", m_tokens.refresh, {}, {} });
        auto t = parseTokens(send(req));
        if (!t) {
            if (t.error == Error::Unauthorized) forgetSession();
            return Result<Account>::fail(t.error);
        }
        return setSession(std::move(*t.value));
    }

    // Clear local state regardless of remote revocation result. Upstream's GET logout
    // carries tokens in its query; deliberately do not use it. A safe POST must be confirmed.
    Error signOut()
    {
        Error result = Error::None;
        if (signedIn()) {
            if (!m_config.secureLogoutPostConfirmed) result = Error::Unconfigured;
            else {
                auto req = request("POST", "/editor/v1/oauth/logout");
                req.form["refresh_token"] = m_tokens.refresh;
                result = send(req).error;
            }
        }
        forgetSession(); cancelAuthorization();
        return result;
    }

    Result<ScoresPage> listScores(int page = 1, int perPage = 32)
    {
        if (const auto e = sessionError(); e != Error::None) return Result<ScoresPage>::fail(e);
        if (page <= 0 || perPage <= 0 || perPage > 100) return Result<ScoresPage>::fail(Error::InvalidInput);
        auto req = request("GET", "/editor/v2/collection/scores");
        req.url = detail::query(req.url, { { "page", std::to_string(page) }, { "per-page", std::to_string(perPage) } });
        auto r = getObject(req);
        if (!r) return Result<ScoresPage>::fail(r.error);
        const auto meta = detail::field(*r.value, "_meta");
        const auto items = detail::field(*r.value, "items");
        const auto n = detail::integer(meta, "currentPage"), pages = detail::integer(meta, "pageCount"), total = detail::integer(meta, "totalCount");
        if (n <= 0 || n > page || pages < 0 || total < 0 || pages > 2147483647 || total > 2147483647
            || !items.is<picojson::array>() || items.get<picojson::array>().size() > size_t(perPage)) {
            return Result<ScoresPage>::fail(Error::InvalidResponse);
        }
        ScoresPage result { int(n), int(pages), int(total), {} };
        if (n < page) return Result<ScoresPage>::ok(std::move(result)); // upstream repeats final page
        for (const auto& item : items.get<picojson::array>()) {
            Score s;
            s.id = detail::integer(item, "id");
            s.title = detail::string(item, "title");
            const auto privacy = detail::integer(item, "privacy");
            if (s.id <= 0 || s.title.empty() || privacy < 0 || privacy > 2) return Result<ScoresPage>::fail(Error::InvalidResponse);
            s.privacy = int(privacy);
            result.scores.push_back(std::move(s));
        }
        return Result<ScoresPage>::ok(std::move(result));
    }

    Result<Score> ownScore(int64_t scoreId)
    {
        if (const auto e = sessionError(); e != Error::None) return Result<Score>::fail(e);
        if (scoreId <= 0) return Result<Score>::fail(Error::InvalidInput);
        auto req = request("GET", "/editor/v1/score/info");
        req.url = detail::query(req.url, { { "score_id", std::to_string(scoreId) } });
        auto r = getObject(req);
        if (!r) return Result<Score>::fail(r.error);
        Score s;
        s.id = detail::integer(*r.value, "id");
        s.ownerId = detail::integer(detail::field(*r.value, "user"), "uid");
        s.revision = detail::integer(*r.value, "revision_id");
        s.title = detail::string(*r.value, "title");
        const auto privacy = detail::integer(*r.value, "privacy");
        if (s.id != scoreId || s.ownerId <= 0 || s.revision <= 0 || s.title.empty() || privacy < 0 || privacy > 2)
            return Result<Score>::fail(Error::InvalidResponse);
        if (s.ownerId != m_account->id) return Result<Score>::fail(Error::NotOwner);
        s.privacy = int(privacy);
        return Result<Score>::ok(std::move(s));
    }

    Result<std::string> downloadOwnScore(int64_t scoreId)
    {
        auto own = ownScore(scoreId);
        if (!own) return Result<std::string>::fail(own.error);
        auto req = request("GET", "/editor/v1/score/download");
        req.url = detail::query(req.url, { { "score_id", std::to_string(scoreId) } });
        req.headers["Accept"] = "application/octet-stream";
        req.maxResponseBytes = 128u * 1024u * 1024u;
        auto r = send(req);
        if (!r) return r;
        // MSCZ ZIP signature/size only. The editor must validate archive and parse score before opening.
        if (!detail::archive(*r.value)) return Result<std::string>::fail(Error::InvalidResponse);
        return r;
    }

    // Explicit user action only. New scores are private and retain copyright by default.
    Result<UploadedScore> uploadNewPrivateScore(std::string title, std::string archive)
    {
        return upload(std::move(title), std::move(archive), 0, 0);
    }
    // Existing private score only. The server must check last_revision_id atomically.
    Result<UploadedScore> updatePrivateScore(int64_t scoreId, int64_t expectedRevision, std::string title, std::string archive)
    {
        if (scoreId <= 0 || expectedRevision <= 0) return Result<UploadedScore>::fail(Error::InvalidInput);
        auto own = ownScore(scoreId);
        if (!own) return Result<UploadedScore>::fail(own.error);
        if (own.value->privacy != 2) return Result<UploadedScore>::fail(Error::Rejected);
        if (own.value->revision != expectedRevision) return Result<UploadedScore>::fail(Error::Conflict);
        return upload(std::move(title), std::move(archive), scoreId, expectedRevision);
    }

private:
    Request request(const char* method, const char* path, bool authenticated = true) const
    {
        Request r;
        r.method = method; r.url = std::string("https://desktop.musescore.com") + path;
        r.headers = { { "Accept", "application/json" }, { "X-MS-CLIENT-ID", m_config.installationId } };
        if (authenticated) r.headers["Authorization"] = "Bearer " + m_tokens.access;
        return r;
    }
    Result<std::string> send(const Request& request)
    {
        if (!configured()) return Result<std::string>::fail(Error::Unconfigured);
        try {
            auto response = m_transport.send(request);
            const auto e = detail::responseError(response.status);
            if (e != Error::None) return Result<std::string>::fail(e);
            if (response.body.size() > request.maxResponseBytes) return Result<std::string>::fail(Error::InvalidResponse);
            return Result<std::string>::ok(std::move(response.body));
        } catch (...) { return Result<std::string>::fail(Error::Network); }
    }
    Result<picojson::value> getObject(const Request& request)
    {
        auto r = send(request);
        if (!r) return Result<picojson::value>::fail(r.error);
        auto parsed = detail::object(*r.value);
        if (!parsed) return Result<picojson::value>::fail(Error::InvalidResponse);
        return Result<picojson::value>::ok(std::move(*parsed));
    }
    static Result<Tokens> parseTokens(Result<std::string> response)
    {
        if (!response) return Result<Tokens>::fail(response.error);
        auto root = detail::object(*response.value);
        if (!root) return Result<Tokens>::fail(Error::InvalidResponse);
        Tokens t { detail::string(*root, "access_token"), detail::string(*root, "refresh_token") };
        if (!detail::validToken(t.access) || !detail::validToken(t.refresh)) return Result<Tokens>::fail(Error::InvalidResponse);
        return Result<Tokens>::ok(std::move(t));
    }
    Result<UploadedScore> upload(std::string title, std::string archive, int64_t scoreId, int64_t revision)
    {
        if (const auto e = sessionError(); e != Error::None) return Result<UploadedScore>::fail(e);
        if (title.empty() || title.size() > 1024 || !detail::archive(archive)) return Result<UploadedScore>::fail(Error::InvalidInput);
        auto req = request(scoreId ? "PUT" : "POST", "/editor/v1/score/upload");
        req.multipart = { { "score_data", std::move(archive), "score.mscz", "application/octet-stream" },
                          { "title", std::move(title), {}, {} }, { "privacy", "2", {}, {} },
                          { "license", "all-rights-reserved", {}, {} } };
        if (scoreId) {
            req.multipart.push_back({ "score_id", std::to_string(scoreId), {}, {} });
            req.multipart.push_back({ "last_revision_id", std::to_string(revision), {}, {} });
        }
        auto r = getObject(req);
        if (!r) return Result<UploadedScore>::fail(r.error);
        UploadedScore s { detail::string(*r.value, "permalink"), detail::string(*r.value, "edit_url"), detail::integer(*r.value, "revision_id") };
        if (!detail::officialPage(s.permalink) || (!s.editUrl.empty() && !detail::officialPage(s.editUrl)) || s.revision <= 0)
            return Result<UploadedScore>::fail(Error::InvalidResponse);
        return Result<UploadedScore>::ok(std::move(s));
    }
    Error sessionError() const { return !configured() ? Error::Unconfigured : !signedIn() ? Error::NoSession : Error::None; }
    void forgetSession()
    {
        std::fill(m_tokens.access.begin(), m_tokens.access.end(), '\0');
        std::fill(m_tokens.refresh.begin(), m_tokens.refresh.end(), '\0');
        m_tokens = {}; m_account.reset();
    }
    Transport& m_transport;
    Configuration m_config;
    Tokens m_tokens;
    std::optional<Account> m_account;
    std::string m_pendingState, m_verifier;
};
} // namespace muse::android::cloud
