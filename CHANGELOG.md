# Changelog

## 1.0.0: final layout (checked in Logic, 2026-11-28: looks much better; the plugin is finished)

- Layout only; no sound, control or saved-project changes from 0.7.0 (still 47 control ids).
- **Rhythm** spans the full width. Its buttons fill the left column; START / STOP and the three options share one row; its three
  knobs sit on the same columns as the right half of Tune the voice.
- **Bass sequencer knobs** are full size, in two even rows on the same columns: Vary and Seed on top, Prob, Gate and Accent under them.
- The five edit buttons are evenly spaced under the lanes; Sequenced bass lines up with the Root menu's right edge.
- The panel is the same size as 0.7.0, shown or hidden.
- Plugin-layer check: 373 checks; a picture of the panel with the section hidden was added to the build's pictures.

## 0.7.0: milestone 4, fourth slice: Chain, and a cleaner panel (tested in Logic on both Macs, 2026-11-28: works)

- **Chain works.** Switch CHAIN on (beside the pattern buttons) and the patterns play one after another by themselves. A new row under
  the lanes, also called CHAIN, has one cell per pattern (1 to 16): click a cell to give that pattern more bars (1x to 8x; "-" = left out),
  right-click or Shift-click to go back, drag to paint, double-click to leave it out. Each pattern plays that many bars (one bar = one
  go through the rhythm), then the next pattern with plays, and after the last it starts again from the first. The box next to the switch
  shows the order, for example 1·3·3·6. The pattern buttons still choose the pattern you are editing; the pattern that is playing has a
  blue outline in the CHAIN row. With nothing set (no plays anywhere) the chosen pattern simply plays.
  It works out which pattern plays from the bar number alone, so it stays in step with the host, loops and jumps, and plays the same
  every time. The Cond lane keeps counting bars across the chain.
- The chain (on or off and the 16 plays) is saved with the project but is not a control, so it cannot be automated. A project from
  before 0.7.0 opens with the chain off.
- **Taken off the panel for good:** Swing, Loop and Roll (they were only drawn, never built) and the dimmed Keyboard section (Key vol,
  Octave, Transpose; it never did anything). The three Keyboard controls' ids stay in the control list, unused, so saved projects keep
  loading; they just have no knob. The section's title no longer says "dimmed parts later".
- **Easier to read:** the lane cells are about a third taller with larger text. The section is 48 units taller, and the edit buttons
  sit under the new CHAIN row.
- No new controls; the 47 ids are unchanged. Hidden panel (BASS SEQ off): the controls sit where they sat in 0.3.0, except that the empty
  Keyboard frame is gone.
- Engine self-test: 1497 checks. Plugin-layer check: 369 checks (run locally and in CI).
- Tested: M4 Mac mini: chain order, walk, outline, off, larger cells, save and reopen all pass. Intel Mac: CPU about 10% or less.

## 0.6.0: milestone 4, third slice: Ratch, Oct and Cond lanes, edit buttons (tested in Logic on both Macs, 2026-11-28: works)

- **Three new lanes** under the four from 0.5.0, in the mock-up's order (Pitch, Prob, **Ratch**, Gate, Accent, **Oct**, **Cond**).
  Click a cell to step it to its next value (right-click or Shift-click: the one before); drag sideways to paint that value
  across cells; double-click puts a cell back.
  - **Ratch**: 1 to 4 hits in the step, evenly spaced; each hit is as long as the Gate says (never longer than its own slot).
    Stop, or Auto bass off, in the middle of a step stops the rest of its hits.
  - **Oct**: -2 to +2 octaves. A note that would leave the bass range is brought back inside it, keeping its pitch class.
  - **Cond**: -, 1:2, 2:2, 1:3, 2:3, 3:3, 1:4, 2:4, 3:4, 4:4, !1. A pass is one go through the rhythm's own bar (counted from the
    bar the host is on), so "1:2" plays every other bar. It is decided from the step count alone, so it is the same on every
    play and stays locked to the host.
- **Edit buttons** (Reverse, Inverse, Transpose, Mutate) act once, on the pattern that is chosen, for good. **Undo** takes back
  the last one. Reverse flips the steps the rhythm uses, in every lane. Inverse turns Pitch upside down inside its own range
  and the octaves round. Transpose moves every Pitch up one note of the chord's (or scale's) notes, round at the top. Mutate
  gives about 60% of the notes a new pitch and about 25% of the gates a new length or an on / off, differently each time.
- **No new controls.** The lanes are saved with the project (a new saved form with seven lanes; a project from 0.5.0 opens with
  its four lanes kept and the new ones at their starting values: one hit, no shift, every pass). The 47 control ids and the
  hidden-panel layout are unchanged. With the new lanes at their starting values the bass is exactly the 0.5.0 bass.
- Still dimmed artwork: Chain, Swing, Loop, Roll.
- Engine self-test: 1479 checks (52 new).
- Tested: M4 Mac mini (Logic 11.2.2) and Intel Mac (Logic 10.7.8): Ratch, Oct, Cond, Mutate / Undo, Reverse, Transpose, save and reopen all as described. Intel CPU under 10%. Feedback: the cells are small and hard to see while editing.

