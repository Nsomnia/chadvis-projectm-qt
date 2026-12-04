# Theme Engine Reimplementation Plan

> Status: **plan, not implemented.** Source wins: if a path, default or behaviour
> here disagrees with `src/`, `src/` is right and this document is the bug.
> Base verified: `dev/bleeding-edge` HEAD `77a0b19215bd3e682922d3f6e16a1984537d2217` (2026-10-14).
> This file owns the theme plan; it links to `ARCHITECTURE.md`, `user/CONFIG.md` and
> `INVARIANTS.md` instead of duplicating them.

## 1. Goal

Reimplement the theme engine so that:

1. A **theme is a definition** — named, versioned, data-only tokens — not hardcoded
   colours in one QML file plus two persisted colour fields.
2. **Built-ins ship by default**: `material`, `gruvbox`, the preserved current look as
   `chadvis-dark`, and the already-advertised `nord` (§5). A new built-in is one
   definition file, not a code change.
3. **User themes** are data files in `<configDir>/themes/`, no rebuild, listed in
   Settings (§6).
4. **Settings gets light modifications only**: a theme selector on the existing
   Appearance page (§9). No new window, save path or rail entry.
5. The current look, persistence and startup ordering keep working: no transparent
   window, no singleton shadowing, no config field dropped on save.

### Non-goals (Phase 1–3)

- No light themes. The schema carries `isDark`, so a light variant is a later
  definition, not a redesign (§5.5).
- No per-token editor; the accent/background swatches stay. A full editor is Phase 4.
- No theming of the projectM surface, karaoke or overlay colours; they keep their keys.
- No remote themes, store, or code execution. Theme files are data: an invalid file
  warns and falls back, never crashes, never runs code, never fetches anything.
- No renaming the QML `Theme` singleton and no C++ bridge named `Theme` (§3).

## 2. Current state (verified from source on `dev/bleeding-edge`)

### 2.1 One owner, two persisted colours

- **Owner:** `src/qml/styles/Theme.qml` (tokens) + `SettingsBridge` (two persisted
  colours). A C++ `ThemeBridge` could never register under `Theme` without shadowing
  the singleton and was **deleted, not repaired** (T0055). Do not reintroduce it.
- `Theme.qml` (v1.1.0, `pragma Singleton`, `QtObject`):
  - **mutable:** accent family + background family (§4.1);
  - **readonly:** text, semantic, border, metrics, typography, shadows, glass;
  - helpers: `parseRgbaHex()`/`toRgbaHex()`, `lighten()`/`darken()`/`withAlpha()`,
    `formatTime*()`, `themeChanged()`;
  - `applyAccent()` / `applyBackground()` recompute derived variants and write back
    through `SettingsBridge.accentColor` / `.backgroundColor`.
- `src/core/ConfigData.hpp` `UIConfig`: `theme{"dark"}`,
  `backgroundColor{Color::black()}`, `accentColor{Color::fromHex("#00FF88")}`,
  plus panel/sidebar state.
- `src/core/ConfigParsers.cpp`: `CHADVIS_UI_FIELDS` parses/serializes `theme`,
  `visualizer_background`→`backgroundColor`, `accent_color`→`accentColor`.
  `serialize()` rebuilds the whole file from the structs, so **any field missing from
  that table does not survive a save**.
- `config/default.toml` `[ui]`: `theme = 'dark'`, `accent_color = '#00FF88FF'`,
  `visualizer_background = '#000000FF'` (historical key name; the value is the UI
  background).
- `src/qml_bridge/SettingsBridgeSettings.inc` (X-macro, included twice) exposes
  `SETTING_COLOR(accentColor)` and `SETTING_COLOR(backgroundColor)`. There is **no**
  `theme` property on `SettingsBridge` today.
- `src/qml/main.qml`: `applyTheme()` calls `Theme.applyAccent(SettingsBridge.accentColor)`
  then `Theme.applyBackground(...)`, seeded from `Component.onCompleted`. Seeding from
  `Theme.qml`'s own `onCompleted` does **not** work (T0047, §3).
- `src/qml/SettingsWindow.qml`: Appearance page is index 5
  (`{ title: "Appearance", eyebrow: "Color and contrast" }`). `saveSettings()`,
  `onClosing` and the reset dialog funnel through `appearancePage.apply()` +
  `SettingsBridge.save()`/`resetToDefaults()`. The palette is bound to `Theme.*`, so
  `themeChanged()` repaints it with no structural change to that file.
- `src/qml/settings/AppearancePage.qml`: header + description + `AppearanceSettings` +
  `apply()` delegation.
- `src/qml/panels/settings/AppearanceSettings.qml`: `apply()` calls
  `Theme.applyAccent(Theme.toRgbaHex(Theme.accent))` and the background equivalent.
  The panel shows two read-only swatches with hex text; there is **no selector**.
- CLI: `src/core/CliArgs.inc`
  `CLI_STRING("--theme", …, "UI theme (dark/gruvbox/nord)", "dark", …, ui().theme)`,
  applied in `src/core/Application.cpp` via
  `applyOverride(opts.theme, CONFIG.ui().theme, "ui.theme")`.

### 2.2 What is broken or aspirational today

1. **`ui.theme` is stored but never consumed.** Nothing reads it and `SettingsBridge`
   does not expose it; `gruvbox`/`nord` change nothing on screen. Only the two colours
   visibly change.
