# ChadVis Documentation

Source-verified documentation hub for ChadVis, a Suno-first desktop client with a
native projectM video workspace.

Every document has exactly one owning subject. If two files claim the same fact,
that is a bug — fix it here rather than adding a third copy.

## Using ChadVis

| Document | Covers |
| :--- | :--- |
| [Installation](user/INSTALL.md) | Prerequisites, Linux and macOS builds, dependencies, running from source. |
| [Configuration](user/CONFIG.md) | Every shipped TOML key: type, default, meaning. |
| [Usage](user/USAGE.md) | The shell surfaces, credential entry, keyboard shortcuts. |

## Development

| Document | Covers |
| :--- | :--- |
| [Architecture](dev/ARCHITECTURE.md) | Process ownership, init/teardown order, the QML shell, bridge registration, Suno data flow. |
| [Invariants](dev/INVARIANTS.md) | Constraints that must not be violated: threading, buffer lifetime, timestamps, testing traps. |
| [Testing](dev/TESTING.md) | The suites, the standalone executables, and how to actually run them. |
| [Manual QA](dev/manual-qa.md) | The MT-001 GUI checklist, real-GUI versus offscreen coverage. |
| [QML linting](dev/QML-LINTING.md) | `./scripts/lint-qml.sh`: checks, deliberate gaps, the three result buckets. |
| [Contributing](dev/CONTRIBUTING.md) | C++23 conventions, error handling, PR process. |
| [Dependencies](dev/DEPENDENCIES.md) | Which supplier owns what, and why Conan is not one of them. |
| [Build speed](dev/BUILD-SPEED.md) | Measured build costs and the knobs that move them. |
| [Releasing](dev/RELEASING.md) | `./scripts/release.sh`: gate rules, tag scheme, the one-command path. |
| [Theme engine plan](dev/THEME-ENGINE-PLAN.md) | What a theme is, where definitions live, the hex byte-order trap, remaining phases. |
| [Reactive GUI plan](dev/REACTIVE-GUI-PLAN.md) | Motion tokens, GUI primitives, the mutation surface, audio-reactive chrome, phases (T0358–T0361). |
| [Agent skills](dev/SKILLS.md) | Which skill covers what, the vendored Qt set and its upstream, the gaps. |

## Suno API research

> Suno publishes no supported API for this client. Everything here is unofficial and
> capture-derived, may break without notice, and is not an integration guide. ChadVis
> is not affiliated with Suno.

**Read [`suno_api/README.md`](suno_api/README.md) before writing code against these
routes** — it states which single file owns which kind of fact.

| Document | Role |
| :--- | :--- |
| [API index](suno_api/README.md) | Authority rules and the `[T1]`/`[LEAD]`/`[VERIFY]` legend. No endpoint tables. |
| [Endpoint inventory](suno_api/ENDPOINT-INVENTORY.md) | Sole API-spec master: hosts, conventions, route catalog with contracts, error and model parsing. |
| [Observed leads](suno_api/OBSERVED-LEADS.md) | Every `[LEAD]`/`[VERIFY]` route and client flag name. Research only, never a contract. |
| [Third-party implementations](suno_api/THIRD-PARTY-IMPLEMENTATIONS.md) | What other clients claim the API is. Always `[LEAD]`, never an allowlist source. |
| [OAuth redirect analysis](suno_api/OAUTH_REDIRECT_ANALYSIS.md) | The captured Google/Facebook flow and the intended `127.0.0.1` loopback path. |
| [Login capture finalization](suno_api/LOGIN-CAPTURE-FINALIZATION.md) | What the captures provide and whether they reach a wire-ready auth path. |
| [Suno MCP](suno_api/MCP.md) | The official MCP server, its auth chain and scopes, from unauthenticated observation. |
| [Touch token shapes](suno_api/TOUCH-TOKENS-SHAPES.md) | Response shapes for the bearer-minting `tokens` and keep-alive `touch` routes. |
| [Client gate recon](suno_api/CLIENT-GATE-RECON-2026-11-07.md) | Point-in-time scan of client-side feature gates, `[LEAD]`. |
| [UI surface inventory](suno_api/UI-SURFACE-INVENTORY.md) | What the web client's UI exposes, from a recorded session. `[LEAD]`. |
| [Evidence provenance](suno_api/raw/README.md) | Capture dates, SHA-256 hashes, evidence handling rules. |

Raw network captures are **not** committed; see
[raw/README.md](suno_api/raw/README.md) for the retention policy.
`src/suno/SunoEndpoints.hpp` mirrors these routes for the code — it is an
implementation convenience, **not** evidence.

## Engine integration

| Document | Covers |
| :--- | :--- |
| [projectM](integration/PROJECTM.md) | The `vc::pm::Bridge` render path, FBO format, preset scanning, limitations. |
| [Suno integration](integration/SUNO.md) | Operator-facing rules for the Suno client, and the API-authority disclaimer. |
| [Lineage](integration/LINEAGE.md) | The ancestry graph: engine, edge store, attribution rules. |

## Project

| Document | Covers |
| :--- | :--- |
| [Roadmap and pivot plan](PIVOT_PLAN.md) | The Suno-first direction, binding rules, phase plan. |
| [Backlog](../TODO.md) | The live work tracker, single source for task state. |
| [Archive](dev/TODO-archive.md) | Completed, dropped and refuted backlog items. Append-only. |
| [Agent rules](../AGENTS.md) | Task loop, model policy, build/test, evidence and secret handling. |
| [PII scrub plan](PII_SCRUB_PLAN.md) | **Proposed, not executed.** Rewriting account identifiers out of git history. |
| [Changelog](../CHANGELOG.md) | Released changes. |
| [Legacy changelog](CHANGELOG_LEGACY.md) | Pre-1.1.0 history. |
| [History](lore/HISTORY.md) | Project chronology, including the 2026-08-26 pivot. |
| [Manifesto](lore/MANIFESTO.md) | Why this project exists, in the authors' own words. |

## For agents

[`AGENTS.md`](../AGENTS.md) is the contract: task loop, model policy, build and test
commands, evidence grades, secret handling. Do not restate it here. The two rules a
doc reader needs: never promote `[LEAD]` to `[T1]` without a human capture, and never
wire a route from `OBSERVED-LEADS.md`.
