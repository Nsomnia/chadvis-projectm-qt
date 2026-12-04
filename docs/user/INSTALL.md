# 🏗️ Installing ChadVis: The "Arch BTW" Protocol

The build wrapper declares support for **macOS and Linux** (`build.sh:2`) and runs unmodified on both. Linux comes first because Arch is the primary development target (the **Code style** rule in [`AGENTS.md`](../../AGENTS.md)); macOS is fully supported — `CHADVIS_QT_PATH` exists for it, and the most recent verified build of this tree lives on a Mac.

---

## 🛠️ Prerequisites

Hard requirements: **CMake 3.20+** (`CMakeLists.txt:1`), **Ninja**, a **C++23** compiler (`cmake/Compiler.cmake:7-8`), **Qt6**. Ninja is not optional — `build.sh` hardcodes `-G Ninja` (`build.sh:138`), so configure fails without it.

### The Arch Command (The One True Way)

```bash
sudo pacman -S cmake ninja qt6-base qt6-multimedia qt6-svg spdlog fmt taglib \
    tomlplusplus glm ffmpeg libprojectM
```

`cmake/Dependencies.cmake` is the authority for what the build requires; this list is that file's Tier 1 in Arch packaging. `qt6-svg` is historical and in no required component list — install it only if something asks.

`glew` is **not** in the build. It was removed on 2026-08-26 and has zero references in `cmake/`, `CMakeLists.txt` or `src/`; installing it is harmless but pointless.

