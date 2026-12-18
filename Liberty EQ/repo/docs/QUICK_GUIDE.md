# Liberty EQ quick guide

## Install

1. Close your DAW.
2. Copy the `LibertyEQ.vst3` folder from the `Liberty EQ/VST` folder to `C:\Program Files\Common Files\VST3\` (Windows asks for permission).
3. Open your DAW and rescan plugins. In Ableton Live: Preferences, Plug-ins, Rescan.
4. Add "Liberty EQ" to a track.

## The window

- **Top bar:** preset name with arrows, Save, A/B, Undo, Redo, phase mode, Bypass.
- **Graph (the big area):** your EQ curve (yellow) over two spectrums. Magenta is the sound going in, cyan is the sound coming out.
- **Right strip:** input and output level meters, and a phase meter (stay on the right side).
- **Bottom left, BAND:** the band you selected. **Bottom middle, DYNAMIC:** that band's dynamics. **Bottom right, GLOBAL:** settings for the whole plugin.

## Make your first EQ

1. Click an empty spot in the graph. A numbered band appears. Drag it left/right for frequency and up/down for gain.
2. Scroll the mouse wheel over the band to change its width (Q). Hold Shift for fine steps.
3. Click a band number (1 to 12) in the BAND panel to select another band.
4. Right-click a band for the shape menu. Double-click a band to remove it.

## Knobs

- Drag up or down to change. Hold Shift for fine control.
- Double-click to reset to the default.
- Right-click to type an exact value, for example `440`, `2k` or `-3`.
- Mouse wheel works too.

## Making a band dynamic

1. Select the band. In the DYNAMIC panel press **Make Dynamic**.
2. **Thresh** is the level where the band starts to react. **Range** is how much it changes: negative values turn the band down, positive turn it up.
3. **Attack** and **Release** set how fast it reacts and recovers.
4. **React when:** Above works when the sound is loud in the band, Below works when it is quiet.
5. **Listen to:** Internal uses the track itself. Sidechain uses another track (set the sidechain source in your DAW, in Live with the small triangle on the plugin's title bar). A kick in the sidechain can duck a bass band.
6. The bar under the knobs shows what the band is doing right now.
7. **Dynamic slots** in GLOBAL sets how many dynamic bands you can have (3, 6 or 12). Fewer slots use less CPU.

## Stereo placement

Each band has a mode: **Stereo** (whole signal), **L/R** (left and right apart) or **M/S** (middle and sides). With L/R or M/S, the **Position** knob picks which side gets the effect. Useful for widening or cleaning up only the sides.

## Phase mode

- **Zero Latency:** no delay, normal EQ phase behaviour. Best for live playing and low CPU.
- **Linear Medium / High:** no phase shift between frequencies, so low end stays tight when you EQ steep cuts. The plugin adds delay, which your DAW compensates automatically. In linear modes, dynamic bands react a little late. Switching modes can make audio restart for a moment.

## Global section

- **Out, Bass, Treble:** output level and gentle low and high tilt.
- **Width, Pan:** stereo width (100% is unchanged) and balance.
- **Mono + Mono Hz:** makes everything below that frequency mono. Great for subs.
- **Auto Gain:** keeps the overall level close to the input as you EQ.
- **Gain-Q:** bell bands get narrower as you boost or cut more.

## Presets

Click the preset name to browse by category (Dubstep, EDM, Metal, Vocal, Custom) or use the arrows. **Save** asks for a name and category and stores your preset in `%APPDATA%\Liberty\EQ\Presets`. To share a preset, send the `.lpreset` file. To use one, put it in that folder. Pressing Enter on an existing name asks once more before overwriting.

## Analyzer chips (top of the graph)

- **EQ range:** how many dB the graph shows.
- **Analyzer:** how many dB the spectrum shows.
- **Slope:** tilts the spectrum so pink noise looks flat (4.5 dB/oct is a good default).
- **FFT:** detail of the spectrum. Higher shows more bass detail but moves slower.
- **Speed:** how fast the spectrum moves.

## Shortcuts

Ctrl+Z undo, Ctrl+Y redo, Delete removes the selected band, left and right arrows browse presets.

## Problems?

If a band does not seem to do anything, check that its **Band On** is lit, that Bypass is off, and that its Gain is not at 0. If something crashes or sounds wrong, open an issue and say your DAW, Windows version and what you did just before.
