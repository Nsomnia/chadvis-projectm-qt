# Build speed (2026-11-08)

Why one class edit rebuilds much of the tree on the 2018 MBA (i5-8210Y, 2 physical /
4 logical, 8 GB), measured from `build-fast/.ninja_log`, `ninja -t deps`, `ccache -s`
and `build.log`.

Status: T0453 (module split) and T0456 (`BuildConfig.hpp`) landed and verified
(450/450 build, ctest 33/33); T0454 env exports landed; the uncacheable threshold is
unconfirmed from a cold cache. T0354 dropped — ld64.lld equals Apple ld (1.051 s median
each, 8 reps).

## Measured cascade

- Header fan-out (TUs per project header): `Types.hpp` 234, `Result.hpp` 183,
  `HttpPolicy.hpp` 141, `SunoModels.hpp` 140, `LyricsData.hpp` 126, `AuthTypes.hpp` 123,
  `ClerkAuthClient.hpp` 122, `SunoEndpoints.hpp` 120, `MangoLicense.hpp` 116,
  `SunoClient.hpp` 115.
- `SunoClient.hpp` includes 11 project headers and is included by 31 files: any endpoint
  or type edit re-parses ~1/3 of the tree.
- Moc umbrella: `project_lib_autogen/mocs_compilation.cpp` has 3,037 dep entries (48
  `Q_OBJECT` classes in one TU), 30–50 s per rebuild. Any `Q_OBJECT` header edit rebuilds
  all 48.
- One `project_lib` (80 MB archive) change relinks 31 test executables at 1.3–2.3 s each;
  `unit_tests` is 27 MB and all test binaries total 584 MB.
- Slowest steps at `-O0 -g0`: app link 69 s, moc 35–50 s, `Application.cpp` 24–26 s,
  `SunoBridge.cpp` 19–23 s, `SunoClient.cpp` 19–21 s.
- `--tests` builds all 31 targets even for one test; `--test name` only filters ctest
  (`build.sh:do_build`).
- Configure is ~24 s per fresh profile (pkg-config, CPM, 130 MB presets download).
- `CHADVIS_VERSION` is `PUBLIC` on `project_lib`, so a version bump changes every TU's
  command line (~350 TUs). Only `Application.cpp` + `CliUtils.cpp` use it.
- Fat TUs: `SunoBridge.cpp` 1,874 lines, `SunoClient.cpp` 1,668, `Application.cpp` 916.
  Split once already (`dc8acc6`); more remains.

## Cache layers

### ccache (in use)

4.13.1, 62% hits, 20% uncacheable, `could_not_use_precompiled_header` ×1,603. The PCH
saves parse time (measured 63%, `8fe8f83`) but every `project_lib` TU misses the cache —
that conflict is the core defect. Fixes: extend `CCACHE_SLOPPINESS`
(`include_file_ctime,include_file_mtime,modules`), set `CCACHE_NOHASHDIR=1` (PCH portable
across the 5 profiles, which currently cache independently), raise `max_size` from 5 GB
(0.8 GB used), `CCACHE_DEPEND=1`, and add `<variant>` + `<source_location>` to
`src/pch.hpp` (pulled in ×183 via `Result.hpp`). Remote: ccache 4.13 supports
`remote-storage` (S3/GCS/Redis/HTTP); one shared bucket makes CI, local and a second
machine hit the same entries — cheaper than any distributed compile.

### sccache (installed, 0.17.0, never launched)

Disk backend unused (0 requests). Would need `SCCACHE_CACHE_SIZE` and
`CCACHE_PREFIX=sccache` (`build.sh` prefers ccache and probes sccache second). Its
`local-disk` + preprocessor mode duplicates ccache; it only wins with its Redis/S3/GCS
backends (the same shared-bucket idea, one tool instead of two). Do not run both launchers
on one TU set.

### RAM disk (not recommended on 8 GB)

2.6–2.8 GB available of 8 GB; a ccache on a RAM disk evicts OS file cache and risks paging
under compile load, and the SSD cache is already memory-backed via macOS file cache.
Revisit only if `ccache -s` shows storage-read misses dominating. Disk is 93% full
(7.5 GB free); 5 GB cache + 1.1 GB `build-fast/` + 650 MB of per-profile presets is the
pressure point — deduplicate presets/images first.

### Ninja (keep)

No replacement worth adopting: the cost is TU count, moc and links, not the scheduler.
`tup`/`Redo` would re-implement CMake+Ninja and break Qt/CPM integration. Better: reduce
work and parallelise. Unused knobs: `CMAKE_UNITY_BUILD` (batch 8 cuts ~350 TUs to ~44,
trading incremental cost of 8 files per edit — only sensible once ccache is fixed, since
unity TUs are cacheable), `CMAKE_PCH_INSTANTIATE_TEMPLATES`, `ninja -t deps` audits. Faster
link: no swap — Apple ld and ld64.lld both 1.051 s median; `mold` is ELF-only.

### Network build: cache server yes, remote compiler no

Do **not** use the 2013 MBA as a distributed compiler (`distcc`/`icecc`/Bazel remote
execution): identical-toolchain synchronisation (Clang, SDK, Qt path, Qt prefix `~/Qt`)
plus PCH and header transfer per TU costs more than 2 local cores save, and a different
macOS minor desynchronises object layouts into link failures that look like code bugs.
Neither tool is installed here.

Do use it, if it is on the LAN, as a **cache server**: `sccache` with `SCCACHE_REDIS` (or
ccache `redis-storage`). Only cache blobs cross the wire, so there is no toolchain parity
problem. Simpler and network-independent: a shared S3/GCS/Redis backend; the 2013 MBA only
wins on cost.

### Structural fixes (bigger than any cache)

- Split `project_lib` (one 80 MB archive, `TargetSetup.cmake:103`) into modules by the
  existing `*_SOURCES` groups: each gets its own moc TU and PCH, tests link their module,
  and the ~30 redundant 17 MB links per `--tests` run go away. **Landed 2026-11-08 as 6
  STATIC libs** (`qt_add_qml_module` needs STATIC; `project_bridges` owns the QML module;
  `project_lib` is an INTERFACE aggregator). `STATUS/T0453.log`, ctest 33/33.
- `BuildConfig.hpp` generated by `configure_file`, so version/AVFILTER/AES flags leave
  `PUBLIC` definitions behind (only 3 files consume them). **Landed:** 
  `src/core/BuildConfig.hpp.in`, 5 consumers, `test_Version` green.
- Header hygiene: split `Types.hpp` (`<filesystem>`/`<span>` out of the 234-TU header),
  forward-declare behind `SunoClient.hpp`, split `SunoEndpoints.hpp` per service. `iwyu`
  is not installed; it would find these in one pass.
- QML: 59 `qmlcache` `.cpp.o` files in the fast loop. Interpreted QML under
  `CHADVIS_FAST_ITERATION` removes them; verify the Qt 6.12 switch in the Qt docs first —
  T0452 records a qmlcachegen segfault in this area.
- projectM: Homebrew `projectm` is 3.1.12 and MacPorts has no port (both verified
  2026-11-08), so no system v4 exists and the CPM source build (19 MB static per profile)
  cannot be replaced. Keep the shared `.cpm-cache` (359 MB) and stop rebuilding per profile.
- Presets: 130 MB per fresh profile (5 profiles = 650 MB). `CHADVIS_BUNDLE_PRESETS=OFF`
  for fast, or share one presets dir by symlink.
- CI: `build.yml`'s ccache key deliberately excludes sources (ccache keys on preprocessed
  source; restore-keys walk back to the last good entry). Changing it fragments the bucket.
