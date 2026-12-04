# Raw Evidence Provenance

The sole API-spec master is [`../ENDPOINT-INVENTORY.md`](../ENDPOINT-INVENTORY.md). Anything described as raw, sniffed, bundled or exported is provenance only: it may be stale, incomplete, secret-bearing or contradictory, and can neither promote nor demote an endpoint's evidence label. A missing or unverifiable local artifact is a provenance defect, not evidence.

This file owns provenance and capture discipline: artifact retention, the SHA-256 manifest, the reviewed-source map, host/filename reconciliation, and the maintenance rule. It deliberately holds **no** endpoint tables, contracts or implementation guidance.

## Handling rules

- Never copy live credentials, cookies, OAuth state/codes, personal data, account or clip identifiers, private text, temporary upload fields, or complete media URLs into Markdown, source, tests, or logs.
- Base64 is encoding, not sanitization. An unredacted Burp XML export is secret material even when its payload is not readable at a glance.
- Prefer host-relative paths, query-key names, field names/types, status codes and redacted structural samples.
- A decoded frontend route string is `[LEAD]` unless a matching direct request/response item exists.
- Record source timestamp, filename and SHA-256 when evidence is reviewed.

## Retained repository artifacts

### Retention policy

Raw captures stay **outside** the repository: the 2026-09-24 Burp XML contains live credentials, cookies, identity data, temporary upload fields and private media URLs. Only one raw artifact is in-repo.

### `sanitized-recon-2026-09-22.json`

A sanitized 79-entry request recording with 64 redactions, supporting the observed Google web-flow reconstruction in [`../OAUTH_REDIRECT_ANALYSIS.md`](../OAUTH_REDIRECT_ANALYSIS.md). It contains no response statuses or bodies and does not validate a loopback or custom-scheme desktop callback.

### Archived: `endpoints_sniffed.list`

An unfiltered endpoint-discovery dump, one URL per line, harvested from Suno web properties, JavaScript bundles, saved HTML and network observations, sorted and deduplicated. It carried no method, auth, schema, status or liveness guarantee and was `[LEAD]` inventory only. **Removed from the repository on 2026-09-26 because it contained real PII** — personal identifiers, account-scoped paths and private text from a signed-in session. Its non-PII `[LEAD]` rows survive as prose in [`../OBSERVED-LEADS.md`](../OBSERVED-LEADS.md), grouped by family. Do not restore it, and do not reconstruct it from Git history into a working tree.

Superseded topic prose remains in Git history and the timestamped backup graveyard; it is not a live authority and must not be linked as current documentation.

## External 2026-09-24 Burp export

Reviewed source: `~/Documents/suno-burp-exports/sept-09-2026/`.

The directory label says September 9, but Burp 2026.8 exported **432 items on 2026-09-24 14:01–14:13 MDT**, and item timestamps are 2026-09-24. The Studio filename is truncated/mistyped as `studio-api-prod.suno.co`; its direct requests use `studio-api-prod.suno.com`. The telemetry filename likewise mis-spells the actual `m-stratovibe.prod.suno.com` host.

The complete XML stays outside the repository because it contains live credentials, cookies, identity data, temporary upload fields and private media URLs. These hashes identify the reviewed local sources without reproducing their contents:

| File | SHA-256 | Evidence role |
|---|---|---|
| `auth.suno.com` | `fdf9794b66a94739ccfda2cd7784eb5cec9b12f8fda696643f55bd9d727cfc01` | Direct Clerk client/tokens/touch evidence |
| `studio-api-prod.suno.co` | `e714fe9cf751ed17dae83bc7ff7a471e236dcebea331e6453e0aab73d028510b` | Direct Studio calls and matching preflights |
| `suno-uploads.s3.amazonaws.com` | `40e256480d15001fbaae3ddcbf5a9bbfbaece5138235ea37ddebac2dcd1998d8` | Direct multipart upload evidence |
| `suno.com` | `7190f66cc7e886da20071793e841b20fec715e18e2ee11ead962c87e5aa757fc` | Web redirect/static-bundle evidence |
| `cdn1.suno.ai` | `a7a4330a4694dfc675d42e41c0e9267be0cb693cc74ccd1d1a02b7f05b5b74fa` | Direct image/static asset requests |
| `cdn2.suno.ai` | `9452a8461f1ff37af82d010ea17618e9d32871928cae72ecde4c5d943dafb615` | Direct image/static asset requests |
| `cdn-o.suno.com` | `d184605c13754cbc7893e17e575fb27e371147fa9a44263d06076b86533eaca3` | Static asset support |
| `goto.suno.com` | `e79e70f3c8a43e298c6b953fb1cd48104ffc6ec7c7751609ec184de05cf2d862` | Static/supporting traffic only |
| `hcaptcha-assets-prod.suno.com_9i3s` | `00b6ddfc27c2a8a185de2594816fd12ba344598d86212e81130026534429343d` | Static assets; no challenge contract |
| `hcaptcha-endpoint-prod.suno.com` | `beec2e0b82fb60ba44ca7ce34843fa5179c37b916e50f3e0c9d9ef1df6b9420b` | Supporting traffic only |
| `logger.full.log.txt` | `cdf06c2302598d143c26df1162a89edf7ebf2060d022faa81355d12388e4e7d1` | One static JavaScript request, not a route log |
| `m-stratrovibe.prod.suno.com` | `0f1ed6e0a20798929b4f1dfc76bf64fefa824ff744364b4ef8bddca410d4ca67` | Telemetry only |
| `s.prod.suno.com` | `546a500f763db371a6da839e7cb7e93d3fef5874d2d9428d522a199590575787` | Telemetry only |
| `statusz.suno.ai` | `6a8536b528ef11ae6127fea499e84f6faaedb746260647335146a57589bac2d9` | Health/static traffic only |

