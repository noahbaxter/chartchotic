# Chartchotic

VST/AU plugin visualizing MIDI as rhythm game charts (Clone Hero/YARG style).

## JUCE Source

DO NOT reference `/Applications/JUCE`. JUCE is a git submodule at `third_party/JUCE/` with
REAPER modifications baked in. Check `docs/REAPER_INTEGRATION.md` for REAPER-specific details.

## Building

Local build (macOS): `./build.sh` (builds VST3+AU, installs)
Options: `release`, `clean`, `--reaper`, `--vst3-only`, `--au-only`, `--standalone`

Release builds are handled by CI. Push to `dev` → `dev-latest` prerelease. Merge to `main`
with VERSION change → tagged release. Version source of truth: `VERSION` file (injected via
CMake). macOS builds are signed + notarized. Windows builds include Inno Setup installer.

## Versioning

`VERSION` file at repo root is the single source of truth. CI injects it into `.jucer` before
Projucer runs. The `JucePlugin_VersionString` define is used in code (not hardcoded strings).
Build channel (`DEV`/`RELEASE`) is injected via preprocessor define `CHARTCHOTIC_BUILD_CHANNEL`.

## Watch Out

**Threading**: Audio thread processes MIDI, GUI thread renders. When updating `noteStateMapArray`,
hold `noteStateMapLock` for the ENTIRE clear+write operation. Never split it — the renderer reads
between calls and you'll get flicker/race conditions. (Burned us in v0.8.6.)

**Perspective math**: All perspective/positioning now flows through the bezier system in
`PositionMath` (via `getColumnPosition` → `getFretboardEdge` → `createPerspectiveGlyphRect`).
`GlyphRenderer` only handles overlay positioning (drum accent scale). Fretboard width scales
are tunable via debug sliders on `SceneRenderer` and passed through to `AnimationRenderer`.

**Render perf**: JUCE's `g.drawImage` cost tracks the SOURCE image size, not the destination
(a big source blows the cache-line budget per destination pixel). Blitting a half-viewport gem
master into a small 9-lane elite gem cost ~230us a sprite against ~36us from a right-sized
source. So keep every blit source close to its drawn size: `AssetManager::rescaleForWidth`
splits masters into full-board vs lane width classes, and `NoteRenderer::curveSizeBucket` bakes
curved gems at roughly their drawn width. Measure with `render_harness --bench N` (prints
per-phase timings plus draw-call count). Note `./test.sh bench` does NOT build: its asset list
still points at the pre-rename `Chartchotic/Assets/`, which is now empty.

**Window renders**: `editor_render` (in `tests/render_harness/`) builds the real editor from the
plugin's own sources and assets and saves the whole window as a PNG, so UI work is checked
against what the plugin actually draws, never a mockup. Build it with
`cmake --build build-render-harness --config Release --target editor_render`, then e.g.
`editor_render out.png --chart akroasis --parts Drums --beat 80 --write`. Options are listed at
the top of `editor_main.cpp`. It runs as the standalone build does: sections come from the chart's
own EVENTS track, but songs, audio and tempo changes do not (playback is one fixed BPM). `--open`
opens a header menu and `--speed` fakes REAPER's playrate for the metronome button.

**Things to look at go in `review/`**: every render, crop, compare sheet or mock made for a
person to look at goes in the main checkout's `review/<branch>/` (branch `/` as `-`), even from a
worktree. Each entry is `YYMMDDHHMM_<what-it-shows>`; a set made together is one stamped folder.
Nothing loose in `review/` itself; a landed branch's folder moves to
`review/_archive/YYMMDDHHMM_<branch>/`. Each branch folder's `README.md` indexes it, oldest first.
`review/` is ignored through `.git/info/exclude`.

**Chart format specs**: `.mid` note types, modifiers, MIDI mappings live at
`../_refs/midi/` (quick reference) and `../chart-formats/docs/Chart-File-Formats/mid-format/`
(full docs). Covers 5-fret guitar, drums, 6-fret, pro guitar, vocals.

**Roadmap & Bugs**: `BACKLOG.md` — check before starting work to avoid duplicating known issues.
