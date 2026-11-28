# Changelog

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
