# Key Commands

All keyboard and mouse shortcuts in Chartchotic. Commands are grouped by when they're available.

## Keyboard

Every key below can be changed in `shortcuts.ini`, using the name in the last column. The menu's
Keys page lists them too, and its Edit shortcuts button opens the file.

<!-- keys:begin -->
<!-- Generated from Shortcuts::commands() by the unit tests. Edit Editor/Shortcuts.cpp, then run
     CHARTCHOTIC_WRITE_DOCS=1 tests/unit/build/unit_tests_artefacts/Release/unit_tests "[docs]" -->

### Anywhere

| Key | Action | shortcuts.ini |
|-----|--------|---------------|
| `W` | Write mode on/off | `toggle-write-mode` |
| none | Read mode | `mode-read` |
| none | Write notes | `mode-write` |
| none | Mark phrases and sections | `mode-mark` |
| `U` | Utility strip | `toggle-utility-strip` |
| `Shift`+`V` | Waveform | `toggle-waveform` |
| `M` | Zoom strip | `toggle-strip-zoom` |
| `,` | Previous song | `previous-chart` |
| `.` | Next song | `next-chart` |
| `K` | Metronome | `toggle-metronome` |
| `N` | Note sounds | `toggle-note-sounds` |

### Write mode

| Key | Action | shortcuts.ini |
|-----|--------|---------------|
| `Q` | Draw or select | `toggle-edit-mode` |
| `R` | Lane tool | `toggle-lane-tool` |
| `E` | Snap | `toggle-snap` |
| `T` | Tuplet | `toggle-tuplet` |
| `Ctrl`+`T` | Next tuplet | `cycle-tuplet` |
| `Ctrl`+`Shift`+`T` | Previous tuplet | `previous-tuplet` |
| `A` | Note type 1 | `note-type-1` |
| `S` | Note type 2 | `note-type-2` |
| `D` | Note type 3 | `note-type-3` |
| `F` | Note type 4 | `note-type-4` |
| `G` | Note type 5 | `note-type-5` |
| `B` | Kick or open only | `toggle-bar-mode` |
| `C` | Copy stamp | `capture-stamp` |
| `V` | Paste stamp | `recall-stamp` |
| `[` | Coarser grid | `grid-coarser` |
| `]` | Finer grid | `grid-finer` |
| `Delete`, `Backspace` | Delete notes | `delete-selection` |
| `Escape` | Deselect | `deselect` |
<!-- keys:end -->

## Scroll Wheel

| Modifier | Action |
|----------|--------|
| None | Scroll timeline (2 beats per tick) |
| Shift | Scroll timeline fine (0.5 beats per tick) |
| Cmd | Adjust note speed |

## Draw Mode
### Mouse

| Input | Action |
|-------|--------|
| Left click | Place note |
| Left drag | Place note + sustain drag |
| Shift + left click | Paint mode (continuous placement) |
| Shift + left drag | Paint mode drag |
| Right click | Erase note under cursor (clears stamp if active) |
| Right drag | Erase marquee |

### Stamp Tool

| Input | Action |
|-------|--------|
| C (in edit mode, 2+ notes selected) | Capture selection as stamp, switch to draw |
| Hold C (in draw mode) + move mouse | Marquee stamp capture (commits on C release) |
| Left click (while stamp active) | Place stamp |
| Left drag (while stamp active) | Place stamp + extend sustains |
| Shift + left drag (while stamp active) | Paint stamp |
| Left/Right arrows (while stamp active) | Shift stamp lanes |
| Escape (while stamp active) | Clear stamp |
| Right click (while stamp active) | Clear stamp + enter erase |

## Edit Mode
### Mouse

| Input | Action |
|-------|--------|
| Left click on note | Select note |
| Left click on empty | Begin marquee select |
| Left drag | Marquee select or move (context-dependent) |
| Alt + left drag | Axis-locked move |
| Double-click on note | Delete note |
| Double-click on empty | Create note |

### Arrow Keys

| Key | Action |
|-----|--------|
| Up arrow | Move selection forward in time (by current step) |
| Down arrow | Move selection backward in time (by current step) |
| Left arrow | Move selection left one lane |
| Right arrow | Move selection right one lane |