2. **Two sources of truth disagree.** `Theme.qml` hardcodes accent `#00bcd4` and
   background `#1a1a1a`; config defaults are `#00FF88FF`/`#000000FF`. Users see the
   config-seeded green-on-black because `main.qml` overwrites the QML literals. The
   definition must become the single source of truth — not one literal picked over the
   other by accident.
3. **Readonly tokens are not themeable.** `textPrimary`, `success`, `error`, `border`,
   etc. are literals, so gruvbox cannot look like gruvbox from accent + background.
4. **Glass/glow hardcode cyan.** `glassBorder`, `glassHighlight`, `glowAccent` use
   `Qt.rgba(0, 0.733, 0.831, …)` and stay cyan under any non-cyan theme. Derive them
   from the active accent.
5. **63 files reference `Theme.`** — that is the migration surface. Keep
   `Theme.<token>` names stable: a rename is a 63-file migration, a definition swap
   behind stable names is not.
6. **No user-defined themes** — no discovery, format, validation or unknown-id fallback.

## 3. Invariants (a PR that violates one is wrong even if it compiles)

1. **One token owner.** `Theme.qml` stays the sole QML token owner; a C++ helper is
   named `ThemeCatalog` (§8) and never shadows the singleton. (ARCHITECTURE.md, T0055.)
2. **Seeding order (T0047).** Seed from `main.qml` `Component.onCompleted`, after
   `SettingsBridge` construction. Never from `Theme.qml`'s `onCompleted` — a lazy
   singleton's completion is not ordered after the bridge; the symptom is a stale
   accent surviving a restart.
3. **Hex byte order.** Config/`vc::Color` hex is `#RRGGBBAA`; Qt parses 8-digit hex as
   `#AARRGGBB`. Convert only through `Theme.parseRgbaHex()`/`toRgbaHex()`. Never use
   `Qt.color(x).toString()` for write-back — it round-trips alpha into red and the
   corruption survives save + reload.
4. **`serialize()` rebuilds the file.** Any new persisted field must be added to the
   `CHADVIS_UI_FIELDS` table (parse + serialize) or it is silently dropped on the first
   save — the same class of bug as the old `gop_size`/`b_frames` drops.
5. **X-macro double inclusion.** A new setting needs one line in
   `SettingsBridgeSettings.inc`, the `Q_PROPERTY` + getter/setter + signal in
   `SettingsBridge.hpp`, and the emit-only stub in the `resetToDefaults()`
   redefinition. A missing stub compiles as a function definition inside a function.
6. **Debounced save.** Setters auto-save after a 2 s debounce; `save()` is the explicit
   path. No bespoke save timer, no `Config::save()` from QML.
7. **Fusion style is pinned** in `Application.cpp` before the engine exists, because the
   macOS native style discards custom control chrome. Theme work must not depend on it.
8. **No hardcoded hex in views.** After the rewrite, any `#RRGGBB` hit from a grep over
   `src/qml/` is either a theme definition or a bug.
9. **Fail closed.** Unknown id, malformed file, missing token, out-of-range value → log
   a warning, fall back (§6.3), keep the window opaque and usable. Never a transparent
   window, crash, or half-applied theme.

## 4. Theme model

### 4.1 Token inventory (from `Theme.qml`, verified)

| Family | Tokens | Today | After reimplementation |
| :--- | :--- | :--- | :--- |
| Accent (mutable) | `accent`, `accentHover`, `accentPressed`, `accentLight`, `accentDark` | Base + derived via `Qt.lighter` / `Qt.darker` in `applyAccent()` | Same derivation. Definition supplies `accent`; the rest derived unless explicitly overridden. |
| Background (mutable) | `background`, `backgroundAlt`, `surface`, `surfaceRaised`, `surfaceOverlay` | Base + derived in `applyBackground()` (`1.05 / 1.15 / 1.25 / 1.35` lighter factors) | Same derivation from `background`; derived unless overridden. |
| Glass (derived) | `glassBackground`, `glassBorder`, `glassHighlight` | Literals, cyan-hardcoded | **Derived** from active `background` + `accent` via `withAlpha()` / `Qt.rgba()` (§2.2.4). No literals. |
| Text | `textPrimary`, `textPrimaryVariant`, `textSecondary`, `textDisabled`, `textOnAccent`, `textLink` | `readonly` literals; `textLink = accent` | Themeable. `textLink` defaults to `accent`; `textOnAccent` must pass contrast against `accent` (§11). |
| Semantic | `success`, `successDim`, `warning`, `warningDim`, `error`, `errorDim`, `info`, `recording`, `recordingPulse` | `readonly` literals; `info = accent` | Themeable. `info` defaults to `accent`; `*Dim` default to `Qt.darker(base, 1.2)`. |
| Border | `border`, `borderLight`, `borderFocus` | `readonly` literals; `borderFocus = accent` | Themeable; `borderFocus` defaults to `accent`. |
| Metrics | `spacing*`, `radius*`, `icon*`, `buttonHeight*`, `inputHeight`, `sidebar*`, `navRail*`, `cardTileMinimum`, `panelHeaderHeight`, `transportHeight`, `topBarHeight`, `statusBarHeight`, `duration*` | `readonly` literals | **Shared in Phase 1.** Schema reserves `metrics`/`typography`/`shadows` for Phase 4; parsers ignore unknown sub-objects with a warning until then. |
| Typography | `fontFamily`, `fontFamilies`, `fontTiny` … `fontDisplay` | `readonly` literals | Shared in Phase 1, same reservation. |
| Shadows | `shadowSmall/Medium/Large`, `glowAccent` | `readonly` literals; `glowAccent` cyan-hardcoded | Shadows shared; `glowAccent` becomes **derived** from `accent`. |