## 0.5.0: milestone 4, second slice: the step lanes of the Bass sequencer (tested in Logic on both Macs, 2026-11-28: works)

- **Sequenced bass** (new switch beside the pattern buttons). Off (the default) the bass is exactly the 0.4.0 bass. On, the auto
  bass plays from four step lanes instead of the rhythm's own bass text: **Pitch, Prob, Gate, Accent**, 16 steps each,
  values 0 to 100. Press a cell and move up or down to set its height; drag sideways to paint across cells; double-click a
  cell to put it back. Steps beyond the rhythm's bar length (12 or 8) are drawn fainter; the step the bass is on is outlined.
- **16 patterns** (buttons 1 to 16): each has its own four lanes. The pattern button chosen is the pattern that plays (a control,
  so it can be automated); the lane values are saved with the project but are not controls. The four starting shapes repeat
  four times.
- **Pitch** picks from the chord's notes over two octaves (the root at 0, the octave at 50, two octaves up at 100); with Notes =
  Chord + scale it picks from the scale's notes. **Root** (new menu) sets the scale's root in scale mode (Follows chord by
  default); in Chord only mode the bass always follows the chord. **Prob** lane x **Prob** knob = the chance a step plays
  (decided by the Seed and the step count, so it is the same on every play). **Gate** lane x **Gate** knob = note length (a
  fraction of two steps, kept between 0.1 and 4 steps). **Accent** lane x **Accent** knob = how much louder an accented step is.
- Direction, Vary, Notes, Scale and Seed work on top of the lanes. Added notes (Vary) are one step long and plain.
- **Six new controls** at the end of the list (the 41 old ids unchanged; version 3): `bassSeqOn`, `bassRoot`, `bassPattern`,
  `bassProb`, `bassGate`, `bassAccent`. An older project opens with Sequenced bass off, Prob 100%, Gate and Accent at centre and the starting patterns.
- Still dimmed artwork: Chain, Ratchet / Octave / Condition lanes, Reverse / Inverse / Transpose / Mutate, Swing, Loop, Roll.
- Hidden panel (BASS SEQ off): unchanged from 0.3.0.
- Tested: M4 Mac mini (Logic 11.2.2) and Intel Mac (Logic 10.7.8): lanes, pattern buttons, Prob, Gate, Root, hide and show, save and reopen all as described. Intel CPU: one instance under 10%.
- Engine self-test and plugin-layer check: both pass (see the CI run). New goldens `check/golden/layout-0.5.0.txt` (47 controls)
  and `params-3.txt`, written by hand.

## 0.4.0: milestone 4, first slice: the Bass sequencer section (tested in Logic on both Macs, 2026-11-27: works)

- **New BASS SEQ switch** in the header shows or hides a new section above Rhythm. Shown (the default for a new instance),
  the panel is 271 units taller and Rhythm and Keyboard sit lower. Hidden, the panel and every control sit exactly where
  they sat in 0.3.0. The choice is saved with the project (not a control).
- **Five new controls** (the 36 old ids are unchanged; these are added at the end as version 2): Bass vary (`bassVary`),
  Bass direction (`bassDirection`: Forward, Pendulum, Drunk walk, Random no-repeat, Chance mix), Bass scale (`bassScale`:
  28 scales), Bass notes (`bassNotes`: Chord only, Chord + scale = passing notes), Bass seed (`bassSeed`, 0 to 999).
- **Defaults reproduce the 0.3.0 bass exactly** (Forward, Vary 0, Chord only). The new controls act on the auto bass
  (Auto bass on, rhythm running). The bass line is a pure function of the step count, so it is the same on every play and
  locked to the host when Host tempo is on. Drums are untouched.
- **Everything else in the mock-up is drawn dimmed** (pattern buttons, chain, sequenced bass, root, step lanes, branch
  buttons, Prob, Gate, Swing, Accent, Loop, Roll): artwork only, no control under it, labelled "dimmed parts later".
- Tested: window and BASS SEQ switch, bass with Auto bass, Direction, Notes / Scale / Vary / Seed, hide and show, state saved
  with the project: all as described on both Macs. Intel CPU: one instance 5% or less.
- Engine self-test: 1402 checks. Plugin-layer check: 276 checks. New golden `check/golden/layout-0.4.0.txt` (41 controls)
  and `params-2.txt`.

## 0.3.0: milestone 3, the 27 chord mode (tested in Logic on both Macs, 2026-11-27: works)

- **"27 chord" is live** (the header switch; the "M3" tag is gone). Changing mode fades everything out in 5 ms first.
- **Plate**: 12 bars instead of 13; the top bar is drawn faint and does nothing (MIDI C4 too). Loudness from the OM-27
  schematic's four output resistors (33K, 24K, 18K, 10K) in groups of three bars. [V-schematic]
