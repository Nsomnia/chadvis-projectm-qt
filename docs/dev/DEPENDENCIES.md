# Dependencies

Who supplies what, and why there is no fourth package manager. Build commands:
[TESTING.md](TESTING.md#build-and-test-commands). Machine-level rules (port
first, then brew, vcpkg for C/C++): one line in [`AGENTS.md`](../../AGENTS.md).

## The four suppliers

| Supplier | Owns | Why it is the owner |
| :--- | :--- | :--- |
| **macOS Qt kit** (MacPorts `/opt/local`, previously Homebrew) | Qt 6.12, OpenGL | This macOS is older than Homebrew supports well. Qt is a shared, version-matched tree — building it per-project costs hours and would not match the shipped plugins. |
| **vcpkg** (Windows CI only) | TagLib, FFmpeg, GLEW, projectM's own deps | Windows has no system package manager for these, and the triplet must match Qt's `/MD` runtime (T0298 in [`TODO.md`](../../TODO.md)). |
| **pkg-config** (macOS, Linux) | TagLib, FFmpeg (`libavcodec`, `libavformat`, `libavutil`, `libswscale`, `libswresample`) | Both ship `.pc` files on every distro worth targeting; the probe in `cmake/Dependencies.cmake` carries the keg-only/`/opt/local` fallback. |
| **CPM.cmake** | `projectM`, and `fmt`/`spdlog`/`toml++` **only when no system copy is found** | Small header-only or four-file libraries where a system copy is a preference. `glm` and `Qt` are `find_package`-required, never fetched. Every CPM dependency is pinned to the **commit its tag names**, so a re-cut tag cannot change a fresh build dir. |

`CMakeLists.txt` enforces C++23 at configure time; see [CONTRIBUTING.md](CONTRIBUTING.md).

## The preset pack

Not a dependency — data the visualizer cannot work without. projectM ships **no**
presets, so a build with none can only draw the built-in idle preset: one
picture for every recording.

`cmake/PresetPack.cmake` fetches
[projectM-visualizer/presets-cream-of-the-crop](https://github.com/projectM-visualizer/presets-cream-of-the-crop)
— the pack projectM itself calls its default, ~9,800 `.milk` presets in category
folders — into the **build** directory (never the source tree), compiles its path
into the binary, installs it to `share/chadvis-projectm-qt/presets`, and on macOS
copies it to `ChadVis.app/Contents/Resources/presets` so a drag-to-`/Applications`
install carries it. `file::presetsDir()` owns discovery; probe order in
[CONFIG.md](../user/CONFIG.md#visualizer).

- **Offline is not a failure.** A failed download, 404, timeout or truncated
  archive warns and leaves the path empty; the app shows the idle preset.
- **`-DCHADVIS_BUNDLE_PRESETS=OFF`** skips it, for a stripped build or a distro
  that packages presets itself.
- **Licensing.** The pack's `LICENSE.md` travels with it and is installed
  alongside: the presets were never individually licensed, projectM
  redistributes them as its default pack and removes any on an author's request.
  This repository does not vendor them; the build fetches them from upstream,
  which keeps the licence claim where it belongs.
- **Immutable pin.** The URL is a fixed commit (`0180df21…`), not `master`, and
  the archive is checked against a pinned SHA-256 before extraction (T0389). A
  mismatch or failed download warns and falls back to the idle preset; it never
  fails the build. Reconfigures reuse an extracted pack, so the fast loop never
  needs the network.

## Configure-time integrity

Two downloads at configure time, both pinned (T0089, T0389):

- **CPM.cmake v0.40.0** is vendored in `cmake/` and tracked by git. Its SHA-256
  (`7b354f3a…`) is verified on *every* configure, so a truncated or altered copy
  fails with a clear message. A source export lacking it downloads into the
  **build** directory (never the source tree), TLS-verified and
  `EXPECTED_HASH`-pinned to the same hash. A cold configure needs no network on
  the normal path.
- **The preset pack**, pinned and hash-checked as above.

`version.txt` is a `CMAKE_CONFIGURE_DEPENDS` input: bumping it re-runs configure
and regenerates `BuildConfig.hpp`, so binary, banner and QML report the current
version, and only the few TUs including that header rebuild.

## Why not Conan

Conan 2 is a good tool and this is the kind of project it is good at — but it
would be a **third** dependency path beside two that work, and the gaps usually
blamed on its absence are already tracked:

- **Pinning.** Every CPM dependency is pinned to the commit its tag names, and
  `CPM_SOURCE_CACHE` is shared across build profiles (T0090, closed 2026-11-11).
  The remaining inputs are host packages found by `find_package`/pkg-config with
  version floors (Qt >= 6.8) — not commit-pinnable, and not what CPM or Conan
  would replace. The Windows `vcpkg.json` is present (T0091, done).
- **Qt.** A Conan recipe either builds Qt from source against this old Intel
  macOS, or needs a binary package that does not exist for Qt 6.12 there. Qt
  stays a system kit.
- **projectM.** The pin lives in `cmake/FindProjectM4.cmake` and is a policy
  decision (T0164), not a version to resolve; a recipe would have to mirror it
  exactly to gain nothing. **Changed 2026-10-31 by owner decision:** the pin is
  now unreleased master `349b7cc` (4.2.0-dev), not tag v4.1.8, because
  `projectm_set_frame_time()` — the only offline-render time source — exists only
  on master. Consequences: an upgrade is a deliberate re-pin plus rebuild, not a
  tag move; and master's vendored glm collides with this tree's system glm, so
  the CPM options must keep `ENABLE_SYSTEM_GLM ON`. Reverting is one line back to
  `4967dc003…` (v4.1.8), which built cleanly here. Verified: full
  `--fast --tests` build plus `unit_tests` all suites 0 on the master pin.
- **CPM source cache.** `CPM_SOURCE_CACHE` defaults to `<source>/.cpm-cache`
  instead of OFF (owner decision 2026-10-31, closing half of T0090): one checkout
  shared by every build profile. The environment variable or the cache overrides
  it.
- **Reproducibility**, the real benefit, is a CI property here and the cheap fix
  is already applied: CPM tags pinned to SHAs, a hash-verified CPM bootstrap, a
  hash-pinned preset pack (T0089, T0389), a `vcpkg.json` on Windows. What remains
  is the SBOM / dependency-vulnerability lane (T0301), independent of the
  package-manager choice.

**Reopen only if** the tree needs a dependency no supplier above can provide on
two of the three platforms, or CI reproducibility becomes a release blocker that
CPM pinning and a `vcpkg.json` cannot answer. Record the reason in
[`TODO.md`](../../TODO.md) first; this file owns the decision.