Rule: **a definition supplies the base colours + themeable literals; derivation fills
the rest.** A definition listing every derived value is accepted but unnecessary; one
with only `accent` + `background` is valid and gets the derived set plus the fallback
theme's text/semantic/border values (§6.3).

### 4.2 Definition schema (versioned, data-only)

One definition = one JSON object, schema version `1`, `camelCase` fields mapped 1:1 to
`Theme.*` names.

```jsonc
{
  "schemaVersion": 1,
  "id": "gruvbox",                    // [a-z0-9][a-z0-9-]*, unique, stable
  "displayName": "Gruvbox",
  "description": "Gruvbox dark, warm retro palette.",
  "isDark": true,
  "author": "ChadVis (built-in)",       // optional
  "source": "builtin",               // "builtin" | "user" — set by loader
  "colors": {
    "accent": "#458588FF",
    "background": "#282828FF",
    // Optional overrides. Absent => derived / fallback (see §4.1).
    "surface": "#3C3836FF",
    "surfaceRaised": "#504945FF",
    "textPrimary": "#EBDBB2FF",
    "textSecondary": "#A89984FF",
    "textDisabled": "#7C6F64FF",
    "textOnAccent": "#282828FF",
    "success": "#B8BB26FF",
    "warning": "#FABD2FFF",
    "error": "#FB4934FF",
    "border": "#504945FF",
    "borderLight": "#665C54FF"
    // "textLink", "info", "borderFocus" default to accent.
    // "*Dim" default to darker(base, 1.2). "recording" defaults to #FF0000FF.
  }
  // "metrics", "typography", "shadows": reserved for Phase 4. Ignored with warning in v1.
}
```

Validation (§11): `id` matches the pattern and is unique; `displayName` non-empty;
`isDark` is a bool; present colours parse via the `#RRGGBB`/`#RRGGBBAA` rule (§3.3);
unknown keys are ignored with a warning, never an error.

### 4.3 What a theme is *not*

- Not a Qt Quick Controls style (Fusion stays pinned).
- Not a projectM preset, karaoke style or overlay style.
- Not code: no JS, QML or executable path. The loader parses JSON and assigns colours.

## 5. Built-in themes

Built-ins are definitions in the §4.2 schema shipped as data files (§8), not `if`
branches in QML. All hex values below are **proposed** review starting points, not
values read from existing code, except where marked “current”. Each must pass the
contrast + visual checks in §12 before shipping. Derived values (`accentHover`,
`surface`, …) follow §4.1 unless a row overrides them.

### 5.1 `material` — default (proposed, Material 3 dark baseline)

| Token | Value | Note |
| :--- | :--- | :--- |
| `accent` | `#BB86FCFF` | Material 3 dark primary (purple) |
| `background` | `#121212FF` | Material 3 dark background |
| `surface` (override) | `#1E1E1EFF` | Material 3 dark surface |
| `surfaceRaised` (override) | `#2A2A2AFF` | One step up from surface |
| `textPrimary` | `#E1E1E5FF` | Near-white, Material on-surface |
| `textSecondary` | `#9A9AA0FF` | Muted on-surface |
| `textDisabled` | `#606060FF` | Same as current disabled |
| `textOnAccent` | `#000000FF` | Black on light purple |
| `success` | `#4CAF50FF` | Material green 500 |
| `warning` | `#FFB300FF` | Keep current warning |
| `error` | `#CF6679FF` | Material 3 dark error |
| `border` | `#3A3A3AFF` | Same as current border |
| `borderLight` | `#4A4A4AFF` | Same as current borderLight |

Rationale for the default: Material 3 dark is the most widely recognised dark baseline
and exercises the full token set (light accent on dark, coloured error, black-on-accent
text) instead of a near-monochrome theme that hides missing tokens.

### 5.2 `gruvbox` — dark (proposed, upstream gruvbox palette)

| Token | Value | Note |
| :--- | :--- | :--- |
| `accent` | `#458588FF` | Gruvbox blue (dark) |
| `background` | `#282828FF` | Gruvbox `bg0` |
| `surface` (override) | `#3C3836FF` | Gruvbox `bg1` |
| `surfaceRaised` (override) | `#504945FF` | Gruvbox `bg2` |
| `textPrimary` | `#EBDBB2FF` | Gruvbox `fg0` |
| `textSecondary` | `#A89984FF` | Gruvbox `gray` |
| `textDisabled` | `#7C6F64FF` | Gruvbox `bg4`-ish grey |
| `textOnAccent` | `#282828FF` | Dark on blue accent |
| `success` | `#B8BB26FF` | Gruvbox green (bright) |
| `warning` | `#FABD2FFF` | Gruvbox yellow (bright) |
| `error` | `#FB4934FF` | Gruvbox red (bright) |
| `border` | `#504945FF` | Gruvbox `bg2` |
| `borderLight` | `#665C54FF` | Gruvbox `bg3` |

### 5.3 `chadvis-dark` — preserved current look (from current behaviour)

The migration theme: **effective runtime** values today (config-seeded, §2.2.2), not the
`Theme.qml` literals.