- **Chords**: nine roots (Eb Bb F C G D A E B) x Major / Minor / 7th = 27 buttons; Db, Ab and F# are drawn faint and do
  nothing (MIDI root keys too). One type at a time: Shift-click does not add a row; row keys held together give the 7th (then
  Minor). A chord is always three notes (the "Chord notes" choice is dimmed). [V-schematic, one-type rule I]
- **Chord memory** (the Chord hold control): a chord press latches the organ, so it keeps sounding after you let go, until
  Instant off, or until Chord hold is switched off. With Chord hold off the chord sounds only while held. [V-manual]
- **One voice**: Voice 1 and its vibrato are dimmed and silent; Voice 2 is labelled HARP. [V-manual: "harp"; the harp being
  the plain voice is I]
- **Six rhythms, any two together**: Rock, Waltz, Slow Rock, Latin, Fox Trot, Swing (original patterns, plain text data in
  `RhythmPatterns.h`). Click a button to add it as the second rhythm; click a lit one to lift it; one always stays on.
  Two rhythms share one clock and each loops at its own length (Rock with Waltz meets again every 48 steps); both sets of
  drums sound, the bass and organ stabs follow the first. A host lock works over the whole cycle. [V-manual: six, any two;
  the way two are combined is I]
- **Unchanged on purpose**: the touch circuit's behaviour (the OM-27 drawing shows a different circuit around the gates, but
  its effect cannot be read from the scan) and what the Auto Bass Chord switch does (the manual's wording is unclear): both
  stay as in the 84 mode.
- No control was added: the 36 ids, order, ranges and menus are exactly those of 0.1.0 (`check/golden`).
- Engine self-test: 1334 checks. Plugin-layer check: 250 checks.

## 0.2.0: milestone 2 (tested in Logic on both Macs: works)

- **Rhythm section is live**: ten rhythm buttons, Start / stop, Sync start (waits for the next chord press), Auto bass
  (follows the chord: root, third, fifth, sixth, octave), Rhythm vol, Bass vol, Tempo, Follow host tempo. The "M2" tag is gone.
- **Patterns** are original and written as plain text data (`engine/include/harmoniqhord/RhythmPatterns.h`): one row per
  drum, a bass row, an organ-stab row; Waltz is 3/4, March 2/4, Blues and Swing have a shuffle. With the rhythm running the
  organ plays the stabs instead of a held block.
- **Drums** (BD, SD, HH, CL, CY) from noise and sine pulses, **bass** a soft square; both join the oversampled path before the
  limiter (no extra non-linear stage). Instant off fades them too.
- **Tempo and host**: the Tempo knob, or the host's tempo (shown on the panel as "HOST nnn"); when the host is playing the
  rhythm is locked to its beats and follows loops and jumps; free running when the host is stopped or in the Standalone.
- **Plate bars' loudness** from the schematic's four resistor groups: low bars quieter, high bars louder, about 10 dB from bar
  1 to 13, overall strum level unchanged; decay stays equal across the bars. Voice 1 is unchanged (see the hand-off note).
- Start / stop is not saved with a project (a project never opens with the drums running).
- The output limiter's ceiling is 0.96 instead of 1.0, so the decimator's overshoot cannot pass full scale.
- No control was added: the 36 ids, order, ranges and menus are exactly those of 0.1.0.

## 0.1.0: milestone 1 (tested in Logic on both Macs: works)

- **Strum voice**: 13 gates (the touch plate), two voices (Voice 1 with vibrato, Voice 2 plain), Sustain, Decay tilt,
  Plate smear, Held note, Velocity, Brightness, Tuning, Plate octave. Band-limited squares, a soft limiter, everything
  oversampled 2x (Normal) or 4x (High); quality changes cross-fade.
- **Chords**: 36 buttons (12 roots in circle-of-fifths order x Major / Minor / 7th), the seven chord types, "3 notes" or
  "All chord notes", the organ (Chord volume) while a button or chord key is down, Chord hold, Instant off.
- **Playing**: the mouse strum plate (drag over the bars, every bar entered fires once), the chord buttons (Shift-click
  adds a row), and MIDI: C3 to C4 strum, C1 to B1 chord root, C2 / D2 / E2 row keys, F2 / CC 123 Instant off.
- **OM-84 mode** only; "27 chord" is shown dimmed (arrives in milestone 3).
- **The panel**: 880 x 660 at 100%, Zoom 75% to 200%, the Anamnesis "gold sections" look. Rhythm (milestone 2) and
  Keyboard (later) are dimmed and tagged.
- **All 36 controls are reserved from this first build** (ids fixed, listed in `check/golden/layout-0.1.0.txt` and
  `check/golden/params-1.txt`). The ones for later milestones exist and are saved, but do nothing yet.
- Engine self-test: 948 checks. Plugin-layer check: 176 checks (control list, saved projects, MIDI and panel events,
  title fit at every zoom in the drawn pixels, text audit, drawing cost, heavy automation, CPU).
