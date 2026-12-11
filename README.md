# Unofficial Peaks

Two channels of drum voices and modulation for Logic, ported from the open-source firmware of the Peaks Eurorack
module. **Not affiliated with, or endorsed by, Mutable Instruments.**

Two plugins from one engine, because a Logic plugin can make sound or send MIDI, not both:

| Plugin | Type in Logic | Functions | State |
|---|---|---|---|
| Unofficial Peaks | Instrument | Bass drum, snare drum, hi-hat, FM drum | milestone 1 of 2 done (0.1.0), tested in Logic 2026-12-10 |
| Unofficial Peaks Mod | MIDI effect | Envelope (ADSR and AD), LFO, tap LFO, bouncing ball, mini sequencer, pulse shaper, pulse randomizer | milestone 2; in 0.1.0 the window is there but dimmed and notes pass through |

Both are under Audio Units > particledots.

Status: **milestone 1 of 2 is done** (version 0.1.0, tested in Logic on 2026-12-10).

Milestone 1 test result (Bryn, M4 Mac mini with macOS Tahoe and Logic 11.2.2, and Intel Mac with macOS 12.7.8 and
Logic 10.7.8): everything worked exactly as described in the eight test steps: installing; the window; the trigger
buttons; C1 and D1; the FM drum and hi-hat; Split output; saving and reopening with the zoom; and the dimmed Mod window
passing notes through to the drums.

The approved picture of the finished modulation window is [docs/milestone-2-panel.png](docs/milestone-2-panel.png).

## Playing the drums

* **C1 plays channel 1, D1 plays channel 2** (Logic's note names, middle C = C3). Each channel's note can be changed;
  both channels may share one.
* **One note is one hit.** Holding or releasing the note changes nothing; the drum rings out on its own.
* The round **trigger button** plays the channel, once per press.
* **Output:** Mix (both channels on both sides) or Split (channel 1 left, channel 2 right).
* **Velocity** sets how much a note's velocity changes the loudness; **Level** sets the channel's loudness.

| Function | Knob 1 | Knob 2 | Knob 3 | Knob 4 |
|---|---|---|---|---|
| Bass drum | Pitch | Punch | Tone | Decay |
| Snare drum | Pitch | Tone | Snappy | Decay |
| Hi-hat | – | – | – | – |
| FM drum | Pitch | FM amount | Decay | Colour (left of centre distorts, right adds noise) |

Knobs: drag; hold Shift for fine moves; double-click for the default.

## Where it differs from the module

* The module switches a snare to a hi-hat when two of its knobs are at maximum. The plugin does not: the hi-hat has its
  own entry in the menu.
* The module has trigger inputs, four shared knobs and a function button. Here the triggers are MIDI notes and the
  buttons, and each channel has its own four knobs.
* Velocity and Level are new; the module has neither.
* A change of function while a drum is sounding fades the old sound out over 2 ms.

## How closely it matches

The drum voices are the firmware's own code, run as the module runs it (48 kHz, 4 samples at a time, channel 1 then
channel 2, one shared random generator). A check on every build gives the plugin and the untouched firmware code the
same knobs, hits and random seed and requires every sample to be equal. At other sample rates the 48 kHz sound is
converted with a windowed-sinc filter. The module's analogue output stage is not modelled.

The delay is reported to Logic, which makes up for it: 4 samples at 48 kHz, about 0.4 ms at other rates.

## Checks on every build

* The engine against the firmware, sample by sample.
* Rates 44.1 to 192 kHz, any block size, nothing stuck, level, velocity, fast automation, CPU (limit 3 % of one core of
  the build machine at 96 kHz with both channels busy; measured under 1 %).
* The plugin layer: control list, saved projects, notes, buttons, bypass, and the panel pictures (title and texts fit at
  every size, nothing overlaps, the lines are drawn, light redraw).
* Apple's auval and pluginval on the finished plugins.

## Later

Not built unless asked for:

* Number station.
* The module's two-knob (split mode) FM drum presets.
* Linked "twin" channels.
* The hidden looping and double-attack envelopes.
* LFO sync to Logic's tempo.
* Controls for the hi-hat.

Left out for good: calibration and firmware updating.

## Licence and credits

The drum voices are adapted from the Peaks firmware and stmlib by **Emilie Gillet** (Copyright 2013 and 2012,
[pichenettes/eurorack](https://github.com/pichenettes/eurorack)), MIT licence. **The code was changed:** names and
include paths, start values for every variable, one random generator per plugin instance, only the macros that are
needed, and no automatic snare-to-hi-hat switch. The MIT licence asks only that her copyright and permission notice go
with every copy; it is kept in every file taken from the firmware and in [LICENSE](LICENSE), which also ships in the
download. This project's own code is MIT too.

The plugins are built with JUCE under its AGPLv3 option, which covers the built downloads; this public repository is
their full source. Fonts: Space Grotesk and Marcellus, SIL Open Font License.

## Building

GitHub Actions builds everything. By hand:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DUPK_BUILD_CHECK=ON
    cmake --build build -j 4
    ctest --test-dir build --output-on-failure
