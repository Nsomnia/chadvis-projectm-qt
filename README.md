<p align="center">
<img src="resources/icons/chadvis-projectm-qt.svg" alt="ChadVis ProjectM-QT logo" width="220"/>
</p>

<h1 align="center">ChadVis: The Suno Frontend for the Elite</h1>

<p align="center">
  <img src="https://img.shields.io/badge/Arch%20Linux-You%20know%20it-1793D1?style=for-the-badge&logo=arch-linux&logoColor=white" alt="Arch Linux">
  <img src="https://img.shields.io/badge/C%2B%2B23-Modern%20C%2B%2B-00599C?style=for-the-badge&logo=c%2B%2B&logoColor=white" alt="C++23">
</p>

---

> "I'm not saying this is better than sex, but I've never had sex that supported projectM v4 presets with zero-copy PBO frame capture." — *Some Senior Dev who definitely uses Arch, btw.*

## 🚀 What is this?

ChadVis is a native **C++23 / Qt6 desktop frontend for [suno.com](https://suno.com)**.
Suno publishes no supported API, so it works from capture-derived evidence in
[`docs/suno_api/`](docs/suno_api/README.md) — an unofficial `[T1]`/`[LEAD]`/`[VERIFY]`
research corpus — and fails closed where the evidence is missing. On top sit the
superpowers the web app cannot have: a **projectM v4** video workspace with Milkdrop
presets, word-synced **karaoke lyrics**, **FFmpeg recording**, and an offline SQLite
library cache.

| Feature | The Chad Way | The "Other" Way |
| :--- | :--- | :--- |
| **Language** | C++23 (Pure Power) | Legacy Garbage |
| **Product** | Suno client shell, projectM second | Either one, never both |
| **Visuals** | projectM v4 (Milkdrop) | Flat static album art |
| **Lineage** | Ancestry graph over the whole library, server attribution kept visibly apart from the infer-from-text heuristic ([design](docs/integration/LINEAGE.md)) | One song page at a time, when the site feels like it |
| **Recording** | FFmpeg software encode; hardware paths exist in code but are not enabled by the build | Recording your screen with a phone |
| **AI Integration** | Capture-based, fail-closed, unofficial | Guessing endpoints and hoping |
| **Flex Factor** | High (Arch BTW) | Non-existent KK&D n00bz |

> **On that recording row:** the build links `libavcodec`, `libavformat`, `libavutil`,
> `libswscale` and `libswresample` with no hardware-acceleration component
> (`cmake/Dependencies.cmake:123`). The `NVENC`/`VAAPI`/`QuickSync`/`AMF` enum and the
> `av_hwdevice_ctx_create` path do exist (`src/recorder/EncoderSettings.hpp:70-76`,
> `src/recorder/VideoRecorderFFmpeg.cpp:553-640`), but the encoder is resolved by name
> through `avcodec_find_encoder_by_name`, so it works only where the installed FFmpeg
> was built with it, and the default is software H.264
> (`src/recorder/EncoderSettings.hpp:79,92`). Read "HW" as *not enabled by ChadVis*,
> not as *absent*.

## 🛠️ Quick Start

```bash
git clone https://github.com/Nsomnia/chadvis-projectm-qt.git
cd chadvis-projectm-qt
./build.sh
```

Prerequisites and platform notes: **[Installation](docs/user/INSTALL.md)**.
`./build.sh` is incremental and keeps the existing CMake configuration; `--rebuild`
is for a clean tree, `./build.sh --help` lists the rest. The binary lands at
`build/chadvis-projectm-qt.app/Contents/MacOS/chadvis-projectm-qt` on macOS (a real
`MACOSX_BUNDLE`), `build/chadvis-projectm-qt` elsewhere. Tests are registered in
`build/tests`; run `ctest --test-dir build/tests --output-on-failure` — pointing
ctest at `build/` finds zero tests and still exits 0.

## 📖 Documentation

Start at the hub: **[docs/README.md](docs/README.md)**.

| Section | Start Here | Contents |
| :--- | :--- | :--- |
| **User** | [docs/user/INSTALL.md](docs/user/INSTALL.md) | Install/build, [configuration](docs/user/CONFIG.md), [usage & hotkeys](docs/user/USAGE.md) |
| **Dev** | [docs/dev/ARCHITECTURE.md](docs/dev/ARCHITECTURE.md) | Process ownership, QML shell, bridges, [invariants](docs/dev/INVARIANTS.md), [testing](docs/dev/TESTING.md) |
| **API** | [docs/suno_api/README.md](docs/suno_api/README.md) | Capture-based research: [endpoint inventory](docs/suno_api/ENDPOINT-INVENTORY.md), [OAuth gate](docs/suno_api/OAUTH_REDIRECT_ANALYSIS.md), [provenance](docs/suno_api/raw/README.md). Mostly `[LEAD]`/unverified; generation, B-Side and billing routes stay gated |
| **Integration** | [docs/integration/SUNO.md](docs/integration/SUNO.md) | [Suno integration](docs/integration/SUNO.md), [projectM v4 internals](docs/integration/PROJECTM.md), [lineage](docs/integration/LINEAGE.md) |
| **Lore** | [docs/lore/MANIFESTO.md](docs/lore/MANIFESTO.md) | The manifesto, [project history](docs/lore/HISTORY.md), dev banter |
| **Changelog** | [CHANGELOG.md](CHANGELOG.md) | What's new, what's still broken, [pre-pivot history](docs/CHANGELOG_LEGACY.md) |

## 🤝 Contributing

Read [docs/dev/CONTRIBUTING.md](docs/dev/CONTRIBUTING.md) and [AGENTS.md](AGENTS.md)
(agents: start there, then `./scripts/task.sh next`). Send a PR and keep it as clean
as a freshly formatted NVMe drive. No exceptions, only `vc::Result<T>`.

## 📜 License

MIT. Because we're not as restrictive as Richard wants us to be, but we still love freedom.
