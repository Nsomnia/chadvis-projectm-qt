# Suno API Canonical Endpoint Inventory

**Status:** canonical API-spec master; consolidated 2026-09-24, last corrected 2026-10-05
**Scope:** Suno web auth, Studio API, library/feed, generation, media processing,
account and social surfaces, capture-backed contracts

**Evidence baseline** (full ranking in §1.2):

- 2026-09-24 Burp export + 2026-08-25 Burp corpus, including the 13-item
  `auth.suno.com` export.
- 2026-09-22 sanitized OAuth recon, 2026-09-23 browser HAR, 2026-09-28/30
  sanitized recon.
- **2026-11-05/06 signed-in full-API HAR** (§4.10) — top of the ladder for the
  Studio mutation set, upload→stem→persona, and the `video_gen` image family.
- **2026-11-06 persona/voice HAR** (§4.11) — voice verification,
  Listen-for-Credits, cover-art image ids.
- **2026-11-26 mobile-app HAR** (§4.13) — the only app-shaped corpus: App
  Attest generation gate, lyrics generation, `queue/start`, `clips/clip_roots`,
  playlist sync tokens, `visual/*` (with a 200 body for `visual/models`).

> **Unofficial and reverse-engineered.** Suno does not publish this API as a
> supported public API. This inventory records behavior observed from the
> production web application, sanitized request recon, and static/endpoint
> scans. A listed route is not an endorsement, availability guarantee, or
> permission to bypass access controls. Use only accounts and actions you are
> authorized to use, and accept that private interfaces can change without
> notice.

> **Canonical-source rule:** this file is the sole API-spec master for this
> repository. Where it conflicts with older topic prose, scans, implementation
> comments, code constants, or any other document, this file wins. It records
> **directly captured** contracts only. `[LEAD]` and `[VERIFY]` rows are not
> contracts and do not live here; they are research and capture planning
> material in [`OBSERVED-LEADS.md`](OBSERVED-LEADS.md).

## Document map

This file owns evidence labels, precedence, hosts, request/response conventions,
the route catalog, capture-backed contracts, status/limit semantics, runtime
notes, capture methodology (§1.5), the deliberately-excluded surfaces (§5.10),
and the captured credential and Clerk-instance shapes (§3.3, §3.4).

Other owners: [`OBSERVED-LEADS.md`](OBSERVED-LEADS.md) holds every
`[LEAD]`/`[VERIFY]` observation; [`THIRD-PARTY-IMPLEMENTATIONS.md`](THIRD-PARTY-IMPLEMENTATIONS.md)
holds other clients' claims and the hosts that are **not** allowlist candidates;
[`OAUTH_REDIRECT_ANALYSIS.md`](OAUTH_REDIRECT_ANALYSIS.md) holds the Google web
sequence, Clerk cookie families and the binding native-callback gate;
[`raw/README.md`](raw/README.md) holds provenance, hashes and retention. The
operational runbook is [`../integration/SUNO.md`](../integration/SUNO.md).

## 1. Evidence, precedence, and conflicts

### 1.1 Confidence labels

| Label | Meaning | Permitted use |
|---|---|---|
| `[T1]` | Directly present in a cited request/response capture, with secrets redacted. For the 2026-09-22 OAuth recon, request presence only is T1. | Historical contract, subject to drift and client-side defensive parsing. |
| `[LEAD]` | Found in a JS/HTML scan, raw endpoint dump, old inventory, reconstructed path, prose without a direct capture, or another client's source. An unlabeled old row is always a lead. | Research and capture planning only. |
| `[VERIFY]` | Sources conflict, or one part of the route contract is not captured. | Do not call until a new capture resolves it. |