| Token | Value | Note |
| :--- | :--- | :--- |
| `accent` | `#00FF88FF` | Config default accent (green) — what users see |
| `background` | `#000000FF` | Config default background (black) — what users see |
| `surface` etc. | *(derived)* | Via the existing `1.15 / 1.25 / 1.35` lighter factors |
| `textPrimary` | `#E0E0E0FF` | Current `Theme.qml` literal |
| `textSecondary` | `#888888FF` | Current literal |
| `textDisabled` | `#606060FF` | Current literal |
| `textOnAccent` | `#1A1A1AFF` | Current literal |
| `success` / `warning` / `error` | `#00FF88FF` / `#FFB300FF` / `#FF4444FF` | Current literals |
| `border` / `borderLight` | `#3A3A3AFF` / `#4A4A4AFF` | Current literals |

`chadvis-dark` is the fallback for a stored `theme = 'dark'` (§7), so nobody's look
changes silently when the engine ships.

### 5.4 `nord` — dark (proposed, already advertised in `--theme` help)

| Token | Value | Note |
| :--- | :--- | :--- |
| `accent` | `#88C0D0FF` | Nord frost blue |
| `background` | `#2E3440FF` | Nord `nord0` |
| `surface` (override) | `#3B4252FF` | Nord `nord1` |
| `surfaceRaised` (override) | `#434C5EFF` | Nord `nord2` |
| `textPrimary` | `#ECEFF4FF` | Nord `nord6` |
| `textSecondary` | `#D8DEE9FF` | Nord `nord4` |
| `textDisabled` | `#4C566AFF` | Nord `nord3` (bright) |
| `textOnAccent` | `#2E3440FF` | Dark on frost |
| `success` | `#A3BE8CFF` | Nord green |
| `warning` | `#EBCB8BFF` | Nord yellow |
| `error` | `#BF616AFF` | Nord red |
| `border` | `#4C566AFF` | Nord `nord3` |
| `borderLight` | `#5E6B85FF` | One step up |

### 5.5 The “and such” rule

Any further built-in (`gruvbox-light`, `solarized-dark`, `dracula`, `catppuccin-mocha`)
is a new definition file + a selector row + a test that loads it. It must not touch
`Theme.qml`, `SettingsBridge`, `ConfigParsers` or the Settings window; if it does, the
engine is not finished. Light themes are deferred only for the `isDark == false` visual
pass (selection, focus, disabled states read differently on light surfaces), not because
the schema cannot hold them.

## 6. Sources, discovery, precedence, fallback

### 6.1 Sources

| Source | Location (proposed) | Lifetime |
| :--- | :--- | :--- |
| Built-ins | `resources/themes/*.json`, shipped through the Qt resource system (same `qrc` mechanism as `resources/chadvis-projectm-qt.qrc`) | Read-only, versioned with the app |
| User themes | `<configDir>/themes/*.json` — the directory holding `config.toml` (`QStandardPaths::GenericConfigLocation` + `chadvis-projectm-qt`, see `user/CONFIG.md`) | User-owned, never overwritten by upgrades |

One parser and one validator (§11) for both. A user theme whose `id` collides with a
built-in is rejected with a warning (built-ins win; the user file is ignored, not
overwritten). The id `custom` is reserved (§7).

### 6.2 Precedence (highest wins)

1. **CLI `--theme <id>`** — session override (§10 persist-or-not rule).
2. **Persisted `[ui] theme`** in `config.toml` — last Settings selection or hand edit.
3. **Default** — `material`.

No environment-variable override in Phase 1. If one is added later it sits between CLI
and config and is documented in `user/CONFIG.md` in the same PR.

### 6.3 Fallback chain

`requested id` → unknown/invalid: warn and use `material` → if `material` itself fails
to load (corrupt resource), use the `chadvis-dark` compiled-in literals → if even that
fails, keep the current `Theme.qml` literals and log an error. Every step keeps the
window opaque and usable. A fallback **never writes the fallback id back to
`config.toml`** unprompted: the stored selection is the user's, and the next launch
retries it (the file may have been temporarily unreadable). The only write is the
explicit Settings save.

## 7. Persistence & migration

### 7.1 What is stored

Phase 1 adds **no new table**. The existing `theme` key changes from stored-but-unused
to the selected theme id:

```toml
[ui]
theme = 'material'          # was 'dark'; now a theme id (§5, §7.2)
accent_color = '#BB86FCFF'   # derived from the active theme; kept for compat
visualizer_background = '#121212FF'  # derived; kept for compat (historical key name)
```

`accent_color`/`visualizer_background` stay in the file and in `CHADVIS_UI_FIELDS`
(removing them breaks existing installs and `roundTripPreservesEveryField`). They
become **derived** values, recomputed on every theme apply, exactly as
`Theme.applyAccent()` writes them today. Hand-editing them without changing `theme` is
overwritten on the next apply; hand-editing them *with* `theme = 'custom'` is the custom
path below.

### 7.2 Migration (first run after upgrade)

| Stored `theme` before upgrade | After upgrade |
| :--- | :--- |
| `'dark'` (old default, or any never-consumed value) | `chadvis-dark`, **unless** the stored accent/background differ from the old defaults — next row |
| `'dark'` + stored accent/background differ from `#00FF88FF` / `#000000FF` | `custom` (§7.3), preserving the user's actual colours |
| `'gruvbox'` / `'nord'` (someone believed the CLI help) | The real `gruvbox` / `nord` theme — the fix for §2.2.1 |
| Any other string | Warning + `material` for display; stored value untouched (§6.3) |

Migration runs once at theme load, in memory. It does not rewrite `config.toml`; the new
id is persisted on the next Settings save, like any other setting change.

### 7.3 `custom` — the preserved-colours theme

`custom` is synthetic, not a file:

