# AGENTS.md

Operating contract for AI agents. The owner is the only human on this project:
they set direction and hand whole tasks to a model, which writes the code and may
delegate to sub-agents. Finish complete tasks in as few steps as quality allows,
and do not spend steps proving what is already proven.

## What this is

ChadVis is a C++23 / Qt6 desktop client for [suno.com](https://suno.com) with a
bundled **projectM v4** (Milkdrop) visualizer, word-synced karaoke lyrics, FFmpeg
recording and an offline SQLite library cache. Suno ships no supported API:
behaviour comes from capture-derived evidence in `docs/suno_api/`, and the client
fails closed where evidence is missing. The Suno client is the product; projectM is
second.

Layout: `src/` (`audio`, `core`, `lyrics`, `qml`, `qml_bridge`, `recorder`, `suno`,
`ui`, `util`, `visualizer`), `tests/` (`unit`, `integration`, `support`), `cmake/`
(all build logic), `scripts/` (dev tooling), `docs/`, `config/default.toml`,
`STATUS/` (claim files and `VERIFY:` logs).

## Task loop — every task, this shape

```bash
git status --short --branch       # know the tree before you touch it
./scripts/task.sh next            # ranked, dependency-satisfied, unclaimed
./scripts/task.sh claim T0477     # atomic; exit 3 = taken, take the next one
```

Work the task as written. Its `(<files>)` write set is your scope. `./scripts/task.sh
heartbeat <ID>` if it runs longer than ~30 minutes.

Close in exactly this order:

1. Mark `[x]` in `TODO.md` (`[?]` if written but not verified).
2. Append `VERIFY: <command> -> <result>` to `STATUS/<ID>.log`, or `CHANGE:` when
   the change is its own proof.
3. `./scripts/task.sh release <ID>` — the claim must be gone from disk.
4. `CHANGELOG.md` under `[Unreleased]`, only when the change is user-visible or
   behavioural.
5. The one doc that owns the behaviour (table below). One owner per fact; never a
   second copy.

Then `./scripts/task.sh next` and keep going. Do not ask whether to continue while
workable items remain. Stop only for an owner decision, a drained backlog, or an
external blocker recorded in `TODO.md` with what was tried and the next step.

Sub-agents follow the same contract. A sub-agent working one task's files works
under your claim; anything else claims its own.

## Speed rules

- **Read the task's files, plus the headers they include. Nothing else.** No
  repo-wide grep tours, no re-reading your own output, no review pass nobody asked
  for.
- **Settled evidence stays settled.** A `[T1]` route, a measured number, or a
  `VERIFY:` line is proven — do not re-probe, re-capture or re-read it to confirm.
  Spend steps on the unknown, never on confirmation.
- **One check per change**: the narrowest build or test that covers it. Add a
  second lane only where the change crosses a lane boundary (threading → tsan,
  recorder/GL → `integration_gl_tests`, QML → `lint-qml.sh`, workflows →
  `check-workflows.py`).
- **No busywork.** No scaffolding, no speculative refactors, no drive-by cleanup
  outside your write set. Record a defect you notice in `TODO.md` and stay on task.
- **Batch.** Parallel tool calls, one command running every needed check, one edit
  pass per file.
- Ordinary engineering decisions — refactor, test, docs, build/CI fix, commit —
  need no permission. Ask only for destructive, irreversible or security-sensitive
  actions, spend, or a product fork.

## Model and delegation policy

- Sub-agents default to **your own model**.
- A **free** model from the harness is allowed when it is a genuinely better fit
  for a sub-agent's slice. Discover them with `opencode models | grep free` (or the
  harness's equivalent listing); free only, sub-agent only.
- **Any other model use needs the owner's explicit authorization first** — a paid
  model, or anything other than your own model for the main task.
- Parallelise by disjoint write sets. `[P]` in `TODO.md` means "disjoint from every
  live claim's files"; `task.sh next` already filters. Never let two agents edit one
  file. Practical ceiling is six concurrent sub-agents.
- Brief each sub-agent with: task ID, exact file list, the one invariant that
  matters, the single verification command, and what it must not touch. Read every
  report before continuing.

## Authoritative documents

| Topic | Owner |
| --- | --- |
| Work queue, priorities | `TODO.md`; claims, marks and `audit` via `./scripts/task.sh` |
| Change history | `CHANGELOG.md` (`[Unreleased]`), `docs/CHANGELOG_LEGACY.md` |
| Docs index | `docs/README.md` |
| Architecture, invariants | `docs/dev/ARCHITECTURE.md`, `docs/dev/INVARIANTS.md` |
| Testing, manual QA | `docs/dev/TESTING.md`, `docs/dev/manual-qa.md` |
| Dependencies | `docs/dev/DEPENDENCIES.md` |
| Contributor conventions | `docs/dev/CONTRIBUTING.md` |
| Release | `docs/dev/RELEASING.md` |
| Agent skills | `docs/dev/SKILLS.md` |
| Suno API research | `docs/suno_api/README.md`; capture kit `docs/suno_api/capture/README.md` |
| Finished/dropped tasks | `docs/dev/TODO-archive.md` |

## Build, test, run

```bash
./build.sh                          # default fast build -> build-fast/
./build.sh --tests --test           # build test binaries, run headless-safe suites
./build.sh --run <TestFunction>     # one QTest function, no ctest
./build.sh --release --test         # optimized build + headless-safe ctest
ctest --test-dir build/tests --output-on-failure
./build.sh --budget                 # resource budget, builds nothing
```

Profiles: `--fast` (`build-fast/`), `--debug` (`build-debug/`), `--release`
(`build/`), `--tsan`, `--asan`, `--ubsan`. Each profile keeps its own directory and
remembers its Qt prefix; never mix flags across trees. `--rebuild` for a clean tree;
build directories are deleted, never archived. `./build.sh --help` lists `--target`,
`--clean` and the tuning options.

Run: `build*/chadvis-projectm-qt.app/Contents/MacOS/chadvis-projectm-qt` on macOS
(the target is a `MACOSX_BUNDLE`), `build*/chadvis-projectm-qt` elsewhere.

Lint and guards:

```bash
./scripts/lint-qml.sh                    # needs a configured build; uses its qmllint target
python3 scripts/check-theme-contrast.py  # no build required
clang-format -i <files>                  # root .clang-format
./scripts/check-workflows.py             # after editing .github/workflows/
./scripts/check-safe-tests.py
./scripts/check-thread-handoffs.py
./scripts/check-endpoints.py --baseline 111
./scripts/check-test-asserts.py
./scripts/check-integration-fresh.py
```

For current Qt API questions use the `qt-documentation` MCP in
`.opencode/opencode.jsonc`; `.clangd` gives live C/C++ diagnostics.

Sanitizers: `./build.sh --tsan --tests && ./build.sh --tsan --safe`, `--asan`
likewise, `--ubsan --tests`.

## Testing truths

- `ctest --test-dir build` discovers **zero** tests and still exits 0 — the
  generated `CTestTestfile.cmake` is in `<profile>/tests`. Use
  `ctest --test-dir build/tests` and read the count, not just the exit code.
- `SAFE_TESTS` in `build.sh` is both the `--tests` build list and the `--safe` run
  list and must contain every entry of `scripts/safe-tests.txt`. A new headless-safe
  test needs an `add_test()` entry and a `SAFE_TESTS` entry, or it never runs.
- `integration_tests` is deliberately outside the `--tests` list. Run
  `./scripts/check-integration-fresh.py` before trusting it; rebuild with
  `./build.sh --target integration_tests`.
- `integration_gl_tests` is the only automated proof of the GL and recording path. A
  skip is not a pass; a green headless run proves nothing about OpenGL, audio,
  recording or long-duration stability.
- Sanitizer findings exit 66 (TSan) or 67 (ASan); any other non-zero exit means the
  lane broke, not that it was clean. `detect_leaks` is unsupported on macOS.

## Code conventions

- C++23 with configure-time toolchain floors (GCC 13, Clang 16, AppleClang 15, MSVC
  19.29) in `cmake/Compiler.cmake`. Qt 6.8+ (CI pins 6.8.3) + Qt Quick/QML. CMake +
  Ninja, CPM for source dependencies, `cmake/FindProjectM4.cmake` for projectM,
  SQLite for persistent local data.
- Expected failures return `vc::Result<T>` or `std::expected` (the tree is migrating
  from the former). Reserve exceptions for genuinely exceptional paths; never swallow
  remote API, database, file, FFmpeg, audio-device or threading errors silently.
- Log through `Logger` (`LOG_*` macros, spdlog). No ad-hoc console output, no new
  `fmt` use.
- One primary responsibility per class; ~200–300 implementation lines is a soft
  target. Organise by architectural role, not by file type.
- QML: reusable components, presentation separate from logic, no network/database/
  audio work on the UI thread, theme tokens for spacing and colour.
- Configuration is a first-class feature: `config/default.toml`, snake_case keys
  (unknown keys are silently dropped), sensible defaults, validation, docs. CLI flags
  override TOML. Credentials never go in TOML.
- Credentials go through `CredentialStore`; the plaintext backend stays gated.
- SQLite: transactions, indexes, foreign keys, reversible or tracked migrations.
  Sync must not duplicate remote data or overwrite unrelated local data.
- Inherited code is not automatically correct: understand it, fix nearby defects,
  improve structure where it materially helps, avoid wholesale rewrites.
- No new framework or major dependency without a concrete benefit.

## Comments and docs

- Comments explain **why**, the trap, or the contract — never what the next line
  does. One line is the default, three is a lot. No dated status diary, no
  commented-out code, no `~/` paths, no ASCII banner rules in source.
- Keep `[T1]`/`[LEAD]`/`[VERIFY]` tags on anything route- or evidence-shaped, plus
  the capture date that justifies a `[T1]`.
- Docs: short paragraphs, bullets for fact lists, one owner per fact, no padding.
  The owner is hard of sight and reads slowly — density, not length.
- Never delete a load-bearing sentence to hit a length target. Compression removes
  words, not facts.

## Suno integration and credentials

- `src/suno/CapturedHosts.cpp` is the trusted-host allowlist. A host enters only
  after direct observation from this client or an authenticated investigation;
  third-party documentation is a lead, never an allowlist entry. Never send
  authenticated requests or automatic remote image requests outside the allowlist.
- Evidence lives in `docs/suno_api/`, graded `[T1]` / `[LEAD]` / `[VERIFY]`, with
  status, path, request/response shape, pagination and error behaviour. The source is
  authoritative when docs and implementation disagree.
- Sanitise everything: never commit or print cookies, bearer tokens, session
  identifiers, raw response bodies, account or clip identifiers, complete media URLs,
  or private user text. Log `url.path()`, not `url.toString()`.
- Prefer the capture probe in `docs/suno_api/capture/` over a browser. Authenticated
  browser inspection is permitted when a probe cannot establish the behaviour.
- Credit-bearing generation is permitted for API research; one representative
  operation per unknown behaviour, then record the result.
- Explicit owner approval for account deletion, irreversible library or playlist
  destruction, and destructive bulk operations. Fail closed whenever a wrong
  operation could modify the wrong object or cause a partial write.

## Git, changelog, graveyard

- Commit at verified checkpoints with a message that explains the change. Docs and
  `CHANGELOG.md` (`[Unreleased]`) land in the same commit as the behaviour.
- Never force-push, rewrite shared history, or merge unrelated work without explicit
  authorization.
- Do not commit build output, caches, or anything containing a credential.
- Never permanently delete source or docs as a shortcut: move them to
  `.backup_graveyard/<date>-<reason>/` with a `MANIFEST.md` saying what each file is
  and why it went (gitignored, so the deletion is what the remote sees). Never park a
  `build*/` tree; delete it.

## CI

Workflows: `guards.yml` (fast guards, no Qt), `build.yml` (Ubuntu GCC/Clang and
macOS: build, QML lint, headless gate), `windows.yml` (Release + `windeployqt`
artifact), `asan.yml`, `tsan.yml`, `release.yml` (only through `scripts/release.sh`),
`antigravity-agent.yml` (agent bridge, not a gate).

- **Every lane is dispatch-only.** Five lanes per commit against a free Actions
  allowance is how this repo reached four figures of runs. `windows.yml` is also
  `workflow_call` because `release.yml` calls it, and `release.yml` keeps its tag
  trigger. Dispatch by hand: `gh workflow run <file> --ref main`.
- Never hide a failing gate with `continue-on-error`, and never re-add `push:` or
  `pull_request:` triggers to "keep the gate honest" unless the owner decided the
  minutes are affordable and the decision is in `CHANGELOG.md`.
- A dispatched run is not a successful run — inspect jobs, logs and artifacts.
  Repeated YAML keys can parse locally and still be rejected by GitHub; run
  `./scripts/check-workflows.py` after editing workflows.

## Release

`./scripts/release.sh` is the only release path; never dispatch `release.yml` by
hand. With no flags it makes a **pre-release** tagged `v<version.txt>-build.<sha>`; a
real release is `./scripts/release.sh --tag vX.Y.Z`. `--dry-run` checks without
dispatching, `--verify` re-checks the last release's assets. It requires a clean
tree, HEAD on `origin/main`, a non-empty `[Unreleased]`, and a green gate at the
release commit. Never weaken a release safeguard to make a release pass.

## Agent skills

`.opencode/skills/<name>/SKILL.md` is canonical; the directory name must match the
frontmatter `name`. `.claude/skills` and `.workbuddy-ai/skills` are symlinks to it,
and `.kilo/skills/<name>` links point at the canonical directory — edit only
`.opencode/skills`. Kilo reads `.kilo/rules/*.md`. Inventory: `docs/dev/SKILLS.md`.

## Communication

Be concise. Report what changed, what was verified and how, and what is blocked.
Never claim an untested feature works; never present a skipped test as evidence. Do
not narrate every command.
