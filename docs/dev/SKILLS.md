# Agent skills

> Reviewed: 2026-11-24 | Model: GPT-5.5

Inventory only. A skill's `SKILL.md` owns its procedure; [`AGENTS.md`](../../AGENTS.md)
owns the operating rules; [`INVARIANTS.md`](INVARIANTS.md) owns *why* a
constraint exists. A skill routes to those, never restates them.

## Harness layout

The same `SKILL.md` works everywhere; only the directory differs. Frontmatter is
`name` + `description`, and the description is the match trigger, so it must say
**when** to use the skill.

| Harness | Project scope | User scope |
| --- | --- | --- |
| OpenCode | `.opencode/skills/<name>/SKILL.md` | `~/.config/opencode/skills/` |
| WorkBuddy | `.workbuddy-ai/skills/<name>/SKILL.md` | `~/.workbuddy-ai/skills/` |
| Claude Code | `.claude/skills/<name>/SKILL.md` | `~/.claude/skills/` |
| Kilo | `.kilo/rules/*.md` (rules; no skill loader observed) | not established |

`.opencode/skills/` is canonical. The WorkBuddy and Claude Code project paths are
symlinks to it, so there is one copy:

```bash
ln -s ../.opencode/skills .workbuddy-ai/skills
ln -s ../.opencode/skills .claude/skills
```

Claude Code reads `CLAUDE.md`, not `AGENTS.md`; the root `CLAUDE.md` is a
one-line import (`@AGENTS.md`) so the rules are not invisible there. Put no rules
in it — that would be a second copy.

The `find-skills` helper claims `~/.workbuddy/skills/`; that directory does not
exist here — the live one is `~/.workbuddy-ai/skills/`. Trust the directory that
exists.

## Vendored: the official Qt set

All **13** skills from
[`TheQtCompanyRnD/agent-skills`](https://github.com/TheQtCompanyRnD/agent-skills)
are present and match upstream's `skills/` listing exactly — nothing missing,
nothing hand-edited:

`qt-cpp-review`, `qt-qml-review`, `qt-qml`, `qt-canvas2d`, `qt-ui-design`,
`qt-cmake-project`, `qt-cpp-docs`, `qt-qml-docs`, `qt-qml-test`,
`qt-qml-test-run`, `qt-qml-profiler`, `qt-figma-token-extraction`,
`qt-figma-component-generation`.

Refresh from upstream rather than editing the vendored copies. QGroundControl's
`tools/skills/` carries only 10 of these — a subset, not a better source. The
Figma pair needs Figma API access this project does not use; inert but harmless.

## Vendored: C++

Four skills overlap substantially — a consolidation candidate, not a feature:

| Skill | Distinct contribution |
| --- | --- |
| `c-cpp-profi` | Only one with scripts, domain detection, fuzz/CI assets and a gate-selection procedure. Most useful of the four. |
| `modern-cpp` | C++20/23/26 idiom reference incl. `std::expected` — matches this tree's error handling. |
| `cpp-coding-standards` | Core Guidelines as a checklist. |
| `cpp-pro` | Prose persona; no unique reference material. |

`cpp-pro` is the weakest and duplicates the other three; it is left rather than
deleted unilaterally. `cpp-pro` and `c-cpp-profi` carry no upstream license file:
treat both as unlicensed third-party content, not for redistribution beyond this
repository.

## Custom: this repository

| Skill | Owns | Added |
| --- | --- | --- |
| `chadvis-verify` | Build profiles, the ctest zero-tests trap, sanitizer lanes, "green is not GL evidence". | pre-existing |
| `suno-capture-client` | Evidence grades, fail-closed host policy, the one-owner HTTP policy, credential/log hygiene. | 2026-10-20 |
| `projectm-gl-render` | Framebuffer-0 rule, leak-instead-of-wrong-namespace-delete, GL test fixture traps. | 2026-10-20 |
| `chadvis-audio-recorder` | Total PCM conversion, split format-context ownership, PTS, the sanitizer gate. | 2026-10-20 |

`chadvis-verify` and the other three are complementary: verify owns *how to build
and test*, the rest own *what is true in their subsystem*. Where `INVARIANTS.md`
already owns a fact, the skill links instead of copying.

## Token-efficiency tooling

The only checked-in RTK guidance is Kilo-specific:
[`.kilo/rules/rtk-rules.md`](../../.kilo/rules/rtk-rules.md). OpenCode's plugin
list in [`.opencode/opencode.jsonc`](../../.opencode/opencode.jsonc) has no active
plugin, and no `caveman` skill exists in this repository — these are not enabled
capabilities in every harness. A portable project skill stays useful without a
shell, RTK binary or third-party plugin; terse "caveman" output is an optional
summary style, never a substitute for clear code or documentation. Verify plugin
provenance and compatibility before enabling one.

## Gaps no public skill fills

Searched and recorded so nobody repeats it:

- **Suno.** No agent skill exists anywhere. SkillHub returns generic programming
  skills (relevance ≈ 0.05); Vercel and ClawHub return nothing. What exists is
  reverse-engineering *clients* — `gcui-art/suno-api` (~3.3k★),
  `SunoAI-API/Suno-API` (~1.8k★), `Malith-Rukshan/Suno-API` — the wrong model:
  they call a hosted proxy, ChadVis is capture-derived with a fail-closed host
  allowlist. Background reading only; **never** a spec or allowlist source.
  `docs/suno_api/THIRD-PARTY-IMPLEMENTATIONS.md` owns that judgement.
- **projectM.** Only bindings and ports upstream (`projectm-rs`, `pym`, Kodi and
  Apple Music plugins). No agent skill, and none know the framebuffer-0
  constraint. Hence the custom skill.
- **Audio / FFmpeg.** No skill found; the rules that matter (two format-context
  deleters, total PCM conversion) are project-specific anyway.
- **OpenCode itself.** No skill documents this repo's harness layout. It belongs
  here, as a fact rather than a procedure.

## Authoring rules

1. **Route, do not duplicate.** If `INVARIANTS.md`, `ENDPOINT-INVENTORY.md`,
   `TESTING.md` or a header comment owns the fact, link to it. A second copy is a
   bug — a skill restating a rule will be believed after the rule changes.
2. **The description is the trigger.** Name the directories and paths a task
   touches, plus the "use when" clause. A vague description never loads.
3. **State the gate.** Every skill that can produce code names the exact
   build/test command and what a *false* green looks like in its area.
4. **Say "unverified" plainly.** GL, burn-in and audio skip headless, and ctest
   counts a skip as success. A skill implying a green run proves pixels is worse
   than no skill.