`[LEAD]` and `[VERIFY]` rows live in [`OBSERVED-LEADS.md`](OBSERVED-LEADS.md);
neither label can justify an implementation. Conflicting `[VERIFY]` subjects are
tracked in [Appendix A](#appendix-a--explicit-conflict-register).

Catalog notation:

- A trailing `?` on a method, such as `GET?`, means the method came from prose
  or reconstruction rather than a direct capture.
- `Bearer?` means a bearer is plausible for a Studio route but the individual
  route's auth requirement was not directly established.
- `Clerk cookies` means only the Clerk cookie names listed in
  [`OAUTH_REDIRECT_ANALYSIS.md`](OAUTH_REDIRECT_ANALYSIS.md) are relevant.
  Analytics and advertising cookies are not authentication inputs.
- `GET/POST` means both methods were directly captured; it does not mean other
  methods are impossible.
- Path spellings, trailing slashes, query-key names, and body-field names are
  significant. Do not silently normalize them from a scan.

### 1.2 Precedence

1. **2026-09-24 Burp export** — strongest for every contract it holds. The
   directory says `sept-09-2026` but timestamps read 2026-09-24; date from
   timestamps. The base64 XML is **not sanitized** and stays outside the repo.
2. **`raw/sanitized-recon-2026-09-22.json`** — strongest for the Google OAuth
   web-request sequence. Request-only: no status or body semantics.
3. **2026-08-25 Burp exports** — govern feed, generation, billing, project and
   media-analysis behaviour 2026-09-24 did not re-observe. Its `auth.suno.com`
   export is strongest for the Clerk contracts: bearer/refresh/handshake shapes,
   `sign_ins` fields, the captcha-gated `verify` heartbeat, `/v1/environment`
   facts, and the two Suno Google legs with 302s. Hash in
   [`raw/README.md`](raw/README.md); no loopback callback captured.
4. **2026-09-23 browser HAR** — web/Studio traffic and the progressive
   `media_urls` observations.
5. **2026-09-28/30 sanitized recon** — governs only what it **directly
   captured**: the `/api/c/check` body (§5.4), the 40-entry `media_urls[]`
   observation (§5.3), recovered write schemas (§5.9), flag/gating counts (§7),
   and the probe verdicts (§1.5). Bundle strings are `[LEAD]`, and a bundle-read
   host name is `[LEAD]` even though the string looks like a contract.
6. **Commit `678be76` and the endpoint map** are implementation references, not
   evidence against a newer capture.
7. **Raw scans, decoded bundles, old prose** supply `[LEAD]` inventory only.
   SDK folklore, constructed media paths and client flags cannot promote a route
   above `[LEAD]`.
8. **Another client's source is `[LEAD]` in both directions.** Their live traffic
   is *their* corpus on *their* date: it can neither promote a row into this file
   nor demote one out of it, including where our local bytes are unverifiable
   ([`raw/README.md`](raw/README.md)). Agreement is not a stronger grade,
   disagreement not a weaker one. A third-party claim may only add a `[LEAD]`
   capture target, add an Appendix A row, or be recorded as a design reference
   ([`THIRD-PARTY-IMPLEMENTATIONS.md`](THIRD-PARTY-IMPLEMENTATIONS.md)).
9. **2026-11-26 mobile-app HAR** — governs the **app-shaped variant** of its
   routes (§4.13). Our own capture of the iOS client (`Suno/534`, header
   `iOS 1.98.0-534`) on the owner's session, so `[T1]`. A variant, never a
   correction: the app keeps the `/api` prefix on `studio-api-prod.suno.com`
   instead of `suno.com/a/api`, omits trailing slashes, and gates generation on
   Apple App Attest. Both spellings answered `200` in their own capture, so
   neither is normalized into the other (§2.2) and no constant in
   `src/suno/SunoEndpoints.hpp` is re-spelled.

### 1.3 Implementation status — a separate axis from evidence

Route catalog tables carry an `Implemented` column with exactly three values:

| Value | Meaning |
|---|---|
| `wired` | The route constant exists **and** is referenced from `src/`. |
| `declared-unused` | The constant exists in `src/suno/SunoEndpoints.hpp` but has zero references in `src/`. |
| `not-in-code` | No constant exists; the row is documented from a capture only. |

> **`[T1]` means "directly captured", not "shipped."** Evidence and
> implementation are **independent axes**. A route can be `[T1]` and
> `declared-unused` (captured, constant present, deliberately not called), or
> `[T1]` and `not-in-code` (captured, nothing in code yet), or `[T1]` and `wired`.
> Conflating the two axes is the specific error this column exists to prevent:
> an `[LEAD]` row cannot become a contract by being wired, and a `[T1]` row does
> not become implemented by being captured. Do not read `declared-unused` as
> "unsupported," and do not read `wired` as "verified."

Reachability is a third axis, not this column. The eleven library/playlist
mutation routes (`set_visibility`, `update_feedback_state`, `toggle_remixes`,
`toggle_show_remixes`, `share/link`, `playlist/set_metadata`,
`playlist/update_clips`, the three `v2/.../tracks/*` routes,
`v2/.../cover-image`) are sent from `SunoLibraryMutations.cpp`, so they are
`wired` but **runtime-unreachable** from QML today — T0011 owns that half.
`wired` never means a user can trigger the route.

`/gen/{id}/convert_wav/`, `/gen/{id}/wav_file/`, `/v1/orchestrator/chat` and
`/v1/orchestrator/history` have constants but no row here: they are `[LEAD]`, and
the `[LEAD]` inventory lives in [`OBSERVED-LEADS.md`](OBSERVED-LEADS.md).

Audit method and boundaries:

- Audit surface: the constant set in `src/suno/SunoEndpoints.hpp` (77 at the
  2026-09-26 audit: 12 referenced, 65 not). A comment reference does not count.
- The three Clerk routes (`GET /v1/client`,
  `POST /v1/client/sessions/{sid}/touch`, `.../tokens`) are built in
  `src/suno/auth/ClerkAuthClient.cpp` from `AUTH_BASE`, since Clerk constants
  live outside `SunoEndpoints.hpp`; a path built and dispatched from a source
  file counts as `wired`. `tokens` was wired 2026-10-17 first, `touch` as the
  shape/protocol fallback (`TOUCH-TOKENS-SHAPES.md`).
- `wired` does not mean a captured variant is implemented: as of 2026-09-28 they
  send **no** `__clerk_api_version`/`_clerk_js_version` keys and hardcode
  `intent=focus` (the **2026-09-24** variant), while 2026-08-25 observed version
  keys and an empty body. Both `[T1]` (§3.1, §5.1); the master picks neither.
- Inline host enforcement against a literal (the playback host check in
  `src/suno/SunoDownloader.cpp`) is invisible to this column.
- Re-run the audit before trusting these values; they describe this tree on
  2026-09-26.

### 1.4 Current client implementation boundary

Capture-backed service boundaries today: same-host Clerk refresh,
`/api/feed/v3`, account/billing reads, Explore, notifications, media-backed
download/playback, and the three-leg `.m4a` upload transport. Generation
submission stays disabled (no CAPTCHA token flow, no durable processing
contract). B-Side/Orpheus, WAV conversion, constructed media and bundle-only
routes stay disabled regardless of UI flags. Runbook:
[`../integration/SUNO.md`](../integration/SUNO.md).

**The 2026-11-26 app capture closes the generation gate, it does not open it.**
The mobile client submits `POST /api/generate/v2` with Apple App Attest headers
(`Suno-AppAttest-Platform/-Assertion/-Nonce/-Key-Id`) against a nonce from
`POST /api/device_attestation/nonce` (§5.16). Attestation is hardware-backed and
registered against that app's bundle id, so a desktop client cannot produce an
assertion at all. Never work around it. The web gate remains the `/c/check`
captcha decision; neither gate lifts the other.

**The media boundary is a decrypt step, not a refusal.** Until 2026-10-22 the
client selected only `content_type == "mp3"` from `audiopipe.suno.ai`, while the
corpora held `m4a-opus` on the CloudFront progressive origin in **40 of 40**
entries (§5.3) and the synced library held **2140 of 2140** in that shape — the
filter rejected everything ever observed. Two accounts disagree on the default
form (§5.3), so both forms are real and neither is the answer alone.

The 2026-10-22 capture settled it: the progressive body is **encrypted**, the
`encoding` field marks it, a content-rights call returns the key, and the body
decrypts to plain `audio/mp4` (§4.9, §5.3). The work is a license-and-decrypt
step, not a wider predicate.

**Withdrawn rule.** "Widening the accepted set requires capture evidence" is no
longer a blocker: implement a media form when the code verifies the answer at
runtime and refuses on failed verification (`AGENTS.md`, "Do not"). A wrong file
must not happen; a refusal with a reason is a legitimate outcome.

**The download-*preparation* family is still `[LEAD]`.** A preparation call
returning a short-lived signed URL separate from the playback array is
registered in [`OBSERVED-LEADS.md`](OBSERVED-LEADS.md) §4.6 and discussed in
[`THIRD-PARTY-IMPLEMENTATIONS.md`](THIRD-PARTY-IMPLEMENTATIONS.md). The
2026-10-22 capture shows a `media_urls[]` entry is fetchable and decryptable —
not that no other media source exists. It may yet be the lossless, paid-tier
path; nothing may depend on it before capture.

### 1.5 Capture methodology — probe verdicts, and three shapes the server manufactures

The 2026-09-28/30 recon added a method the earlier corpora lacked: probing routes
and **reading server validation errors as schema evidence**. It has three silent
traps — each produces output shaped exactly like a captured contract and wrong
anyway.

**Validation-error recovery is legitimate; the error's own shape is not.** An
empty body against a write route returns `422` with required field names, types
and full enum members — that is how §5.9 was recovered, and it is `[T1]`-grade.
But:

- **The `loc` chain is fabricated.** A probe reports
  `loc=['body','spec','is_public']`, yet a nested `{"spec":{...}}` body still
  fails *Field required* while the **flat** `{"is_public": …}` validates. Read
  every recovered write schema as flat; never rebuild a payload by walking `loc`.
- **`detail` is a string holding a Python `repr()`**, not the RFC 9457 array the
  name implies, so it breaks any structured parser.

**Route registration must be judged by `x-matched-path` equalling the requested
path, never by status.** The platform returns `x-matched-path: /` for many
paths that do not exist, because they fall through to the root layout and render
the homepage with a **`200`**. A naive `200 → EXISTS` rule marks nonexistent
staff paths as live. A 404 is not the only dead answer either: the verdict
vocabulary observed is

| Probe result | Verdict | What it establishes |
|---|---|---|
| `401` unauthenticated | existence only | A handler is registered. **No request and no response body was seen**, so this is exactly the `[LEAD]` definition reached by a better oracle — never promoted to `[T1]`. |
| `404` **with** a JSON body | route registered, resource missing | The *resource* handler answered `{"detail": "…"}`. The route is live. |
| `404` with `text/html` | route not registered | A genuine absence. |
| `405` on `GET`/`OPTIONS` | registered, POST-only | Existence, no contract. |

**Four routes first recorded as dead were `{param}` path-template artifacts** of
the prober's own list and were reclassified live on re-probe. A naive 404 is weak
evidence — the same lesson §6.2 states for client-side routes.

**Host enumeration is not a name pattern.** `studio-api-beta`, `-dev`,
`-preview`, `-canary` and bare `studio-api` do not resolve. Staging is the only
live non-production tier and answers **unauthenticated** — a disclosure for the
responsible-disclosure record, not a client configuration.

## 2. Base URLs and request conventions

### 2.1 Hosts

| Host | Role | Evidence |
|---|---|---|
| `https://suno.com` (base `/a/api`) | Web application and OAuth final destination, and **the client's API base since T0336**. Serves `feed/v3`, `unified/*`, `notification/v3`, and the mutation set. | `[T1]` Burp/HAR/recon; browser HAR 2026-10-24; route-probe 2026-10-26 |
| `https://auth.suno.com` | Current Clerk host; catalog auth paths are host-relative. | `[T1]` 2026-08-25 and 2026-09-24 Burp; 2026-09-22 recon |
| `https://studio-api-prod.suno.com` | Live alias of the Studio API; byte-identical 200s to the new base for routes probed 2026-10-26. Kept in code as a captured host, not used by `API_BASE`. | `[T1]` 2026-08-25 and 2026-09-24 Burp; 2026-09-23 HAR |
| `https://suno-uploads.s3.amazonaws.com` | Temporary direct multipart upload target returned by the audio-upload initializer. | `[T1]` 2026-09-24 request/response |
| `https://cdn1.suno.ai`, `https://cdn2.suno.ai` | Captured image asset hosts. | `[T1]` response fields and direct requests, 2026-09-24 |
| `https://d2lwuy8qc234o3.cloudfront.net` | Captured progressive-media host, and the **only** host observed for `media_urls[]` in the 2026-09-30 recon (40 of 40 entries). | `[T1]` response values in captured clip objects (2026-09-24); sole observed progressive host (2026-09-30) |
| `https://audiopipe.suno.ai` | Captured streaming-audio host. **Zero** occurrences as a captured response value in the 2026-09-30 recon. | `[T1]` response values in 2026-09-24 clip objects — a **different corpus** from the recon; see section 5.3 |
| `https://studio-api.prod.suno.com` | Alternate host observed only in returned media fields, including the forbidden sentinel; not an API base. | `[T1]` response value only |
| `https://suno-ai--orpheus-prod-web.modal.run` | Claimed Orpheus service. | `[LEAD]`; no reviewed Orpheus request/response contract |
| `https://clerk.suno.com` | Prototype-era/legacy Clerk host. | `[LEAD]`; not the canonical current web host |
| `https://studio-api.sky.suno.com` | Alternate/staging name found in scans. | `[LEAD]`; do not substitute for the captured production host |

This table is a **contract-host allowlist**, not a log of every corpus host.
Asset, telemetry, analytics and health-check hosts — `cdn-o.suno.com`,
`goto.suno.com`, `s.prod.suno.com`, `statusz.suno.ai`, the hCaptcha hosts, and
`m-stratovibe.prod.suno.com` — are deliberately **absent**: none carries a
promoted contract. Provenance is in [`raw/README.md`](raw/README.md). Never add a
host here without a captured contract for it.

**Named trap — the CloudFront domains in the bundle corpus are not media.**
`d3uc069fcn7uxw`, `d20xtzwzcl0ceb`, `d2lb3d8e434rsy` and `dn3ebm5xp8ng9` are
Datadog RUM browser-agent `intakeOrigins` sitting beside
`www.datadoghq-browser-agent.com` and `http://localhost`. They carry no Suno
bytes. The one CloudFront host we *do* hold as `[T1]`, `d2lwuy8qc234o3`, appears
**zero** times in that corpus — a bundle host that looks right is not a captured
one.

Naming a captcha provider in §3.4 does **not** add a captcha host, widget or
challenge endpoint here. A sitekey is a public embed value, not an API contract.

All Studio routes here are host-relative paths starting `/api/`, e.g.
`https://studio-api-prod.suno.com/api/feed/v3`. Scan artifacts like
`/marketplace/api/...` are frontend-prefix contamination: normalize to `/api/...`
while preserving the rest of the path and any trailing slash.

### 2.2 Studio request conventions

- Auth is normally `Authorization: Bearer {suno_api_jwt}`.
- Captured Studio requests also sent `Device-Id`, `Browser-Token`, `Origin`,
  `Referer`, browser `User-Agent`. The subset is route/capture-specific; no
  route requires every header.
- `Device-Id` was UUID-shaped, `Browser-Token` a timestamp-shaped JSON value.
  Neither is reproduced here.
- Cross-origin families were preceded by `OPTIONS` preflights. Native clients
  gain no CORS behaviour, but cookie-jar and header handling still need
  capture-backed testing.
- JSON, form encoding and multipart are not interchangeable: feed and the audio
  upload pair use JSON, Clerk session POSTs form encoding, the returned storage
  URL a direct multipart upload. Elsewhere use only a captured content type.
- The storage upload uses the initializer's temporary URL and policy fields, not
  the Suno bearer. Treat them as short-lived secrets: never log, persist or
  construct them.
- IDs are opaque — never substitute one for another on text form alone.
- Never add or remove a trailing slash; both forms occur and the difference can
  be meaningful.
- Never infer fields from JS names, UI labels or old prose. Only captured field
  names belong in a request contract.

### 2.3 Response handling

- Parse defensively: any field may be absent, null, empty or added later.
- Distinguish an empty string from a missing field; captured generation clips
  start with empty media URL strings while processing.
- Never log bearer tokens, Clerk cookies, OAuth state/code values, user IDs,
  emails or complete media URLs that identify private content.
- The 2026-09-22 recon is request-only: no status, redirect, body or cookie
  behaviour is established for that run.

## 3. Authentication and OAuth

Clerk cookie families, the captured Google web-flow request table and the
binding native-callback gate are owned by
[`OAUTH_REDIRECT_ANALYSIS.md`](OAUTH_REDIRECT_ANALYSIS.md) and are not duplicated
here. That file is the only place a native-callback requirement may be stated.

### 3.1 Canonical bearer acquisition and session-token routes

1. `GET /v1/client` on the Clerk host with the captured cookie context.
   2026-09-24 sent no query keys, 2026-08-25 version keys; both `[T1]`
   point-in-time variants.
2. Read the session id from `response.last_active_session_id` and the bearer from
   the matching `response.sessions[].last_active_token.jwt`. Never assume array
   position. `[T1]`
   In 2026-08-25 all four identifiers — envelope `last_active_session_id`,
   `sessions[0].id`, the token's `sid` claim, and the `touch` `{sid}` segment —
   were identical. One capture, one session: that does not prove it holds for
   multi-session accounts. The envelope stays the selector
   ([conflict register](#appendix-a--explicit-conflict-register)).
3. Use that bearer as `Authorization: Bearer {jwt}` for Studio calls. `[T1]`
4. `POST /v1/client/sessions/{sid}/touch` — 2026-09-24 sent no query keys and
   form body `intent=focus`, 200 carrying `client` and `response` envelopes;
   2026-08-25 sent version query keys with an empty body. Both `[T1]` variants;
   never synthesize a hybrid or pick one as universally required.
5. `POST /v1/client/sessions/{sid}/tokens` — 2026-09-24 sent no query keys and an
   empty body, 200 returning a top-level `jwt`. `[T1]`

`POST /v1/client/sessions/{sid}/tokens/api` remains unobserved. Since both
`tokens` and `touch` are captured, neither universally replaces the other;
preference, fallback order and requiredness stay `[VERIFY]`. The
prototype-era `clerk.suno.com` client-suffix route is not part of the flow.

### 3.2 Captured auth and OAuth route catalog

All rows here are `[T1]`. Every `[LEAD]` and `[VERIFY]` auth row is in
[`OBSERVED-LEADS.md`](OBSERVED-LEADS.md); the method/purpose conflicts among
them remain recorded in [Appendix A](#appendix-a--explicit-conflict-register).

| Method | Path | Auth | Purpose | Evidence | Implemented |
|---|---|---|---|---|---|
| GET | `/v1/client` | Clerk cookies | Fetch client/session state and initial bearer | `[T1]` Burp 2026-08-25 and 2026-09-24 | wired |
| POST | `/v1/client/sessions/{sid}/touch` | Clerk cookies | Touch active session and obtain a fresh bearer from client/session envelopes | `[T1]` Burp 2026-08-25 and 2026-09-24; request variants coexist | wired |
| POST | `/v1/client/sessions/{sid}/tokens` | Clerk cookies | Mint/return a session bearer as top-level `jwt` | `[T1]` Burp 2026-09-24 | wired (tokens-first, touch fallback, 2026-10-17) |
| POST | `/v1/client/sign_ins` | Clerk/browser context | Begin Clerk sign-in attempt; the captured form carries a `redirect_url` naming a Suno-owned SSO completion path | `[T1]` request-only recon 2026-09-22; form flow also in Burp 2026-08-25 | not-in-code |
| GET | `/social/login/google-oauth2/` | Browser/Clerk context | Provider redirect initiation; captured 302 to the provider, `Set-Cookie: sessionid` (HttpOnly, `SameSite=None`, Secure) | `[T1]` request-only recon 2026-09-22; Burp 2026-08-25 request/response | not-in-code |
| GET | `/social/complete/google-oauth2/` | Provider callback context | Suno-owned Google callback; captured 302 to the captured `next` target, sets a Clerk `__client` cookie | `[T1]` request-only recon 2026-09-22; Burp 2026-08-25 request/response | not-in-code |
| GET | `/v1/client/handshake` | Clerk cookies | Browser cookie/session handshake; takes an absolute `redirect_url` and 302-redirects to it with a one-shot `__clerk_handshake` query value | `[T1]` Burp 2026-08-25 | not-in-code |
| POST | `/v1/client/verify` | Clerk cookies | Captcha-gated Clerk session heartbeat/keepalive; 204 No Content every observed time | `[T1]` Burp 2026-08-25, 5 items | not-in-code |
| GET | `/v1/environment` | Clerk/public instance context | Clerk instance/environment configuration | `[T1]` Burp 2026-08-25 | not-in-code |

`POST /v1/client/sessions/{sid}/tokens` has been `[T1]` and `wired` since
2026-10-17 (tokens-first, `touch` fallback); before that it was the intended
`not-in-code` case for §1.3.

**`sign_ins` form contract — `[T1]`.** The 2026-08-25 capture recorded a
form-encoded body with fields, in order, `strategy` (`oauth_google`),
`redirect_url` (a `suno.com` SSO completion path), and
`action_complete_redirect_url` (the post-handshake target with the handshake
value in a query parameter). No value is reproduced here. **Field contract
only**: the completion route named by `redirect_url` was never itself exchanged
and stays `[LEAD]` in [`OBSERVED-LEADS.md`](OBSERVED-LEADS.md). Do not assume
those are the only legal values for other providers.

**The app's silent Google sign-in — `[T1]` 2026-11-26.** The mobile client posts
the same route as `application/x-www-form-urlencoded` with a **two-field** body,
`strategy=google_one_tap` and `token` (a Google ID token). It does not contradict
the web flow: that one completes a redirect, this one hands Clerk an
already-issued identity token. The `200` returned the ordinary
`sign_in_attempt` envelope (`status: "complete"`, `created_session_id`,
`is_new_user`) and set `__client`, `__client_uat` and `sessionid` — the only
captured completion of this kind.

What it does not establish: the ID token was minted for the **app's own** Google
client (`azp` names an `…apps.googleusercontent.com` iOS client), so a desktop
cannot obtain one, and nothing says a token from another client is accepted. A
Google ID token is still not a Studio bearer; none may enter `SunoClient`.

**`verify` is not `/v1/verify`.** `POST /v1/client/verify` is `[T1]`;
`/v1/verify` is separate, unobserved, and has its own conflict row and `[VERIFY]`
lead. Never merge or alias them.

**Stale lead row.** The `/v1/client/verify` row in
[`OBSERVED-LEADS.md`](OBSERVED-LEADS.md) is superseded and should be dropped by
its owner; this master wins on conflict, so nothing here waits on it.

### 3.3 Captured Clerk credential shapes — `[T1]`

The 2026-08-25 export makes three credentials observable. Record **shapes, claim
names and lifetimes only** — no token, `secret`, `jti`/`jit`, `client_id`,
`user_id`, session id, email or handle is reproduced here, and none may be
logged, persisted or reconstructed from these names.

| Credential | Where it appears | Observed shape | Observed lifetime |
|---|---|---|---|
| Access token | `Authorization: Bearer` on Studio calls; `sessions[].last_active_token.jwt` in the `/v1/client` envelope | RS256, JOSE `kid: suno-api-rs256-key-1`; the JOSE header additionally carried an `x-ably-token` key | **Exactly 3600 s** (`exp - iat`, one sample) |
| Refresh token | A separate credential inside the `__client` cookie — not the `__session` access cookie | RS256, same `kid`; carries a `suno.com/claims/token_type` of `refresh`, a `suno.com/claims/client_id`, `iss`, `exp`, and a `secret` claim that is the actual bearer material | **≈ 1 year**, matching the observed `Set-Cookie` `Max-Age=31536000` |
| Handshake nonce | The `__clerk_handshake` query value appended to the handshake `redirect_url`, and the `Max-Age=0` cookie of the same name | RS256; `suno.com/claims/token_type` of `handshake`, `iss`, plus a `handshake` **array whose entries are literal `Set-Cookie` directive strings** | One-shot (`Max-Age=0`) |

Access-token claim names as observed: standard `aud` (`suno-api`), `azp`
(`https://suno.com`), `iss` (`https://auth.suno.com`), `sub`, `sid`, `iat`,
`exp`; namespaced `suno.com/claims/token_type`, `suno.com/claims/user_id`,
`suno.com/claims/email`, `https://suno.ai/claims/clerk_id`,
`https://suno.ai/claims/email`; device/session `suno/did` (numeric),
`suno/handle`, `suno/user_id`, `suno/username`, `suno/joined`; entitlement
`plan`, `jit`, `fva`. One capture's claim set, not a closed schema: never reject
an unknown claim, never require one beyond what the client reads.

`__client_uat` is a separate **non-secret** instance-keyed companion cookie
(`Domain=suno.com`, `Max-Age=31536000`) carrying session-presence metadata. It
is not a credential and never substitutes for the `__client` refresh credential;
suffixes are owned by
[`OAUTH_REDIRECT_ANALYSIS.md`](OAUTH_REDIRECT_ANALYSIS.md).

**What the handshake is — `[T1]`.** `GET /v1/client/handshake` takes an absolute
`redirect_url` and answers 302 with a `Location` carrying that URL plus the
handshake nonce. The nonce's `handshake` array is the sanctioned way to exchange
a refresh credential for a session credential: literal cookie directives that
clear `__session` and `__clerk_handshake` and set `__client_uat` to `0`. Observed
query keys: `redirect_url`, `__clerk_api_version`, `suffixed_cookies`,
`__clerk_hs_reason` (`client-uat-but-no-session-token`), `format=nonce`.

**What it does not establish.** Not that a non-`suno.com` `redirect_url` — in
particular a `http://127.0.0.1:<port>` loopback target — is accepted; both
observed values were `https://suno.com/…`. Whether Clerk honours an arbitrary
`redirect_url` is the single open question, owned by
[`OAUTH_REDIRECT_ANALYSIS.md`](OAUTH_REDIRECT_ANALYSIS.md). **This section is not
that gate and does not relax it.** Never hand-roll the handshake, synthesize a
`Set-Cookie` array, or construct a nonce.

The measured 3600 s lifetime confirms the sub-hour proactive-refresh window is
proportionate; it establishes no refresh cadence, route preference or server
renewal policy. `tokens` vs `touch` remains `[VERIFY]` (§3.1,
[conflict register](#appendix-a--explicit-conflict-register)).

### 3.4 Captured Clerk instance and captcha configuration — `[T1]`

`GET /v1/environment` (14 KB JSON) is `[T1]` and `not-in-code`. Only the fields
below are recorded. Other top-level keys in the response — `user_settings`,
`commerce_settings`, `fraud_settings`, `api_keys_settings`, `maintenance_mode`,
`organization_settings` — are named only; contents deliberately not reproduced.

| Field | Observed value | Notes |
|---|---|---|
| `auth_config.single_session_mode` | `true` | One session at a time, which is why the session-selector corroboration in section 3.1 is single-session by construction. |
| `auth_config.identification_strategies` | `oauth_apple`, `oauth_discord`, `oauth_facebook`, `oauth_google`, `oauth_microsoft`, `oauth_token_apple`, `phone_number` | **Six social providers are enabled server-side, not only Google.** |
| `auth_config.first_factors` | `phone_code` | Distinct from the identification strategy list; do not conflate the two arrays. |
| `auth_config.second_factors` | `[]` | Empty in this capture; not a universal statement. |
| `auth_config.preferred_sign_in_strategy` | `otp` | |
| `auth_config.password` / `auth_config.phone_number` / `auth_config.username` | `on` / `on` / `off` | Username sign-in is off. |
| `display_config.google_one_tap_client_id` | present | **Equal to the `client_id` sent to Google** in the captured `/social/login/google-oauth2/` redirect. Agreement is the recorded fact; the value is an OAuth client identifier and is never reproduced here. |

**Two separate captcha systems — `[T1]`.** The Clerk auth captcha and the
`suno.com` web sign-in UI captcha are **different providers guarding different
things**, and the generation captcha is a third, separately governed surface.
They are not two names for one challenge and must never be conflated.

| Guard | Provider | Evidence |
|---|---|---|
| Clerk authentication — the `/v1/client/verify` heartbeat (section 5.1) | **Cloudflare Turnstile** | `display_config` reported `captcha_provider: turnstile`, `captcha_heartbeat: true`, and `captcha_widget_type: smart`. The `captcha_token` values on the wire had Turnstile's `1.<payload>.<hash>` shape, which independently rules out hCaptcha for this route. |
| The `suno.com` web sign-in and session-recovery **UI** | **hCaptcha** | The 2026-09-22 sanitized recon records `POST`/`OPTIONS` to `api.hcaptcha.com/getcaptcha/…` on those pages. A separate provider, on a different surface, with a different token shape. |
| Generation — `POST /api/c/check` (section 5.4) | **Cloudflare Turnstile, version `2`.** `[T1]` | 2026-09-30 recon **captured the body**: `{"ctype":"generation"}` → `200` `{"required": <bool>, "captcha_version": 2}`. The provider follows the server's `captcha_version` map (`1` = hCaptcha, `2` = Turnstile), so this is an observed response contract, not a bundle inference. Client constants `TURNSTILE_GENERATION_CAPTCHA_VERSION = 2` and `HCAPTCHA_GENERATION_CAPTCHA_VERSION = 1` agree but stay `[LEAD]` alone; `FORCE_ENABLE_CAPTCHA = false` is a bundle default, `[LEAD]`. Uncaptured: sitekey, token lifetime, widget mode, token format. **`required` is per-account, not universal** — the one captured call returned `required: false`, which records what *that* account was told (`false` most simply means above a trust threshold), guarantees nothing for another account or a later call, and is **not authorization to solve a challenge**; automating a captcha is a human's ToS decision, never an inference from a `false`. |

The two Turnstile sitekeys below are the only secret-shaped values this document
may carry: Cloudflare sitekeys are public by design, embedded in every page that
uses them, and grant no access. Recording them is what makes the contract usable.

```text
display_config.captcha_provider             = "turnstile"
display_config.captcha_heartbeat            = true
display_config.captcha_widget_type          = "smart"
display_config.captcha_public_key           = "0x4AAAAAAAWXJGBD7bONzLBd"
display_config.captcha_public_key_invisible = "0x4AAAAAAAFV93qQdS0ycilX"
display_config.captcha_oauth_bypass         = []
```

`captcha_oauth_bypass` was empty. The `/v1/client` envelope also carries
`captcha_bypass` (`false`), an independent captcha-requirement signal beside the
`display_config` values, and `cookie_expires_at` (epoch ms, equal to the access
token's `exp` × 1000). **Infer nothing about `captcha_bypass` beyond its name**;
treat `cookie_expires_at` as advisory metadata, not a session lifetime.

A client must not solve or replay a Turnstile token, must not send one from
either route to the other, and must not treat either sitekey as an API
credential.

## 4. Captured route catalog

Every row in this section is `[T1]`. All `[LEAD]` and `[VERIFY]` rows were
extracted to [`OBSERVED-LEADS.md`](OBSERVED-LEADS.md) on 2026-09-26 without
change to their evidence status. `Implemented` is section 1.3's axis and is
independent of the evidence label.

### 4.1 Billing and account commerce

| Method | Path | Auth | Purpose | Evidence | Implemented |
|---|---|---|---|---|---|
| GET | `/api/billing/info/` | Bearer | Current billing/credit/account information | `[T1]` Burp 2026-08-25 | wired |
| GET | `/api/billing/usage-plans` | Bearer | Available usage-plan list | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/billing/usage-plan-descriptions/` | Bearer | Plan descriptions | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/billing/usage-plan-faq/` | Bearer | Plan FAQ content | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/billing/usage-plan-web-table-comparison/` | Bearer | Web plan-comparison data | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/billing/eligible-discounts` | Bearer | Account-eligible discounts | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/billing/conversion-tracking` | Bearer | Conversion-tracking surface | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/billing/auto-reload/nudge-check` | Bearer | Auto-reload nudge check | `[T1]` Burp 2026-08-25 | declared-unused |

Billing **mutations are captured as routes and deliberately excluded** —
`cancel-sub`, `cancel-sub/undo`, `change-plan`, `change-plan/preview`,
`pause-sub`, `unpause-sub`, `accept-sub-coupon`, and
`auto-reload/enable|disable`. Their request schemas are **not** captured: the
2026-09-30 recon confirmed each as POST-only (`405` on `GET`/`OPTIONS`) and
deliberately did not probe their bodies. See section 5.10 for why absence from
the client is deliberate. Checkout, portal, payment-method, and survey routes
remain uncaptured.

### 4.2 User, backend session, and onboarding

| Method | Path | Auth | Purpose | Evidence | Implemented |
|---|---|---|---|---|---|
| GET | `/api/session/` | Bearer | Bootstrap user/session plus runtime model catalog | `[T1]` Burp 2026-08-25 | wired |
| GET | `/api/user/metadata` | Bearer | User metadata/plan summary | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/user/get_user_session_id/` | Bearer | Suno-side session identifier | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/user/tos_acceptance` | Bearer | Terms-acceptance state | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/user/user_config/` | Bearer | Read current config using an empty JSON object | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/onboarding/current` | Bearer | Current onboarding state | `[T1]` Burp 2026-08-25 | not-in-code |
| POST | `/api/onboarding/start` | Bearer | Start onboarding flow | `[T1]` Burp 2026-08-25 | not-in-code |

The endpoint mirror also carries a `SESSION_CATALOG` alias for the same
`/api/session/` path; it is `declared-unused` and is not a second route.

### 4.3 Projects and Studio

| Method | Path | Auth | Purpose | Evidence | Implemented |
|---|---|---|---|---|---|
| GET | `/api/project/me` | Bearer | Workspace/project listing | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/project/default` | Bearer | Default workspace and project clips | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/project/{project_id}` | Bearer | Project detail | `[T1]` HAR 2026-09-23 | declared-unused |
| GET | `/api/project/default/pinned-clips` | Bearer | Pinned default-workspace clips | `[T1]` HAR 2026-09-23 | declared-unused |
| GET | `/api/project/{project_id}/pinned-clips` | Bearer | Pinned clips for any project, not just `default` | `[T1]` HAR-11 2026-11-06; §4.10 | constant-only |
| POST | `/api/project/{project_id}/clips` | Bearer | Add clips to a project; body `{update_type, metadata:{clip_ids}}`; 204 | `[T1]` HAR-11 2026-11-06; §4.10 | constant-only |

Project **reads** are `[T1]`; **mutations** are not. The 2026-09-28 recon shows these
**registered** — create-project, save-project, render-state, render-state-multitrack,
`project_revision/{id}/clone`, `create-or-load-project-for-clip/{id}`, project trash,
project clips, collaborators, collaborator-me, invite, project metadata. That is
`[REGISTERED]`, not `[T1]`: most came from the bundle, not a probe, so no shape is
observed. **No project creation, collaboration or Studio save/render contract is
captured**, and none may be wired on existence alone — the video-workspace surface is
gated on our own wiring, not Suno's API.

### 4.4 Generation, lyrics, prompts, and analysis

| Method | Path | Auth | Purpose | Evidence | Implemented |
|---|---|---|---|---|---|
| POST | `/api/c/check` | Bearer | Captcha requirement check for generation; returns `required` and `captcha_version` | `[T1]` Burp 2026-08-25; request/response body recon 2026-09-30 | declared-unused |
| POST | `/api/generate/v2-web/` | Bearer | Captured web music-generation submission | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/generate/cowrite-lyrics/` | Bearer | Single-shot lyrics co-writing/editing | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/lyricists` | Bearer | Lyricist/persona selection list | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/lyrics-projects` | Bearer | List/read lyrics projects | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/lyrics-projects` | Bearer | Create/update lyrics-project surface | `[T1]` Burp 2026-08-25; exact mutation schema not canonicalized here | declared-unused |
| POST | `/api/lyrics-projects/{id}/flush` | Bearer | Persist/finalize lyrics-project state | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/prompts/v2` | Bearer | Prompt/style data | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/prompts/v2` | Bearer | Prompt/style mutation surface | `[T1]` Burp 2026-08-25; exact mutation schema not canonicalized here | declared-unused |
| GET | `/api/prompts/suggestions` | Bearer | Prompt suggestions | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/prompts/upsample` | Bearer | Prompt/tag upsampling | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/gen/{id}/aligned_lyrics/v2/` | Bearer | Timed word alignment | `[T1]` Burp 2026-08-25 | wired |
| POST | `/api/gen/{id}/downbeats_streaming/v2` | Bearer | Complete downbeat analysis response | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/gen/{id}/waveform-aggregates` | Bearer | Multi-resolution waveform aggregates | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/gen/{id}/increment_play_count/v2` | Bearer | Play-count telemetry | `[T1]` Burp 2026-08-25 | not-in-code |
| POST | `/api/gen/{id}/listen_milestone` | Bearer | Listen-milestone telemetry | `[T1]` Burp 2026-08-25 | not-in-code |
| GET | `/api/gen/{id}/comments` | Bearer | Generation/clip comments | `[T1]` Burp 2026-08-25 | declared-unused |

Generation submission is captured but intentionally **not** wired: the CAPTCHA
token flow and durable processing contract are unimplemented (section 1.4).

### 4.5 Library, feed, and playlists

| Method | Path | Auth | Purpose | Evidence | Implemented |
|---|---|---|---|---|---|
| POST | `/api/feed/v3` | Bearer | Primary cursor-based library feed | `[T1]` Burp 2026-08-25 | wired |
| POST | `/api/unified/feed` | Bearer | Profile-style unified feed | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/unified/homepage` | Bearer | Homepage/unified feed | `[T1]` corrective endpoint map/Burp evidence | declared-unused |
| GET | `/api/clips/get_songs_by_ids` | Bearer | Bulk clip/song hydration by repeated `ids` query values | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/playlist/me` | Bearer | Current user's playlists | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/unified/explore` | Bearer | Cursor-based explore feed | `[T1]` Burp 2026-09-24 | wired |
| POST | `/unified/library` (host `suno.com`, base `/a/api`) | Bearer | The library as a set of *feeds*: playlists, albums, and playlist cards | `[T1]` browser 2026-10-24 | not-in-code |
| POST | `/feed/v3` (host `suno.com`, base `/a/api`) | Bearer | The same cursor-based library feed, on the new base | `[T1]` browser 2026-10-24 | **our path, old host** |
| POST | `/unified/feed` (host `suno.com`, base `/a/api`) | Bearer | Generic container feed: `{feed_id, cursor, page_size, request_metadata?, target_user_id?, customization?}`. Transport for `liked_songs`, `generic_playlist:<id>` and `recently_played` | `[T1]` browser 2026-10-21 (`recently_played`) | declared-unused |
| GET | `/playlist/{playlist_id}/?page=N` (host `suno.com`, base `/a/api`) | Bearer | One playlist and its clips. **Numbered page, not a cursor**; body is the playlist object at top level (see §4.5) | `[T1]` probe 2026-10-26 | not-in-code |
| POST | `/api/gen/{gen_id}/set_visibility/` | Bearer | Set a clip's public/private visibility; body `is_public: boolean` | `[T1]` validation-probe contract 2026-09-30 | wired |
| POST | `/api/clips/{clip_id}/toggle_remixes/` | Bearer | Toggle remix permission; body `can_remix: boolean` | `[T1]` validation-probe contract 2026-09-30 | wired |
| POST | `/api/clips/{clip_id}/toggle_show_remixes` | Bearer | Toggle remix-list visibility; body `show_remix: boolean` | `[T1]` validation-probe contract 2026-09-30 | wired |
| POST | `/api/gen/{gen_id}/update_feedback_state/` | Bearer | Record a feedback state; body `feedback_reason: string` | `[T1]` validation-probe contract 2026-09-30 | wired |
| POST | `/api/gen/{gen_id}/update_reaction_type/` | Bearer | Like / unlike (and dislike) a clip. Request `{reaction: "LIKE"|null, recommendation_metadata: {}}`; response `{play_count, skip_count, flagged, clip, updated_at}` (+ `reaction_type: "L"` on a like only) | `[T1]` live UI capture 2026-10-26 | not-in-code |
| POST | `/api/share/link` | Bearer | Mint a share link; body `content_id`, `content_type` (both strings) | `[T1]` validation-probe contract 2026-09-30 | wired |
| POST | `/api/playlist/set_metadata` | Bearer | Rename/describe a playlist; body `name`, `description`, `playlist_id` (all strings) | `[T1]` validation-probe contract 2026-09-30 | wired |
| POST | `/api/playlist/update_clips/` | Bearer | Add/remove/reorder playlist clips; body `playlist_id`, `metadata`, `update_type` | `[T1]` validation-probe contract 2026-09-30 | wired |
| POST | `/api/playlist/v2/{id}/tracks/add` | Bearer | Append 1–100 clips by id | `[T1]` validation-probe contract 2026-09-30 | wired |
| POST | `/api/playlist/v2/{id}/tracks/remove` | Bearer | Remove 1–100 clips by id | `[T1]` validation-probe contract 2026-09-30 | wired |
| POST | `/api/playlist/v2/{id}/tracks/reorder-by-index` | Bearer | Reorder by index; body `positions` | `[T1]` validation-probe contract 2026-09-30 | wired |
| POST | `/api/playlist/v2/{id}/cover-image` | Bearer | Set playlist cover; body `id`, `type` | `[T1]` validation-probe contract 2026-09-30 | wired |
| POST | `/api/playlist/create/` | Bearer | Create a playlist; body `{name, description}`; response is the full 25-key playlist object | `[T1]` HAR-11 2026-11-06; §5.13 | constant-only |
| POST | `/api/playlist/trash/` | Bearer | Trash a playlist; body `{"playlist_id":…}` **flat**; 204 with empty body | `[T1]` HAR-11 2026-11-06; §5.13 | constant-only |
| PATCH | `/api/playlist/v2/{id}` | Bearer | Edit name/publicity/description; body `{metadata:{name,is_public}, bio:{description}}` | `[T1]` HAR-11 2026-11-06; §4.10 | constant-only |
| POST | `/api/playlist/v2/{id}/trash` | Bearer | **Undoable** playlist trash; body `{"undo":false}`; returns `{success, updated_fields, errors}` | `[T1]` persona HAR 2026-11-06; §4.11 | wired (`PlaylistTrashV2`) |

#### 2026-10-24 — the unified library endpoint on the site host (`[T1]`)

A signed-in browser session on suno.com issued:

```
POST https://suno.com/a/api/unified/library
{"cursor": null, "customization": {"include_synthetic": true}}      200  application/json
```

The envelope is a **page of feeds**, not a page of clips:

```
{ feeds: [ { feed_id, feed_title, feed_direct_link, feed_image_url?,
             items: [ { content_id, logging_context, content_type,
                        content_item: <playlist_schema|album_schema|song_schema>,
                        added_at? } ],
             presentation: { item_layout, show_clip_detail,
                             should_initially_collapse, row_count },
             next_cursor?, item_count, feed_metadata? } ] }
```

Three feed kinds were observed in one response: `library_playlists` (also carries
the synthetic `liked` row, `feed_id: liked_songs`, `is_pinned_in_library: true`),
`library_albums`, and one `generic_playlist:<id>` per playlist the page chose to
render — those are the feeds whose `content_type` is `clip`, and their
`content_item` is the same `song_schema` this client already parses out of
`/api/feed/v3` (`id`, `title`, `status`, `model_name`, `metadata.prompt/tags/
type/duration`, `media_urls[].url/content_type/delivery/encoding`, `image_url`,
`is_liked`, `display_name`, `handle`, `created_at`, `caption`, `albums[]`,
`action_config.actions[]`).

**Pagination is a numeric string offset, and `page_size` is ignored.** Measured
2026-10-26 with a fresh bearer: `page_size` 20, 50 and 100 return a **byte-identical
96 450-byte body** to the request that omits it — 11 rows, `item_count: 57`,
`next_cursor: "10"`. So this route cannot be made to return more per call, and the
"more than ten tracks a call" hope is settled as **no** for `/unified/library`. (The
clip feed `/feed/v3` is the opposite: it honours `limit` up to 100 and answers 400 at
200 — that is the route a bulk library sync should use, and §4.5's other rows need no
`page_size`.) A third feed also appeared in that response — `recently_played`, 9 items,
`next_cursor "10"` — so the library page is assembled from at least three containers.

Two sessions (2026-10-21, 2026-10-24) sent `{cursor: null, customization:
{include_synthetic: true}}` with **no `page_size`** and got the same first page:
`library_playlists`, `items` length **11**, `item_count: 57`,
`next_cursor: "10"`. Eleven because one synthetic row (`liked_songs`,
`is_pinned_in_library: true`) does not advance the cursor — use `next_cursor`,
never `items.length`.
**"More than ten tracks a call" is unsupported by the captures.** What is faster
is the *shape*: one call describes playlists/albums/cards without hydrating
clips, and `playlist_clips` is **empty** in the listing (a playlist's clips need
their own feed). The bundle defaults feed-hook `page_size` to 12 and
`/unified/feed` accepts it; `unified/library` honouring it is `[VERIFY]` (no
capture sent one).

**Host facts.** `suno.com` with base `/a/api` is captured for two surfaces (this
one, §4.8's notification v3), so it is an allowlist candidate. The same capture
shows `audio_url` as `https://studio-api.prod.suno.com/api/forbidden` — a
placeholder pointing at a host this client never calls; the playable form is
still `media_urls[]`. **Do not wire `studio-api.prod` or the `m-stratovibe.prod`
telemetry host**: neither is an audio or API route this client needs.

#### 2026-10-26 — a playlist's clips, read back (`[T1]`, read-only probe)

```
GET https://suno.com/a/api/playlist/{playlist_id}/?page=1     200  17 130 bytes for a 2-clip playlist
```

The body is the **playlist object at top level** — not the `{playlist,
playlist_clips}` the bundle implied. Keys: `entity_type, id, name, playlist_clips[],
image_url, num_total_results, current_page, is_owned, is_trashed, is_public,
is_hidden, user_display_name, user_handle, user_avatar_image_url,
user_is_verified, description, upvote_count, dislike_count, flag_count,
skip_count, play_count, song_count, total_duration, is_discover_playlist`. Each
`playlist_clips[]` entry is `{clip, relative_index, created_at}`; `clip` is the
feed's `song_schema`.

**Paging:** `?page=N` is 1-based and there is **no `has_more`**; a page past the end is a
200 with an empty `playlist_clips` and a 699-byte body, so "finished" is
`current_page * page_size >= num_total_results` or an empty array, never a flag.

#### 2026-10-26 — like / unlike, captured from the real UI (`[T1]`)

Driven in a signed-in browser: one click on a Library card's Like control, one click
to undo it. Both calls:

```
POST https://suno.com/a/api/gen/{clip_id}/update_reaction_type/     200
```

| | request body | response body |
| --- | --- | --- |
| Like | `{"reaction":"LIKE","recommendation_metadata":{}}` | `{play_count, skip_count, flagged, reaction_type, clip, updated_at}` |
| Unlike | `{"reaction":null,"recommendation_metadata":{}}` | `{play_count, skip_count, flagged, clip, updated_at}` |

**Three asymmetries that each bite the obvious implementation:**

1. **Request spells the state, response abbreviates it.** Request takes `"LIKE"`
   (JSON `null` clears); response reports `reaction_type: "L"`.
2. **`reaction_type` is absent from the unlike response**, not empty-string. A
   parser that requires it turns every unlike into a failure.
3. **`clip` is an id string, not the object** (159-byte body). A caller expecting
   the updated song must re-read it; the id is all that says which one changed.

`recommendation_metadata` was empty on both calls — treat it as an opaque
passthrough, do not invent keys. Dislike (`"DISLIKE"`, response letter
presumably `"D"`) is **not** captured.

**Two cursor styles, per route.** `unified/library`'s `next_cursor` is a numeric
string offset (`"10"`); `feed/v3`'s is a 36-character opaque token with a sibling
`has_more`. One shared pagination helper misparses one of them.

No id, token, cookie or CDN URL from that capture is recorded here.

**Server-side search is `filters.searchText` on `POST /feed/v3` — `[T1]`
2026-11-08**, captured by typing in the library search box on `/me` through the
page's own network stack (no replay, no token handling outside the browser):

```
{cursor: null|string, limit: number,
 filters: {disliked: string, trashed: string, fromStudioProject: string,
           stem: string, stemComplement: string,
           user: {userId: string},
           searchText: string}}
```

Response is the ordinary feed envelope `{clips, has_more, search_request_id}`,
where `search_request_id` appears only on a search. One request per keystroke
debounce; there is no separate `/search` route for the library box. The earlier
`[LEAD]` and the "local filtering only" note are superseded.

The Explore/search page uses two different routes, also `[T1]` 2026-11-08:

| Method | Path | Request body | Response |
|---|---|---|---|
| POST | `/unified/search/suggest` | `{term: string, suggestion_size: number, content_size: number}` | `{feed}` |
| POST | `/unified/search/omnisearch` | `{term: string, completion_method: string}` | `{feed: {feed_id, feed_title, items}}` |

`suggest` fires per keystroke, `omnisearch` on submit (page then shows
`/explore?q=…`). `feed.items` inner shape was not captured, so item kinds stay
`[LEAD]`. `/api/search`, `/search/history`, `/search/users`,
`/unified/search/suggest/history` and `.../item` were not observed; they remain
`[LEAD]` in OBSERVED-LEADS §4.5 and must not be wired.

**Library and playlist mutations were request-only until 2026-11-06.** The rows
above carry **request** contracts from schema probe (§5.9), responses in §5.13.
HAR-11 captured four former bundle-strings as §4.10 rows: `playlist/create/`,
`playlist/trash/` (flat body, 204), `gen/{id}/set_metadata/`, and
`gen/{id}/update_reaction_type/`. `gen/trash` answered 200 live on 2026-11-06
via the trash page's restore button. `POST /api/clips/delete/` answered `404`;
no `DELETE` spelling other than `/lyrics-projects/{id}` is probed. Never wire any
of these on the strength of a neighbouring row.

### 4.6 Clips, media, rights, upload, and processing

| Method | Path | Auth | Purpose | Evidence | Implemented |
|---|---|---|---|---|---|
| GET | `/api/clips/{clip_id}/attribution` | Bearer | Clip attribution/rights metadata | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/clips/parent` | Bearer | Parent clip relation | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/clips/remixes` | Bearer | Clip remixes | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/clips/remixes/count` | Bearer | Remix count | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/clips/get_similar/` | Bearer | Similar clips | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/mango/rights` | Bearer **or anonymous** (guest token in the response) | Content key + CTR counter for an encrypted media body | `[T1]` Burp 2026-08-25; **shape reproduced and exercised live 2026-10-22**, section 5.11 | wired (`SunoClient::requestContentKey`) |
| GET | `/api/video/generate/{clip_id}/status/` | Bearer | Video-render status | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/video_gen/pending_batches` | Bearer | Pending video batch identifiers | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/uploads/audio/` | Bearer | Initialize an audio upload and return a temporary direct-upload URL/policy | `[T1]` Burp 2026-09-24; JSON request/response | wired |
| POST | `/api/uploads/audio/{id}/upload-finish/` | Bearer | Finalize a completed direct audio upload | `[T1]` Burp 2026-09-24; JSON request/empty-object response | wired |
| POST | Returned URL on `suno-uploads.s3.amazonaws.com` | Temporary signed multipart fields | Direct-upload captured audio bytes | `[T1]` Burp 2026-09-24; 204 response | wired |
| POST | `/api/uploads/audio/{id}/initialize-clip/` | Bearer | Turn a finished upload into a clip; `{clip_id, rights_clearance_available}` | `[T1]` HAR-11 2026-11-06; §5.14 | constant-only |
| GET | `/api/clip/{clip_id}` | Bearer | One clip with no feed envelope | `[T1]` HAR-11 2026-11-06; §4.10 | constant-only |
| POST | `/api/clip/{clip_id}/vox-stem` | Bearer | Extract a vocal stem from a clip over a user-selected range | `[T1]` HAR-11 2026-11-06; §5.14 | constant-only |
| GET | `/api/processed_clip/{pack_id}` | Bearer | Poll a processed stem; adds `vocal_audio_url` | `[T1]` HAR-11 2026-11-06; §5.14 | constant-only |
| GET | `/api/processed_clip/{pack_id}/waveform-aggregates` | Bearer | Waveform for a processed stem | `[T1]` HAR-11 2026-11-06; §4.10 | constant-only |

The direct-upload row is the only target here not fixed by the catalog: URL and
fields come from the initializer response and must never be hard-coded (§2.2).
HAR-11 closed the non-transport half — `initialize-clip` links the upload to a
clip (§5.14, with stem extraction and the persona built from it).

### 4.7 Persona and custom models

| Method | Path | Auth | Purpose | Evidence | Implemented |
|---|---|---|---|---|---|
| GET | `/api/custom-model/pending/` | Bearer | Pending custom-model state | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/custom-model/shared` | Bearer | Model catalogue + `generation_config.capabilities` / `allowed_condition_combinations` | `[T1]` HAR-11 2026-11-06; §5.14 | constant-only |
| GET | `/api/persona/get-personas/` | Bearer | Persona list | `[T1]` HAR-11 2026-11-06; §4.10 | constant-only |
| GET | `/api/persona/get-persona/{id}/` | Bearer | One persona | `[T1]` HAR-11 2026-11-06; §4.10 | constant-only |
| POST | `/api/persona/create/` | Bearer | Create a persona from a clip + vocal stem + range; spends credits | `[T1]` HAR-11 2026-11-06; §5.14 | constant-only |

Persona **creation** (from an uploaded vocal stem) and the voice-verification
chain that gates a voice persona are captured (§5.15). Persona edit and
visibility stay `[LEAD]`, as does `get-followed-personas/`; the app HAR captured
`GET /persona/get-loved-personas` with the same persona objects, so that read is
`[T1]` (§4.13).

No plan matrix, verification requirement or per-account model limit is canonical
without a capture. No custom-model **training**, archive or voice-clone route is
captured.

### 4.8 Social, sharing, notifications, and following

| Method | Path | Auth | Purpose | Evidence | Implemented |
|---|---|---|---|---|---|
| GET | `/api/profiles/{handle}/info` | Bearer | Public/private profile information | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/profiles/pinned-clips` | Bearer | Pinned profile clips | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/notification/v2` | Bearer | Notifications | `[T1]` Burp 2026-08-25 | wired |
| GET | `/api/notification/v2/badge-count` | Bearer | Notification badge count | `[T1]` Burp 2026-08-25 | wired |
| POST | `/api/notification/v2/clear-badge` | Bearer | Clear notification badge | `[T1]` Burp 2026-08-25 | not-in-code |
| POST | `/api/notification/v2/read` | Bearer | Mark notifications read, optionally before a UTC cutoff | `[T1]` Burp 2026-09-24 | wired |
| GET | `/api/share/stats` | Bearer | Share count/statistics | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/social/following-feed` | Bearer | Activity feed for followed accounts | `[T1]` Burp 2026-09-24; subsequent-page behavior `[VERIFY]` | declared-unused |

The following feed's first page is captured; no cursor was, so later pages stay
`[VERIFY]` (§5.5). Follows, song-copy and comments are uncaptured; share-link
creation is captured (§4.5).

**A static negative — read before trusting `wired` here.** Two passes over ~96
client-bundle chunks (7.3 MB), 2026-09-28 and 2026-09-30, found **zero**
`/api/notification*` routes; the only `notification` strings are i18n keys plus
`notification-feed-v3-enabled` and `notification-settings`.

That is a **static negative, not proof of removal.** The §6.2 rule — absence
from the bundle is evidence of client-side disuse, not server removal — applies
**symmetrically**, which is why these rows stay `[T1]`: the 2026-08-25 and
2026-09-24 exports are real request/response pairs. Never use
[`OBSERVED-LEADS.md`](OBSERVED-LEADS.md) to argue them away.

It does change **risk posture**: three `wired` live calls on a surface a user can
open at any time with zero current client corroboration. **Do not delete
`SunoNotificationService` on a static negative, and do not present the surface as
working.** A dead route must degrade to a visible error state, not an empty list
that reads as "no notifications". One authenticated probe settles it.

#### 2026-10-24 — the notification surface answered as v3 on the site host (`[T1]`)

A signed-in browser session on suno.com issued:

```
GET https://suno.com/a/api/notification/v3?include_hooks=true     200  application/json
Authorization: Bearer …      cookie: __session…      browser-token: …
```

Two host-level facts matter:

1. **The API base on that host is `/a/api`, not `/api`** — the path is
   `suno.com/a/api/notification/v3`. Every §2 constant is written relative to a
   base that must not itself end in `/api`; with this host, `API_BASE` is
   `https://suno.com/a/api` and the constants keep their spelling.
2. **The route is v3, and the shape is not v2's.** Envelope:
   `{notified_at, notifications[], next_before_datetime_utc}` — pagination is a
   **UTC timestamp cursor**, not an offset. Each entry: `id, notification_type,
   template, updated_at, is_read, content_id`, `avatars[]` of
   `{image_url, action{type,url}}`, `text[]` of `{text, bold, action?}` segments,
   `thumbnail_url`, `action`/`thumbnail_action` of the same `{type,url}` shape,
   and on follow notifications a
   `trailing_button{state,label,completed_label,action{type,handle}}`.

**What v2 has and v3 does not:** `user_profiles`, `content_title`,
`content_message`, `caption`, `priority`, `total_users` — exactly what
`SunoNotificationService::parseResponse` reads for the author name and caption.
Pointing it at v3 unchanged yields notifications with an empty author and caption:
a silent degradation, not a crash. Replacements are `text[]` (segments concatenate
to the sentence the v2 caption carried) and `avatars[0].image_url`.

**Not settled here:** the mutation routes. `POST /notification/v2/read` and
`/clear-badge` are in the bundle but were never on the wire in this session.

**The feed half stopped being a lead the same day.** A later session
(2026-10-24T03:08Z) shows `POST https://suno.com/a/api/feed/v3` → 200, 20 clips,
`has_more: true`, opaque `next_cursor`, and
`POST https://suno.com/a/api/unified/library` → 200 (§4.5). The base moved
**wholesale**; under §6.2 the old rows are not removed —
`studio-api-prod.suno.com/api/feed/v3` answered 200 as late as 2026-10-21 and
simply stopped being called.

**The list moved, the counter did not:** 25 calls to `/a/api/notification/v3`
alongside 25 to `/a/api/notification/v2/badge-count` (values rising). `read` and
`clear-badge` remain v2-only in the bundle.

**Not recorded, deliberately:** bearer, `__session` cookie, `browser-token`,
account id, notification ids, and every `cdn*.suno.ai` URL in the body.

### 4.9 Feature gates, app chrome, and captured analysis surfaces

| Method | Path | Auth | Purpose | Evidence | Implemented |
|---|---|---|---|---|---|
| POST | `/api/statsig/experiment/` | Bearer | Query experiment parameters | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/statsig/experiment/forked-onboarding` | Bearer | Forked-onboarding experiment state | `[T1]` Burp 2026-08-25 | not-in-code |
| GET | `/api/labs/configs` | Bearer | Labs catalog/configuration | `[T1]` Burp 2026-08-25 | not-in-code |
| GET | `/api/modals` | Bearer | App modal catalog | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/cms/nudges/publish-nudge` | Bearer | Publish nudge state/content | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/cms/nudges/share-nudge` | Bearer | Share nudge state/content | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/cms/cover-art-suggestions` | Bearer | CMS cover-art prompt suggestions; `{items:[{slug,label,prompt}]}` | `[T1]` HAR-11 2026-11-06; §4.10 | constant-only |
| GET | `/api/realtime/discover` | Bearer | Realtime/Ably discovery and token metadata | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/realtime/token` | Bearer | Ably token for the SSE stream; body `{capabilities:[{channel_pattern,subscribe}]}` | `[T1]` HAR-11 2026-11-06; §4.10 | constant-only |
| GET | `/api/report_v2/refund_prompt` | Bearer | Refund dialog copy; response `{variant, refund_amount}` | `[T1]` HAR-11 2026-11-06; §4.10 | not-in-code (deliberate) |
| GET | `/api/labs/configs` | Bearer | Lab catalogue; ids `live-radio`, `genre-wheel`, `listen-and-rank`, `milo` | `[T1]` persona HAR 2026-11-06; §4.11 | constant-only |
| GET | `/api/v2/integrations` | Bearer | In-app connector list; `{connections:[]}` — where an MCP connection appears | `[T1]` persona HAR 2026-11-06; §4.11 | constant-only |
| POST | `/api/suno_chat/rooms` | Bearer | Create a Suno Chat room; **403 `feature_disabled`** | `[T1]` persona HAR 2026-11-06; §4.11 | constant-only (gated) |
| GET | `/api/visual/models` | Bearer | Visuals model matrix; **403 `feature_disabled`** on 2026-11-06, **200 with the full matrix** on 2026-11-26 (§4.13) | `[T1]` persona HAR 2026-11-06 and app HAR 2026-11-26; §4.11, §5.16 | constant-only (account-gated) |
| GET | `/api/visual/presets` | Bearer | Suno's own visualizer backgrounds; `{backgrounds:[{group,id,label,ref,imageUrl,width,height}]}` | `[T1]` app HAR 2026-11-26; §5.16 | constant-only |
| POST | `/api/visual/generations` | Bearer | Visuals generation submit; `{prompt,model,idempotencyKey,aspect,task}` → queued envelope with two takes | `[T1]` app HAR 2026-11-26; §5.16 | constant-only |
| GET | `/api/visual/generations/{id}` | Bearer | Poll a visual generation; same envelope, `status` `queued`→`running` | `[T1]` app HAR 2026-11-26; §5.16 | constant-only |
| POST | `/api/visual/assets/uploads` | Bearer | Reserve a reference-image upload; `{bytes,contentType}` → 201 with the target | `[T1]` app HAR 2026-11-26; §5.16 | constant-only |
| POST | `/api/visual/assets/uploads/{id}/complete` | Bearer | Finalize the reference image; `status:"pending"` (moderation is later) | `[T1]` app HAR 2026-11-26; §5.16 | constant-only |
| GET | `/api/feature-flags` (legacy base) | Bearer | Feature flags; **401** anonymous. Captured on `suno.com/api`, not `/a/api` | `[T1]` browser 2026-10-24; §4.11 | constant-only |
| GET | `/api/preferences/{summary,tasks,stats,rewards,leaderboard,profile}` | Bearer | Listen-for-Credits rating program (earns credits) | `[T1]` persona HAR 2026-11-06; §5.15 | constant-only |
| POST | `/api/preferences/{submit,tasks/release-buffer}` | Bearer | Submit a rating (captcha-gated) / return a claimed task | `[T1]` persona HAR 2026-11-06; §5.15 | constant-only |
| GET | `/api/challenge/progress` | Bearer | Challenge/bonus progress | `[T1]` Burp 2026-08-25 | not-in-code |
| GET | `/api/contests/` | Bearer | Contest catalog | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/music_player/playbar_state` | Bearer | Read playbar state | `[T1]` Burp 2026-08-25 | declared-unused |
| POST | `/api/music_player/playbar_state` | Bearer | Synchronize playbar state | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/personalization/memory` | Bearer | Personalization memory/profile | `[T1]` Burp 2026-08-25 | declared-unused |
| GET | `/api/personalization/settings` | Bearer | Personalization settings | `[T1]` Burp 2026-08-25 | declared-unused |

Observed **client-side** flag and cache names are not here. They are localStorage
keys with zero capture evidence, and they are listed — clearly marked as flag
names, never as routes — in
[`OBSERVED-LEADS.md`](OBSERVED-LEADS.md). Forcing a client-side flag is not proof
that the backend has enabled a route, plan, model, or entitlement.

### 4.10 The 2026-11-05/06 signed-in full-API HAR — `[T1]`

One signed-in browser session, 508 `suno.com` requests, captured at
`~/Documents/suno-recon-har-recordings-full-api/suno.com_Archive.har`. It
settles the mutation set §5.9 only had rejections for, and it is the first
capture of the audio-upload → vocal-stem → persona chain (§5.14). Every row
below answered 200 unless noted.

| Method | Path | Purpose | Implemented |
|---|---|---|---|
| GET | `/a/api/clip/{clip_id}` | One clip, no feed envelope (40 keys, same clip schema) | constant-only |
| POST | `/a/api/clip/{clip_id}/vox-stem` | Extract a vocal stem from a clip; body `{vocal_start_s, vocal_end_s}` | constant-only |
| GET | `/a/api/processed_clip/{pack_id}` | Poll a processed stem; adds `vocal_audio_url` | constant-only |
| GET | `/a/api/processed_clip/{pack_id}/waveform-aggregates` | Waveform for a processed stem | constant-only |
| POST | `/a/api/uploads/audio/{id}/initialize-clip/` | Turn a finished upload into a clip; `{clip_id, rights_clearance_available}` | constant-only |
| POST | `/a/api/gen/{id}/listen_milestone` | Playback telemetry; `{milestone:"5s"\|"30s"\|"60s"}` | not-in-code (deliberate) |
| POST | `/a/api/gen/{id}/increment_play_count/v2` | Play counter; `{sample_factor:1}` | not-in-code (deliberate) |
| POST | `/a/api/gen/{id}/update_reaction_type/` | **Like / dislike / clear**; `{reaction, recommendation_metadata}` | constant-only |
| POST | `/a/api/gen/{id}/set_metadata/` | Title + image + upload-TOS flag | constant-only |
| POST | `/a/api/gen/{id}/set_audio_description` | Gemini/AI audio description accept; `audio_content_types` vocabulary | constant-only |
| POST | `/a/api/persona/create/` | Create a persona from a clip + vocal stem + range | constant-only |
| GET | `/a/api/persona/get-persona/{id}/` | One persona | constant-only |
| GET | `/a/api/persona/get-personas/` | Persona list | constant-only |
| POST | `/a/api/playlist/create/` | `{name, description}` → full playlist object (§5.13) | constant-only |
| POST | `/a/api/playlist/trash/` | `{"playlist_id":…}` **flat** → 204 empty | constant-only |
| PATCH | `/a/api/playlist/v2/{id}` | `{metadata:{name,is_public}, bio:{description}}` → playlist | constant-only |
| POST | `/a/api/project/{id}/clips` | `{update_type:"add", metadata:{clip_ids:[…]}}` → 204 | constant-only |
| GET | `/a/api/project/{id}/pinned-clips` | Pin read for any project, not just `default` | constant-only |
| DELETE | `/a/api/lyrics-projects/{id}` | **204 empty** — the only captured DELETE verb | constant-only |
| GET | `/a/api/custom-model/shared` | Model catalogue + `generation_config.capabilities` (§5.14) | constant-only |
| GET | `/a/api/cms/cover-art-suggestions` | `{items:[{slug,label,prompt}]}` cover-art prompts | constant-only |
| POST | `/a/api/realtime/token` | Ably token; body is a `capabilities[]` list | constant-only |
| GET | `/a/api/video_gen/model-configs` | Video/image model matrix | constant-only |
| POST | `/a/api/video_gen/cost/image` | Credit cost of one image | constant-only |
| POST | `/a/api/video_gen/image/generate` | Cover-art generation; `{prompt,quantity,image_gen_category,aspect_ratio}` | constant-only |
| POST | `/a/api/video_gen/history` | Generated-media history | constant-only |
| POST | `/a/api/video_gen/poll_batches` | Poll generated-media batches | constant-only |
| GET | `/a/api/challenge/progress` | Daily challenges + earned credits | constant-only |
| GET | `/a/api/report_v2/refund_prompt` | Refund dialog copy; `{variant, refund_amount}` | not-in-code (deliberate) |

Three corrections this capture forces on earlier sections:

1. **`/api/playlist/trash/` and `/api/gen/trash` differ.** Playlist trash is
   captured here and in §5.13: flat body, 204. Clip trash was exercised live on
   2026-11-06 from the trash page's restore button, 200; the HAR body (UI-07,
   §4.12) shows `{"trash": false, "clip_ids": [...]}` →
   `{"ids": [...], "is_trashed": false}`.
2. **A "like" is a reaction write.** No `/toggle_like` exists in any capture;
   `update_reaction_type` with `reaction ∈ {LIKE, DISLIKE, null}` is the whole
   mechanism.
3. **`gen/{id}/set_metadata/` is real.** Formerly never-probed: the site sends
   `{title, image_url, is_audio_upload_tos_accepted}` and gets the updated clip.

`GET /api/challenge/progress` and `/api/video_gen/*` were already reached by the
2026-08-25 Burp corpus; this capture is the first with request bodies for the
`video_gen` image family.

### 4.11 The 2026-11-06 persona / voice / credits HAR — `[T1]`

A second signed-in session, this time driving `/me` + the persona and voice
surfaces: `~/Documents/suno-master-utility-browser-extension/scratchpad/suno.com_me_persona.har`.
Every row answered 200 unless the status column says otherwise.

| Method | Path | Purpose | Implemented |
|---|---|---|---|
| GET | `/a/api/voice-verification/phrase/` | Phrase to sing for verification; `{phrase_id, phrase_text}` | constant-only |
| POST | `/a/api/processed_clip/voice-vox-stem` | Stem from an **upload**; `{upload_id, recording_type}` or a vocal range | constant-only |
| POST | `/a/api/voice-verification/` | Start the comparison; `{voice_recording_id, verification_recording_id, phrase_id}` | constant-only |
| GET | `/a/api/voice-verification/{id}` | Poll; terminal `status:"approved"` | constant-only |
| GET | `/a/api/preferences/summary` | Listen-for-Credits balance: `tasks_available`, `daily_submit_cap:200`, `credits_processed` | constant-only |
| GET | `/a/api/preferences/tasks` | Next rating task: `{task_id, review_items[], project, project_category}` | constant-only |
| POST | `/a/api/preferences/submit` | Submit ratings; **403 `verification_required`** until the rater profile + captcha are done | constant-only |
| POST | `/a/api/preferences/tasks/release-buffer` | Give a task back; empty body -> 200 | constant-only |
| GET | `/a/api/preferences/rewards` | Streak program; `min_tasks_per_streak_day:5`, `next_reward.credits` | constant-only |
| GET | `/a/api/preferences/stats` | Lifetime rater stats | constant-only |
| GET | `/a/api/preferences/leaderboard` | Daily credits leaderboard | constant-only |
| GET/PUT | `/a/api/preferences/profile` | Rater creator profile; GET `{}` until filled | constant-only |
| GET | `/a/api/survey/survey-questions/{slug}` | Post-task survey; observed slug `listen_and_rank` | constant-only |
| GET | `/a/api/labs/configs` | Lab catalogue; ids `live-radio`, `genre-wheel`, `listen-and-rank`, `milo` | constant-only |
| GET | `/a/api/v2/integrations` | In-app connector list; `{connections:[]}` here — where an MCP connection appears | constant-only |
| POST | `/a/api/suno_chat/rooms` | Create a Suno Chat room; **403 `feature_disabled`** for this account | constant-only (gated) |
| GET | `/a/api/visual/models` | Visuals models; **403 `feature_disabled` here, 200 with the matrix on 2026-11-26 (§4.13)** | constant-only (account-gated) |
| GET | `/a/api/generate/cowrite-lyrics/models/` | Cowrite model list; `[]` for this account | constant-only |
| POST | `/a/api/gen/prompt_image/` | Single cover-art image; `{prompt}` -> `{image_url, image_s3_id, upload_id}` | constant-only |
| POST | `/a/api/video_gen/action` | Seen/watch telemetry; **204** | not-in-code (deliberate) |
| POST | `/a/api/playlist/v2/{id}/trash` | **Undoable** playlist trash; `{"undo":false}` -> `{success, updated_fields:["is_trashed"], errors:{}}` | wired (`PlaylistTrashV2`) |
| POST | `/a/api/unified/library` | Library listing; `{cursor, customization:{include_synthetic}}` -> nested `feeds[]` | constant-only |
| GET | `/a/api/feature-flags` (legacy `/api` base) | **401** anonymous. Served outside `/a/api`; see §4.11 note | constant-only |

**Two trash routes, two contracts.** `POST /playlist/v2/{id}/trash` returns a
per-field result; `POST /playlist/trash/` (§5.13) returns `204` and nothing else.
Prefer the v2 route — a caller can tell a partial write from a success.
`{"undo":true}` is the un-trash spelling; both directions answered 200 live on
2026-11-06 against a scratch playlist (§4.12).

**`feature-flags` is the odd one.** The only captured request is
`GET https://suno.com/api/feature-flags` (pre-`/a/api` base) answering `401
{"error":"Unauthorized"}` unauthenticated. No `/a/api/feature-flags` request
exists, so the constant is absolute rather than joined to `API_BASE`.

**Coverage note — every other capture was diffed, not just these two.** The
2026-10-14 auth-flow HARs add no API route outside §3.2/§4: only the
`/auth/session-recovery` page and an `OPTIONS` preflight for
`/unified/homepage/explore` (which stays `[VERIFY]` — preflight only). The
2026-10-24 log supplied `/feature-flags` and `/unified/library`.
`suno.com_me.har` (2026-10-31) is **truncated** — `jq` fails at EOF, the tail is
JS source — so it yields no new routes; re-take it if it matters.

### 4.12 The 2026-11-06/07 signed-in UI capture — `[T1]`

A live signed-in Chrome walk of the `/me` surface and the create flows — sidebar,
tabs, trash, playlists, persona page, `Create` modes, upload chain — via a
CDP-backed browser tool, with the owner's DevTools HAR confirming every body
below. Status 200 unless noted.

**Library tabs.** The tabs are React-server-component pages (`?_rsc=…`); their
JSON data arrives through these:

| Method | Path | Body / shape |
|---|---|---|
| GET | `/a/api/video/hooks/user_hooks?start_index=0&page_size=10&user_handle=…` | Hooks tab (video-hook family) |
| GET | `/a/api/video/hooks/me/liked/v2?start_index=0&page_size=10&user_handle=` | Liked Hooks tab |
| GET | `/a/api/video/hooks/suggested_clips?page_size=30&start_index=0` | suggested clips for the hook composer |
| GET | `/a/api/profiles/listen-history?limit=20` | History tab |
| GET | `/a/api/clips/trashed_v2?limit=20` | Trash list |
| GET | `/a/api/playlist/me?page=1&show_trashed={false\|true}&show_sharelist=false` | Playlists tab; trash view flips `show_trashed` |
| GET | `/a/api/project/me?page=1&sort=max_created_at_last_updated_clip&show_trashed=false&exclude_shared=false` | Workspaces tab |
| GET | `/a/api/lyrics-projects?limit=100&sort=updated_at` | Studio Projects tab |
| POST | `/a/api/unified/feed` | Albums tab: `{"feed_id":"library_albums","cursor":null,"page_size":12,"request_metadata":{"term":"","library_scope":"all"}}` → `{feed:{feed_id,feed_title,feed_direct_link,items:[{content_id,content_type:"album",content_item}],presentation,item_count}}`. Playlists variant sends `feed_id:"library_playlists"` + `customization:{include_synthetic:true}` |
| POST | `/a/api/unified/homepage/explore` | `{"cursor":"3"}` — cursor-paged discover |

Response shapes (field names only): `listen-history` →
`{history:[{content:<song_schema>}]}`; `trashed_v2` → `{clips:[<song_schema>]}`.
`user_hooks` / `me/liked/v2` were not in the HAR (tabs unvisited). Read services
for these tabs are still TODO (T0383 reads half) — constants exist, no caller.

**Clip trash / restore.** `POST /a/api/gen/trash`
`{"trash":false,"clip_ids":[…]}` → `{"ids":[…],"is_trashed":false}`.
Exercised live from the trash page's restore button; `trash:true` is the twin
direction, same route. Wired as `ClipTrashRestore` in `SunoLibraryMutations`
(T0383); `POST /a/api/playlist/v2/{id}/trash` likewise as `PlaylistTrashV2`.

**Playlist trash / recover.** `POST /a/api/playlist/v2/{id}/trash`
`{"undo":false}` and `{"undo":true}` both → `{"success":true,
"updated_fields":["is_trashed"],"errors":{}}`. Both directions sent live; the
scratch playlist round-tripped back to active.

**Personas.** `PUT /a/api/persona/edit-persona/{id}/`
`{persona_id,name,description,is_public,persona_type:"vox",user_input_styles,
vox_audio_id,vocal_start_s,vocal_end_s}` → 200 (no-op save).
`GET /a/api/persona/get-persona-paginated/{id}/?page=1` lists clips using the
voice. `POST /a/api/persona/{id}/toggle_love/` fires on a plain page load with no
gesture — a like/unlike echo, not telemetry. The Public switch is disabled
server-side for this account ("no tracks using the voice"), so the visibility
write stays uncaptured.

**Create modes share one generation route.** `POST /a/api/c/check`
`{"ctype":"generation"}` → `{required:false,captcha_version:2}`.
`POST /a/api/generate/v2-web/` carries every mode: speech via
`metadata.is_speech:true` (+ `backing_music`, `mv:"chirp-goose"`), sounds via
`task:"sound"` + `mv:"chirp-hawk"` + `metadata.sound_configs.user_loop`,
simple/agent via `task:"agentic_thinking"` + `gpt_description_prompt`. Speech
cost 10 credits for a 2-clip answer.

**Studio (multitrack) surface.**

| Method | Path | Shape |
|---|---|---|
| GET | `/a/api/studio/list-projects?limit=16&name=&archived=false&sort_order=desc` | `{projects:[{last_version_at,id,title,created_at,updated_at,archived,major_version}]}` |
| POST | `/a/api/studio/create-project?title=…&major_version=2` | query params, empty body → project object |
| GET | `/a/api/studio/project/{id}` | `{state:{tracks[],timing,loop,selection,…},latest_version_id,owner_user_id,…}` |
| GET | `/a/api/agent/conversation/{project_id}?limit=100&include_internal=true` | `{conversation_id:"studio_agent_project#…",entries:[],artifacts:[]}` |
| GET | `/a/api/plugins/catalog?include_archived=true` | plugin catalogue |
| GET | `/a/api/plugins/{id}/presets` | plugin presets |

**Image upload mirrors the audio chain.**
`POST /a/api/uploads/image/` `{"extension":"png"}` → `{id,url,fields,
is_file_uploaded}` (signed S3 target); `POST /a/api/uploads/image/{id}/upload-finish/`
→ `{upload_id,moderation_status:"approved"}`.

**The rejection branch — `[T1]` 2026-11-26.** The app's
`POST /uploads/image/{id}/upload-finish` answered `200` with
`{upload_id, moderation_status:"rejected", moderation_reason:"nudity_sexual"}`.
So `moderation_status` has at least `approved` / `rejected`, `moderation_reason`
appears **only on a rejection**, and its value is a snake_case machine token.
Approval stays uncaptured on this route (the only `approved` value is the web
body above); treat "not `rejected`" as unknown, never as approval. The app's
initializer body is `{"extension":"jpeg"}`.

**Prompt suggestions (simple mode).**
`POST /a/api/prompts/suggestions/contextual` `{signature:{has_audio_condition,
attached_song_count,source_genres[],image_count,has_video,has_lyrics},count:5}`
→ `{suggestions[],transform,is_genre_conditioned}`.

**Audio upload chain corrections** (UI-07). `upload_type` also takes
`"file_upload"`. `upload-finish/` answers `{}` — success is status-only.
`initialize-clip/` answered `{clip_id:…, rights_clearance_available:false}` for a
plain sine MP3, so **the false branch is real and observed**; branch on it, do
not treat it as an error. A 3 s file is rejected client-side as too short with no
network call. No `uploads/audio/{id}/` GET-status route was observed.

**`processed_clip` status.** `GET /a/api/processed_clip/{id}` for a finished voice
stem answered `status:"complete"` with `voice_recording_id`, `vocal_start_s`,
`vocal_end_s`, `vocal_audio_url` — status goes beyond `submitted`/`approved`.

**`statsig/experiment/forked-onboarding`** → `{onboarding_group:"default",
reason:"statsig_parameter_store"}` — the onboarding bucket endpoint.

**Trim has no standalone route.** The sample-trim handles are create-form state
carried into the generation body, as with `vox-stem` ranges; there is no "trim
save" endpoint.

**A page-context `fetch()` to `/a/api/*` answers 401** — the app's own client
attaches the bearer, not cookies, so console probes learn nothing.
`feature-flags` is unreachable from the browser too (`statsig` is the gate
store); `v2/integrations` needs a real MCP link.

**Environment tiers.** The bundle picks its Datadog env by which base is
allowed: `studio-api-prod.suno.com` = prod, `studio-api-staging.suno.com` =
staging. A `studio-api.prod.suno.com/api/forbidden.webm` fetch also appears
(legacy prod asset host).

### 4.13 The 2026-11-26 mobile-app HAR — `[T1]`

Our own capture of the **iOS app** (`Suno/534`, header `iOS 1.98.0-534`), signed
in as the owner. Call it "app HAR". Every row answered `200`, `201` or `202`
unless the table says otherwise; every quoted body is the app's own.

**Three shape facts precede any row**, each explaining why no route is re-spelt
here:

1. **Host and prefix did not move.** The app calls
   `https://studio-api-prod.suno.com/api/…` — the old base — not
   `suno.com/a/api`. It is a second live consumer of the alias (§2.1, T0336)
   using pre-2026-10-24 spellings.
2. **Most app paths omit the trailing slash**: `/billing/info`,
   `/playlist/create`, `/persona/get-personas`, `/gen/{id}/aligned_lyrics/v2`,
   `/uploads/image`. Both spellings answered in their own capture; neither may
   be tidied into the other (§2.2).
3. **The app sends no browser headers** — no `Origin`, `Referer`,
   `Browser-Token`, `Device-Id`. It sends `session-id` (a 64-hex **header**, not
   a cookie), `X-Suno-Client`, `X-Suno-Timezone`, `X-Suno-Region`, `anonymous-id`
   and `Authorization: Bearer`. Their absence from this client is not a defect;
   none of these values may be reproduced.

#### Session, lyrics, prompts, chrome

| Method | Path | Body → response |
|---|---|---|
| POST | `/api/clerk/v1/client/sessions/{sid}/tokens?_is_native=true` | **Cookie-authenticated, no `Authorization`**, empty body → `{jwt}` plus `Set-Cookie: __session`, `__session_<suffix>`, `__client_uat`, `__client_uat_<suffix>` with **one-hour** expiry. The Clerk mint proxied on the API host (§5.16) |
| POST | `/api/device_attestation/nonce` | empty → `{nonce}` — the App Attest challenge (§5.16) |
| POST | `/api/generate/v2` | Attested batch submit, `Suno-AppAttest-*` headers; same batch envelope as `v2-web/` (§5.4, §5.16) |
| POST | `/api/generate/lyrics` | `{make_instrumental, prompt}` → `{id}` |
| GET | `/api/generate/lyrics/{id}` | `{text, title, status:"running", error_message}` — poll (§5.16) |
| POST | `/api/prompts/upsample` | `{original_tags}` → `{upsampled, request_id}` |
| GET | `/api/cms/create/info-chip` | `{language:"en", platform:"ios"}` — app chrome, not a contract |
| POST | `/api/user/user_config` | `{}` → publication defaults and player preferences (§5.13) |
| GET | `/api/billing/info` | Credits/plan envelope; the §5.13 superset, **no trailing slash** |

#### Library, queue, clips, personas, playlists

| Method | Path | Body → response |
|---|---|---|
| POST | `/api/queue/start` | `{container_type:"synthetic_playlist", override, queue_id, device_id, version_id, context_id:"my_songs", device_name, seed_item:{content_type,content_id}}` → `{version_id, state:{context_container_type, context_id, injected_items:[]}}` — autoplay/radio seed (§5.16) |
| GET | `/api/clips/clip_roots?clip_id=…` | `{clips:[], clip_attribution_type:"original"}` — what the clip **is**, the companion of `clips/{id}/attribution` (§5.16) |
| GET | `/api/clip/{id}` | One clip, no envelope |
| GET | `/api/gen/{id}/aligned_lyrics/v2` | `{aligned_words:[{word,success,start_s,end_s,p_align}]}`, **no trailing slash** (§5.16) |
| POST | `/api/playlist/create` | `{name}` → the full 25-key playlist object, **no trailing slash** |
| POST | `/api/playlist/sync/v2` | `{playlists:{<playlist id>:<token>}}` → `{playlists:[{playlist_id, sync_token}]}` (§5.16) |
| GET | `/api/persona/get-personas?is_trashed=false` | `{personas:[…]}`, each wrapping its `clip`; **new `is_trashed` query key**, no trailing slash |
| GET | `/api/persona/get-loved-personas` | `{personas:[…]}`, each with `root_clip_id` and the same wrapped `clip` |

#### Visuals, video-gen, and uploads

| Method | Path | Body → response |
|---|---|---|
| GET | `/api/visual/models` | **200**, `{models:[…]}` — the model matrix (§5.16). The 2026-11-06 corpus got `403 feature_disabled` here |
| GET | `/api/visual/presets` | `{backgrounds:[{group:"visualizer",id,label,ref,imageUrl,width,height}]}` — Suno's own visualizer backgrounds |
| POST | `/api/visual/generations` | `{prompt, model:"image-1", idempotencyKey, aspect:"9:16", task:"text_to_image"}` → queued envelope with **two takes** (§5.16) |
| GET | `/api/visual/generations/{id}` | The same envelope, `status:"running"`, `takes[].providerPhase:"queued"` |
| POST | `/api/visual/assets/uploads` | `{bytes, contentType:"image/jpeg"}` → `201`; the body was 4 131 bytes and is **not reproduced**, so its key set is uncaptured — the asset id appears only in the `{id}` of the follow-up call |
| POST | `/api/visual/assets/uploads/{id}/complete` | empty → `{contentType, createdAt, id, liked, mediaType, ownerUserId, rev, s3Key, source:"uploaded", status:"pending"}` |
| POST | `/api/video_gen/image/generate` | `{prompt, quantity, image_gen_category}` → `{batch_id, status:"processing", title, image_ids[]}` |
| GET | `/api/video_gen/image/generate/{batch_id}` | `{batch_id, prompt_text, status, images:[{id, image_url, status, display_order}]}` — the batch's own poll |
| POST | `/api/uploads/image` | `{extension:"jpeg"}` → `{id, url, fields}` (signed S3 target) |
| POST | `/api/uploads/image/{id}/upload-finish` | empty → `{upload_id, moderation_status:"rejected", moderation_reason:"nudity_sexual"}` (§4.12) |

**Two corrections this capture forces on earlier sections.**

1. **`visual/models` is not permanently 403.** §4.11 recorded
   `403 feature_disabled` and §5.15 said "record the 403, do not fix it" — right
   about the gate, wrong about reachability: the same account answered `200` with
   the whole matrix three weeks later. The 403 is an **account/feature gate**, so
   "Visuals aren't available" must never be described as "there is no Visuals
   API".
2. **Aligned lyrics keep section markers inside the first word.** The captured
   `aligned_words[]` carry the line break and bracket tag on the word opening a
   section (`"[Verse 1]\nGet "` then `"me "`). A consumer assuming `word` is a
   bare token renders the tag as a lyric and mis-times it; strip a leading `[…]`
   and boundary whitespace, not inside every word.

**Not recorded, deliberately:** bearer, `__session`/`__client` cookies, the App
Attest assertion/nonce/key id, `anonymous-id`, `session-id`, `device_id`, the
account id, clip/lyrics/persona ids, and every `cdn*.suno.ai` URL. Bodies were
read for field names, envelope shape, statuses and counts only.

## 5. Capture-backed contracts

### 5.1 Clerk client and session-token contracts

**Initial bearer — `[T1]`**

```http
GET /v1/client
```

The 2026-08-25 variant appended `__clerk_api_version` and `_clerk_js_version`
query keys; the 2026-09-24 request did not. Query requiredness is point-in-time;
never synthesize one request for both.

Relevant captured response structure, with values omitted:

```text
response.last_active_session_id
response.sessions[].id
response.sessions[].last_active_token.jwt
captcha_bypass
cookie_expires_at
```

Select the session matching `last_active_session_id`. A session-array index is
not a stable selector. `captcha_bypass` and `cookie_expires_at` are
top-level fields, not `response` children; their observed values and their
deliberately limited interpretation are in section 3.4.

**Session touch — `[T1]`, with point-in-time request variants**

```http
POST /v1/client/sessions/{sid}/touch
Content-Type: application/x-www-form-urlencoded

intent=focus
```

The 2026-09-24 request had no query keys and the form body above; its 200
response contained both `client` and `response` session envelopes. The
2026-08-25 capture used version query keys and an empty form body. Defensive
parsing may accept both envelope shapes, but requiredness and preference remain
`[VERIFY]`.

**Session token — `[T1]`**

```http
POST /v1/client/sessions/{sid}/tokens
Content-Type: application/x-www-form-urlencoded
```

The 2026-09-24 body was empty and the 200 response shape was:

```json
{
  "jwt": "<redacted>"
}
```

This directly resolves the old “unobserved” claim. It does not prove that
`tokens` replaces `touch`, and `/tokens/api` remains unobserved.

**Client verification route — `[T1]`, resolved to POST**

The method conflict recorded before 2026-09-28 is closed. The 2026-08-25
`auth.suno.com` export observed this route **five times**, every time as
`POST`, every time answering `204 No Content`:

```http
POST /v1/client/verify?__clerk_api_version=…&_clerk_js_version=…
Content-Type: application/x-www-form-urlencoded

captcha_token=<redacted>&captcha_widget_type=invisible&captcha_action=heartbeat
```

The calls were spread roughly 1–8 minutes apart with no other traffic between
them: a **captcha-gated Clerk session heartbeat**, which three observations
agree on — the field is literally `captcha_action=heartbeat`, the instance's
`display_config` carries `captcha_heartbeat: true` with
`captcha_provider: turnstile` (§3.4), and the cadence is periodic keepalive.

`204 No Content` settles the safety question: **this route cannot return a
bearer, so it is not a refresh route or a generic "verify bearer" call.** Never
repurpose it as a preflight, never branch on its `204` as success for anything
else, never synthesize a heartbeat to keep a session alive. It stays
`not-in-code` (§3.2) — captured, understood, deliberately not called.

Its captcha is the Clerk-auth Turnstile system, not the web sign-in hCaptcha and
not the generation captcha (§3.4).

`/v1/verify` is a **different route**: unobserved, with its own `[VERIFY]`
conflict entry. Never merge or alias the two.

### 5.2 `POST /api/feed/v3` contract

**Request shape — `[T1]`**

The 2026-09-24 export contains 23 direct calls. The captured top-level request
keys were `cursor`, `limit`, and `filters`:

```json
{
  "cursor": null,
  "limit": 20,
  "filters": {
    "disliked": "False",
    "fullSong": "False",
    "public": "False",
    "stemComplement": "False",
    "trashed": "False",
    "unlocked": "False",
    "upload": "False",
    "liked": "False",
    "cover": {
      "presence": "<captured-presence-string>"
    },
    "fromStudioProject": {
      "presence": "<captured-presence-string>"
    },
    "persona": {
      "presence": "<captured-presence-string>"
    },
    "stem": {
      "presence": "<captured-presence-string>"
    },
    "user": {
      "presence": "<captured-presence-string>"
    },
    "workspace": {
      "presence": "<captured-presence-string>"
    },
    "ids": {
      "presence": "<captured-presence-string>",
      "clipIds": ["<redacted-clip-id>"]
    },
    "sort": {
      "sortBy": "created_at",
      "sortDirection": "desc"
    }
  }
}
```

Contract rules:

- The eight flag fields are JSON **strings** `"True"`/`"False"`, not booleans.
- `cover`, `fromStudioProject`, `persona`, `stem`, `user`, `workspace` are
  presence objects; captured identifier fields are optional. Never replace
  presence semantics with booleans.
- `ids` carries a presence string and `clipIds[]` when ids are present; ids stay
  opaque and unreproduced.
- Captured `sort.sortBy` values: `created_at`, `upvote_count`; directions `asc`,
  `desc`. An observed set, not an exhaustive enum.
- First-page cursor is `null`. Later pages put the prior `next_cursor` under
  request key `cursor`; never send `next_cursor` as the key.
- **`searchText` was not in any reviewed feed request.** Server-side search stays
  unverified; never add it from prose, UI behaviour or a client parameter.

**Response shape — `[T1]`**

The response root contains `clips`, `has_more`, and optional `next_cursor`.
Observed clip status values included `complete` and `streaming`; this is not an
exhaustive status vocabulary.

```json
{
  "clips": [
    {
      "id": "<opaque-clip-id>",
      "status": "streaming"
    }
  ],
  "next_cursor": "<opaque-cursor>",
  "has_more": true
}
```

Every observed non-final page carried a cursor. Every observed
`has_more: false` page omitted `next_cursor`. Do not synthesize a cursor after
the final page.

### 5.3 Clip and progressive-media schema

The following are **observed keys**, not a guarantee that every clip has every
field. `[T1]` evidence comes from feed, generation, project, and HAR captures.

| Area | Observed fields | Notes |
|---|---|---|
| Identity | `id`, `entity_type`, `title` | Song captures used `entity_type: "song_schema"`. |
| Processing | `status` | Observed values included `submitted` and `complete`; this is not an exhaustive status vocabulary. |
| Legacy media | `audio_url`, `video_url`, `image_url`, `image_large_url` | Values may be empty while processing. A non-empty value may still be a forbidden sentinel; see below. |
| Progressive media | `media_urls[]` | Each observed audio item has `url`, `content_type`, `delivery`, and `encoding`. **This array is a playback authority, not an established download contract** — see the correction below. |
| Observed media taxonomy | `m4a-opus` / `progressive` on the CloudFront host | **The only progressive combination observed in the 2026-09-30 recon: 40 of 40 entries, no exceptions.** `mp3`, `webm-opus`, and any `streaming` delivery were **not** observed there. `mp3` and `webm-opus` over `streaming` remain `[T1]` *response values in the 2026-09-24 clip objects* — a different corpus — and are not contradicted, but they are not the normal case and must not be documented as one. |
| Model observation | `major_model_version`, `model_name` | Values are account/time/model-catalog dependent. |
| Engagement | `play_count`, `upvote_count`, `allow_comments`, `is_verified` | Observed clip metadata/counters. |
| Ownership | `handle`, `display_name`, `user_id`, `is_public`, `is_trashed`, `is_liked` | Not all generation responses contained every ownership key. |
| Creation | `created_at`, `batch_index`, `has_hook`, `is_persona_root`, `action_config` | Observed on some clip contexts. |
| Metadata object | `tags`, `negative_tags`, `prompt`, and other generation/creation fields | `metadata` contents vary by route and generation mode. |

A captured media item has this shape:

```json
{
  "url": "<redacted-complete-media-url>",
  "content_type": "m4a-opus",
  "delivery": "progressive",
  "encoding": "<captured-encoding>"
}
```

In the 2026-09-24 feed sample, every clip had a non-empty legacy `audio_url`,
but every value used the alternate media host's `/api/forbidden` sentinel. That
sentinel is **non-playable**, not a successful media URL. Select a playable item
from `media_urls[]` by captured content type/delivery; never use a
construct-from-ID CDN fallback.

**What the 2026-09-30 recon observed — `[T1]`.** Two authenticated feed bodies
hold **40 `media_urls[]` entries with zero exceptions**:

| Field | Observed value | n / 40 |
|---|---|---|
| host | the captured CloudFront host | 40 |
| `content_type` | `m4a-opus` | 40 |
| `delivery` | `progressive` | 40 |
| `encoding` | `1.0.0` | 40 |

`mp3` occurs **zero** times in those bodies, and `audiopipe.suno.ai` **zero**
times anywhere in that corpus. The app HAR (2026-11-26, §4.13) is a **third
corpus agreeing on both**: `m4a-opus` / `progressive` / `encoding "1.0.0"` on the
same CloudFront host, with the legacy `audio_url` again the `/api/forbidden`
sentinel served from the API host — a second reason never to read a non-empty
`audio_url` as playable. Two distinctions matter, neither a demotion:

- **Corpus is the axis, not host.** The `audiopipe.suno.ai` rows and the
  `mp3`/`webm-opus`-over-`streaming` values are `[T1]` from the **2026-09-24
  Burp corpus**; the 40-entry observation is the **2026-09-30 recon**. Two
  accounts, two times, two served forms — a client handles both. Neither `[T1]`
  deletes the other; the recon only shows which is the observed default.
- **A bundle string is not a capture.** `audiopipe.suno.ai` appears in the recon
  only as bundle literals — a hostname regex that also matches `audiopipe-dev`,
  and a **constructed** URL template. That is `[LEAD]` (§1.1) and exactly the
  construct-from-ID fallback forbidden above.

**`media_urls[]` is playback; downloading is a separate, uncaptured contract.**
The earlier "playback/**download** authority" wording is withdrawn. Established:

- `media_urls[]` is captured as a shape whose contents are the progressive
  `m4a-opus` variant on the CloudFront host — `[T1]`.
- `mp3` is **zero of 40** observed entries (2026-09-30), so selecting an `mp3`
  entry selects against an observed-empty set.
- The 2026-09-24 corpus separately showed legacy `audio_url` carrying
  `/api/forbidden`.
- **Superseded 2026-10-22:** an entry *is* transferable. The feed's URL fetched
  back `Content-Type: audio/mp4`, `Accept-Ranges: bytes`, **encrypted**; a
  content-rights call plus AES-128-CTR decrypt produced a plain `audio/mp4`
  (§5.11). The array is a usable media source *once decrypted* — never a
  download-preparation route.

A download-preparation family is `[LEAD]` in
[`OBSERVED-LEADS.md`](OBSERVED-LEADS.md) §4.6 and
[`THIRD-PARTY-IMPLEMENTATIONS.md`](THIRD-PARTY-IMPLEMENTATIONS.md); it is absent
from §4 here because it is uncaptured. Its shape, host, and the host its signed
URL points at are unknown. **Never treat a captured media URL as a download
contract, and never add a host to `src/suno/CapturedHosts.cpp` on the strength of
a signed URL this repository has not seen returned.**

**Client consequence (superseded 2026-10-22).** The download/playback layer once
selected only `content_type == "mp3"` on the `audiopipe.suno.ai` streaming
origin, which rejected **100%** of observed media: clips resolved to nothing and
play buttons did nothing. The fix was to capture the form and use it, never to
widen a bundle selector. Current rule: an entry whose body decrypts to a
recognised container is usable; anything else is refused **with a reason**.

Constructed fallbacks `cdn1.suno.ai/{clip_id}.mp3` and
`d2lwuy8qc234o3.cloudfront.net/1/clip/{clip_id}.m4a` remain `[LEAD]`. The
2026-10-22 entries carry the second path shape because the *server* put it there;
constructing it stays forbidden, reading it off the feed is the contract.

### 5.4 Captured generation and polling behavior

**Captcha check — `[T1]`**

```http
POST /api/c/check
Content-Type: application/json

{"ctype": "generation"}
```

`ctype` is a single-value enum; `generation` was the only observed member.
`token_provider`, where a call supplies it, is an **integer** — a string value
422s — and the captured provider map is `1` = hCaptcha, `2` = Turnstile.

A captured response:

```json
{
  "required": false,
  "captcha_version": 2
}
```

`captcha_version: 2` resolves the generation provider to **Cloudflare
Turnstile** (section 3.4). It is the same provider as Clerk authentication and a
*different* provider from the `suno.com` web sign-in UI's hCaptcha, which is why
the three surfaces stay separated there. A token from either of those two is not
evidence about this route.

**What `required: false` establishes — and does not.** One account, one call; the
consistent reading is a per-account trust threshold, and no further:

- **Not universal.** Another account, tier or trust state can get `true` from the
  same route with the same body.
- **Not durable.** Not cached, not sticky, not a capability.
- **Not permission.** Nothing authorizes solving, replaying, routing around or
  auto-obtaining a token. That is the user's terms-of-service decision; a client
  treats `required: true` as an ordinary handled branch, not an obstacle.
- Generation submission stays **not** wired (§1.4): this section identifies
  *which* captcha guards the route, it does not remove the gate.

Never assume captcha is required: call the captured flow and handle both answers.

**The app's route is a different route behind a different gate — `[T1]`
2026-11-26.** The mobile client posts `POST /api/generate/v2` (not `v2-web/`)
with `Suno-AppAttest-Platform/-Assertion/-Nonce/-Key-Id`, after taking a nonce
from `POST /api/device_attestation/nonce` (§5.16). Same batch envelope as the web
route (`id`, `clips[]`, `batch_size`, `status`, `created_at`), answering
`status: "running"` with two clips. Not interchangeable: the assertion is
hardware-backed and registered with Apple against that bundle id, so a desktop
cannot mint one and the app route never bypasses the web captcha. Generation
submission stays unwired for both captured routes.

**Generation submission — `[T1]`**

`POST /api/generate/v2-web/` was captured with a JSON body containing a
captcha token, generation type, title/tags/prompt text, model key, flags,
metadata, cover/continue/artist/persona references, a client transaction ID,
and lyrics-project linkage. The captured response contained a batch `id`,
`clips[]`, batch/model/status metadata, creation time, and batch size.

Those keys are capture-backed for that run only; they are deliberately **not** a
universal required schema:

- Model identifiers and availability are runtime data.
- Cover/continue/artist/persona fields are conditional.
- Client metadata is web-client state, not an API requirement.
- The response used `id` and `clips[]`; older prose claiming a mandatory
  `task_id` is not canonical.

**Completion polling — `[T1]` behavior, not a fixed `/api/gen/{id}` contract**

The 2026-08-25 capture observed submitted clips with empty `audio_url`, then
observed completion through:

1. `POST /api/feed/v3` using the captured cursor contract, and/or
2. `GET /api/clips/get_songs_by_ids` using repeated `ids` query parameters.

No fixed polling interval was established. `GET /api/gen/{id}` remains a
`[LEAD]`, not the canonical poll route.

**Lyrics co-writing — `[T1]`**

`POST /api/generate/cowrite-lyrics/` was a single-shot request/response. The
captured response exposed a lyrics request ID, lyrics ID, and edited lyrics.
No polling was observed for that call.

### 5.5 Notification, following, and explore contracts

**Mark notifications read — `[T1]`**

`POST /api/notification/v2/read` used JSON with `all` (boolean) and
`before_datetime_utc` (string), and returned a 200 object containing a `status`
string. The capture does not establish a complete status enum.

All three routes stay `[T1]` on capture despite the 2026-09-28/30 recon's
**static negative** (zero `/api/notification*` in ~96 bundle chunks); §4.8 records
why that demotes nothing. Never resolve the disagreement by deleting the surface.

**Following feed — `[T1]` route, `[VERIFY]` subsequent-page behavior**

`POST /api/social/following-feed` used JSON with numeric `page_size` plus string
`ranking_method` and `result_type`. The 200 response contained
`first_item_timestamp`, `last_item_timestamp`, `page_size`, and `items[]`.
Observed item variants were clip, comment, and followed-user-profile shapes. No
next-page token or cursor was captured, so later-page behavior remains
`[VERIFY]`.

**Explore feed — `[T1]`**

`POST /api/unified/explore` used JSON with `cursor` as a string or `null`. Its
200 response contained `feeds[]` and `next_cursor`; the captured feed objects
included identifier/title, metadata, items, presentation, and logging-context
fields. Exact presentation and logging schemas are intentionally not promoted
beyond those observed categories.

### 5.6 Three-step audio upload contract

**1. Initialize — `[T1]`**

`POST /api/uploads/audio/` used JSON with string `extension` and `upload_type`.
The 200 response contained an opaque upload `id`, a temporary `url`,
`is_file_uploaded`, and a `fields` object with `AWSAccessKeyId`, `Content-Type`,
`key`, `policy`, and `signature`.

**2. Direct storage upload — `[T1]`**

POST multipart form data to the **returned** storage URL with the returned
fields plus `file`. The captured leg returned 204. Do not substitute a
hard-coded bucket URL, synthesize policy fields, attach the Suno bearer, log
the temporary URL/fields, or retain them beyond the upload operation.

**3. Finish — `[T1]`**

`POST /api/uploads/audio/{id}/upload-finish/` used JSON with boolean
`agreed_to_vip_upload_terms` and string `upload_filename` and `upload_type`.
The 200 response was an empty object.

This proves the initialize → direct multipart → finish transport sequence only.
The original export did not capture `initialize-clip`, processing-status, or
upload-to-generation linkage. **HAR-11 closed all three on 2026-11-06** — see
§5.14, which owns the link to a clip, the vocal-stem extraction and poll, and
the persona that makes the upload reusable. `finish` here returns an empty
object in both captures; the clip id comes from `initialize-clip`, not from
`finish`.

### 5.7 Other captured analysis contracts

- `GET /api/gen/{id}/aligned_lyrics/v2/` returned `aligned_words[]` with
  `word`, `start_s`, `end_s`, `success`, and `p_align`, plus opaque auxiliary
  objects. The older `start_time`/`end_time` field claim is superseded.
  `[T1]`
- `POST /api/gen/{id}/downbeats_streaming/v2` accepted `{}` and returned a
  complete downbeat analysis object in one response despite the route name.
  `[T1]`
- `GET /api/gen/{id}/waveform-aggregates` returned multi-resolution waveform
  aggregate levels. `[T1]`
- `GET /api/video/generate/{clip_id}/status/` and
  `POST /api/video_gen/pending_batches` were captured. `[T1]`
- `POST /api/lyrics-projects`,
  `POST /api/lyrics-projects/{id}/flush`, and both methods on
  `/api/prompts/v2` were captured, but their complete mutation schemas are not
  reproduced here. `[T1] route/method; schema intentionally conservative]`

### 5.8 Routes whose detailed schemas remain uncaptured

A recovered **request** contract says what to send, nothing about what comes back.
Hence two families:

**Request captured, response not** — writable, with no documented success or
failure envelope:

- Library and playlist mutations — see section 5.9 for the recovered request
  set; **responses are captured since 2026-10-26 in §5.13**, so this family is
  in the list for the routes §5.13 did not touch, not for the whole set
- Billing mutations (section 5.10), which are additionally excluded on purpose
- Prompt mutation payloads beyond captured route/method evidence
- ~~Audio-upload `initialize-clip`, processing status, generation linkage, and
  post-finish lifecycle~~ **captured 2026-11-06, §5.14** — the link is
  `initialize-clip` → `clip_id`, extraction is `vox-stem` + `processed_clip`
  poll, and the consumer is `persona/create/`
- Download preparation, ZIP export, and exact `Content-Disposition`/filename
  behaviour
- Persona/custom-model creation, training, archive, and voice verification
- Checkout, portal, payment-method, and survey surfaces

**No contract on either axis** — do not write a client against these at all:

- Project/collaboration creation and Studio save/render operations
- Lyrics generation, infill, mashup, pair, concat, merge, extend, and cover
  variants other than the captured v2-web submission
- Comments, follows, and song-copy behavior
- Feature-gate values, entitlement matrices, and client cache contents
- Orpheus chat/history/model contracts
- Validation/error envelopes generally (section 6)

Capture request and response before writing a client for either family; the lead
inventory is in [`OBSERVED-LEADS.md`](OBSERVED-LEADS.md).

### 5.9 Recovered library and playlist mutation request contracts — `[T1]` (request side)

**Response shapes for this subset are in §5.13.** The 2026-09-30 recon sent an
empty object to each write route, then wrong-typed values; the validation error
names every required field, its type and — for enums — the full member list.
**Nothing was created**: each payload was rejected by the validator or by a
lookup on a non-existent id. 64 write endpoints were probed; the library and
playlist subset is recorded here.

| Method | Path | Required request fields | Server-side rule not expressible in the schema |
|---|---|---|---|
| POST | `/api/gen/{gen_id}/set_visibility/` | `is_public: boolean` | **"Cannot make trashed clips public."** Observed by reaching the handler, not by validation. |
| POST | `/api/clips/{clip_id}/toggle_remixes/` | `can_remix: boolean` | — |
| POST | `/api/clips/{clip_id}/toggle_show_remixes` | `show_remix: boolean` | — |
| POST | `/api/gen/{gen_id}/update_feedback_state/` | `feedback_reason: string` | — |
| POST | `/api/share/link` | `content_id: string`, `content_type: string` | — |
| POST | `/api/playlist/set_metadata` | `name: string`, `description: string`, `playlist_id: string` | — |
| POST | `/api/playlist/update_clips/` | `playlist_id: string`, `metadata: object`, `update_type: ENUM {add, remove, remove_by_id, reorder}` | — |
| POST | `/api/playlist/v2/{id}/cover-image` | `id: string`, `type: ENUM {generated}` | — |
| POST | `/api/playlist/v2/{id}/tracks/add` | `clip_ids: array` | **`clip_ids` must hold between 1 and 100 items.** |
| POST | `/api/playlist/v2/{id}/tracks/remove` | `clip_ids: array` | **1–100 items.** |
| POST | `/api/playlist/v2/{id}/tracks/reorder-by-index` | `positions: array` | — |

Four rules bound them:

- **Bodies are flat.** The error's `loc` chain is manufactured (§1.5); every
  field above is a top-level key.
- **A required-field list is a minimum, not a maximum** — it is what the server
  rejected for. Unlisted optional fields may exist.
- **A probe `4xx` is not a response contract.** The only response facts here are
  rejections; no success body was observed.
- **Neighbouring routes are not covered.** `POST /api/playlist/create/`,
  `/api/playlist/trash/`, `/api/gen/{gen_id}/set_metadata/` and
  `/api/gen/{gen_id}/update_reaction_type/` are §4.10 rows.
  `POST /api/gen/trash` answered 200 on a restore click (2026-11-06, §4.12):
  existence `[T1]`, body from the HAR (`{trash, clip_ids}`). `POST
  /api/clips/delete/` answered `404`; no `DELETE` on any route was probed, so a
  `DELETE` spelling is unproved. Existence, contract and entitlement are three
  independent axes (§1.1) — a captured field is not permission to act.

### 5.10 Known surfaces that are deliberately excluded

Recorded so absence is not read as oversight. Each exists and is **not
implemented on purpose**; adding one is a product decision.

**Money-moving billing mutations.** `cancel-sub`, `cancel-sub/undo`,
`change-plan`, `change-plan/preview`, `pause-sub`, `unpause-sub`,
`accept-sub-coupon`, `auto-reload/enable|disable` — each confirmed POST-only
(`405` on `GET`/`OPTIONS`), bodies deliberately unprobed. A desktop client that
can cancel, re-plan or discount a subscription is a permanent support and ToS
burden. The §4.1 read-only surface stays.

**Legal and privacy consent writes.** `PUT /api/privacy/data-sharing-consent`,
`POST /api/user/vip_program_acceptance` write consent records on the user's
behalf; unprobed route strings. A third-party client able to record consent
carries consequences its author cannot discharge.

The 2026-09 corpus shows the body (`{accepted: <bool>}`) and reads
`accepted_vip_program_tos` / `data_sharing_consent` off the user object. **Easy
to call, still excluded** — the contract is `[LEAD]`-visible, the probe was
never run, and no body belongs in a third-party consent record.

**Contest clip downloads.** `remix-contest-disable-downloads` is live in
production; contest clips are download-restricted server-side, so no download
path may be built for them.

**Staff backoffice.** `/b-side/*` (84 routes incl. impersonation) is in neither
the deployed page set nor the API surface — authorization by non-deployment.
Responsible-disclosure material, never a surface to build on.

For all of the above: existence observed, contract not, entitlement not ours to
grant — leave the switch off.

### 5.11 Content-rights (mango) response schema and the encrypted media form -- `[T1]` 2026-10-22

`POST /api/mango/rights` has been catalogued since the 2026-08-25 Burp corpus
(§4.6) with its payload unreproduced. The 2026-10-22 capture is the first to show
the shape *and* use it, and was taken **anonymously**: no `Authorization`, no
cookie, no `Device-Id`.

**Request** (`https://studio-api-prod.suno.com`, section 2.1):

```json
{ "content_params": { "content_id": "<clip uuid>", "content_type": "clip" } }
```

`Content-Type: application/json`. `content_type` was `"clip"` in every
observation.

**Response** -- `200`, and the object carries exactly three fields:

| Field | Shape | Meaning |
|---|---|---|
| `key` | base64, 60 chars (44 bytes) | AES-GCM-wrapped **content key** |
| `iv` | base64, 60 chars (44 bytes) | AES-GCM-wrapped **CTR counter** |
| `glt` | string, 197 chars | guest license token -- the anonymous session's key material |

Each blob is `12-byte GCM nonce || 16-byte ciphertext || 16-byte tag`, so the
plaintext is 16 bytes: an **AES-128** content key and a 16-byte counter block. No
expiry, key id or algorithm field — the shape is fixed.

**The unwrap, as the server's client does it.** Wrapping key is `SHA-256` of the
session token (the bearer when authenticated, otherwise the response's `glt`);
AES-GCM with a 12-byte nonce (the blob's first 12 bytes) and **AAD = the
`content_id` string**. A wrong token, clip id or blob is a GCM **authentication
failure** — no wrong-but-decryptable output, so this step *verifies*. That is
what makes the anonymous path safe: the server cannot be asked for a key we
cannot prove.

**The media form.** The `media_urls[]` entry carrying `encoding` points at the
CloudFront progressive host and its body is **encrypted**: `Content-Type:
audio/mp4`, `Accept-Ranges: bytes`, first bytes high-entropy rather than a
container header. Decrypting with the unwrapped key and counter (AES-128-**CTR**,
128-bit big-endian counter, per 16-byte block) yields an MP4 starting
`ftypisom` — the encrypted body *is* the `audio/mp4` file, the container itself is
not encrypted (no CENC `encv`/`sinf` box, one CTR stream, so any
16-byte-aligned byte range decrypts).

Observed 2026-10-22: 2140 of 2140 `media_urls[]` entries in this client's synced
library were `content_type: "m4a-opus"`, `delivery: "progressive"`,
`encoding: "1.0.0"`, on the allowlisted CloudFront host, **no query string** —
unsigned, needs no credential.

**Authenticated variant, same day.** A request with `Authorization: Bearer
<clerk jwt>` returned `200` with **no `glt`** (two fields) and unwrapped with
`SHA-256(bearer)`. So the server wraps with the SHA-256 of whatever token the
request carried and issues a guest token when there was none. The client
implements exactly that: send the bearer, unwrap with its digest first, fall back
to `glt`, refuse when neither unwraps.

**Not captured:** the `streaming` delivery, `webm-opus`, and the 2026-09-24 `mp3`
form — so not implemented. Nothing observed about a paid-tier or lossless
variant; the download-preparation family (§1.4) may still lead there.

**Corroboration (`[LEAD]`, not evidence).** The site bundle does the same two
steps as `fetchLicenseServerDataAndMedia` / `createDecryptTransform`: same
SHA-256 → AES-GCM → AES-CTR chain, AAD, 12-byte nonce, `glt` fallback. Bundle
text is not a capture (§1.1); it explains *why* the shape is the shape. The
bearer-first ordering above came from capture, not the bundle.

Reproduction: [`capture/README.md`](capture/README.md). No key, token, clip
id, or complete media URL from this capture appears in this repository.

### 5.12 Which host answers the rights call, and what it costs -- 2026-10-22

Three routes probed live on 2026-10-22 while wiring the decrypt, because a
second-hand claim said the route had moved to `suno.com/api`. It has not, and a
wrong host is a 404 that reads like a dead route.

| URL | Result |
|---|---|
| `https://studio-api-prod.suno.com/api/mango/rights` | **200**, `key`/`iv`/`glt` (anonymous) |
| `https://studio-api.prod.suno.com/api/mango/rights` | **200** (anonymous) |
| `https://suno.com/api/mango/rights` | **404** -- a Next.js error page, not an API |

The site's client agrees: its service worker receives its API base from the page
(`sendApiSetup(token ? {Authorization: Bearer <token>} : {},
"https://studio-api-prod.suno.com")`) and fetches `${apiBase}/api/mango/rights`
(`suno.com/sw.js`, `fetchDrmKey`). Desktop and browser use the same route, host
and body.

**What the call is, and is not.** It is the PLAYBACK licence: called when a clip
starts, limited client-side to one request per second, cached per clip for an
hour (`CONTENT_KEY_CACHE_TIME = 3 600 000`, keyed `content_id:content_type`,
reporting `keySource` cache-vs-network). It answers a fully anonymous request,
which a metered route could not. The metered route is the DOWNLOAD product,
`GET /api/download/clip/{clip_id}?format=mp3`, behind the site's Download button
and its "download credits" upsell. This client calls none of it.

**Suno's browser-only shortcut.** The worker also exposes
`/_sw-mango/manifest.m3u8?...` and `/_sw-mango/passthrough?...`, which fetch the
encrypted asset, call the same rights route, and serve DECRYPTED bytes as HLS or
a whole file. Third-party downloaders use it (a Playwright-driven Chromium
fetching the passthrough URL; another remuxing plaintext HLS segments) — the
worker they lean on *is* the rights + AES-CTR chain, running in the browser. A
service worker only intercepts pages it controls, so a native client cannot call
`/_sw-mango/*`; it must reimplement the two steps, which is what `MangoLicense`
+ `MangoCrypto` + `SunoDownloader` do, and why the client makes one licence
request per clip per hour rather than one per play.

### 5.13 Mutation and account response shapes, captured live — `[T1]` 2026-10-26

Driven against a signed-in account: a real control where the UI has one, else the
client's own bodies against §5.9 routes. **Everything below is a response
shape** — the half §5.9 never had. Every reversible change was undone in the same
run (reaction cleared, permissions and visibility restored); scratch playlists
trashed.

#### Reactions and clip flags

| Route | Request | Response |
|---|---|---|
| `POST /gen/{id}/update_reaction_type/` | `{"reaction":"LIKE","recommendation_metadata":{}}` | `{play_count, skip_count, flagged, reaction_type:"L", clip, updated_at}` |
| same | `{"reaction":"DISLIKE","recommendation_metadata":{}}` | same shape, `reaction_type:"D"` |
| same | `{"reaction":null,"recommendation_metadata":{}}` | same shape **without `reaction_type`** |
| `POST /clips/{id}/toggle_remixes/` | `{"can_remix":bool}` | `{clip_id, can_remix}` — 71 bytes |
| `POST /clips/{id}/toggle_show_remixes` | `{"show_remix":bool}` | `{clip_id, show_remix}` — 71 bytes |

`clip` in the reaction response is an **id string**, not the clip. `reaction_type` is
the initial of the request value and is **absent** when cleared — never `""`.

#### Visibility

`POST /gen/{id}/set_visibility/` with `{"is_public":bool}` returns the **entire updated
clip** at the top level (10 076 bytes for a short clip), not `{clip: …}`. It carries one
key the feed's copy did not: `pending_publish`.

#### Playlist CRUD

| Route | Request | Response |
|---|---|---|
| `POST /playlist/create/` | `{name, description}` | the full playlist object (25 keys; `entity_type, id, name, playlist_clips[], image_url, num_total_results, current_page, is_owned, is_trashed, is_public, is_hidden, user_display_name, user_handle, user_avatar_image_url, user_is_verified, description, reaction, upvote_count, dislike_count, flag_count, skip_count, play_count, song_count, is_discover_playlist, copy_failures`) |
| `POST /playlist/set_metadata/` | `{playlist_id, name, description}` | the playlist object again, 456 bytes, **without** `image_url`/user fields |
| `POST /playlist/v2/{id}/tracks/add` | `{clip_ids:[…]}` | `{successes, failures}` — 111 bytes for two |
| `POST /playlist/v2/{id}/tracks/remove` | `{clip_ids:[…]}` | `{successes, failures}` |
| `POST /playlist/v2/{id}/tracks/reorder-by-index` | `{positions:[{clip_id, index}]}` | `{success, updated_fields, errors}` — 66 bytes |
| `POST /playlist/trash/` | `{"playlist_id":"<id>"}` **flat** | **`204 No Content`, empty body** |
| `POST /playlist/v2/{id}/cover-image` | `{cover_source:{id, type}}`, `type ∈ {"generated","visual"}` | 404 `{status_code, detail, detail_fallback, error_type:"cover_source_not_found", retryable:false}` when `id` is not an image id |

**Three traps, each measured:**

1. **`trash` is the only 204 here, and its 422 misreports the field path.**
   `{"spec":{"playlist_id":…}}` answers `422 … loc ["body","spec","playlist_id"]`
   even when `spec.playlist_id` is present: the route accepts more than one body
   schema and FastAPI reports the *last* variant's error. Flat
   `{"playlist_id": …}` works, and success is an empty 204 — a client that parses
   a body fails on the *success* path.
2. **`tracks/add`, `tracks/remove` report per-clip outcome**, not a status:
   `{successes, failures}`. A 200 with every id in `failures` is a failure.
3. **A cover image is an image id, not a clip id.** A clip id gives a clean
   `404 cover_source_not_found` (`retryable:false`) — diagnosable, but the caller
   must know the source is an image.

#### Account and quota (`GET /billing/info/`)

11.9 KB of account state, and the single route a credits readout needs. Top-level keys: `subscription_platform, is_active, is_past_due,
credits, subscription_type, subscription_anchor, subscription_id, renews_on, period,
monthly_usage, monthly_limit, credit_packs, download_credit_packs, plan, models,
max_active_custom_models, max_custom_model_clips, plan_price, plan_currency,
plan_currency_price, default_currency, eligible_currencies, country_code,
payment_method_type, can_upgrade_immediately, plans, accessible_features,
revcat_subscriptions_offering_id, total_credits_left, free_persona_clips_remaining,
free_cover_clips_remaining, free_remasters_remaining, free_mobile_remasters_remaining,
free_mobile_v4_gens_remaining, free_web_v4_gens_remaining, free_vox_gens_remaining,
has_been_subscriber_before, last_subscription_period_end, has_valid_school_email,
has_been_student_subscriber_before, day0_boost, promotions, audio_upload_limits,
voice_upload_limits, voice_record_limits, agentic_limits, period_end,
remaster_model_types, download_usage, is_pause_scheduled, is_paused, is_gifted`.

The numbers that matter for a UI: **`total_credits_left`** is what the site shows as
"Credits Remaining" (8 234 in the capture), `monthly_usage` / `monthly_limit` are the
period's spend against the plan allowance (2 290 of 10 000), `credits` is a smaller
per-action balance (524), and `download_usage` carries the download allowance the
account page shows as "Downloads Remaining" (57). `renews_on` / `period_end` give the
billing date. `plan` names the tier; `plans` and `accessible_features` are the catalogue
and the entitlement list.

Two read-only companions: `GET /session/` → `{user, models, roles, flags, configs,
experiments, statsig_custom_properties, data_sharing_consent}`, and
`GET /user/user_config/` → the publication defaults and player preferences
(`publish_remix_default`, `publish_pin_default`, `publish_comment_default`,
`player_play_related`, `player_play_next_queued`, `show_credits`,
`notification_preferences`, `data_restrictions_*`).

**Not captured:** `suno_chat/rooms` and `visual/models` bodies (403
`feature_disabled` for this account on 2026-11-06), and dislike on another
user's discover-feed clip. The `cover-image` id space **was** captured (§5.15):
`POST /gen/prompt_image/` returns `image_s3_id`, the id
`{"cover_source":{"id":…,"type":"generated"}}` expects. Billing beyond reads
(`checkout`, `portal`, payment methods) is excluded by §5.10.

### 5.14 Audio upload → vocal stem → persona, and the model capability matrix — `[T1]` 2026-11-05/06

The "upload your own audio" chain for cover / mashup / inspiration, in the order
the site runs it. All bodies are the site's own.

**Step 1 — reserve an upload.** `POST /uploads/audio/`

```json
{"extension": "wav", "upload_type": "audio_recording"}
```

Response `{id, url, fields, is_file_uploaded}`. `url` + `fields` are a signed S3
POST policy; bytes go to `suno-uploads.s3.amazonaws.com` as multipart form data
with those fields verbatim (204). Never construct the URL or fields (§2.2).

**Step 2 — make it a clip.** `POST /uploads/audio/{id}/initialize-clip/`

```json
{"user_reviewed_tags": true}
```

Response `{clip_id, rights_clearance_available}` — the gate on whether the upload
can feed a persona or cover. Treat `false` as "ask the user, do not guess".

**Step 3 — finalize.** `POST /uploads/audio/{id}/upload-finish/`

```json
{"upload_type": "audio_recording",
 "upload_filename": "….wav",
 "agreed_to_vip_upload_terms": false}
```

**Step 4 — extract a vocal stem.** `POST /clip/{clip_id}/vox-stem`

```json
{"vocal_start_s": 45, "vocal_end_s": 74}
```

Response `{id, status, source_clip_id, vocal_start_s, vocal_end_s}`. `id` is a
**processed-clip** id, not a gen id; the range must come from the user's
selection — no auto-detect route is captured.

**Step 5 — poll it.** `GET /processed_clip/{pack_id}` → the same five keys plus
`vocal_audio_url` once `status` settles; the stem then downloads from
`suno-data-uploads.s3.amazonaws.com/studio/uploads/processed_{id}_vocals.m4a`.

**Step 6 — create the persona.** `POST /persona/create/`

```json
{"root_clip_id": "<gen clip>", "name": "…", "description": "…",
 "is_public": false, "persona_type": "vox",
 "vox_audio_id": "<processed-clip id>", "vocal_start_s": 13.11,
 "vocal_end_s": 178.22, "user_input_styles": "…",
 "clips": ["<gen clip>"]}
```

A persona is the reusable artifact generation later conditions on — what makes
voice-consistent covers and mashups possible. Creation spends credits.

**Not captured:** `upload_type` beyond `audio_recording` (named values seen
elsewhere: `Song Demo`, `Voice`, `Sample`), the failure envelope when
`rights_clearance_available` is `false`, and whether `project/{id}/clips`
`update_type` accepts `remove`.

#### Model capabilities — `GET /custom-model/shared`

The only server-side statement of what a model can do. Response
`{generation_config, items}`, where `generation_config` is
`{major_version, capabilities, allowed_condition_combinations, max_lengths}`.
Captured `capabilities` (18): `generate`, `extend`, `upload_extend`, `cover`,
`cover_extend`, `artist_consistency`, `artist_cover`, `artist_extend`, `infill`,
`infill_intro`, `infill_outro`, `artist_infill`, `cover_infill`,
`playlist_condition`, `underpainting`, `overpainting`, `vox`, `vox_extend`.

`allowed_condition_combinations` is the real constraint on chaining modes: read
it, never assume two capabilities compose.

#### `POST /feed/v3` filter vocabulary (adds to §5.2)

23 distinct keys observed in one session, all inside `filters`, values as the
strings `"True"`/`"False"` rather than booleans: `disliked`, `public`,
`trashed`, `unlocked`, `upload`, `fullSong`, `fromStudioProject`, `stem`,
`stemComplement` (presence objects), `persona` (`{presence, personaId}`),
`user` (`{presence, userId}`), `workspace` (`{presence, workspaceId}` where
`"default"` is the fallback), `sort`
(`{sortBy ∈ upvote_count|created_at, sortDirection ∈ asc|desc}`). Paging is a
cursor: pass the last clip id as `cursor` with `limit`.

### 5.15 Voice verification, Listen for Credits, and cover-art image ids — `[T1]` 2026-11-06

Three families that were `[LEAD]` before this session, all from the persona HAR
(§4.11).

#### Voice verification — the write half of a persona voice

`T0349` called this capture-gated. Four calls; the two stem routes differ by what
they take as input.

```
GET  /voice-verification/phrase/
     -> {phrase_id, phrase_text}
POST /uploads/audio/ -> signed S3 POST -> initialize-clip/ -> upload-finish/
POST /processed_clip/voice-vox-stem
     {"upload_id": "<upload>", "recording_type": "verification"}
     -> {id, status: "submitted", voice_recording_id, vocal_start_s, vocal_end_s}
     (the timed variant sends vocal_start_s/vocal_end_s instead of recording_type,
      and the response omits recording_type)
POST /voice-verification/
     {"voice_recording_id": …, "verification_recording_id": …, "phrase_id": …}
GET  /voice-verification/{id}
     -> {id, status: "approved", verification_prompt_text, …}
```

`/processed_clip/voice-vox-stem` takes an **upload** id; `/clip/{id}/vox-stem`
(§5.14) takes a **gen clip** id. The wrong kind is an error, not a fallback.

`status` was only seen as `"submitted"` then `"approved"`. Do not invent a
rejection vocabulary.

#### Listen for Credits — a route family that ADDS credits

`GET /labs/configs` lists the lab as `listen-and-rank`. The program pays credits
for rating clips on prompt-following, which makes it the only surface found that
increases the balance instead of spending it.

| Route | Contract |
|---|---|
| `GET /preferences/summary` | `{tasks_completed, credits_processed, credits_waiting, tasks_available, daily_submit_limit_reached, daily_submit_cap: 200, next_available_in_seconds, rater_profile_required, rater_profile_completed, …}` |
| `GET /preferences/tasks` | `{task_id, review_items:[{key, url, …}], project, project_category}` — `url` points at an mp3 in `suno-data-uploads.s3.amazonaws.com/labelmaker-inputs/…` |
| `POST /preferences/submit` | `{task_id, preference:{<key>:<key>}, feedback, listen_time_seconds:{<key>:<seconds>}}`; **403 `verification_required`** with `retryable:false` until the rater profile and captcha are satisfied |
| `POST /preferences/tasks/release-buffer` | Empty body -> 200. Returns a claimed task. |
| `GET /preferences/rewards` | Streak program: `current_streak_days`, `tasks_today`, `min_tasks_per_streak_day: 5`, `claimable[]`, `next_reward{reward_key, credits, interval_days, days_remaining}` |
| `GET /preferences/stats` | `{tasks_completed, credits_earned, listening_seconds, projects_contributed, active_days, current_streak_days, longest_streak_days, …}` |
| `GET /preferences/leaderboard` | `{window:"daily", metric:"credits", window_start, window_end, entries:[{rank, handle, display_name, avatar_image_url, …}]}` |
| `GET /preferences/profile` | `{}` until filled |
| `PUT /preferences/profile` | `{creator_type, musical_background, preferred_genres[], other_genres, language_fluencies[], other_languages, listening_setup, …}` -> `{profile:{…}}` |
| `GET /survey/survey-questions/{slug}` | `{questions:[{id, slug, prompt, type, options[], is_required, order}]}`; observed slug `listen_and_rank` |

Two consequences: submission is captcha-gated in practice, so a headless loop
cannot farm it; and `release-buffer` exists because tasks can be claimed and
abandoned — claiming without releasing degrades the account's task availability.

#### Cover-art image ids — the space §5.13 said was missing

`POST /gen/prompt_image/` with `{prompt}` answers
`{image_url, image_s3_id, upload_id}`, where `image_s3_id` is of the form
`image_<uuid>`. That is exactly what `POST /playlist/v2/{id}/cover-image` wants:

```json
{"cover_source": {"id": "<image_s3_id>", "type": "generated"}}
```

`POST /video_gen/image/generate` (§4.10) is the batched variant needing
`video_gen/poll_batches`; `gen/prompt_image/` is single-image and synchronous.
Both from the same account.

#### Feature-gated surfaces — record the 403, do not "fix" it

`POST /suno_chat/rooms` → `403 {"error_type":"feature_disabled","detail":"Suno
Chat isn't available right now.","retryable":false}`; `GET /visual/models` →
`403 ... "Visuals aren't available right now."`. **Account/feature gates**, not
client bugs. `GET /v2/integrations` answers `{connections: []}` — the in-app
connector list where an MCP connection would appear.

**`visual/models` reopened on 2026-11-26: the gate is per account and the body
exists.** The same account answered `200` with the whole matrix (§4.13, §5.16),
so the 403 means "this account cannot use Visuals *now*", never "there is no
Visuals API". The matrix, not a document, is where a client learns what a visual
model can do.

### 5.16 The app's gates and its new families — `[T1]` 2026-11-26

Bodies are the app's own (§4.13). Only `clips/clip_roots` is wired; the rest is
recorded and deliberately not called, and the App Attest pair is recorded
precisely **because** it must never be.

#### App Attest — the app-side generation gate

```http
POST /api/device_attestation/nonce
Authorization: Bearer …            session-id: …        X-Suno-Client: iOS …
(no body)                          -> 200 {"nonce": "<opaque>"}

POST /api/generate/v2
Suno-AppAttest-Platform: ios
Suno-AppAttest-Assertion: <assertion>
Suno-AppAttest-Nonce: <nonce>
Suno-AppAttest-Key-Id: <key id>
Authorization: Bearer …            anonymous-id: …      X-Suno-Region: CA
```

The response is the §5.4 batch envelope (`id`, `clips[]`, `batch_size: 2`,
`status: "running"`, `created_at`): same *pipeline*, different **gate**.

**What the assertion is, and why this client never tries.** App Attest assertions
come from a hardware-backed key that Apple provisioned for that installation and
bound to the app's bundle id; the server validates them with Apple. A desktop
process can neither mint one nor request one for another app, so the gate is
**unpassable by construction**, not by missing work — the phone holds an
attestation key, and that is the whole answer.

Not established: whether non-generation writes also need the assertion (only the
generation submit was observed), its lifetime or key-id lifecycle, and whether
`nonce` is single-use. Build on none of them.

#### Lyrics generation — `generate/lyrics`, not co-write

```json
POST /api/generate/lyrics
{"make_instrumental": false,
 "prompt": "[Verse 1]\n…"}                       -> {"id": "<lyrics id>"}

GET  /api/generate/lyrics/{id}
   -> {"text": "", "title": "", "status": "running", "error_message": ""}
```

A **different product** from `generate/cowrite-lyrics` (§4.4): co-write edits
supplied text in one shot; this *generates* from a prompt and is polled. The
observed poll was `running` with an empty `error_message`, so the terminal
`status` is uncaptured, and "not `running` means done" is not evidence. Treat a
non-empty `error_message` as failure regardless of `status`.

#### The autoplay seed — `queue/start`

```json
POST /api/queue/start
{"container_type": "synthetic_playlist", "override": false,
 "queue_id": "<uuid>", "device_id": "<64 hex>",
 "version_id": "<uuid>", "context_id": "my_songs",
 "device_name": "Apple iPhone",
 "seed_item": {"content_type": "clip", "content_id": "<clip id>"}}

-> {"version_id": "<uuid>",
    "state": {"context_container_type": "synthetic_playlist",
              "context_id": "my_songs", "injected_items": [],
              "version_id": "<uuid>"}}
```

`queue_id` and `version_id` were **client-minted** fresh UUIDs, `device_id` a
64-hex value, `context_id` the literal `"my_songs"`. The response's `version_id`
was a **different** UUID, so the server's queue version is its own — never assume
the client's was accepted. Two traps: `injected_items: []` is only the *injected*
set (an empty array does **not** mean an empty queue; the seed rides in
`seed_item`), and only `override: false` is captured, so what `true` replaces is
unproven. **No queue read is captured** — this route starts one, nothing says how
to list it.

#### `clips/clip_roots` — what the clip *is*

```json
GET /api/clips/clip_roots?clip_id=<clip id>
-> {"clips": [], "clip_attribution_type": "original"}
```

The other side of `clips/{id}/attribution` (§4.6): attribution says "derived from
what", this says "is it a root at all". Its observed answer for an original song
is an **empty `clips[]` with `"original"`** — a real answer, not a failed read.
`"original"` is the only captured `clip_attribution_type`, so the derived value is
unknown; never guess it from the field name. This family *is* wired:
`SunoClipDetailService::parseRoots` keeps an absent array distinct from an empty
one, and a missing type renders as nothing rather than "original".

#### Playlist sync tokens — `playlist/sync/v2`

```json
POST /api/playlist/sync/v2
{"playlists": {"<playlist id>": "<base64 token>"}}
-> {"playlists": [{"playlist_id": "<id>", "sync_token": "<base64 token>"}]}
```

The token is opaque and server-issued, and the answer **echoed back the token the
request sent** — not a demonstrated new version. The capture shows a round trip
and nothing about minting, advancing or invalidating a token, so the route's
purpose is uncaptured. Build nothing beyond storing and echoing a token.

#### Visuals — the matrix, and one generation

`GET /visual/models` answered `200` with `{models:[{id, label, tier, mediaType,
provider, description, resolutions, aspects, durations, chainedDurations,
defaultTakes, maxTakes, maxPromptChars, maxReferenceImages, referenceMode,
tasks[], plans[], staffOnly, credits}]}`. The observed matrix:

| Model | Media | Tier | Resolution | Tasks | Credits | Prompt cap |
|---|---|---|---|---|---|---|
| `video-1` | video | Fast | 480p | `text_to_video`, `image_to_video`, `extend` | `perSecond.480p` 15 | 30 000 |
| `video-2` | video | Standard | 720p | same | `perSecond.720p` 30 | 30 000 |
| `image-1` | image | Fast | — | `text_to_image`, `image_edit` | `perGeneration` 1 | 800 |
| `image-2` | image | Standard | — | same | `perGeneration` 25 | 47 199 |
| `image-4` | image | Max | — | same | `perGeneration` 50 | 47 199 |

Video entries: `durations` 5–15 s, `chainedDurations` `[30,60]`,
`referenceMode: "first_last"`, `maxReferenceImages: 2`. Image entries:
`referenceMode: "references"`, up to 4. `defaultTakes` and `maxTakes` are `2`
everywhere. **Credits are per-model server data** — never derive a cost from a
tier name, never read `perGeneration` as the session catalog's per-song cost.

One submit, two takes:

```json
POST /visual/generations
{"prompt": "…", "model": "image-1",
 "idempotencyKey": "<client uuid>", "aspect": "9:16",
 "task": "text_to_image"}

-> {"aspect": "9:16", "id": "gen_…", "mediaType": "image",
    "model": "image-1", "origin": "visual", "prompt": "…",
    "requestId": "req_…", "rev": 3, "runId": "<uuid>",
    "status": "queued", "takeCount": 2,
    "takes": [{"creationId": "crt_…", "take": 1, "status": "pending"}],
    "credits": {"charged": 0, "refunded": 0, "reserved": 1},
    "eta": {"expectedMs": 10634, "predictedAt": …, "level": "learned"},
    "task": "text_to_image", "createdAt": …, "updatedAt": …}

GET /visual/generations/{id}
-> the same envelope, "status": "running",
   "takes": [{"creationId": "crt_…", "take": 1, "providerPhase": "queued"}]
```

**A request is two generations:** `takeCount: 2`, two `creationId`s, one
`credits.reserved: 1`. Show the take count *before* submitting and never reuse
`idempotencyKey`. `eta` is a server prediction, not a promise. No completed
generation (no image URL), no `image_edit`, and no video task body was captured,
so this family stays **read-only research** until one completes.

#### Reference-image upload, and the batch cover-art poll

`POST /visual/assets/uploads` `{bytes, contentType:"image/jpeg"}` answered `201`
with a body not reproduced here (4 131 bytes), so the initializer's key set is
uncaptured; the only id is the one `.../uploads/{id}/complete` receives. That
call answered `{contentType, createdAt, id, liked, mediaType, ownerUserId, rev,
s3Key, source:"uploaded", status:"pending"}`. `status: "pending"` is the
load-bearing part: moderation is later, so "complete" means "uploaded", not
"usable".

`POST /video_gen/image/generate` answered `{batch_id, status:"processing", title,
image_ids[]}`; `GET /video_gen/image/generate/{batch_id}` returns
`{images:[{id, image_url, status, display_order}]}`. Ids arrive before URLs: poll,
never construct a URL (§5.15).

#### The Clerk mint on the API host

```http
POST /api/clerk/v1/client/sessions/{sid}/tokens?_is_native=true
Cookie: __client_uat=…; __client_uat_…=…; __session=…; __session_…=…
(no Authorization, no body)
-> 200 {"jwt": "<access token>"}
   Set-Cookie: __session=…; __session_…=…; __client_uat=…; __client_uat_…=…
```

Three facts and one non-fact. **Same-host** — the API host proxies Clerk, so the
app refreshes without a cross-origin call. **Cookie-authenticated only** — no
`Authorization`, the refresh cookie is the credential. Access-token lifetime is
again **one hour** (`exp - iat` = 3600 s, `Set-Cookie` one hour out). Not
established: whether `_is_native=true` is required or diagnostic, and whether
this route accepts a cookie `auth.suno.com` would reject. The client keeps
**tokens-first, touch-fallback** on `auth.suno.com` (§3.1, Appendix A); this is a
third variant, recorded and not wired.

#### Persona reads — `is_trashed` and `get-loved-personas`

`GET /persona/get-personas?is_trashed=false` answered `{personas:[…]}`;
`GET /persona/get-loved-personas` the same array without a query key. Each entry
carries the persona's fields **plus `root_clip_id` and a fully nested `clip`**
(the `song_schema`), so a list renders without a second read per row. `is_trashed`
was the only query key, `false` the only value — a "show trashed" view has no
captured contract.

**What §4.13 does not settle:** whether the attestation gate also covers
non-generation writes; the terminal status of a lyrics generation; how a started
queue is read back; what `override: true` replaces; the derived
`clip_attribution_type`; what a playlist sync token is for; a completed
`visual/generations`; and whether `_is_native=true` is required. Each is a
capture target, not an inference.

One extrapolation worth naming: **every app route above was captured on
`studio-api-prod`, and `clips/clip_roots` is the only one this client calls on
`API_BASE`.** The bases are byte-identical for the routes probed on both (T0336),
but this route was not among them, so its `suno.com/a/api` spelling is `[VERIFY]`
while the route is `[T1]`. The wired caller settles the section empty on any
non-2xx, so a wrong base costs one request — not a wrong answer.

## 6. Errors, statuses, and rate limits

### 6.1 What the captures establish

- The 2026-08-25 Studio/auth session primarily captured successful 200
  responses, several 204 responses, and OAuth/handshake 302 redirects.
- The 2026-08-25 `auth.suno.com` export added two status shapes: the handshake
  and both Google legs answered **302** with a `Location`, and the captcha-gated
  heartbeat answered **204 No Content** with no body (§5.1) — the strongest
  single proof a route returns no credential.
- The 2026-09-24 export holds 74 direct Studio calls: 73 × 200, 1 × 204. Route
  evidence, not a universal success/error envelope.
- Feed, project, generation-submit and media-analysis routes returned JSON; some
  telemetry, upload-finish and direct-upload responses returned an empty body.
- The 2026-09-22 OAuth recon has no statuses or bodies, so it adds no status
  semantics.
- No reviewed capture provides a canonical Suno error-body schema.

### 6.2 What is not established

Do not promote these old claims as Suno contracts:

- `200` universally means every documented operation succeeded.
- `401` has one stable refresh/error-body shape.
- `403`, `404`, or `405` have stable Suno error JSON.
- `429` means insufficient credits.
- `430` means requests are too frequent.
- A generation or upload route has a fixed retry count or polling interval.

`429` and `430` meanings are explicitly unresolved. Generic HTTP handling and
captured metadata are fine; branching on the old “insufficient credits” /
“too frequent” folklore is not. Capture status, headers and a redacted body per
rate/quota path before encoding behaviour.

A `404` is not proof a scanned route never existed — it may be rollout,
entitlement, host/path drift, method mismatch or a bad request. A client-side
feature gate never substitutes for server authorization.

## 7. Model, entitlement, and runtime notes

| Topic | Canonical statement | Evidence |
|---|---|---|
| Model catalog | `GET /api/session/` returned `models[]` plus `user` and runtime configuration. `models[].major_version` and `models[].max_lengths.*` were JSON **integers**, while identifier/name/availability fields remained strings or structured values. Parse numeric fields as numbers with range checks; do not string-coerce them or hardcode an old model list. | `[T1]` Burp 2026-08-25 and 2026-09-24 |
| Account numeric fields | `user.total_clips` was an integer. Billing fields such as `credits`, `monthly_usage`, `monthly_limit`, and `total_credits_left` were integers, while plan/credit-pack price fields included floating-point numbers. Select the parser by field semantics; do not apply one integer conversion to every JSON number. | `[T1]` Burp 2026-09-24 |
| Generation model key | A generation capture used a model key and returned model metadata. The session catalog's numeric `major_version` is not, by itself, proof of the request `mv` string. Read the runtime external model key and availability; do not derive or hardcode a generation key from the integer alone. | `[T1]` generation capture; runtime catalog `[T1]` |
| Captured model identifiers | The captured model keys are **v6 `chirp-hawk`**, **v6-wild `chirp-hawk-wild`**, **v6-mini `chirp-goose`**, and remaster **`chirp-halibut`**, with `major_model_version` matching the tier. This supersedes any older claim that v3.5 is *the* captured model — v3.5 is one tier among several, and the captured account's own default remaster model reported `can_use: false`, a per-account entitlement distinct from `PlanFeature.Remaster`. | `[T1]` response values, 2026-09-30 |
| Credit arithmetic | Captured client constants put `CREDITS_PER_SONG = 5` while `canGenerateSong` requires at least 10 credits, and `CUSTOM_MODEL_CREDIT_COST = 100`. The threshold is therefore **not** the per-song cost; do not derive "enough credits for one song" from the cost alone. | `[LEAD]` client constants — runtime data, not a contract |
| Model duration/stem limits | Do not hardcode values from old V3/V4/V5/V5.5 summaries. Numeric limits in the session/billing catalog are account- and model-dependent runtime data. One asymmetry is captured and worth not flattening: `max_neg_tags` is 1000 on **every** model, while `max_tags` caps at 200 on v4 and below. | `[T1]` numeric catalog fields; `[LEAD]` constants; old hardcoded lists superseded |
| Prompt/title limits | Do not hardcode old character maxima. `models[].max_lengths.title`, `prompt`, `tags`, `negative_tags`, and `gpt_description_prompt` were captured as JSON integers; validate defensively before converting to application integers. | `[T1]` session shape; values are runtime data |
| Generation status | `submitted` and `complete` were observed. This is not the complete status vocabulary. | `[T1]` feed/generation captures |
| Polling | Captured completion was observed through feed/get-songs; no interval is canonical. | `[T1]` behavioral capture |
| Feature gates | Statsig routes are captured. Gate names/defaults/local-storage values from scans are leads, not server authorization. | `[T1]` route; `[LEAD]` values |
| Server feature flags | `GET /api/session/` returns a `flags` map that needs **no credentials**: **47** flags in production. The same corpus measures **58** on the staging tier. The machine-readable drift record, the findings write-up, and the disclosure all agree on **47 / 58**; the corpus's own long-form `endpoints.md` §6d figure of **51 is stale** and is superseded by the three that agree. Do not quote 51. Names captured include `studio`, `studio-v2`, `studio-clip-editor`, `editing-stems`, `generative-stems`, `stem-dryer`, `negative-tags`, `video-to-song`, `crop-remove`, `control-sliders`, `max-mode`, `remix`, `playlists`, `song-duration-control`, `agentic-simple`, `contest-hub`, `v3_alpha`, `v3p5`, `custom-model-v6-cutover`, and `remix-contest-disable-downloads`. | `[T1]` response values, 2026-09-30 |
| Gating planes | **At least seven independent planes** decide what a given account may see or do; none can be flipped client-side and the server enforces entitlements separately. See the note below. | `[T1]` response values; one plane `[LEAD]` |
| Billing/plan matrix | Billing exposes numeric credit, usage, download, upload, voice, agentic, and custom-model limits. Values remain account/time dependent; parse integer and floating-point fields according to their names, never as booleans or fixed plan constants. | `[T1]` Burp 2026-09-24 shape; entitlement interpretation remains runtime data |
| Upload limits | Billing returned numeric `audio_upload_limits.min` and `.max`; the old fixed two-minute claim remains non-canonical. Apply account/runtime limits rather than a hardcoded duration. | `[T1]` numeric shape 2026-09-24; fixed duration superseded |
| Stem counts | The old “12 stems” claim is not canonical without model/catalog or processing capture. | `[LEAD]` |
| Video status | The captured video-status response exposed `status` and `video_url`, but one observed `complete` value with an empty URL is not a universal success rule. Clip-level media remains distinct. | `[T1]` route; interpretation conservative |
| Realtime | `GET /api/realtime/discover` returned stream/auth metadata. Do not log the returned token material. | `[T1]` |
| Cookies/analytics | Clerk cookies establish browser auth; analytics cookies do not grant Studio authorization. | `[T1]` auth request context |

**The seven gating planes.** Listing them stops a client from mistaking one source
of truth for the whole answer; each has been the sole apparent answer before.

| # | Plane | Observed | Evidence |
|---|---|---|---|
| 1 | Server `flags` on `/api/session/` | 47 unauthenticated; a larger set when authenticated (57); 58 on staging. `roles` = `is_day_zero_user`, `pro`, `staff`, `unlimited_credits`. The unauthenticated/staging split is a disclosed exposure, not a client strategy. | `[T1]` response values |
| 2 | Statsig | 1,311 gates and 606 dynamic configs, with **no ID→name mapping**. The names are opaque numeric IDs, so "gate X controls feature Y" is unsupportable from this data and must not be written down as though it were. | `[T1]` counts; `[LEAD]` semantics |
| 3 | ParameterStore | A client-side `Parameter`/`ParameterStore` const-enum: 60 parameters across 6 stores. The 2026-09 bundle corpus consumes it under the `orpheus_*` namespace — `orpheus_is_enabled`, `orpheus_is_auto_mode`, `orpheus_is_canvas_enabled`, `orpheus_default_to_chat` — so the Orpheus surface is behind a client-side boolean that is trivially `false` by default. | `[LEAD]` client const-enum |
| 4 | `PlanFeature` | 22 server-supplied entitlements, delivered per plan. | `[T1]` response values |
| 5 | `access_group_attrs` on `/api/user/metadata` | Per-account cohort membership. The captured account carried `is_voices_early_access: "true"`. The 2026-09 bundle corpus shows two sibling entitlement fields on the same user object — `is_trusted_vip` and `accepted_vip_program_tos` — both tri-state in practice (`true`/`false`/absent), which is why an absent field must not be read as a denial. | `[T1]` response value; sibling field names `[LEAD]` |
| 6 | `experiments` on `/api/session/` | A first-class server experiments plane, **distinct from both Statsig and `flags`**. Captured as an empty object for the authenticated account and `null` unauthenticated — an empty plane is not an absent plane. | `[T1]` response values |
| 7 | **`configs.gen-endpoint`** | The server states which generation route to call: the captured value was `/api/generate/v2-web/`, the same path the client's own hardcoded constant uses. | `[T1]` response value |

Plane 7 matters because **the server telling the client which route to use is
recorded nowhere else** and is the cheapest to miss: a hardcoded path looks
correct today and can be moved onto another pipeline server-side. Read it at
runtime; the captured value is not a constant.

Two consequences. **Visibility, not access** — it explains an absent capability
instead of silently omitting it, and is not a bypass. And a flag whose name also
appears as a community-documented generation parameter is **first-party**, which
is a usable attribution rule for several previously-unverified claims.

One further dimension, not an eighth plane: a client-identity header changes
which model catalogue `/api/session/` serves. Not an entitlement bypass — the
captured account already held the newer-model rights — noted only so a
client-keyed catalogue is not mistaken for a gated one.

## 8. Provenance and future-capture maintenance

Provenance, SHA-256 hashes, retention rules, the reviewed-source inventory, the
host-filename misspell reconciliation and the maintenance rule for future
captures are owned by [`raw/README.md`](raw/README.md) and not duplicated here.

## Appendix A — explicit conflict register

The master's authoritative record of *unresolved* subjects, so that a `[VERIFY]`
row in [`OBSERVED-LEADS.md`](OBSERVED-LEADS.md) is never read as an open question
with no owner.

| Subject | Conflicting claims | Canonical resolution | State |
|---|---|---|---|
| Clerk session-token exchange | Older material rejected `/tokens`; the 2026-09-24 export directly captured both `POST /v1/client/sessions/{sid}/tokens` and `POST .../touch`. | Both are `[T1]` observed same-host session routes. `/tokens` returned a top-level `jwt`; `touch` returned client/session envelopes. `/tokens/api` remains unobserved. This client resolves the preference as tokens-first with touch fallback (2026-10-17, see `TOUCH-TOKENS-SHAPES.md`); whether either route is universally required remains `[VERIFY]`. | **Resolved coexistence; client selection tokens-first + touch fallback** |
| `/v1/client/verify` | Older auth material disagreed between GET and POST. | The 2026-08-25 `auth.suno.com` export observed `POST` five times, all `204 No Content`, with a `captcha_action=heartbeat` form body. It is a captcha-gated Clerk session heartbeat and, having no body, cannot return a bearer. Not-in-code, and not a refresh or generic-preflight route. | **Resolved for method and purpose** |
| `/v1/verify` | Older auth material disagreed between POST and GET. | No reviewed capture establishes either method or response contract. The 2026-08-25 `auth.suno.com` export resolved `/v1/client/verify` and touched nothing here; the two routes stay separate. | **Unresolved `[VERIFY]`** |
| `client?_method=PATCH` | Older auth material disagreed between GET and POST. | `_method=PATCH` suggests an override form, but neither transport method is captured. Do not synthesize a request. | **Unresolved `[VERIFY]`** |
| `/api/song_copy/send-song` | Older social material and inventory disagreed between GET and POST. | Route exists only as a lead in the available corpus; method and payload are unproved. | **Unresolved `[VERIFY]`** |
| `/api/openai-speech/` | Old material and scans describe a GET surface, but no reviewed request/response capture establishes its method or compatibility contract. | Do not promote the GET claim. Preserve the route only as `[VERIFY]`. | **Unresolved `[VERIFY]`** |
| `/api/user/user_config/` | Older material used GET. | `POST` with an empty JSON object is `[T1]`; the update/patch schema is not established by that read. | **Resolved for read method** |
| `/api/unified/feed` and `/api/unified/homepage` | Older material used GET. | Both are captured as `POST`. | **Resolved** |
| `/api/mango/rights` | Older inventory used GET. | `POST` is `[T1]`. | **Resolved** |
| `/api/billing/conversion-tracking` | Older inventory used POST. | `GET` is `[T1]`. | **Resolved** |
| `/api/notification/v2/clear-badge` | Older inventory used GET. | The 2026-08-25 capture observed `POST` with an empty 204 response. | **Resolved** |
| Generation polling | Old prose presented `GET /api/gen/{id}` as the canonical poll. | The captured generation flow observed completion through `POST /api/feed/v3` and `GET /api/clips/get_songs_by_ids`. `/api/gen/{id}` remains a `[LEAD]`. | **Resolved for captured flow** |
| `/api/uploads/video` vs `/api/uploads/video/` | Both spellings occur in scans/docs. | No reviewed capture selects one. Preserve separate path leads; their methods remain `[VERIFY]`, and clients must not alias the spellings. | **Unresolved `[VERIFY]` at use time** |
| `/api/generate/lyrics-infill` vs `/api/generate/lyrics-infill/` | Both spellings occur in the raw scan. | Both are `[LEAD]`; neither may be rewritten into the other. | **Unresolved `[VERIFY]` at use time** |
| Orpheus paths/models | Claims range from `/session-history` to orchestrator paths and OpenAI-compatible `/api/v1/...` paths; model names were listed without a direct contract capture. | All are `[LEAD]` or `[VERIFY]`; no supported Orpheus API is canonical. | **Unresolved** |
| Following-feed pagination | The first-page request/response is captured; no next-page token or cursor was captured. | First page stays `[T1]`; later-page behavior is `[VERIFY]` and must not be synthesized. | **Unresolved `[VERIFY]`** |
| Server-side library search | Older notes said no reviewed request contains `searchText`, so local filtering only. | 2026-11-08 capture shows the library search box sends `filters.searchText` on `POST /feed/v3`; the search page uses `/unified/search/suggest` and `/unified/search/omnisearch`. See §4.5. | **Resolved 2026-11-08** |
| Route preference across Clerk routes | Both `tokens` and `touch` are captured; neither is proven sufficient alone. | This client resolves it as tokens-first with one touch fallback on protocol/shape failure (2026-10-17); a client must not assume either route is universally sufficient. Universal requiredness remains `[VERIFY]`. | **Resolved for this client; universal requiredness `[VERIFY]`** |
| Captcha provider behind `POST /api/c/check` | Three incompatible statements coexisted: this row said "not captured", section 3.4 said "resolved to `[LEAD]`: Cloudflare Turnstile v2", and section 5.4 said "deliberately left unstated". The two other captcha surfaces being separately resolved is what invited reading one route's provider as another's. | **Resolved to `[T1]`: Cloudflare Turnstile, version `2`.** The 2026-09-30 recon captured the response body of `POST /api/c/check` — `200` with `{"required": <bool>, "captcha_version": 2}` — and `captcha_version` maps to a provider directly (`1` = hCaptcha, `2` = Turnstile). The bundle constants that previously carried this as `[LEAD]` were corroboration, not the basis. Clerk auth remains Turnstile `[T1]` and the `suno.com` sign-in UI remains hCaptcha `[T1]`; this third route is Turnstile by its own captured response. The captured `required: false` is one account's trust-threshold answer — not universal, and not authorization to automate a challenge. | **Resolved for provider; per-account `required` remains per-account** |
| Session identifier source | The implementation re-derives the active session id from the access token's `sid` claim instead of selecting `response.last_active_session_id`, which reads as a deviation from the section 3.1 selector rule. | In the 2026-08-25 capture the envelope's `last_active_session_id`, `sessions[0].id`, the `sid` claim, and the `touch` `{sid}` segment are all the same value, which **corroborates** the substitution. That is one capture with a single session, and the instance reports `single_session_mode: true`, so equivalence for a multi-session account is unproved. Select from the envelope; do not assume array position. | **Corroborated single-session; multi-session unproved** |
| Acceptance of a non-`suno.com` handshake `redirect_url` | Both captured handshake `redirect_url` values were `https://suno.com/…`, so it is unclear whether Clerk validates or honours an arbitrary absolute target. | Not this file's question. The handshake contract is captured in section 3.3; the loopback gate and its five proof requirements are owned solely by [`OAUTH_REDIRECT_ANALYSIS.md`](OAUTH_REDIRECT_ANALYSIS.md) and are unchanged. | **Unresolved — gate held** |
| Server feature-flag count | The corpus's long-form `endpoints.md` §6d states 51 server flags; its own machine-readable drift record, findings write-up, and disclosure all state **47** production / **58** staging. | **47 / 58.** Three independent artifacts agree and one does not, so the outlier is the stale figure: quote 47. The corpus's `endpoints.md` is not edited here — it is a captured artifact outside the repository, and a capture is evidence, not a file this project maintains. | **Resolved — 47, not 51** |
| `media_urls[]` as the download authority | This document's section 5.3 called the array "the playback/**download** authority". A third-party client (`suno-cli` @ `6d28c67a`) and independently the 2026-09 bundle corpus both describe a **separate** download-preparation contract: a preparation route returning a short-lived signed URL, with the legacy `audio_url` as the fallback. | **Our captures stand and no `[T1]` is demoted.** What the captures establish is the array's *shape*, not its fitness for download: `mp3` is zero occurrences in 40 of 40 observed entries, and the legacy field carried a `/api/forbidden` sentinel in the 2026-09-24 sample. The "download authority" wording was an interpretation layered on a shape and is withdrawn in section 5.3. The preparation family stays `[LEAD]` in [`OBSERVED-LEADS.md`](OBSERVED-LEADS.md) until captured — and per section 1.2 item 8, a third-party claim cannot promote it either way. | **Unresolved — capture stands; characterization corrected** |
| `/api/edit/stems/{clip_id}` trailing slash | `suno-cli` @ `6d28c67a` spells it **without** a trailing slash; our lead rows carry a trailing slash. No capture from this repository selects either spelling. | Neither spelling may be rewritten into the other. This is a spelling conflict, not a retitling — path template *parameter names* (`{id}` vs `{clip_id}`) are **not** on the wire and are not drift, so they are deliberately not recorded here. | **Unresolved `[VERIFY]` at use time** |
| Co-write model-discovery method | `OBSERVED-LEADS.md` §4.4 carries `POST? /api/generate/cowrite-lyrics/models/` (loose normalized scan); `sunox` @ `8a20930d` (2026-10-27) calls it `GET` and reports a live authenticated read against that method. | Neither method is captured by this repository. A capture settles it; do not alias one onto the other. The sibling co-write submit route is `[T1]`; this discovery surface is not, and its method stays unproven. | **Unresolved `[VERIFY]`** |
| `/api/clips/adjust-speed/` method and shape | Our lead row says `GET?` ("mutation-by-GET is not trusted") from old inventory; `sunox` @ `8a20930d` (2026-10-27) reports a live `POST` body with field names `clip_id`, `speed_multiplier`, `keep_pitch`, `title`, answered by a processing clip directly. | The GET is a transcription artifact and the POST claim is `[LEAD]`; neither is a capture here. A capture decides. Field names are registered as `[LEAD]` only. | **Unresolved `[VERIFY]`** |
| `POST /api/clips/delete/` live claim vs `404` probe | `sunox` @ `8a20930d` (2026-10-27) live-verifies permanent clip deletion through `POST /api/clips/delete/` with `{"ids": [...]}` on 2026-07-10; this master's 2026-10-26 probe of the same spelling answered `404` (see the library-mutation row above). | Both observations stand separately: the dates and account states differ and nothing is captured twice. Do not build deletion on either authority. The trash route's reported shape (§7.3 wording above) remains the only thing this client may act on, and it stays unwired. | **Unresolved — the 404 vs live-claim gap is not explained by either artifact** |
| Progressive media host and content type | The 2026-09-24 clip objects returned `mp3`/`webm-opus` over `streaming` on `audiopipe.suno.ai`, while the 2026-09-30 feed bodies returned `m4a-opus` over `progressive` on the CloudFront origin in 40 of 40 entries with no `mp3` and no `audiopipe` occurrence. Two captures of two accounts disagree about the default. | **Both observations stand as `[T1]`**; they are different corpora, not a correction of one another. The recon's 40-entry observation is the only evidence for which form is *observed as the default*, and the client's `mp3`-plus-`audiopipe` filter therefore rejects 100% of it (section 5.3). `audiopipe.suno.ai` does appear inside the recon's client bundles as a hostname regex and a constructed URL template, which is `[LEAD]` and does not affect its `[T1]` row in section 2.1. | **Unresolved which is served to a given account; both captured** |
| Notification routes vs current client bundle | `/api/notification/v2`, `/v2/badge-count`, and `/v2/read` are `[T1]` from the 2026-08-25/2026-09-24 request-response exports and all three are `wired`, yet two passes over ~96 client-bundle chunks found **zero** `/api/notification*` strings. | The captures are real, so the rows stay `[T1]` and nothing is demoted: section 6.2's rule that absence from the bundle is evidence of client-side disuse rather than server removal applies symmetrically. What the negative changes is handling, not status — degrade a failing notification surface to a visible error state rather than deleting the service on a static negative, and do not present it as working. One authenticated probe settles it. | **Unresolved — captured routes, uncorroborated by the current client** |
| Library mutation request contracts | This master and the backlog both treated library and playlist mutations as needing a fresh human capture. | **Request** contracts are `[T1]` — recovered from server validation errors, 64 write endpoints probed, and the library/playlist subset is canonical in section 5.9. **Response** shapes were not captured, and `playlist/create/`, `playlist/trash/` and `gen/{id}/set_metadata/` response rows are captured in §5.13 and §4.10; `gen/trash` answered 200 on a restore-to-library click on 2026-11-06 (§4.12): existence `[T1]`, body confirmed from the owner's HAR. `POST /api/clips/delete/` answered 404. Recovered bodies are **flat** (section 1.5). | **Resolved for requests; playlist/create/trash + `gen/trash` response shapes captured; trash verbs wired (T0383)** |
| `visual/models` availability | §4.11 and §5.15 record `403 feature_disabled "Visuals aren't available right now."` for the 2026-11-06 session and instruct a reader to record the gate; the 2026-11-26 app capture gets `200` with the whole model matrix. | **Both are `[T1]`.** The 403 is an **account/feature gate on that session**, and the 200 is the body that route returns when the gate is open (§4.13, §5.16). Neither demotes the other: "the gate is closed here" and "the route and its body exist" are different claims. Consequence: describe Visuals as *account-gated*, never as *non-existent*, and read the gate from `visual/models` at runtime rather than from a stored 403. | **Resolved — gate vs existence separated** |
| Generation submission route and gate | The web corpora capture `POST /api/generate/v2-web/` behind the `/c/check` captcha decision (§5.4). The 2026-11-26 app capture submits on `POST /api/generate/v2` with Apple App Attest headers after `POST /api/device_attestation/nonce`. | **Two routes, two gates, neither interchangeable** (§4.13, §5.16). The batch envelope is shared; the gate is not, and neither lifts the other. App Attest is hardware-backed and bound to the app's bundle id, so a desktop client cannot pass the app's gate, and that is a permanent boundary rather than missing work. Both routes stay not wired. | **Resolved — distinct routes; app gate unpassable outside the app** |
| Trailing slash on the app base | Every earlier corpus is a web/browser capture and spells these paths with a trailing slash (`/billing/info/`, `/playlist/create/`, `/persona/get-personas/`, `/gen/{id}/aligned_lyrics/v2/`, `/uploads/image/`); the 2026-11-26 app capture calls each **without** one and gets `200`. | **Both spellings are `[T1]` on their own capture**, and §2.2 forbids adding or removing one automatically. So the constants in `src/suno/SunoEndpoints.hpp` keep the web spelling, no slash-less twin is added for a route that already exists, and a client that needs the app spelling must capture *its own* call rather than infer it from this row. | **Unresolved which the router prefers — both observed** |
| `persona/get-loved-personas` | §4.7 listed `get-loved-personas/` as `[LEAD]` alongside `get-followed-personas/`. | The 2026-11-26 app capture directly observed `GET /persona/get-loved-personas` answering `{personas:[…]}` with `root_clip_id` and a nested `clip` per entry (§4.13). Promoted to `[T1]`; `get-followed-personas/` remains `[LEAD]` and must not be promoted from this neighbour. | **Resolved `[T1]` for loved; followed still `[LEAD]`** |
| `sign_ins` form fields | §3.2 records the web flow's three fields (`strategy`, `redirect_url`, `action_complete_redirect_url`) with `strategy: oauth_google`; the 2026-11-26 app capture posts **two** fields, `strategy: google_one_tap` and `token` (a Google ID token), and completes the sign-in without any redirect. | Both are `[T1]` point-in-time variants of one route, and neither is a hybrid of the other (§3.2). The app's token exchange is the only captured completion that never leaves `suno.com`, and its ID token is scoped to the app's own Google client — so it is not a desktop sign-in path. A Google ID token is still not a Studio bearer. | **Resolved as two variants; desktop use unproven** |