- `accent`/`background` are the stored `accent_color`/`visualizer_background`.
- All other tokens come from `chadvis-dark` (§5.3).
- Selecting `custom` shows the existing accent/background swatches; editing them edits
  the theme (Phase 1 keeps swatch-only display; a picker is Phase 4).
- Never listed as built-in, never written as a file. A durable named theme means saving
  a user theme file (§6.1) — Phase 3 may add “Export as theme”; Phase 1 does not.

## 8. Architecture

### 8.1 Components

| Component | File(s) (proposed) | Owns |
| :--- | :--- | :--- |
| Token owner | `src/qml/styles/Theme.qml` (existing, extended) | All `Theme.*` tokens, derivation, `themeChanged()`, `currentThemeId`, `applyThemeById(id)` |
| Definitions (data) | `resources/themes/*.json` (new) + `src/qml/styles/ThemeDefinitions.qml` **or** embedded JSON — see decision below | Built-in definitions. Pure data. |
| Catalog / loader | `src/qml_bridge/ThemeCatalog.{hpp,cpp}` (new) + registration in `BridgeRegistration.cpp` | Discovery (built-in + user dir), JSON parse, validation (§11), `availableThemes`, `themeDefinition(id)`. Named `ThemeCatalog`, **never** `Theme`. |
| Selection persistence | `SettingsBridge` (+1 property) + `Config`/`ConfigParsers` (existing field, + validation) | `themeName`, debounced save, reset-to-defaults |
| Selector UI | `src/qml/panels/settings/AppearanceSettings.qml` (extended) | Theme ComboBox + preview swatches |
| Seeding | `src/qml/main.qml` `applyTheme()` (extended) | Startup apply, T0047 ordering |

**Decision to confirm in the PR:** built-ins as JSON in the resource system (preferred —
one parser, validator and schema for both sources) or as a QML data file. The fallback
is a QML data file for built-ins + JSON for user files, with the C++ catalog validating
both. Either way `Theme.qml` never parses files: it asks the catalog for a resolved
definition.

### 8.2 Data flow

```
Startup:
  Config loads config.toml ([ui] theme, accent, background)
    -> Application applies CLI --theme override in memory (§10)
    -> main.qml Component.onCompleted calls applyTheme()
      -> Theme.applyThemeById(resolvedId)
        -> ThemeCatalog.themeDefinition(id)   // validated, fallback chain §6.3
        -> Theme sets every token, derives the rest, fires themeChanged()
        -> SettingsBridge.themeName reflects the applied id (not the stored id when CLI overrode it)
        -> (no config write at startup)

Settings change:
  User picks a theme in AppearanceSettings ComboBox
    -> Theme.applyThemeById(id)               // live preview, same path as startup
    -> appearancePage.apply() on Save / Close // commits: SettingsBridge.themeName = id
    -> SettingsBridge.save()                  // debounced / explicit, existing path
    -> next launch seeds from the persisted id

Reset:
  SettingsBridge.resetToDefaults() restores themeName = 'material'
    -> appearancePage.apply() reapplies it (existing reset flow)
```

Startup, Settings preview, Settings apply and reset all funnel through
`Theme.applyThemeById()`. A second apply path in C++ or the panel is a bug.

### 8.3 What does *not* change

- `Theme.<token>` names — all 63 referencing files keep working.
- `SettingsWindow.qml` structure, page rail, save/close/reset flow.
- `Config` singleton shape and the `ConfigParsers` table-driven pattern.
- `SettingsBridge` debounce (2 s) and `save()` semantics.
- Fusion pinning and `QQuickWindow` palette bindings.
- `formatTime*()`, `lighten()`/`darken()`/`withAlpha()` helpers.

## 9. Settings window — light modifications

One selector + one preview row in the existing Appearance panel, one new bridge
property. No new page, window or save path.

### 9.1 `src/qml/panels/settings/AppearanceSettings.qml` (the main change)

1. **Theme row** above the existing swatches:
   - `AppComboBox` (existing `src/qml/components/AppComboBox.qml`, do not invent one)
     with `model: ThemeCatalog.availableThemes` (`{ id, displayName, description }`).
   - `currentIndex` bound to the catalog entry matching `Theme.currentThemeId`.
   - On activation: `Theme.applyThemeById(id)` — live preview, same function as startup
     (§8.2). The panel holds no copy of the selection; `Theme` is the source of truth
     until `apply()` commits.
   - Below the combo, one line of `description` for the selected theme
     (`color: Theme.textSecondary`, `font: Theme.fontCaption`).
