# Suno API Research Index

> **Unofficial, capture-based research**
>
> Suno publishes no supported API contract for this client. These notes are
> point-in-time observations, may change without notice, and are not an official
> integration guide. ChadVis is not affiliated with or endorsed by Suno.

## Authority boundary

- [`ENDPOINT-INVENTORY.md`](ENDPOINT-INVENTORY.md) is the **sole API-spec master** for routes, request/response shapes, host distinctions and `[T1]` status. Within auth it also owns the captured credential shapes ([§3.3](ENDPOINT-INVENTORY.md#33-captured-clerk-credential-shapes--t1)) and the instance/captcha configuration ([§3.4](ENDPOINT-INVENTORY.md#34-captured-clerk-instance-and-captcha-configuration--t1)).
- [`OBSERVED-LEADS.md`](OBSERVED-LEADS.md) catalogues every `[LEAD]`/`[VERIFY]` row. Never a contract, never an implementation source; it exists for research and capture planning, and may not be wired without a direct capture.
- [`THIRD-PARTY-IMPLEMENTATIONS.md`](THIRD-PARTY-IMPLEMENTATIONS.md) registers other clients' API material. Every claim there is `[LEAD]` by definition — another client's traffic is not a capture by this repository — so it can neither promote nor demote a row. It also records the hosts those sources name that are deliberately **not** allowlist candidates.
- [`MCP.md`](MCP.md) is the **official Suno MCP Beta surface**: announcement facts, the RFC 9728→RFC 8414 auth chain observed live unauthenticated (`[T1]`), the per-assistant connection steps and the early-access gate. Companion to TODO.md T0356/T0357; the inventory gains rows only as MCP routes are captured authenticated.
- [`UI-SURFACE-INVENTORY.md`](UI-SURFACE-INVENTORY.md) is the **web client's visible surface list** from a recorded replay (`[LEAD]`, UI evidence only, no request data). It answers "does this capability have a button" for T0346's families and never states a method, path, or body.
- [`CLIENT-GATE-RECON-2026-11-07.md`](CLIENT-GATE-RECON-2026-11-07.md) is the **client-side gate recon record**: the delivered Turbopack client's Statsig gate plane, staff-override surface and per-surface gate evidence (`[LEAD]`, never promoted). It answers "how does the client evaluate gates" for T0370 and never states a method, path, or body.
- [`OAUTH_REDIRECT_ANALYSIS.md`](OAUTH_REDIRECT_ANALYSIS.md) owns the observed Google web flow, the Clerk cookie families and the **native-callback gate**. The intended desktop path is the system browser plus an app-owned `http://127.0.0.1:<port>` loopback for Google/Facebook login; Clerk's loopback acceptance still owes a human capture.
- [`raw/README.md`](raw/README.md) records provenance, SHA-256 hashes, artifact retention and capture discipline. Raw scans and unredacted exports are evidence, never contracts or documentation sources.
- [`APP-HAR-2026-11-26-SCHEMA-DELTAS.md`](APP-HAR-2026-11-26-SCHEMA-DELTAS.md) is the **field-level delta record** for the iOS app capture: which wire field arrived as a different type, what was wired, and what stays recorded-only. Routes stay in the inventory; only field shapes and their consumers live here.

This index holds no endpoint tables, auth recipes, model claims or schemas. Update the canonical inventory first; this file is navigation only.

## Evidence labels

- `[T1]`: directly present in a reviewed request/response capture.
- `[LEAD]`: scan, bundle, prose, or reconstruction without a direct contract.
- `[VERIFY]`: conflicting, incomplete, or observed but not established as universally required.

Labels are defined in [`ENDPOINT-INVENTORY.md`](ENDPOINT-INVENTORY.md) section 1.1, the label authority. `[T1]` is point-in-time evidence, not an availability or compatibility guarantee, and it does **not** mean the route is implemented — implementation state is a separate axis ([section 1.3](ENDPOINT-INVENTORY.md)).

## 2026-09-24 capture audit

The external source directory is labeled `sept-09-2026`, but its Burp export and all item timestamps are 2026-09-24. The raw base64 XML is unsanitized and stays outside the repository; see [`raw/README.md`](raw/README.md) for the reviewed-source map, the full SHA-256 manifest, and the host/filename reconciliation.

Raw captures stay **outside** the repository. The only in-repo raw material is the sanitized recon:

- [Sanitized OAuth recon](raw/sanitized-recon-2026-09-22.json) — request-only evidence for the web-flow analysis: 79 entries, 64 redactions, no response statuses or bodies.

The endpoint sniff list that used to sit here was removed on 2026-09-26 because it contained real PII; its non-PII `[LEAD]` rows survive as prose in [`OBSERVED-LEADS.md`](OBSERVED-LEADS.md). Do not restore it.

Never copy live credentials, cookies, OAuth state/codes, personal data, identifiers, private text, temporary upload fields, or complete media URLs into Markdown or logs.
