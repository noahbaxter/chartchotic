<p align="center">
  <img src="./logo.png" alt="Chartchotic" width="700">
</p>

Chartchotic is a VST3/AU/LV2 plugin that lets you visualize and author MIDI notes and events as a 5-fret rhythm game highway.

![Preview Image](preview.png)

---

## Features

**Multi-Highway** - View up to 4 instruments or difficulties at once. Guitar, Bass, Keys, Drums, Rhythm, and Co-op Guitar are all supported.

**Guitar** - Notes, chords, sustains, HOPOs, opens, taps. Trill and tremolo lane markers. Configurable auto-HOPO threshold.

**Drums** - Standard, Pro Drums, and Elite Drums with 2x kicks, ghost/accent dynamics, and disco flip. Roll and swell lane markers.

**Authoring** - Star power, solos, fills/BREs, and sections. Export finished charts with a single click.

**Deep REAPER Integration** - Auto-discovers instrument tracks by name. Zero-latency timeline scrubbing. Waveform views.

---

## DAW Compatibility

| DAW | Status | Notes |
|-----|--------|-------|
| **REAPER** | Fully supported | Zero-latency timeline scrubbing, auto track discovery, multi-highway |
| **Other DAWs** | Not currently supported | Broader DAW support planned for a future release |

---

## Installation

Download the latest version from [releases](https://github.com/noahbaxter/chartchotic/releases).

**macOS:**
- VST3: `~/Library/Audio/Plug-Ins/VST3/`
- AU: `~/Library/Audio/Plug-Ins/Components/`

**Windows:**
- Most DAWs: `C:\Program Files\Common Files\VST3\`
- REAPER: Check Preferences > Plug-ins > VST for custom paths

**Linux:**
- User: `~/.vst3/`
- System: `/usr/local/lib/vst3/` or `/usr/lib/vst3/`

After installing, restart your DAW to autoscan for the plugin.

---

## Quick Start

1. Add Chartchotic to any MIDI track in REAPER
2. Name your tracks using standard chart names: `PART GUITAR`, `PART BASS`, `PART DRUMS`, `PART KEYS` (or pick them directly on the Tracks page)
3. The plugin auto-discovers instruments and displays them
4. Click instrument/difficulty icons in the toolbar to control what's visible
5. Adjust note speed and highway length to your liking

---

## Supported Track Names

| Track Name | Instrument |
|------------|-----------|
| `PART GUITAR` | Lead Guitar |
| `PART GUITAR COOP` | Co-op Guitar |
| `PART RHYTHM` | Rhythm Guitar |
| `PART BASS` | Bass |
| `PART KEYS` | Keys |
| `PART DRUMS` | Drums |
| `PART ELITE DRUMS` | Elite Drums |

---

## AI Disclosure

Generative AI was used to write some of the code in this project. This README and any text a user may see is 100% written by me. No art asset was generated or AI upscaled. The icons, fonts, gems, highways and other chart art are all made by the artists credited below.

---

## Support

Have questions or found a bug? [Open an issue](https://github.com/noahbaxter/chartchotic/issues).

Want to support development? [Donate here](https://www.paypal.com/donate/?business=3P35P46JLEDJA&no_recurring=0&item_name=Support+the+ongoing+development+of+Chartchotic.&currency_code=USD).

---

## License

Chartchotic is open source under the MIT license. Art assets are provided for build purposes only.

**Art**
- [Inventor211](https://www.youtube.com/@inventor211) - All chart assets
- [kanaizo](https://youtube.com/@kanaizo) - Bundled highway textures

**Icons**
- [Lucide](https://lucide.dev) (ISC)
- [Tabler Icons](https://tabler.io/icons) (MIT)
- [Phosphor Icons](https://phosphoricons.com) (MIT)
- [Iconoir](https://iconoir.com) (MIT)
- [Material Design Icons](https://pictogrammers.com/library/mdi/) (Apache 2.0)
- [Bright explosion](https://game-icons.net/1x1/lorc/bright-explosion.html) by Lorc, from [game-icons.net](https://game-icons.net) (CC BY 3.0)
- [Bravura](https://github.com/steinbergmedia/bravura) by Steinberg (SIL OFL)

**Fonts**
- [Turret Road](https://fonts.google.com/specimen/Turret+Road) by Dale Sattler (SIL OFL)
- [Chakra Petch](https://fonts.google.com/specimen/Chakra+Petch) by Cadson Demak (SIL OFL)
- [Russo One](https://fonts.google.com/specimen/Russo+One) by Jovanny Lemonad (SIL OFL)
