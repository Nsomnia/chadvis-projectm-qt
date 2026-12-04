# 📜 The History of ChadVis

Dates and milestones below come from `git log` and `CHANGELOG.md`. No lore was invented; where the two disagree, the commit log wins.

## 2025-12: The First Render

The repository opens on 2025-12-25 with a scaffold and the commit message that started the vibe. Rendering is the hard part: the first milestone lands 2025-12-27, followed by a fortnight of audio-rate, framebuffer and preset-selection debugging.

## 2026-01 to 2026-02: The Visualizer Shipped

- `1.0.0` (2026-01-27) and `1.1.0` (2026-01-28) — first releases.
- 2026-02-02 — build system, persistent Suno cookies and sidebar navigation land in one sitting. The changelog on the last: "Tabs are so 2010. Icons are the future."

## 2026-04: The Audit

- `2.0.0` (2026-04-19) and `2.1.0` (2026-04-20).
- 2026-04-28 — full codebase audit: 19,294 LOC across 10 modules, 24 issues, 18 fixed in five phases. Lyrics parsing unified, the endpoint map centralized, CLI arguments moved to a table-driven X-macro system, `SettingsBridge` collapsed from 453 to roughly 120 lines, `SettingsPanel` split into per-category sub-panels, dead code archived to `.backup_graveyard/`. Net: 38 files changed, 894 lines removed.

## 2026-08-26: The Pivot

The product changed identity. [`docs/PIVOT_PLAN.md`](../PIVOT_PLAN.md) records the decision: **Suno.com frontend first, projectM second** — the Suno client shell (library, generation, downloads, playlists, account) is the product, projectM the secondary visualizer, karaoke and music-video engine. The same day the monolithic `CMakeLists.txt` splits into `cmake/` modules with a real toolchain floor (AppleClang 15 / GCC 13 / MSVC 19.29), and Suno auth moves into a dedicated subsystem with keychain-backed `CredentialStore`.

## 2026-09-24: The Capture Audit

432 Burp items are reviewed. Their timestamps are 2026-09-24 even though the source directory is labeled `sept-09-2026`. The raw XML is unsanitized, so it stays outside the repository and is only hash-indexed for provenance. Only directly observed behaviour is promoted to contract; everything else is `[LEAD]` or `[VERIFY]`. Live API authority shrinks to four files, and the Suno client shell merges into `main` the same day.

## 2026-09-26: 1.1.0

`v1.1.0` is the first release whose source, executable and release metadata all come from the same `version.txt` value, and the one where documentation stops being aspirational and starts being source-verified.

---

> "We're not done. We're just done pretending we know things we don't." — *The Senior Dev*
