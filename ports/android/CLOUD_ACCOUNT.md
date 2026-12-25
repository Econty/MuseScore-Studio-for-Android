# Account and cloud file workflow

The Home → Scores → Cloud scores page provides **browser-managed MuseScore.com account access** and the operating-system file picker. It does not claim to sign in to the native editor or automatically synchronize with MuseScore.com.

## Available now

- **Sign in / My scores** opens the official `https://musescore.com/my-scores` in the system browser. Sign in and manage your own cloud scores there. The port does not receive sign-in credentials, browser cookies or OAuth tokens.
- Download your own MSCZ or MSCX file through the browser, return to the application and select **Open a score file…**. A downloaded file is a local copy, not a linked MuseScore.com score. Edit and save it, then use the website to replace the cloud score manually.
- On Android, select an installed document provider (for example, a storage service appearing in the operating-system file picker) to open or save an editable score or save a copy. For an opened writable document, the existing file-save flow writes through its document URI after checking for an external change. Its provider, not this application, is responsible for transfer to the cloud. Providers may be read-only, lack a working connection, or reject in-place writes; keep a local backup.
- On Linux, use the file picker to open or save a copy in an existing synced folder managed by the user's sync client.

No automatic data is sent to MuseScore.com. The account link is opened only when selected. The cloud page never reports a native signed-in state, reads browser storage, downloads scores or uploads any score without the user doing so on the website.

## Native MuseScore.com integration: pending provider support

The GPL desktop source defines an OAuth authorization-code flow in [abstractcloudservice.cpp](../../src/framework/cloud/internal/abstractcloudservice.cpp) and account, score list, download, upload and revision APIs in [musescorecomservice.cpp](../../src/framework/cloud/musescorecom/musescorecomservice.cpp). Its API is a service for the desktop editor, not a verified public third-party API contract. Its current client disables PKCE and includes an access token in request URLs. The open-source license on the editor does not independently authorize use of the hosted service or a desktop application's identity.

A native third-party integration requires confirmation from MuseScore that the port may use its account and personal-score API, including identification/registration requirements, consent/scopes, Android and desktop callback URIs, support for OAuth PKCE/S256 and secure bearer-token transport, rate limits, privacy options, refresh/revocation semantics, and revision-conflict semantics. See the official [service terms](https://musescore.com/legal/terms) and [publishing handbook](https://handbook.musescore.org/file-management/publish-to-musescore.com).

Then implement a non-Qt client with:

1. The approved system-browser authorization flow, random one-use state and PKCE, verified callbacks and app-specific identity. Never request passwords or embed client secrets in an APK.
2. HTTPS-only validated requests and tokens confined to platform secure storage (Android Keystore-backed encrypted storage and desktop secret service), with explicit sign-out and revocation. Never log credentials or put tokens in request URLs.
3. Explicit account state, pagination and offline cached metadata; download explicitly selected own files only, validating size, type and content before opening.
4. Private-by-default opt-in upload, save-as/replace selection, revision checking against last known server revision, durable local backups and a conflict-resolution prompt. Do not silently overwrite remote content or publish a private score.
5. Offline queue with manual retry, cancellation, clear upload progress and per-file status derived from actual server responses. Exercise the API with mock responses before any authorized test account.

## Implemented Qt-free protocol core

[`app/cloud_protocol.h`](app/cloud_protocol.h) now implements the same desktop API routes and the observed data schema, without depending on Qt. [`tests/cloud_protocol.cpp`](tests/cloud_protocol.cpp) exercises request construction, response parsing and session/revision handling through a deterministic mock `Transport`.

| Operation | Desktop service route | Protocol core |
| --- | --- | --- |
| Browser authorization | `https://musescore.com/oauth/authorize` | Approved client registration, exact redirect, one-use state, S256 PKCE parameters |
| Exchange code | `POST /editor/v1/oauth/token` | Approved client identifier, code, redirect, verifier (no embedded secret) |
| Verify account | `GET /editor/v1/me` | Validate account ID/name before showing signed-in state |
| List own scores | `GET /editor/v2/collection/scores` | Upstream pagination parameters and response metadata |
| Check ownership/revision | `GET /editor/v1/score/info` | Match requested ID and current account; expose revision and privacy |
| Download own score | `GET /editor/v1/score/download` | Ownership gate, bounded response and MSCZ ZIP signature; caller must fully validate archive before opening |
| New private score | `POST /editor/v1/score/upload` | Desktop multipart score_data, title, privacy=2, license=all-rights-reserved |
| Replace private score | `PUT /editor/v1/score/upload` | Ownership, privacy and revision check, desktop score_id and last_revision_id multipart fields, conflict handling |
| Refresh | `POST /editor/v1/oauth/refresh` | Desktop refresh_token multipart, re-check account with /me |
| Logout | `/editor/v1/oauth/logout` | Local logout always; safe POST revocation only if confirmed by provider |

The API origin is fixed to `https://desktop.musescore.com`. No endpoint is contacted by this protocol until an injected transport is supplied and its configuration explicitly confirms provider authorization, PKCE S256 and Authorization Bearer support. There is no production transport, account registration or embedded secret in the port. The desktop's GET logout and query-string token authentication are **not copied**; the safe alternatives require provider compatibility. The secure POST revocation route is conditional, not known to be supported. The platform adapter is responsible for generating cryptographically random state/verifier and S256 challenge, enforcing short authorization lifetime and exact callback origin/path, rejecting duplicate or malformed callback parameters, implementing HTTPS with certificate verification, rejecting redirects, limiting transfer size/time, excluding secrets from logging, and handling multipart and form encoding. It must use Android Keystore-backed or desktop secure storage for any persisted token, not plain files. The core currently retains tokens only in memory, does not expose them through diagnostics, and clears local session on sign-out.

The browser account UI remains the available end-user workflow; a passing mock protocol test is not a live account or synchronization test. The existing system document picker and in-place save guard are independent. Native OAuth, production transport, secure persistence, cloud score cache, background synchronization and service authorization remain open checklist items.

## Verification

Run `python3 ports/android/tests/cloud_workflow.py` to check the native action wiring, fixed official URL and absence of automatic account/network calls from this page. This source-level check is not end-to-end evidence. Run the offline C++ protocol tests on Linux:

```sh
cmake --build build-linux --target android_cloud_protocol_test
build-linux/app/android_cloud_protocol_test
```

They can also run independently of the renderer with `c++ -std=c++20 -Wall -Wextra -Werror -Isrc/framework ports/android/tests/cloud_protocol.cpp -o /tmp/cloud-protocol-test && /tmp/cloud-protocol-test`. No live score/account requests are sent.

Manual Linux/Android acceptance:
1. Start an unchanged app profile; Home → Scores shows New & recent, Cloud scores, and Library. The Cloud page clearly distinguishes browser sign-in from native integration.
2. Without signing in, tap **Sign in / My scores** to confirm the system browser opens the official account page. Return without entering any account data.
3. Open a disposable score via the cloud page's file picker and edit it. Switch back to Home → Cloud scores and save a copy. Reopen the copy; confirm edits and original-file integrity.
4. On Android repeat with a test document in an installed writable provider and then a read-only/offline provider. Save or cancellation must not mark failed changes as committed. Verify with the provider's own sync status.
5. Verify tab and button hit targets, scrolling and labels in English and Russian at wide and narrow widths.
