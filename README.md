# MODX M Controller 🐈

<p align="center"><a href="https://ko-fi.com/studio87"><img src="https://raw.githubusercontent.com/SpeakingColors/.github/main/assets/kofi-banner.svg" alt="Support Studio 87 on Ko-fi" width="440"></a></p>

<img src="assets/icon.svg" width="96" align="right" alt="icon">

Edit, play, automate and store everything in a Yamaha MODX M from your DAW, on Linux, Windows and macOS.

<p align="center"><img src="docs/screenshot.png" alt="MODX M Controller, editing an AN-X part" width="900"><br><sub>The real plugin window.</sub></p>

**[Download](https://github.com/SpeakingColors/modxm-controller-vst/releases)** · [Manual (PDF)](docs/modxm-controller-vst-manual.pdf) · [Try the window in your browser](https://speakingcolors.github.io/modxm-controller-vst/mockup/) (with a pretend synth)

## What it does
- **Instrument plugin** (VST3, CLAP) and standalone app. It opens the synth's USB MIDI and USB sound by itself, so it works in DAWs that block SysEx, Ableton Live included
- **Every parameter** of AWM2, Drum, FM-X and AN-X parts, effects, EQs, Motion Sequencer, arpeggios, control assign, scenes, Super Knob, Knob Auto, Live Set, user curves, user tunings and system settings. A test checks that all 1661 can be reached
- **Both ways**: turn a knob on the synth and the window follows
- **Sounds**: preset and user bank browser, favourites, single parts, files, bank backup, store with a read-back check, undo, compare
- **Automation** of everything (588 fixed lanes, 128 free ones), learn for any MIDI controller, total recall with the project
- **Extras**: 88 algorithms with a chain and carrier filter, tempo-synced envelopes of 1 to 16 bars for risers, a four-sound morph, MPE by spreading a part over several parts, spectrum, loudness and width

## Honest status
Built from Yamaha's public MODX M Data List and tested against a simulated synth made from it, plus pluginval. **Not tried on a real MODX M yet**: back up your user banks first. See the [roadmap](ROADMAP.md).

## Build
`sh tests/run.sh` runs the tests that need no JUCE. For the plugin, clone JUCE 8.0.16 into `third_party/JUCE`, then `cmake -B build && cmake --build build --config Release`. `sh tools/build_mockup.sh` builds the browser version of the window from the same code (Emscripten).

`src/Model.h` is the synth's memory and messages, `src/Brain.h` the logic, `src/ui` the window, `src/Plugin.cpp` the plugin around them, `data/` the tables ([how they were made](tools/datalist/README.md), [MIDI data format](docs/MIDI-DATA-FORMAT.md)).

<p align="center">
  <a href="https://ko-fi.com/studio87"><img src="https://img.shields.io/badge/Support_Studio_87-on_Ko--fi-FF5E5B?style=for-the-badge&logo=kofi&logoColor=white" alt="Support Studio 87 on Ko-fi"></a>
</p>

☕ Free and open source, made by one person. If it helps your music, a coffee on [Ko-fi](https://ko-fi.com/studio87) keeps it coming. 💜

## License
AGPL-3.0-or-later, see [LICENSE](LICENSE). Fonts: Roboto Condensed, OFL.

Not affiliated with or endorsed by any hardware maker named here. All trademarks belong to their owners.

The cat head is the branding of Studio 87 and is not covered by the code's licence, see [LOGO.md](LOGO.md).