The export directly supports only the contracts promoted in the canonical inventory. Bundle-only routes, analytics, static assets, health checks and telemetry remain `[LEAD]` or otherwise non-contractual. It did not capture a Google OAuth callback, a loopback/custom-scheme callback, direct generation submission, playlist mutation, WAV conversion, video-generation submission, or an Orpheus/Modal request.

### Manifest verification status — UNVERIFIABLE as of 2026-09-28

**The manifest above can no longer be checked against local disk.** As of 2026-09-28, `~/Documents/suno-burp-exports/` held four top-level files and one subdirectory:

| Present path | Observed SHA-256 | Observed state | Against the manifest |
|---|---|---|---|
| `sept-09-2026/` | — | One file, `was-base64-need-real-text`, **0 bytes** | The 432-item 2026-09-24 corpus is **gone**. The placeholder hashes `e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855`, the SHA-256 of the empty string. |
| `auth.suno.com` | `1b19e06d0760704475c62ccae3ad0f08ce66a8d7770e536d20eb5209db262bcf` | 1 182 268 bytes, 18 `<item>` elements, Burp 2026.7.3, `exportTime` Tue Aug 25 21:59:33 MDT 2026 | **Does not match** the manifest's `fdf9794b…`. This is a **2026-08-25 export**, not the 2026-09-24 artifact; see below. |
| `audiophile.suno.ai` | `9c3b873f4d0ef7ea89848dc9e0142e3fbf602a6d5cc4ee216108768b5a7a5fcf` | 1 240 bytes, well-formed Burp XML header, **0 `<item>` elements** | Not in the manifest. |
| `clerk.suno.com` | `0f74bf5533531bb368f83b665f74b83841c9b12ee4c392b09af36929afae0b46` | 1 240 bytes, well-formed Burp XML header, **0 `<item>` elements** | Not in the manifest. |
| `studio-api.prod.suno.com` | `072e2149726d0cfbb9eaa1d66fe018ef790cb23f5f29aaf2da1f466613e34957` | 911 bytes, well-formed Burp XML header, **0 `<item>` elements** | Not in the manifest, and a **different artifact** from `studio-api-prod.suno.co` — see [Host and filename reconciliation](#host-and-filename-reconciliation). |

No other manifest row has a matching file: thirteen of fourteen entries are **absent**, and the fourteenth (`auth.suno.com`) is a different artifact sharing the filename. Every row above is therefore currently unverifiable.

**Consequence.** Most `[T1]` promotions rest on the 2026-09-24 corpus, so they now rest on this manifest and the sanitized recon, not on re-reviewable raw bytes. A reviewer can no longer independently confirm that the reviewed bytes are the promoted bytes.

**What this does not do.** It demotes nothing: the canonical master owns labels, and this file explicitly cannot promote or demote. Missing local bytes are a **provenance and integrity defect**, not new evidence either way, and an absent file is never evidence that a contract changed. **Do not delete this manifest** — it is the only surviving record of what was reviewed and when. Re-capture into a **new** dated directory before relying on any promotion that needs the bytes re-reviewed.

**Retention rule this exposed.** A capture directory kept its name while its contents were replaced, which is exactly how a manifest stops matching silently. See the maintenance rule below.

## External 2026-08-25 `auth.suno.com` export

Reviewed source: `~/Documents/suno-burp-exports/auth.suno.com` — a **distinct and additional** source, not a substitute for the 2026-09-24 export.

| Field | Value |
|---|---|
| Exporter | Burp 2026.7.3 |
| `exportTime` | Tue Aug 25 21:59:33 MDT 2026 |
| Item timestamps | 2026-08-25 20:44–20:48 and 2026-08-26 00:57–01:25 MDT |
| Items | **18 total: 13 API items + 5 static `GET /npm/@clerk/clerk-js@5/…` bundle fetches** |
| SHA-256 | `1b19e06d0760704475c62ccae3ad0f08ce66a8d7770e536d20eb5209db262bcf` |
| 2026-09-28 review note | A **different artifact** from the manifest's `fdf9794b…` `auth.suno.com` row, which belongs to the absent corpus. Neither is the other's hash or substitute. |

The five bundle fetches are static assets with no contract. The 13 API items support exactly this, and nothing wider: the captured Clerk `/v1/client` envelope, the `sign_ins` form-field contract, both Suno-owned Google social legs with their 302 statuses, the `handshake` request/response shape, the captcha-gated `verify` heartbeat, the `/v1/environment` instance and captcha configuration, and the observed Clerk credential shapes. Those promoted contracts are in [`../ENDPOINT-INVENTORY.md`](../ENDPOINT-INVENTORY.md) sections 3.1–3.4 and 5.1.

It did **not** capture: a loopback or non-`suno.com` callback, a Clerk `redirect_url` validation result, the refresh-token route preference, any `/tokens` call, any Studio route, or any generation request. The file stays outside the repository — live credentials, cookies, identity data and redirect query strings.

## External 2026-11-26 mobile-app capture — no local artifact

Reviewed source: an **inline HAR excerpt** of Suno's own iOS client (`Suno/534`, client header `iOS 1.98.0-534`), submitted in a development request on 2026-11-26. Secrets were **partly** redacted by the submitter, so treat the remainder as live material. It was never written into this repository and no file was archived, so this entry has **no path and no SHA-256** — the provenance defect this file exists to make visible.

| Field | Value |
|---|---|
| Exporter | The app's own network stack (`CFNetwork/Darwin`), captured by the submitter |
| Item timestamps | 2026-11-26 07:57–08:10 UTC |
| Items | 28 request/response pairs plus two clip/desktop-library JSON samples |
| SHA-256 | **Not available** — the bytes never landed on disk here |
| Retention | Nothing kept. Cookies, bearer, App Attest values, account fields and clip/persona identifiers in the submitted text were **not** copied anywhere. |

It supports [`../ENDPOINT-INVENTORY.md`](../ENDPOINT-INVENTORY.md) §4.13 (route catalog and its three shape facts) and §5.16 (the App Attest chain, lyrics generation, the queue seed, `clips/clip_roots`, playlist sync tokens, the `visual/*` family, the image-upload rejection shape, the same-host Clerk mint, and the two persona reads).

It did **not** capture: a completed `visual/generations` (no image URL), an `image_edit` or video task body, a `queue` read, a terminal lyrics-generation status, an approved image upload, the derived value of `clip_attribution_type`, or a purpose for a playlist sync token. Those stay capture targets.

**Two discipline notes.** (1) A capture pasted into a chat is not a reviewed artifact: it has no hash and cannot be re-checked, so its rows are `[T1]` on the strength of the request/response shape alone — record that plainly rather than implying a stored corpus. (2) Re-capturing this surface should write a **new** dated directory and hash on disk; overwriting this entry's prose with a manifest row later is fine, but inventing a hash now is not.

## Reviewed-source map

Consolidated from the canonical master on 2026-09-26; the 2026-08-25 `auth.suno.com` row added 2026-09-28. Hash prefixes are the first 16 hex characters of the full values above.

| Source file | SHA-256 prefix | Directly observed role | Limitation |
|---|---|---|---|
| `auth.suno.com` (2026-08-25) | `1b19e06d07607047` | 13 API items: `/v1/client` envelope, `sign_ins` form fields, both Google social legs (302), `handshake` shape, captcha-gated `verify` heartbeat, `/v1/environment` instance/captcha config, captured credential shapes | Point-in-time; **no loopback or non-`suno.com` callback**, no `/tokens`, no Studio or generation call. Raw file contains live auth material and stays outside the repository. |
| `auth.suno.com` (2026-09-24) | `fdf9794b66a94739` | `GET /v1/client`, session `POST .../tokens`, session `POST .../touch` | Point-in-time; no Google callback; contains live auth material. **File not present locally — unverifiable.** |
| `studio-api-prod.suno.co` | `e714fe9cf751ed17` | 74 direct Studio calls and 48 matching preflights, including feed, account/billing, notification, social, explore, upload-init/finish and media/status routes | Filename is truncated/mistyped; actual API host is `studio-api-prod.suno.com`. Contains credentials and private data. |
| `suno-uploads.s3.amazonaws.com` | `40e256480d15001f` | Direct multipart audio upload leg and 204 response | Temporary URL and policy fields are secret; no Studio bearer is used. |
| `suno.com` | `7190f66cc7e886da` | Web redirects, static bundles, web session-recovery evidence | Bundle strings remain leads; no Google OAuth captured. |
| `cdn1.suno.ai`, `cdn2.suno.ai`, `cdn-o.suno.com` | `a7a4330a4694dfc`, `9452a8461f1ff37a`, `d184605c13754cbc` | Direct image/static asset requests supporting media-host distinctions | Assets do not prove API authorization or return URL stability. |
| `logger.full.log.txt` | `cdf06c2302598d14` | One static JavaScript request | Not a log of route calls; decoded route strings are `[LEAD]` only. |
| Remaining telemetry/static/health files | See manifest above | Supporting provenance and hash manifest | No promoted product API contract. |

This map must not copy raw payloads, complete media URLs, identifiers, or personal data into Markdown.

## Earlier evidence and implementation references

| Source | Role | Limitation |
|---|---|---|
| 2026-08-25 Burp exports and sanitized extracts (Studio-corpus exports) | Feed, generation, billing, project, clip, lyrics, analysis, video and app behavior not re-observed directly on 2026-09-24 | External, point-in-time. Distinct from the `auth.suno.com` Clerk export above, which owns the 2026-08-25 auth contracts. |
| 2026-09-22 `sanitized-recon-2026-09-22.json` | Strongest direct evidence for the observed Google OAuth request sequence | Request-only; no response status/body. |
| 2026-09-23 browser HAR | Browser/Studio traffic and progressive-media evidence | External, point-in-time capture. |
| Sniff list (now archived out of tree) | Candidate route discovery | `[LEAD]` only; no method, schema, status or liveness guarantee. |
| `src/suno/SunoEndpoints.hpp` and commit `678be76` | Implementation mirror and corrective history | Neither is a capture and neither overrides the canonical inventory. |

## Host and filename reconciliation

The naming discrepancies were previously recorded in two places that disagreed. Reconciled here, once:

- **Studio API host.** The export *filename* is truncated as `studio-api-prod.suno.co`; the actual host its direct requests use is `studio-api-prod.suno.com`. Quote the filename when identifying the artifact; use the real host when describing the contract.
- **Telemetry host.** The export *filename* `m-stratrovibe.prod.suno.com` mis-spells the actual `m-stratovibe.prod.suno.com`.
- **`studio-api.prod.suno.com` (dotted, 2026-09-28).** The file of this name beside `sept-09-2026/` is **not** the manifest's `studio-api-prod.suno.co` artifact: the names differ in dot placement (`prod` vs `-prod`), it is not in the manifest, and it contains zero `<item>` elements. Never alias the two, and never infer a host from either filename.
- **`cdn-o.suno.com`.** Appears in the hash manifest as a static-asset source but has **no entry in the canonical master's host table**, deliberately and fail-closed: it carries no promoted contract, so allowlisting it would invite exactly the unsanctioned host use the master exists to prevent. The same applies to `goto.suno.com`, `s.prod.suno.com`, `statusz.suno.ai` and the hCaptcha asset/endpoint hosts. Provenance lives here; the allowlist lives in the master. Naming a captcha **provider** in the master adds no captcha **host** to that allowlist.

## Maintenance rule for future captures

Merged from the canonical master on 2026-09-26; the single place capture discipline is stated. For every future capture:

1. Record capture timestamp, source filename, SHA-256, exact method, normalized host/path, content type, and only redacted request/response shapes.
2. Promote to `[T1]` only from a directly reviewed request/response. Scans, bundles, prose and client constants remain `[LEAD]`.
3. `[T1]` means observed, not universally required. Keep conflicting variants or unknown fallback/preference behaviour `[VERIFY]` until a capture resolves it.
4. Never record secrets, cookies, OAuth codes/state, personal data, identifiers, private text, temporary upload fields, or complete media URLs.
5. Update this file's manifest and remove dead live-document links; never copy raw secret-bearing exports into the repository. A capture that must be archived for PII is deleted from the tree, not committed and redacted later.
6. Move a row from the canonical master into [`../OBSERVED-LEADS.md`](../OBSERVED-LEADS.md) — never the reverse — unless a direct capture satisfies the promotion criteria there.
7. **Never let a capture be truncated or overwritten in place.** Write each capture into a **new** dated directory. A directory that keeps its name while its contents are replaced is exactly how a manifest silently stops matching. After recording a manifest, re-hash the files and confirm it still matches disk; if not, mark the affected entries unverifiable rather than letting them look current.
8. Record a **locatable** path per manifest entry, so a missing file is obvious rather than silent.
