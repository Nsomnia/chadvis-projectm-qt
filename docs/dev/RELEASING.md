# Releasing ChadVis

One command ships executables:

```bash
./scripts/release.sh                # pre-release of the pushed HEAD, waits, verifies
./scripts/release.sh --dry-run      # run every check, dispatch nothing
./scripts/release.sh --tag v1.2.0   # a real release, marked "Latest"
```

The script is the procedure. This document explains what it enforces and why, so
the next person changes it deliberately instead of working around it.

## Dependabot does not build executables

Dependabot only opens dependency-bump pull requests; even here, where it watches
one ecosystem (`github-actions`), it has no relation to compilation, packaging or
publishing. Binaries come from GitHub Actions via
`.github/workflows/release.yml`, triggered by `scripts/release.sh`.

## The shape of a release

```
release.sh
  ├── refuses a dirty tree or a HEAD that is not origin/main
  ├── refuses an empty CHANGELOG [Unreleased] section
  ├── dispatches the `build` and `windows` gates at that exact SHA and waits
  ├── dispatches release.yml with tag + ref (the commit is pinned)
  ├── waits for the run
  └── verifies all three assets are attached
```

`release.yml` builds **Release** on Ubuntu, macOS and Windows, runs the 11
headless ctest entries on each, packages (`cpack` TGZ/`dmg`, `windeployqt` zip),
and creates the GitHub release **at the commit it built**. The script never tags
locally: a tag made on a laptop and a CI-built binary can disagree, and no release
page field shows that disagreement.

`GITHUB_TOKEN` cannot trigger a workflow from a tag it creates, so the dispatch
path does the build and publish itself. A tag push (`on: push: tags: v*`) still
works and is what an ordinary maintainer uses.

## When an agent may start a release

The default is a human decision. An agent may dispatch one itself only when
**all** of these hold, and still through `./scripts/release.sh` — never a
hand-written `gh workflow run release.yml`, because the script applies the
refusals below:

1. **`[Unreleased]` holds a release's worth of entries** — finished, user-visible
   changes, not one half-done item and not an empty section (the script refuses
   an empty one for this reason).
2. **The gate is green at that exact commit.** `build` and `windows` passed on
   the pushed `HEAD`; neither runs on a push (all workflows are dispatch-only,
   `AGENTS.md` §CI), so `release.sh` dispatches both and waits, and `guards`
   passed when dispatched by hand. A local build has no gate record.
3. **The tag kind is deliberate.** `vX.Y.Z` only for a real release allowed to be
   "Latest"; anything that may still move is `vX.Y.Z-build.<short-sha>`.

Run `--dry-run` first, then the real command, and report the run URL. If either
path refuses — dirty tree, wrong HEAD, empty section, red gate, second run — stop
and say which refusal fired. The refusal is the answer, not an obstacle.

## Tags decide the kind

| Tag | Kind | GitHub "Latest" |
| :--- | :--- | :--- |
| `v1.2.0` | release | yes |
| `v1.2.0-build.1a2b3c4` | pre-release | no |

The hyphen after the version is the only signal; script and workflow both derive
the flag from it. `version.txt` is the base version and must agree with the tag
before the hyphen — the workflow refuses a mismatch on both paths.

Re-dispatching the same tag is safe and is the recovery path for a flaky runner:
assets upload with `--clobber` and notes are rewritten from what arrived.

## What a release may lack

- **Windows**: a *pre-release* may ship without the zip, and the notes say so. A
  real release (`v1.2.0`) refuses to publish without it. `windows.yml` is a
  reusable workflow called by `release.yml`, so the zip comes from the same run,
  not a second build that could differ.
- **macOS**: never. `MACOSX_BUNDLE` is set and the bundle check stops packaging if
  it ever is not. A release with no `.dmg` is a Linux-only release pretending
  otherwise.

## The macOS artifact is ad-hoc signed, never notarised

There is no Developer ID certificate here. `TargetSetup.cmake` runs
`codesign --force --deep --sign "-"`, which binds the bytes to the bundle and
identifies no developer. Gatekeeper blocks the app on any machine that did not
build it; the release notes say so at the top of every release, because it is the
first thing a user hits. The `.tar.gz` and the Windows zip have no equivalent
problem.

## Before changing the release path

- `./scripts/check-workflows.py` after any workflow edit. GitHub rejects a
  mapping with a repeated key and drops the file; a YAML library keeps the last
  and reports nothing. The symptom is a run with **zero jobs** and "This run
  likely failed because of a workflow file issue".
- `./scripts/release.sh --dry-run` after changing the script: it exercises every
  refusal and prints the tag it would use.
- A published release is not evidence the app runs. `integration_tests`,
  `integration_gl_tests` and `test_OffscreenRenderSpike` need a drawable or an
  audio device and skip headless; ctest counts a skip as success. See
  [TESTING.md](TESTING.md) and the MT-001 checklist.

## Manual fallback

If Actions is unavailable, the same three artifacts can be built locally:

```bash
./build.sh --release
cmake --build build --target package   # --release uses build/
```

A fallback, not the procedure: a local artifact has no gate record and no pinned
commit, so attach it only with a note saying so.
