# QML linting

Most QML mistakes are invisible until runtime: a typo in a property name is not
a compile error, a `color` in a `string` field is not a type error, a missing
`id` means a handler silently never runs. This catches them first.

## The command

```bash
./scripts/lint-qml.sh
```

It prints `no blocking problems`, or file, line and column for each defect.
Exit code `0` clean, `1` when a blocking problem is found, so it works
pre-commit or as a CI gate. CI runs it in `.github/workflows/build.yml` right
after the build step.

```bash
./scripts/lint-qml.sh          # what matters (default; what CI runs)
./scripts/lint-qml.sh --strict # full raw list, fails on anything
./scripts/lint-qml.sh --list   # counts only, one line
```

## What it checks

A linter that reports everything is one nobody runs, so output is split into
three buckets; only the first is actionable:

| Bucket | Count today | Meaning |
| :--- | ---: | :--- |
| **blocking** | 0 | Something is wrong. Fix before committing. |
| **unqualified** | 144 | `Theme.accent` written as `accent` in a scope with no local of that name — resolves today by accident of scope. Style preference, board item **T0048**. |
| **AOT diagnostics** | ~920 | The ahead-of-time pass being conservative about types it cannot see through (`Cannot load property tab from QVariant`). Also T0048. |

The default prints blocking findings and summarises the other two, so it fits
one screen; `--strict` shows everything.

`.qmllint.ini` turns a raw `qmllint` run — about 1,100 lines, 900 of them the
same "can be shadowed" warning — into that 3-line summary. It sets the checks
the tree treats as errors and leaves the rest as noise; its own comments record
which is which, including what is *deliberately* disabled.

## Why it wraps the build

`qmllint src/qml/**/*.qml` does not work here, because the tree has three
conflicting requirements:

- `main.qml` uses relative local imports (`import "views"`), resolved against
  the **source** layout.
- `Theme.qml` imports its own `ChadVis` module for `SettingsBridge`, which needs
  the **built** module.
- The built `ChadVis/qmldir` names its files relative to *itself*.

No working directory satisfies all three, and running it wrong yields "cannot
access value for name Theme" on every file — 144 phantom defects that are a
resolution problem. So the script runs the build's own `project_lib_qmllint`
target, which CMake already wires correctly, and classifies its output. That is
also why it tells you to run `./build.sh --fast --tests` first: the target needs
the generated `qmldir` and `qmltypes`.

## Fixing a finding

```bash
$ ./scripts/lint-qml.sh
qmllint: 1 problem(s) that must be fixed:

Error: src/qml/panels/LyricsPanel.qml:4:1: Unused import [unused-imports]
```

Open the file, go to the line, delete the import, re-run. No build step between
editing and checking.

## Reading the output without knowing QML

Each finding is `path:line:column: <what> [category]`, the offending line, and a
caret under the token. `<what>` is a full sentence:

- `Cannot assign binding of type QColor to QString` — a colour written into a
  text field. This caught T0047, where the theme colour went into a text field
  and came back as garbage.
- `Unused import` — harmless, but it misleads a reader into thinking that
  module is available here.
- `Member X of Y can be shadowed` — a name that could resolve elsewhere by
  scope. Low priority, T0048 backlog.

## Reducing the backlog

The 144 `unqualified` findings are mechanical: qualify the name at each site.
Each fix removes a real accident risk, since an unqualified name resolves to
whatever the nearest enclosing scope defines.

Do **not** reduce the backlog by turning the check off in `.qmllint.ini`. That
converts "144 known work-items" into "the tree says there are none", which is a
backlog disappearing instead of being cleared — the more serious of the two
states per `AGENTS.md`.
