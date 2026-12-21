<p align="center"><img src="images/liberty-music-ray-logo.png" alt="Liberty Music Ray" width="180"></p>

# Liberty EQ

A free 12-band dynamic equalizer plugin (VST3, Windows) made for bass music, with a clean neon window, a before/after spectrum, and 35 presets for dubstep, EDM, metal and vocals.

![Liberty EQ window](images/liberty-eq-window.png)

**[Download Liberty EQ 1.0.1 (Windows VST3, zip)](https://github.com/Liberty-Music-Ray/Liberty-EQ/raw/main/LibertyEQ-1.0.1-Windows-VST3.zip)**: unzip it and follow `INSTALL.txt` inside.

Music, presets and more from Liberty Music Ray: <https://hyperfollow.com/LibertyMusicRay>

Questions, bug reports or collaboration: libertymediaart@gmail.com (or open an issue here).

## Get just the plugin

You do not need the source code. The finished plugin is in the folder [`Liberty EQ/VST`](Liberty%20EQ/VST).

**Option 1: download only that folder with git** (needs git 2.25 or newer):

```
git clone --filter=blob:none --sparse https://github.com/Liberty-Music-Ray/Liberty-EQ.git
cd Liberty-EQ
git sparse-checkout set "Liberty EQ/VST"
```

The plugin is then in `Liberty-EQ\Liberty EQ\VST`.

**Option 2:** click the green Code button on GitHub, then Download ZIP, and open `Liberty EQ/VST` inside it.

**New to git?** No problem. [Git for beginners](Liberty%20EQ/repo/docs/GIT_FOR_BEGINNERS.md) shows where to download Git and how to use it, step by step. Learning it is a good skill to pick up.

Then follow `INSTALL.txt` in that folder. Short version: copy `LibertyEQ.vst3` into `C:\Program Files\Common Files\VST3\` and rescan plugins in your DAW.

New to it? Read the [Quick Guide](Liberty%20EQ/repo/docs/QUICK_GUIDE.md). It takes five minutes.

## What it does

- 12 bands. Each picks one of 13 shapes: Bell, Low Shelf, High Shelf, Notch, Low Cut, High Cut (6 to 96 dB per octave), Band Pass, Tilt Shelf, All Pass, Step Down, Step Up, Arch and Wave.
- Any band can be dynamic, so it only works when the sound is loud (or quiet) in its range. Choose 3, 6 or 12 dynamic slots. Dynamic bands can listen to the track itself or to a sidechain input.
- Each band can work on the whole stereo signal, on Left/Right, or on Mid/Side, with a Position control.
- Zero Latency mode, or Linear Phase (Medium or High quality). Your DAW compensates the delay.
- Two spectrum analyzers at once: the original sound in magenta behind, the changed sound in cyan in front.
- Output gain, Bass and Treble tilt, stereo Width, Pan, and Mono-below-a-frequency.
- Auto Gain and Gain-Q.
- 35 factory presets ([list](Liberty%20EQ/repo/docs/PRESETS.md)), your own saved presets, A/B compare, undo/redo, level and phase meters, resizable window.

## Where it works

| Host | Status |
|------|--------|
| Ableton Live 12 (Windows) | Tested by the author. |
| Other VST3 hosts on Windows (FL Studio, Reaper, Bitwig, Cubase and others) | Should load, since this is a standard VST3 plugin, but **not tested yet**. Please report what you find. |
| Audacity 3.2 or newer | Audacity supports VST3 effects. Not tested. |
| OBS Studio | OBS only loads older VST2 plugins itself, so it cannot load this directly. A VST3 host plugin for OBS (for example atkAudio) may work. Not tested. |
| macOS and Linux | Not supported yet. See [docs/BUILDING.md](Liberty%20EQ/repo/docs/BUILDING.md), "Other platforms". |

## Build it yourself, or fork it

See [docs/BUILDING.md](Liberty%20EQ/repo/docs/BUILDING.md). It covers building, the code layout, and the rules for forks.

If you fork this project, please keep the `NOTICE` file and credit this repository (https://github.com/Liberty-Music-Ray/Liberty-EQ) as the original source in your README.

## Also from Liberty Music Ray

[Liberty Limiter](https://github.com/Liberty-Music-Ray/Liberty-Limiter): a free limiter with a sidechain duck and six colors.

## Credits

- **Liberty Music Ray:** creative direction, design, testing and every idea in the plugin.
- **Claude** (an AI model made by Anthropic): wrote nearly all of the code. This project was "vibe coded": Liberty Music Ray directed and tested, Claude wrote the code.

## License

Liberty EQ's own code is under the Apache License 2.0 (`LICENSE`). It uses the Steinberg VST3 SDK, which is MIT licensed. See `Liberty EQ/repo/THIRD_PARTY_NOTICES.md`.

<img src="Liberty%20EQ/repo/docs/licenses/artwork/VST_Compatible_Logo_Steinberg_with_TM.png" alt="VST Compatible logo" width="110">

VST is a registered trademark of Steinberg Media Technologies GmbH.