2. **Preview row**: four 20×20 swatches (`radius: 4`, `border.color: Theme.border`,
   the panel's existing pattern) for the selected theme's `accent`, `background`,
   `surface`, `textPrimary`. Reads either the selected definition or the live tokens —
   pick one, document it in the PR, implement only one.
3. `apply()` changes from

   ```qml
   Theme.applyAccent(Theme.toRgbaHex(Theme.accent))
   Theme.applyBackground(Theme.toRgbaHex(Theme.background))
   ```

   to

   ```qml
   Theme.applyThemeById(Theme.currentThemeId)   // re-applies + commits
   SettingsBridge.themeName = Theme.currentThemeId
   ```

   Delete the old two-line body: keeping it re-derives accent/background from stale
   tokens and undoes the theme's text/semantic/border values. The `toRgbaHex`
   round-trip stays inside `applyThemeById()` (§9.3).
4. When `currentThemeId == "custom"`, the accent/background swatch rows stay visible as
   the Phase 1 `custom` editor. For named themes they may stay as read-only info or be
   hidden — pick one, document it, keep it consistent with the preview row.
5. `AppearancePage.qml` description becomes “Choose the theme used throughout ChadVis.”
   One string change, no layout change.

### 9.2 `src/qml/settings/AppearancePage.qml`

- Description string only (§9.1.5). No layout, no new imports.
- `apply()` stays a delegation to `appearanceSettings.apply()`.

### 9.3 `src/qml/styles/Theme.qml`

- Add `property string currentThemeId: "material"`.
- Add `function applyThemeById(id)`:
  1. Resolve via `ThemeCatalog.themeDefinition(id)` (fallback §6.3).
  2. Set `currentThemeId` to the *resolved* id (not the requested one when fallback fired).
  3. Assign every themeable token from the definition or from derivation/fallback.
  4. Recompute `glass*` and `glowAccent` from the new accent.
  5. Write derived `accentColor`/`backgroundColor` back through `SettingsBridge` via
     `toRgbaHex()` (same write-back as today, keeps `config.toml` compat, §7.1).
  6. Emit `themeChanged()` **once**, after all assignments, so the UI repaints once per
     theme change rather than once per token.
- Keep `applyAccent()`/`applyBackground()` as thin wrappers applying a single-colour
  delta on top of the current theme (the `custom` path and legacy callers). They go
  through the same derivation and single-`themeChanged()` path — no duplicate derivation.
- Make the currently-`readonly` themeable tokens (§4.1) mutable `property`. Metrics,
  typography and shadows stay `readonly` in Phase 1.
- Delete the hardcoded cyan literals in `glass*`/`glowAccent`, and the hardcoded
  accent/background defaults: initial values come from the `material` definition, with
  `chadvis-dark` literals as last resort (§6.3), not as QML literals that disagree with
  config.
- Keep `parseRgbaHex()`/`toRgbaHex()` exactly as they are — they are the T0047 fix.

### 9.4 `SettingsBridge` (+1 property)

- `SettingsBridgeSettings.inc`: add `SETTING_STRING(themeName, ThemeName, ui().theme)`.
- `SettingsBridge.hpp`: add
  `Q_PROPERTY(QString themeName READ themeName WRITE setThemeName NOTIFY themeNameChanged)`
  + getter/setter/signal declarations.
- `SettingsBridge.cpp`: add the getter/setter (X-macro) **and** the emit-only stub in
  `resetToDefaults()` (§3.5). Reset restores `themeName = "material"`.
- Name it `themeName`, not `theme`: `Theme` is the QML singleton, and `themeName` reads
  unambiguously at every call site.
- No theme-definition API on the bridge. The catalog owns definitions; the bridge owns
  the one persisted selection string.

### 9.5 `SettingsWindow.qml` — no structural change (verify, don't assume)

- Confirm every colour in the file is a `Theme.*` binding (it is, as of the base
  commit). A literal found by the audit is a theme bug: fix it in the same PR.
- Save/close/reset already call `appearancePage.apply()`. No change once §9.1.3 lands.

## 10. Startup, seeding, CLI

1. `main.qml` `applyTheme()` becomes:

   ```qml
   function applyTheme() {
       Theme.applyThemeById(ThemeCatalog.resolveThemeId(
           SettingsBridge.themeName, /* cliOverride: */ AppThemeOverride))
   }
   ```

   The CLI plumbing is the implementer's choice (read-only bridge property or context
   property set by `Application`), but the rule is fixed: **CLI override is session-only.**
   It changes what is displayed and what `Theme.currentThemeId` reports; it does not
   change `SettingsBridge.themeName` and is not written to `config.toml` unless the user
   saves from Settings. Today `applyOverride(opts.theme, CONFIG.ui().theme, …)` writes
   the CLI value into the live `Config`, which *would* persist on the next
   `SettingsBridge.save()` — a trap the PR must close, not preserve.
2. CLI help becomes `"UI theme (material/gruvbox/chadvis-dark/nord)"`, default
   `"material"`. Unknown `--theme` → stderr warning + fallback chain (§6.3), exit code
   unchanged, window still opens.
3. `ConfigParsers::parseUI()` validates `theme`: trim, lowercase, reject empty /
   whitespace / path separators / `..`. An invalid stored value is kept as stored (so it
   can be hand-fixed) but treated as unknown at resolve time (§6.3). No silent rewrite
   at load.
4. `config/default.toml`: `theme = 'material'`; `[ui]` keeps `accent_color` /
   `visualizer_background` at the `material` values (§5.1) so a fresh install's file
   matches what it displays.
5. `UIConfig::theme` default becomes `"material"`, with a struct comment recording that
   `'dark'` is a legacy alias for `chadvis-dark` (§7.2).

## 11. Validation

One validator for built-ins and user files (in `ThemeCatalog`). It returns a resolved
definition + warnings, or a failure that triggers the fallback chain.

| Check | Rule |
| :--- | :--- |
| JSON parses | Otherwise rejected; warning logged with path + line. |
| `schemaVersion` | Must be `1`. Unknown version → rejected (never “best effort” on a future schema). |
| `id` | `^[a-z0-9][a-z0-9-]*$`, unique across built-ins + user files. Collision → user file ignored with a warning. `custom` reserved → rejected. |
| `displayName` | Non-empty, ≤ 64 chars. |
| `isDark` | Must be a bool. Missing → default `true` + warning. |
| Colours | Each present colour parses as `#RRGGBB` or `#RRGGBBAA` via §3.3. Unparseable → whole file rejected (a half-parsed theme is worse than none). |
| Contrast (warning, not rejection) | `textPrimary` vs `background`, `textOnAccent` vs `accent`: WCAG ratio < 4.5 → warning, theme still loads. The author fixes it; the loader never adjusts colours. |
| Unknown keys | Ignored + warning (forward-compat for Phase 4 `metrics`/`typography`). |
| Size | File > 64 KiB → rejected (a palette, not a document). |
| No code | JSON only. No `eval`, no QML, no includes. |

