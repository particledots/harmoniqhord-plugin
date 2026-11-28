# HarmoniQhord

An original AU / VST3 / Standalone instrument for Logic Pro, inspired by the feel of an early-1980s touch-plate
strum-and-chord instrument (the Suzuki Omnichord OM-84). It is not a copy, contains no Suzuki code, samples or artwork,
and is not affiliated with Suzuki. Facts about the original come from owner's manuals and published circuit write-ups
only; nothing is ported (the original is analog with a closed-ROM microcontroller).

In Logic: **AU Instruments > particledots > HarmoniQhord** (put it on a software instrument track).

Status: **milestone 1 (0.1.0) built; waiting for the Logic test.** Milestone 2 (rhythm section, host tempo) and
milestone 3 (27 chord mode) come later and are already reserved in the control list.

## Playing it

| What | How |
|---|---|
| Choose a chord | Click one of the 36 buttons: 12 roots (Db Ab Eb Bb F C G D A E B F#) x Major / Minor / 7th. Shift-click in the same column adds or removes a row: Major + 7th = major seventh, Minor + 7th = minor seventh, Major + Minor = diminished, all three = augmented. |
| Strum | Press on the plate and drag across the bars (either way); every bar entered sounds once. A tap sounds one bar. |
| MIDI strum | C3 to C4 (MIDI 60 to 72): the 13 bars. Velocity is set by the Velocity control. |
| MIDI chord | Hold a row key (C2 Major, D2 Minor, E2 7th) and press a root key (C1 to B1). A held root key plays the organ. |
| Instant off | The button, F2, or "all notes off" (CC 123): everything fades in 5 ms. |

Logic's note names: middle C = C3 = MIDI 60.

## The controls

Levels: Volume, Voice 1 (the wavy voice), Voice 2, Sustain, Chord (the organ). Tune the voice: Tuning, Brightness,
Vib. rate, Vib. depth, Decay tilt, Smear, Velocity, Plate oct. Play options: Held note (the note rings its own length or
holds while touched), Chord notes (3 notes or all), Quality (Normal 2x or High 4x oversampling). Chord hold keeps the chord
selected after you let go (the organ still stops).

Dimmed on the panel, reserved in the control list: Rhythm (milestone 2), Keyboard and Transpose (later), 27 chord (milestone 3).

## Labels used in the design notes

[V] verified from a published manual; [V-circuit] stated by a circuit write-up (not checked by me against a schematic);
[I] inferred; [D] a design choice of mine. Where the original is unknown, a control covers it (Plate octave, Chord notes,
Decay tilt, Held note, Vib. rate and depth, Brightness, Smear).

## Installing

Download the `Harmoniqhord-macOS` package from the Actions run, unzip it and double-click
`Install-Unofficial-Plugin.command` (it asks for your Mac password once and installs the AU). `INSTALL.txt` in the package
has the manual steps too. Universal binary (Apple Silicon and Intel), macOS 11 or newer, ad-hoc signed.

## Folders

- `engine/`: the sound, plain C++ (no plugin framework), with `harmoniqhord_engine_test`.
- `plugin/`: the JUCE wrapper, controls and panel (`Source/`), built-in fonts (`Fonts/`, SIL Open Font License).
- `check/`: `HarmoniqhordCheck`, a host-less test of the plugin layer, and the golden control lists.
- `tools/install/`: the easy installer shared by all particledots plugins.

## Notes

The control ids are fixed. Anything added later goes at the end, as version 2. Every push runs the engine test, the
plugin-layer check (which also draws pictures of the panel), the macOS build, `auval -v aumu Hqhd Pdot` and pluginval.
