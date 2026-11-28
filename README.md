# HarmoniQhord

An original AU / VST3 / Standalone instrument for Logic Pro, inspired by the feel of an early-1980s touch-plate
strum-and-chord instrument (the Suzuki Omnichord OM-84). It is not a copy, contains no Suzuki code, samples or artwork,
and is not affiliated with Suzuki. Facts about the original come from owner's manuals and published circuit write-ups
only; nothing is ported (the original is analog with a closed-ROM microcontroller).

In Logic: **AU Instruments > particledots > HarmoniQhord** (put it on a software instrument track).

Status: **version 0.4.0 (milestone 4, first slice) was tested in Logic on both Macs (M4 Mac mini and Intel Mac) on 2026-11-27
and works.** 0.1.0 (strum, chords), 0.2.0 (rhythm section, host tempo), 0.3.0 (the 27 chord mode) and 0.4.0 (the Bass
sequencer section: Vary, Direction, Scale with passing notes, Seed, and the BASS SEQ show/hide switch) are finished. The
dimmed parts of the Bass sequencer section are still to come.
**Version 0.5.0 (milestone 4, second slice: Sequenced bass with pattern buttons 1 to 16 and the Pitch, Prob, Gate and Accent
lanes, Root, Prob / Gate / Accent knobs) was tested in Logic on both Macs on 2026-11-28 and works.**
**Version 0.6.0 (milestone 4, third slice: the Ratch, Oct and Cond lanes, the Reverse / Inverse / Transpose / Mutate edit
buttons and Undo) was tested in Logic on both Macs on 2026-11-28 and works** (Intel CPU under 10%). Still dimmed: Chain, Swing,
Loop, Roll. 
**Version 0.7.0 (milestone 4, fourth slice: Chain works; the dimmed Swing, Loop, Roll and Keyboard parts are taken off the panel; the
lane cells are taller with bigger text) was tested in Logic on both Macs on 2026-11-28 and works** (Intel CPU about 10% or less). The Bass sequencer section is now complete as planned
(Swing, Loop and Roll will not be built).
**Version 1.0.0 (final layout: Rhythm across the full width, every knob on one column grid, the Bass sequencer's five knobs in
two even rows) was checked in Logic on 2026-11-28 and looks right. HarmoniQhord is finished.** No sound or behaviour changes from 0.7.0.

## Playing it

| What | How |
|---|---|
| Choose a chord | Click one of the 36 buttons: 12 roots (Db Ab Eb Bb F C G D A E B F#) x Major / Minor / 7th. Shift-click in the same column adds or removes a row: Major + 7th = major seventh, Minor + 7th = minor seventh, Major + Minor = diminished, all three = augmented. |
| Strum | Press on the plate and drag across the bars (either way); every bar entered sounds once. A tap sounds one bar. |
| MIDI strum | C3 to C4 (MIDI 60 to 72): the 13 bars. Velocity is set by the Velocity control. |
| MIDI chord | Hold a row key (C2 Major, D2 Minor, E2 7th) and press a root key (C1 to B1). A held root key plays the organ. |
| Instant off | The button, F2, or "all notes off" (CC 123): everything fades in 5 ms (the rhythm's drums and bass too; its clock keeps running). |
| Rhythm | Pick one of the ten rhythm buttons, press START / STOP. The drums play; with a chord held the organ plays the pattern's stabs instead of a held block. AUTO BASS adds a bass line that follows the chord. SYNC START: START / STOP waits, and the rhythm begins with the next chord you press. |
| Tempo | The Tempo knob (40 to 240 bpm). With HOST TEMPO on and a host that gives its tempo (Logic) the knob is ignored and the panel shows the host's tempo. If the host is also playing, the rhythm is locked to its beats: a start waits for the next sixteenth of the host's grid, and a loop or a jump of the playhead takes the rhythm with it. With the host stopped, or in the Standalone, it runs free from step 1. |

Logic's note names: middle C = C3 = MIDI 60.

In the **27 chord mode** (header switch) the rules change as described in "The 27 chord mode" below.

## The controls

Levels: Volume, Voice 1 (the wavy voice), Voice 2, Sustain, Chord (the organ). Tune the voice: Tuning, Brightness,
Vib. rate, Vib. depth, Decay tilt, Smear, Velocity, Plate oct. Play options: Held note (the note rings its own length or
holds while touched), Chord notes (3 notes or all), Quality (Normal 2x or High 4x oversampling). Chord hold keeps the chord
selected after you let go (the organ still stops).

Rhythm: ten rhythm buttons (Rock 1, Rock 2, Disco, Latin, Country, March, Tango, Blues, Swing, Waltz), Start / stop, Sync
start, Auto bass, Rhythm vol, Bass vol, Tempo, Follow host tempo. Start / stop is not saved with the project (a project never
opens with the drums running).

Dimmed on the panel, reserved in the control list: Keyboard and Transpose (later).

## The 27 chord mode

Labels as in "Labels used in the design notes" below; [V-schematic] = read by eye from the OM-27 service schematic.

| What | In the 27 mode |
|---|---|
| Plate | 12 bars (four octaves of three notes, no top root); the 13th bar is faint and does nothing. Loudness from the four output resistors, 33K / 24K / 18K / 10K, in groups of three bars. [V-schematic] |
| Chords | Nine roots, Eb Bb F C G D A E B, in three rows Major / Minor / 7th. Db, Ab, F# are faint and do nothing. A 7th button puts the 7th in the place of the 5th, so every chord has three notes (the "Chord notes" choice is dimmed). [V-schematic] |
| One type at a time | The manual does not say what two buttons together do. Here Shift-click does not add a row, and row keys held together give the 7th (then Minor). [I] |
| Chord memory | The Chord hold control. On: a chord press keeps the organ sounding after you let go, until Instant off (or Chord hold is switched off). Off: only while held. [V-manual] |
| Voice | One voice, the harp: Voice 1 and its vibrato are dimmed and silent; Voice 2 is labelled HARP. That the harp is the plain voice is [I]. |
| Rhythm | Six buttons, any two together: Rock, Waltz, Slow Rock, Latin, Fox Trot, Swing. [V-manual] Two share one clock and each loops at its own length (Rock with Waltz meets again every 48 steps); both sets of drums sound, the bass and the organ stabs follow the first rhythm. [I] |
| Not changed | The touch circuit's behaviour and the Auto Bass Chord switch: the drawing and the manual do not settle them, so they behave as in the 84 mode. |

The six patterns are original (plain text in `engine/include/harmoniqhord/RhythmPatterns.h`), like the ten of the 84 mode.

## The rhythm patterns

No document gives the original's step patterns (they sit in a closed ROM), so all ten are **original**, written as plain
text step grids in `engine/include/harmoniqhord/RhythmPatterns.h` from general style conventions. Each pattern has a row per
drum (BD, SD, HH, CL, CY), a bass row and an organ-stab row, one character per sixteenth note. Changing a pattern is a text
edit in that one file. The drums are original sounds made from noise and sine pulses (the circuit has noise through a gate
for the hats, cymbal and snare and pulse generators for the bass drum, claves and snare); the bass is a soft square wave.

## The plate bars' loudness

The four resistor groups in the OM-84 schematic (33K, 24K, 18K, 10K, in groups of 4, 3, 3 and 3 bars) sit in each gate's
output and set its loudness: the low bars are quieter, the high bars louder, about 10 dB from bar 1 to bar 13. The decay
parts are the same in every gate, so the bars decay alike (Decay tilt 0). The overall level of a strum is kept as before.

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
