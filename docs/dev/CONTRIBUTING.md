# Contributing

## Code rules

1. **C++23**, non-negotiable — the toolchain floor is enforced at configure time
   (`cmake/Compiler.cmake:7-8`). Older compilers fail deep inside standard
   headers, so they are rejected up front.
2. **Expected failures return `vc::Result<T>`**, not exceptions. `catch` is
   reserved for genuinely exceptional paths: the tree has 14 `catch` sites, five
   bare `catch (...)`, plus third-party types (`toml::parse_error`,
   `spdlog::spdlog_ex`). Recoverable, user-facing failures go through `Result`.
   `AGENTS.md` tracks a long-term migration toward `std::expected`; do not spread
   `Result<T>` further than needed.
3. **Smart pointers**: `std::unique_ptr` owns, raw pointers borrow (and are
   null-checked).
4. **Formatting**: run `clang-format` (root `.clang-format`) before committing.
5. **Documentation**: a new feature gets docs. Persona is optional; the
   technical facts are not.

### Logging and console I/O

Do not restate this policy from memory — [`AGENTS.md`](../../AGENTS.md) owns it
(`std::println` over `std::cout`/`printf`). The tree is nearly clean: one `fmt`
include remains (`src/recorder/VideoRecorderFFmpeg.cpp:8`), a leftover, not a
precedent. A rule restated differently in another document is a bug worth a
one-line PR.

## Workflow

1. Fork and clone.
2. Branch: `feature/your-awesome-thing` or `fix/that-annoying-bug`.
3. Build with `./build.sh` (`--rebuild` only for a clean rebuild); same wrapper
   on macOS and Linux — see the [installation guide](../user/INSTALL.md).
4. Test:

    ```bash
    ctest --test-dir build/tests --output-on-failure
    ```

    **Use `build/tests`, not `build`.** CTest treats "zero tests discovered" as
    success, so `ctest --test-dir build` reports green while running nothing. Read
    the test count, not the exit code. A new test source also needs its
    `add_test()` in `tests/unit/CMakeLists.txt` — an unregistered binary is the
    same false green. Full inventory and the manual GUI checklist:
    [`TESTING.md`](TESTING.md).
5. PR: say what you changed, what you verified and what you did not, and name the
   backlog item you are closing.

A PR is complete when a fresh configure and build succeed, the relevant tests
pass, and the logs were read. Stale binaries, declaration-only changes and "it
compiled last Tuesday" are not evidence.

## Review

Review is direct, technical and about the code: naming, `const` correctness,
whether you reached for `std::span`. Nothing personal — fix the indentation, and
argue the design in the PR thread if you disagree.

**Richard Stallman** will ask whether you used only free software on a machine
that respects your freedom. He is not joking, and he is not the merge gate.

## Getting started

The backlog is root [`TODO.md`](../../TODO.md) — read it before picking work and
mark items honestly (`./scripts/task.sh claim <ID>`). There is no `.agent/TODO.md`;
`.agent/` holds only a codebase-exploration prompt and a dated capture directory,
nothing resembling a task list. GitHub issues are fine too. We always need more
shaders, better hardware-accel support, and more bickering in the docs.
