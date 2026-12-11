# Unofficial Peaks

Two channels of drum voices and modulation for Logic, ported from the open-source firmware of the Peaks Eurorack
module. **Not affiliated with, or endorsed by, Mutable Instruments.**

Two plugins from one engine, because a Logic plugin can make sound or send MIDI, not both:

| Plugin | Type in Logic | Functions | State |
|---|---|---|---|
| Unofficial Peaks | Instrument | Bass drum, snare drum, hi-hat, FM drum | milestone 1 of 2 done (0.1.0), tested in Logic 2026-12-10 |
| Unofficial Peaks Mod | MIDI effect | Envelope (ADSR and AD), LFO, tap LFO, bouncing ball, mini sequencer, pulse shaper, pulse randomizer | milestone 2 of 2 done (0.2.0), tested in Logic 2026-12-10 |

Both are under Audio Units > particledots.

Status: **finished.** Both milestones are done and tested in Logic (version 0.2.0, 2026-12-10).

Milestone 1 test result (Bryn, M4 Mac mini with macOS Tahoe and Logic 11.2.2, and Intel Mac with macOS 12.7.8 and
Logic 10.7.8): everything worked exactly as described in the eight test steps: installing; the window; the trigger
buttons; C1 and D1; the FM drum and hi-hat; Split output; saving and reopening with the zoom; and the dimmed Mod window
passing notes through to the drums.

Milestone 2 test result (Bryn, Intel Mac with macOS 12.7.8 and Logic 10.7.8): all eight test steps work: installing;
the window; setting up the mapper; the LFO and the envelope moving Retro Synth's cutoff; the mini sequencer sending
notes; the pulse shaper playing the drums (with **Send notes** chosen); and saving and reopening.

## The modulation plugin

Put **Unofficial Peaks Mod** in a MIDI FX slot of a Software Instrument track. Its two channels send MIDI CC; the
**Unofficial Peaks Mapper** (a Scripter script, in the download) in the slot below turns that into movements of any
knob on the same track.

### Setting up the mapper

1. Add **Scripter** in a MIDI FX slot below Unofficial Peaks Mod and click **Open Script in Editor**.
2. Delete everything there, paste the whole of `Unofficial Peaks Mapper (paste into Scripter).txt`, click **Run Script**
   and close the editor. In Scripter's preset menu choose **Save As...** and call it `Unofficial Peaks Mapper`.
3. Set a lane's **Source** to Channel 1 or Channel 2, open its **Target** menu, choose **Learn plug-in parameter** and
   move the knob to be modulated. **Min** and **Max** set the range.

### Functions

| Function | Knob 1 | Knob 2 | Knob 3 | Knob 4 | A note (or the button) |
|---|---|---|---|---|---|
| Envelope (ADSR) | Attack | Decay | Sustain | Release | plays it; held notes hold Sustain; a new note restarts it |
| Envelope (AD) | Attack | Decay | – | – | plays it once |
| LFO | Speed | Shape | Variation | Phase | restarts the wave |
| Tap LFO | Level | Shape | Variation | Phase | sets the speed from the time between notes |
| Bouncing ball | Gravity | Bounce | Height | Throw | drops the ball again |
| Mini sequencer | Step 1 | Step 2 | Step 3 | Step 4 | moves to the next step |
| Pulse shaper | Pre-delay | Length | Gap | Repeats | makes a pulse and its repeats |
| Pulse randomizer | Accept | Repeat | Delay | Jitter | may make a pulse, may repeat it |

The numbers under the knobs show what they do (time, speed, shape, note).

### What it sends

| | Value (14-bit CC) | Pulse functions (127 on, 0 off) |
|---|---|---|
| Channel 1 | CC 14 + 46 | CC 85 |
| Channel 2 | CC 15 + 47 | CC 86 |

On MIDI channel 7 unless changed. **Two particledots plugins on one track must be set to different MIDI channels.**

* **Trigger note** is "Any" or one note. **Stop**, All Notes Off and bypass release it.
* **Mini sequencer and pulse functions** can send CC, notes, or both (**Send as**). A channel that sends notes **uses up
  the notes that trigger it**: the instrument hears the plugin's notes instead. With the trigger note on "Any" that is
  every note you play; choose one note to keep the others.
* The sequencer starts at step 1 each time Play is pressed. Its notes run two octaves either side of C3, with **Pitch
  Snap** (semitones, or octaves and fifths), **Scale** and **Key**; CC is not snapped. **Reset note** goes back to step 1.
* A value is sent when it has moved by 0.2 % (at least 6 ms apart) or 100 ms after the last, and at most once per audio
  block. Stages of about 50 ms or longer move smoothly; under about 20 ms the knob jumps. The LFO is smooth to about
  8 Hz and rough above 20 Hz (estimate).

### Where it differs from the module

* Pulses last at least 20 ms in MIDI (unless the next one comes sooner). Their times are those the module's firmware
  really runs: 0.5 ms to 5 s at most, twice as fast as its table was meant for.
* Choosing Envelope (AD) does not play it by itself.
* Tap LFO's Level stops at the normal LFO's level, which is the full CC range.
* The LFO's Variation stops one step short of the very end for the triangle, where the module's code would freeze.
* The bouncing ball, the other functions and their quirks are otherwise the firmware's.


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

* Both engines against the firmware, sample by sample (every function, all pairings, changes while running).
* The drum engine against a frozen copy of version 0.1.0, sample by sample.
* The modulation engine's MIDI: values, timing, nothing left on after stop, bypass or fuzzing, CPU under 1 %.
* The mapper script, run on the plugin's real MIDI, alone and chained with the Tetrad and Hillside mappers.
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

The drum voices and the modulation and trigger functions are adapted from the Peaks firmware and stmlib by **Emilie Gillet** (Copyright 2013 and 2012,
[pichenettes/eurorack](https://github.com/pichenettes/eurorack)), MIT licence. **The code was changed:** names and
include paths, start values for every variable, one random generator per plugin instance, only the macros that are
needed, no automatic snare-to-hi-hat switch, and for the modulation functions a few
read-outs the plugin needs (which envelope stage, which sequencer step). The MIDI sender and the mapper are reused from
particledots' Hillside and Tetrad plugins, the scale list from Triune. The MIT licence asks only that her copyright and permission notice go
with every copy; it is kept in every file taken from the firmware and in [LICENSE](LICENSE), which also ships in the
download. This project's own code is MIT too.

The plugins are built with JUCE under its AGPLv3 option, which covers the built downloads; this public repository is
their full source. Fonts: Space Grotesk and Marcellus, SIL Open Font License.

## Building

GitHub Actions builds everything. By hand:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DUPK_BUILD_CHECK=ON
    cmake --build build -j 4
    ctest --test-dir build --output-on-failure