Unit tests: valid minimal definition (accent + background only), full definition,
unknown-id fallback, malformed JSON, bad hex, duplicate id, reserved `custom`, unknown
schema version, contrast warning emission.

## 12. Testing & QA

### 12.1 Automated

| Test | Where (proposed) | Covers |
| :--- | :--- | :--- |
| Definition parse + validation | `tests/unit/qml_bridge/test_ThemeCatalog.cpp` (new) or `tests/unit/core/test_ThemeDefinition.cpp` | §11 table, one case per row |
| Derivation | Same file | Derived accent/background families match the §4.1 factors; glass/glow derived from accent, not cyan |
| Config round-trip | `tests/unit/core/test_ConfigLoader.cpp` — extend `roundTripPreservesEveryField` | `theme = 'gruvbox'` and `'custom'` survive parse → serialize → parse; `accent_color`/`visualizer_background` still round-trip |
| SettingsBridge property | `tests/unit/qml_bridge/` — extend the SettingsBridge tests | `themeName` getter/setter, `themeNameChanged`, reset-to-`material` |
| Migration | `tests/unit/core/test_ConfigLoader.cpp` or a new migration test | §7.2 table, one case per row |
| QML lint | `./scripts/lint-qml.sh` | Changed QML passes the existing three-bucket lint (`QML-LINTING.md`). No new suppressions without a comment citing this plan. |
| Build | `./build.sh --fast --tests` then `./build.sh --fast --tests --safe` | Green. Sanitizer pass (`--tsan`, `--asan`) before merge if the PR touches `ThemeCatalog`/`ConfigParsers`. |

### 12.2 Manual QA (real GUI — a green headless run is not evidence)

Per theme (`material`, `gruvbox`, `chadvis-dark`, `nord`, one user theme, `custom`):

1. Launch → theme applied, window opaque, no stale accent.
2. Settings → Appearance → selector lists all themes with correct names and
   descriptions; selecting each repaints the shell and Settings window immediately.
3. Save → quit → relaunch → same theme.
4. Reset → `material`, saved.
5. `--theme gruvbox` → gruvbox for the session; quit without saving → next launch
   returns to the persisted theme. `--theme bogus` → warning + `material`, window opens.
6. Hand-edit `theme = 'bogus'` → warning + `material`, stored value untouched.
7. Malformed user theme in `<configDir>/themes/` → warning, ignored, app launches.
8. Valid user theme → appears in the selector, applies, persists.
9. Contrast spot-check body/disabled/accent-button/error text per theme — no
   white-on-yellow, no black-on-black.
10. Add a theme row to `manual-qa.md` (MT-001); do not invent a second checklist.

## 13. Rollout — phases

Ship in order; each phase merges only when its acceptance criteria pass. Compiling is
not “done”.

### Phase 0 — Plan + tests (this document + failing tests first)

- This plan lands on `dev/bleeding-edge`.
- Add the §12.1 schema/validation/derivation/migration tests against a stub catalog if
  needed; they fail until Phase 1.

### Phase 1 — Theme model + built-ins + apply path

Files: `Theme.qml` (§9.3), `resources/themes/*.json` (4), `ThemeCatalog` (§8.1),
`main.qml` seeding (§10.1), `ConfigParsers` validation + `UIConfig` default
(§10.3/10.5), `config/default.toml` (§10.4), CLI help (§10.2).

Acceptance: all four built-ins load; `applyThemeById()` swaps every token with one
`themeChanged()`; startup seeds correctly; `--theme` works; unknown id falls back; tests
green.

### Phase 2 — Settings selector (the “light modifications”)

Files: `AppearanceSettings.qml`, `AppearancePage.qml` (one string), `SettingsBridge` +
`.inc` (§9.4), `ThemeCatalog.availableThemes`.

Acceptance: §12.2 items 2–4 pass; save/close/reset preserve the theme; no new save path;
no `SettingsWindow.qml` structural change.

### Phase 3 — User-defined themes

Files: `ThemeCatalog` user-dir discovery, validation (§11), docs (§14).

Acceptance: §12.2 items 7–8 pass; duplicate-id and malformed-file handling verified; a
user theme never overwrites a built-in.

### Phase 4 — Polish (separate PRs, not this plan's gate)

- `metrics`/`typography`/`shadows` overrides in the schema.
- Light themes (`isDark == false`) + a light visual pass.
- Colour picker / full `custom` editor.
- “Export current colours as theme file” for `custom`.
- Import/export UI (copying a `.json` into `<configDir>/themes/` is already the manual
  path).

## 14. File-by-file change list (implementer checklist)

