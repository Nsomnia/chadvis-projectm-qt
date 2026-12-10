# AGENTS.md

Operating instructions for AI agents. The only developers on this codebase are
agents; the user is oversight. Be decisive, keep going, and do not ask about
ordinary engineering choices. Ask only before destructive, irreversible or
security-sensitive actions (account deletion, destroying library data, force-push).

## What this is

ChadVis is a C++23 / Qt6 desktop frontend for suno.com with a bundled projectM v4
visualizer, word-synced karaoke lyrics, FFmpeg recording, and an offline SQLite
library cache. Suno publishes no supported API: behaviour comes from
capture-derived evidence in `docs/suno_api/`, and the client **fails closed**
where evidence is missing. The Suno client is the product; projectM is second.

Layout: `src/` (`audio`, `core`, `lyrics`, `qml`, `qml_bridge`, `recorder`,
`suno`, `ui`, `util`, `visualizer`), `tests/`, `cmake/`, `scripts/`, `docs/`,
`config/default.toml`.

## Authoritative documents (read the owner before changing its behaviour)

| Topic | Owner |
| --- | --- |
| Work queue | `TODO.md` — record discovered defects/debt there as you find them |
| Change history | `CHANGELOG.md` (`[Unreleased]`) — update in the same commit as behaviour |
| Architecture, invariants | `docs/dev/ARCHITECTURE.md`, `docs/dev/INVARIANTS.md` |
| Testing, manual QA | `docs/dev/TESTING.md`, `docs/dev/manual-qa.md` |
| Dependencies, release | `docs/dev/DEPENDENCIES.md`, `docs/dev/RELEASING.md` |
| Suno API research | `docs/suno_api/README.md`, `docs/suno_api/ENDPOINT-INVENTORY.md` |
| Skills inventory | `docs/dev/SKILLS.md` (canonical copies in `.opencode/skills/<name>/SKILL.md`) |

Everything else — task leases, STATUS logs, skill minutiae — is detail in those
documents, not a gate on doing the work.

## Build, test, run

```bash
./build.sh                          # default fast build -> build-fast/
./build.sh --tests --test           # build + run headless-safe suites
./build.sh --run <TestFunction>     # one QTest function, no ctest
ctest --test-dir build/tests --output-on-failure
./scripts/lint-qml.sh               # needs a configured build
python3 scripts/check-theme-contrast.py
./scripts/check-endpoints.py --baseline 111
```

Profiles: `--fast`, `--debug`, `--release`, `--tsan`/`--asan`/`--ubsan` (each
keeps its own `build-<profile>/`; never mix flags across trees).

**Testing traps:**

- `ctest --test-dir build` discovers **zero** tests and still exits 0. Use
  `build/tests` and read the test count.
- `SAFE_TESTS` in `build.sh` must contain every entry in `scripts/safe-tests.txt`.
  A new headless-safe test needs an `add_test()` and a `SAFE_TESTS` entry, or it
  never builds or runs.
- `integration_tests` / `integration_gl_tests` are outside `--tests`. A skip is
  not a pass; a green headless run proves nothing about OpenGL, audio or
  recording. Check `./scripts/check-integration-fresh.py` before trusting one.
- Sanitizer findings exit 66 (TSan) / 67 (ASan); any other non-zero exit means
  the lane broke. Never claim an untested feature works.

## Code conventions

- C++23 (enforced at configure), Qt6/QML, CMake + Ninja, CPM deps, SQLite.
- Expected failures return `vc::Result<T>` / `std::expected`. Log through the
  `Logger` (`LOG_*`); no ad-hoc console output or new `fmt` uses. Never swallow
  API/DB/file/FFmpeg/audio/threading errors silently — name the reason.
- One responsibility per class (~200–300 impl lines is a soft target). QML:
  reusable components, presentation separate from logic, no network/DB/audio on
  the UI thread, theme tokens only.
- Config is first-class: `config/default.toml`, snake_case keys (unknown keys
  are silently dropped), CLI flags override TOML. **Credentials never go in
  TOML** — they go through `CredentialStore`.
- SQLite: transactions, indexes, foreign keys, tracked migrations. Sync must
  not duplicate remote data or overwrite unrelated local data.
- Inherited code is not automatically correct, but avoid wholesale rewrites.
  No new framework/dependency without a concrete benefit.

## Suno integration

- `src/suno/CapturedHosts.cpp` is the trusted-host allowlist. A host enters
  only after direct observation; third-party docs are a lead, never an
  allowlist entry. Never send authenticated requests outside it.
- Evidence in `docs/suno_api/`, graded `[T1]` / `[LEAD]` / `[VERIFY]`. The
  source is authoritative when docs and code disagree. **Never commit or print**
  cookies, tokens, session ids, raw bodies, account/clip ids, full media URLs,
  or private user text. Log `url.path()`, not `url.toString()`.
- Prefer the capture probe in `docs/suno_api/capture/` over a browser.
  Credit-bearing generation is permitted for research — one representative
  operation per unknown, then record it.
- Fail closed whenever an incorrect operation could modify the wrong object.
  The same applies to UI: an unexplained disabled control is a bug — every
  gated verb says which layer refused it and why.

## CI

Every lane is **dispatch-only** (no push/PR triggers — Actions minutes are
scarce). Dispatch by hand with `gh workflow run <file> --ref main` after
inspecting the workflow. Never add `push:`/`pull_request:` triggers back, never
hide failures with `continue-on-error`, and run
`./scripts/check-workflows.py` after editing workflows. Releases go only
through `./scripts/release.sh`; never dispatch `release.yml` by hand.

## Git

- Commit at verified checkpoints; messages explain the change. Update
  `CHANGELOG.md` `[Unreleased]` in the same commit as behaviour changes.
- Never force-push, delete remote branches, or rewrite shared history.
- Never permanently delete source as a shortcut: move it to
  `.backup_graveyard/` with a timestamp suffix (gitignored). Delete build
  trees instead of parking them. Never commit build output or credentials.
- Start from `git status --short --branch` and `git log -5 --oneline`; do not
  discard or silently incorporate unrelated pre-existing changes.

## Communication

Be concise. Report what changed, what works, what was verified, what is
blocked. Do not narrate every command.
