# Changelog

## 0.2.0: milestone 2 (built; not yet tested in Logic)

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

## 0.1.0: milestone 1 (built; not yet tested in Logic)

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