The macOS line installs the same dependencies in Homebrew packaging: `qt` is one formula, there is no `libprojectM` (Homebrew cannot supply v4 — see [projectM v4 on macOS](#projectm-v4-on-macos)), and it adds `pkg-config`, which the build only uses as an optional probe.

### Notes on the list

Three tiers; confusing them produces "the library is installed but configure still fails".

**Tier 1 — required from the system, no fallback.** Missing here is a hard configure error:

*   **Qt6**: `find_package` requires `Core Gui Multimedia Network Quick Qml QuickControls2 Sql` (`cmake/Dependencies.cmake:12-13`), all covered by `qt6-base`. The test lane additionally needs `Qt6::Test` (`tests/CMakeLists.txt:2`) and `Qt6::OpenGL` (`tests/integration/CMakeLists.txt:18`), which come from the same base install — a configure stop on either means the Qt6 install, not a missing line.
*   **OpenGL**: `find_package(OpenGL REQUIRED)` (`cmake/Dependencies.cmake:20`), used directly by the visualizer renderers. It comes from the platform stack, so no package is named for it.
*   **TagLib**: audio metadata, read by `src/audio/analysis/MediaMetadata.cpp` and `src/suno/SunoDownloader.cpp`. `pkg-config` first, then manual `find_path`/`find_library`; a total miss is a `FATAL_ERROR` (`cmake/Dependencies.cmake:112-115`).
*   **GLM**: `find_package(glm REQUIRED)` (`cmake/Dependencies.cmake:120`).
*   **FFmpeg**: `libavcodec`, `libavformat`, `libavutil`, `libswscale`, `libswresample` (`cmake/Dependencies.cmake:123`), searched per-component with a `FATAL_ERROR` naming the missing one. That is the whole list — no hardware-acceleration component, because hardware encoding is resolved at runtime from your FFmpeg.
*   **projectM v4**: v4 specifically; v3 is legacy. Detection tries a config package, then `pkg-config projectM-4`, then a CPM source build.

**Tier 2 — system first, CPM fallback.** Installing these is an optimisation: `find_package(... CONFIG QUIET)` succeeds and the CPM branch is skipped (`cmake/Dependencies.cmake:38`, `:51`, `:64`). Covers **spdlog / fmt / toml++** (pinned CPM source build as fallback). The first configure needs network access either way, because CPM is bootstrapped regardless.

**Tier 3 — CPM only, no system option.** Nothing to install; `CPMAddPackage` is unconditional (`cmake/Dependencies.cmake:76` for `pffft`, `:86` for `moodycamel/readerwriterqueue`). A fresh clone needs network access on every platform.

**Optional tooling:** **pkg-config** — `find_package(PkgConfig QUIET)`, genuinely optional ("everything below degrades to manual search", `cmake/Dependencies.cmake:16`), which is why the Homebrew line carries it and the pacman line does not.

### The "I'm on something else" List

Any distribution that provides the libraries above works — Fedora, openSUSE, Debian and friends. The pacman line is simply the one tested against.

### Automatic dependency installation (opt-in)

`-DCHADVIS_AUTO_INSTALL_DEPS=ON` gives a missed probe one install attempt through the host package manager — `apt`/`dnf`/`pacman` on Linux, MacPorts then Homebrew on macOS, `vcpkg`/`winget`/`choco` on Windows — then re-probes. If it still fails, the old rules apply: CPM source build where one exists (fmt, spdlog, toml++, projectM), otherwise the same `FATAL_ERROR`. `build.sh` does not forward extra `-D` flags, so run configure yourself, e.g. `cmake -S . -B build -DCHADVIS_AUTO_INSTALL_DEPS=ON`.

*   Off by default, opt-in on purpose, and it touches your system. On Linux/macOS privileged managers run non-interactive `sudo`; without passwordless sudo (and not root) they are skipped with a warning instead of hanging. A failed install never fails configure.
*   Qt is only attempted where the packaged version clears the 6.8 floor (Homebrew, MacPorts, Arch, Fedora) — Debian/Ubuntu's Qt is skipped — and projectM v4 only where a manager carries v4 (most distros ship v3, and Homebrew's `projectm` formula is pinned to 3.1.12, so the CPM build stays primary there).
*   `-DCHADVIS_AUTO_INSTALL_DRY_RUN=ON` prints the install commands instead of running them.

---

## 🏗️ The Build Process

One portable Bash wrapper, the same on both platforms, incremental by default.

```bash
git clone https://github.com/Nsomnia/chadvis-projectm-qt.git
cd chadvis-projectm-qt
./build.sh
```

`./build.sh --rebuild` for a clean rebuild, `--debug` / `--release` to select a configuration, `--help` for the option list. A bare `./build.sh` reuses whatever CMake settings are cached in `build/`.

`--rebuild` deletes `build/` and configures from scratch. Build directories are generated artefacts; keep a binary you care about by copying it out (`build/chadvis-projectm-qt.app` on macOS, `build/chadvis-projectm-qt` elsewhere) before rebuilding.

### 🍎 macOS / Homebrew

```bash
brew install cmake ninja qt ffmpeg spdlog fmt taglib tomlplusplus glm pkg-config
```

Then build as above. The wrapper probes these prefixes in this order (`build.sh:87-98`):

1. `/opt/homebrew/opt/qt` — Apple Silicon
2. `/usr/local/opt/qt` — Intel
3. `/usr/lib/qt6` — Linux

If Qt lives elsewhere, point the wrapper at it (it is passed through as `CMAKE_PREFIX_PATH`, `build.sh:139-141`, and reused for every later configure, so exporting it once in your shell profile is fine):

```bash
export CHADVIS_QT_PATH=/path/to/your/qt
./build.sh
```

If configure cannot find Qt, read the configure output first — it prints the prefix it used, or `autodetect`.

#### projectM v4 on macOS

**Homebrew cannot give you projectM v4.** The `projectm` formula in homebrew-core is pinned to **3.1.12** (v3, the legacy tier) and there is no v4 formula. On macOS the `pkg-config` detection path is also disabled by design (`cmake/FindProjectM4.cmake:34` excludes `APPLE`). Two options:

1. **Install projectM v4 yourself** so it exports `projectM4Config.cmake` with the `libprojectM::projectM` and `libprojectM::playlist` targets, then point CMake at that prefix.
2. **Let CPM build it.** With no v4 package config, the build fetches and compiles projectM **v4.1.6** from source as static libraries (`cmake/FindProjectM4.cmake:59-68`). This is the default path and needs network access plus a working toolchain.

Either way the first configure is slower, and the [tier 3 packages](#notes-on-the-list) mean a fresh clone needs network access on every platform, macOS included.

---

## 🚀 Post-Installation

The binary lands at **`build/chadvis-projectm-qt.app/Contents/MacOS/chadvis-projectm-qt`** on macOS (the target is a real `MACOSX_BUNDLE`), and at `build/chadvis-projectm-qt` on Linux and Windows — the top of the build directory, not under `src/`. The wrapper prints the exact path when it finishes (`build.sh:697-704`).

```bash
./build/chadvis-projectm-qt.app/Contents/MacOS/chadvis-projectm-qt   # macOS
./build/chadvis-projectm-qt                                          # Linux / Windows
```

No install rules are needed for a local run, but they exist: `cmake --install build` installs the binary to `bin/`, the config template to `share/chadvis-projectm-qt/config/`, and on Linux a `.desktop` file and icon (`cmake/Install.cmake`). That installed template is what a first Linux launch probes to seed `config.toml`; see the [configuration reference](CONFIG.md#-file-location) for where it lands.