| File | Change |
| :--- | :--- |
| `src/qml/styles/Theme.qml` | `currentThemeId`, `applyThemeById()`, mutable themeable tokens, derived glass/glow, thin `applyAccent()`/`applyBackground()`, delete hardcoded literals (§9.3) |
| `resources/themes/material.json` | New — §5.1 |
| `resources/themes/gruvbox.json` | New — §5.2 |
| `resources/themes/chadvis-dark.json` | New — §5.3 |
| `resources/themes/nord.json` | New — §5.4 |
| `resources/chadvis-projectm-qt.qrc` | Add the four theme files (or the `resources/themes/` prefix) |
| `src/qml_bridge/ThemeCatalog.hpp` / `.cpp` | New — discovery, parse, validate, `availableThemes`, `themeDefinition(id)` |
| `src/qml_bridge/BridgeRegistration.cpp` | Register `ThemeCatalog` (distinct name; never `Theme`) |
| `CMakeLists.txt` / QML module lists | New QML files into `qt_add_qml_module`; `ThemeCatalog` sources; `resources/themes/` in the resource build |
| `src/core/ConfigData.hpp` | `UIConfig::theme` default `"material"` + legacy-alias comment |
| `src/core/ConfigParsers.cpp` | Validate/normalise `theme` in `parseUI()`; `CHADVIS_UI_FIELDS` already covers `theme` |
| `config/default.toml` | `theme = 'material'`, accent/background = material values |
| `src/qml_bridge/SettingsBridge.hpp` / `.cpp` / `SettingsBridgeSettings.inc` | `themeName` property (§9.4) |
| `src/qml/panels/settings/AppearanceSettings.qml` | Selector + preview + new `apply()` (§9.1) |
| `src/qml/settings/AppearancePage.qml` | Description string (§9.1.5) |
| `src/qml/main.qml` | `applyTheme()` → `applyThemeById()` + CLI override plumbing (§10.1) |
| `src/core/CliArgs.inc` | Help text `material/gruvbox/chadvis-dark/nord`, default `material` |
| `src/core/Application.cpp` | CLI override = session-only (§10.1 trap) |
| `src/qml/SettingsWindow.qml` | Verify only; fix any literal colour found (§9.5) |
| `tests/unit/qml_bridge/test_ThemeCatalog.cpp` (new) + `tests/unit/core/test_ConfigLoader.cpp` (extend) | §12.1 |
| `docs/README.md` | Add this plan to the Development table |
| `docs/dev/ARCHITECTURE.md` | Update the “one owner of the theme” section: catalog + definitions, still one token owner |
| `docs/dev/INVARIANTS.md` | Add the §3 invariants not already there (seeding order, hex order, serialize-rebuild, no C++ `Theme`) — link, don't duplicate |
| `docs/user/CONFIG.md` | `[ui] theme` row: now a theme id; built-ins; `custom` rule; user-theme directory |
| `docs/user/USAGE.md` | Settings → Appearance: theme selector |
| `TODO.md` | Track the phases (state lives there, not in this plan — `docs/backlog/README.md` contract) |

## 15. Risks / traps (read before implementing)

- **T0047 again.** The seeding-order and hex-order bugs were both “worked on my machine”
  bugs. Any change to `applyTheme()`, `applyThemeById()` or the hex helpers gets reviewed
  against §3.2–3.3 explicitly, not just tested once.
- **The serialize trap.** A field missing from `CHADVIS_UI_FIELDS` is silently dropped on
  save. Extend `roundTripPreservesEveryField`; do not bypass it.
- **The X-macro trap.** A missing emit-only stub in `resetToDefaults()` produces “function
  definition is not allowed here” — one line per entry, easy to miss in review.
- **The CLI-persists trap.** `applyOverride()` writes into live `Config`; the next
  `save()` persists it. Session-only needs explicit plumbing (§10.1), not a comment.
- **The 63-file surface.** `Theme.<token>` names are API. No rename without a 63-file
  migration in the same PR.
- **The cyan-glass trap.** Any literal `0.733 / 0.831` left after Phase 1 is a theme bug.
- **The `visualizer_background` name.** It stores the UI background. Renaming the key is
  a separate migration with its own compat story.
- **Contrast is a warning, not an auto-fix.** Adjusting an author's colours produces a
  theme nobody can reproduce from the file. Log, don't adjust.

## 16. Open decisions (resolve in the implementing PR, not after)

1. **Built-in storage:** JSON resources (preferred, §8.1) vs QML data file. Confirm in
   the PR description.
2. **Preview semantics:** selected definition vs live tokens (§9.1.2). Pick one.
3. **`custom` swatches:** visible for named themes or hidden (§9.1.4). Pick one.
4. **CLI plumbing:** context property vs bridge read-only property (§10.1). Pick one.
5. **Exact Material values:** §5.1 is a proposed baseline. Confirm the final hex with a
   screenshot + contrast numbers, or swap in a reviewed Material 3 set and update this
   plan in the same PR.
6. **Default theme:** `material` per the request (“defaults being material, gruvbox, and
   such”). `chadvis-dark` as the default is a one-line change (`config/default.toml` +
   `UIConfig` + reset default), but it must be a recorded decision, not a drive-by.

## Appendix A — Example user theme file

`<configDir>/themes/solarized-dark.json`:

```json
{
  "schemaVersion": 1,
  "id": "solarized-dark",
  "displayName": "Solarized Dark",
  "description": "Solarized dark, etched precision.",
  "isDark": true,
  "colors": {
    "accent": "#268BD2FF",
    "background": "#002B36FF",
    "textPrimary": "#839496FF",
    "textSecondary": "#586E75FF",
    "success": "#859900FF",
    "warning": "#B58900FF",
    "error": "#DC322FFF",
    "border": "#073642FF"
  }
}
```

## Appendix B — Example `[ui]` after selecting gruvbox

```toml
[ui]
theme = 'gruvbox'
accent_color = '#458588FF'         # derived from the theme
visualizer_background = '#282828FF'  # derived from the theme
show_playlist = true
# … rest of [ui] unchanged …
```
