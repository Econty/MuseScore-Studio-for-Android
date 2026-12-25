// SPDX-License-Identifier: GPL-3.0-only
#include "../app/cloud_protocol.h"
#include <cassert>
#include <deque>
#include <iostream>

using namespace muse::android::cloud;
struct Mock final : Transport {
    std::deque<Response> responses;
    std::vector<Request> sent;
    Response send(const Request& request) override {
        assert(!responses.empty());
        assert(request.url.starts_with("https://desktop.musescore.com/"));
        assert(!request.followRedirects);
        assert(request.url.find("access_token") == std::string::npos);
        assert(request.url.find("refresh_token") == std::string::npos);
        sent.push_back(request);
        auto r = std::move(responses.front()); responses.pop_front(); return r;
    }
    void add(int status, std::string data = {}) { responses.push_back({status, std::move(data)}); }
};
std::string field(const Request& r, const std::string& name)
{
    for (const auto& f : r.multipart) if (f.name == name) return f.data;
    return {};
}
int main()
{
    Configuration conf {"community-test", "http://127.0.0.1:41382/callback", "independent-installation", true, true, true, false};
    Mock mock;
    Client disabled(mock, {});
    assert(!disabled.configured());
    assert(disabled.listScores().error == Error::Unconfigured);
    assert(!disabled.authorize(std::string(43, 's'), std::string(43, 'v'), std::string(43, 'c')));
    assert(mock.sent.empty());

    Client client(mock, conf);
    assert(client.configured() && !client.signedIn());
    const std::string state(43, 's'), verifier(43, 'v'), challenge(43, 'c');
    auto auth = client.authorize(state, verifier, challenge);
    assert(auth && auth.value->starts_with("https://musescore.com/oauth/authorize?"));
    assert(auth.value->find("code_challenge_method=S256") != std::string::npos);
    assert(auth.value->find("client_id=community-test") != std::string::npos);
    assert(auth.value->find(verifier) == std::string::npos);
    assert(client.completeAuthorization(conf.redirectUri, "wrong", "test-code").error == Error::InvalidCallback);
    assert(client.completeAuthorization(conf.redirectUri, state, "test-code").error == Error::InvalidCallback);
    assert(mock.sent.empty());

    assert(client.authorize(state, verifier, challenge));
    mock.add(200, R"({"access_token":"test-access","refresh_token":"test-refresh"})");
    mock.add(200, R"({"id":7,"name":"Test user"})");
    auto a = client.completeAuthorization(conf.redirectUri, state, "test-code");
    assert(a && a.value->id == 7 && client.signedIn());
    assert(mock.sent[0].url.ends_with("/editor/v1/oauth/token"));
    assert(mock.sent[0].form.at("code_verifier") == verifier);
    assert(!mock.sent[0].headers.contains("Authorization"));
    assert(mock.sent[1].headers.at("Authorization") == "Bearer test-access");
    assert(client.completeAuthorization(conf.redirectUri, state, "test-code").error == Error::InvalidCallback);

    mock.add(200, R"({"_meta":{"totalCount":1,"pageCount":1,"currentPage":1},"items":[{"id":42,"title":"Test score","privacy":2}]})");
    auto scores=client.listScores();
    assert(scores && scores.value->scores.size()==1 && scores.value->scores.front().id==42);
    assert(mock.sent.back().url.ends_with("/editor/v2/collection/scores?page=1&per-page=32"));
    mock.add(200, R"({"_meta":{"totalCount":1,"pageCount":1,"currentPage":1},"items":[{"id":42,"title":"Test score","privacy":2}]})");
    assert(client.listScores(2).value->scores.empty());
    mock.add(200, R"({"items":[{"id":42}]})");
    assert(client.listScores().error == Error::InvalidResponse);
    mock.add(429);
    assert(client.listScores().error == Error::RateLimited);
    mock.add(302);
    assert(client.listScores().error == Error::Rejected);
    mock.add(200, "{} garbage");
    assert(client.listScores().error == Error::InvalidResponse);

    constexpr auto own = R"({"id":42,"revision_id":31,"title":"Test score","privacy":2,"user":{"uid":7}})";
    constexpr auto other = R"({"id":42,"revision_id":31,"title":"Test score","privacy":2,"user":{"uid":8}})";
    mock.add(200, other);
    assert(client.downloadOwnScore(42).error == Error::NotOwner);
    assert(mock.sent.back().url.ends_with("/editor/v1/score/info?score_id=42"));
    const std::string archive = "PK\003\004" "synthetic-archive-marker";
    mock.add(200, own); mock.add(200, archive);
    assert(*client.downloadOwnScore(42).value == archive);
    assert(mock.sent.back().url.ends_with("/editor/v1/score/download?score_id=42"));
    mock.add(200, own); mock.add(200, "<html>Error</html>");
    assert(client.downloadOwnScore(42).error == Error::InvalidResponse);

    constexpr auto uploaded = R"({"revision_id":32,"permalink":"https://musescore.com/user/7/scores/42","edit_url":"https://musescore.com/edit/42"})";
    mock.add(200, uploaded);
    assert(client.uploadNewPrivateScore("Test", archive).value->revision == 32);
    assert(mock.sent.back().method == "POST" && mock.sent.back().url.ends_with("/editor/v1/score/upload"));
    assert(field(mock.sent.back(), "privacy") == "2");
    assert(field(mock.sent.back(), "license") == "all-rights-reserved");
    assert(field(mock.sent.back(), "score_data") == archive);
    mock.add(200, own);
    assert(client.updatePrivateScore(42, 30, "Test", archive).error == Error::Conflict);
    assert(mock.sent.back().method == "GET"); // no stale update
    mock.add(200, own); mock.add(409);
    assert(client.updatePrivateScore(42, 31, "Test", archive).error == Error::Conflict);
    assert(mock.sent.back().method == "PUT");
    assert(field(mock.sent.back(), "last_revision_id") == "31");
    assert(field(mock.sent.back(), "score_id") == "42");
    mock.add(200, own); mock.add(200, uploaded);
    assert(client.updatePrivateScore(42, 31, "Test", archive));
    mock.add(200, R"({"id":42,"revision_id":31,"title":"Test score","privacy":0,"user":{"uid":7}})");
    assert(client.updatePrivateScore(42, 31, "Test", archive).error == Error::Rejected);

    mock.add(200, R"({"access_token":"new-access","refresh_token":"new-refresh"})");
    mock.add(200, R"({"id":7,"name":"Test user"})");
    assert(client.refresh());
    assert(mock.sent[mock.sent.size()-2].url.ends_with("/editor/v1/oauth/refresh"));
    assert(field(mock.sent[mock.sent.size()-2], "refresh_token") == "test-refresh");
    assert(mock.sent.back().headers.at("Authorization") == "Bearer new-access");
    const auto count=mock.sent.size();
    assert(client.signOut()==Error::Unconfigured && !client.signedIn());
    assert(mock.sent.size()==count); // no insecure query-token logout
    assert(client.listScores().error==Error::NoSession);
    assert(mock.responses.empty());
    std::cout << "Cloud protocol: configuration, OAuth state, token exchange, login, list, own-score download, private upload, revision conflict, refresh and local logout passed\n";
}
