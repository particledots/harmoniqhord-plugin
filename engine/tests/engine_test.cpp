// Self-test of the HarmoniQhord engine. Plain C++, runs headless (no JUCE, no sound card).
//
//   1. Chord table: all 84 button combinations (12 roots x 7 types) give the table of the design brief, in both
//      "Chord notes" settings; the button order and the root names.
//   2. Plate mapping: the pitch of every gate for every root, the notes rule as data, and the pitch that actually
//      comes out of the engine for every gate (measured).
//   3. Decay: the time constant rises with Sustain, Decay tilt scales it as stated, both Held note modes behave,
//      a retrigger rises from where the level is (no restart from zero).
//   4. Chord state: a closed chord (Chord hold off, nothing held) does not sound the plate; the organ sounds only
//      while a chord is held; Instant off fades everything in 5 ms and the instrument plays again afterwards.
//   5. Fuzz: 60 s of random parameter jumps, random notes, random chords and Instant off: no NaN, no infinity, bounded.
//   6. Click check: fast automation of every continuous control stays as smooth as the steady sound.
//   7. Aliasing: the top note with Brightness at 1, both qualities.
//   8. Quality change cross-fades without a click; both qualities have the same pitch and level.
//   9. Every sample rate of Logic gives a finite, bounded sound.
//  10. CPU speed (reported).
//  11. Frozen ids: the control id list equals check/golden/params-1.txt.
//  12. Plate loudness (milestone 2): the four resistor groups set each bar's level (about 10 dB end to end), decay stays equal.
//  13. Rhythm (milestone 2): the ten patterns as data, the step clock (tempo, shuffle, pattern changes, start and stop), the lock
//      to a host's position (alignment, loop jumps, host stop), Sync start, the auto bass, the organ stabs, and the sound that
//      comes out (finite, bounded, silent after stop, Instant off, volumes).
//  14. The 27-chord mode (milestone 3): the six rhythms as data, nine roots and three types, 12 bars with the 13th silent, the
//      measured pitch of every bar, one voice, chord memory that latches the organ, the fade when the mode changes, two
//      rhythms together (the common cycle, bass from the first, a host lock over the cycle), and the 60 s fuzz with mode flips.
//  15. The bass sequencer, first slice (milestone 4): the 28 scales as data, the five play orders, the plain bass is note for note
//      the milestone 3 bass, Vary (nested, never the first slot of a bar, chord notes or scale notes, seeded), the drums untouched,
//      the bass read from the step count (free-running, locked to a host, after a loop and a jump), and a fuzz.

#include "harmoniqhord/BassLine.h"
#include "harmoniqhord/Chords.h"
#include "harmoniqhord/Engine.h"
#include "harmoniqhord/ParamIds.h"
#include "harmoniqhord/Params.h"
#include "harmoniqhord/Scales.h"

#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <fstream>
#include <functional>
#include <random>
#include <string>
#include <vector>

using namespace hqh;

static int checks = 0, failures = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static constexpr double kPi = 3.14159265358979323846;

// ------------------------------------------------------------------------------------------------ helpers

struct Rig
{
    Engine e;
    double fs;
    Params p;
    explicit Rig (double sr = 48000.0, int quality = QualityNormal) : fs (sr)
    {
        p.quality = quality;
        e.setParams (p);
        e.prepare (sr);
        e.setChord (0, RowMajor);
        e.setChordState (false, true);
        e.setParams (p);
        e.snapSmoothers();
    }
    void set (const Params& np, bool snap = true) { p = np; e.setParams (p); if (snap) e.snapSmoothers(); }
    std::vector<float> run (double seconds, int block = 256)
    {
        const long total = (long) (seconds * fs);
        std::vector<float> out ((size_t) total);
        long done = 0;
        while (done < total)
        {
            const int n = (int) std::min<long> (block, total - done);
            e.process (out.data() + done, n);
            done += n;
        }
        return out;
    }
};

// A clean, steady test voice: Voice 2 only, no smear, full strike, long ring.
static Params cleanVoice()
{
    Params p;
    p.voice1 = 0.0f; p.voice2 = 1.0f; p.volume = 0.7f; p.brightness = 1.0f;
    p.smear = 0.0f; p.velocity = 0.0f; p.sustain = 1.0f; p.heldNote = HeldHolds;
    return p;
}

static double estimateHz (const std::vector<float>& v, double fs, size_t from, size_t to)
{
    // rising zero crossings with linear interpolation
    double first = -1.0, last = -1.0;
    int count = 0;
    for (size_t i = from + 1; i < to && i < v.size(); ++i)
        if (v[i - 1] < 0.0f && v[i] >= 0.0f)
        {
            const double t = (double) (i - 1) + (double) (-v[i - 1]) / (double) (v[i] - v[i - 1]);
            if (count == 0) first = t;
            last = t;
            ++count;
        }
    if (count < 3) return 0.0;
    return (count - 1) * fs / (last - first);
}

static double rms (const std::vector<float>& v, size_t a, size_t b)
{
    b = std::min (b, v.size());
    double s = 0.0;
    for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
    return b > a ? std::sqrt (s / (double) (b - a)) : 0.0;
}

static double peakAbs (const std::vector<float>& v, size_t a = 0, size_t b = (size_t) -1)
{
    b = std::min (b, v.size());
    double m = 0.0;
    for (size_t i = a; i < b; ++i) m = std::max (m, (double) std::fabs (v[i]));
    return m;
}

static double maxStep (const std::vector<float>& v, size_t from = 1, size_t to = (size_t) -1)
{
    to = std::min (to, v.size());
    double m = 0.0;
    for (size_t i = std::max<size_t> (from, 1); i < to; ++i) m = std::max (m, (double) std::fabs (v[i] - v[i - 1]));
    return m;
}

static bool allFinite (const std::vector<float>& v)
{
    for (float x : v) if (! std::isfinite (x)) return false;
    return true;
}

static double cents (double a, double b) { return 1200.0 * std::log2 (a / b); }

// ------------------------------------------------------------------------------------------------ 1. chord table

static void testChordTable()
{
    // The table of the design brief, written out a second time here, as data.
    struct Row { int rows; const char* suffix; int three[3]; int nAll; int all[4]; };
    const Row table[] = {
        { 1, "",     { 0, 4, 7 },  3, { 0, 4, 7 } },
        { 2, "m",    { 0, 3, 7 },  3, { 0, 3, 7 } },
        { 4, "7",    { 0, 4, 10 }, 4, { 0, 4, 7, 10 } },
        { 5, "maj7", { 0, 4, 11 }, 4, { 0, 4, 7, 11 } },
        { 6, "m7",   { 0, 3, 10 }, 4, { 0, 3, 7, 10 } },
        { 3, "dim",  { 0, 3, 6 },  3, { 0, 3, 6 } },
        { 7, "aug",  { 0, 4, 8 },  3, { 0, 4, 8 } },
    };
    int combos = 0;
    for (int root = 0; root < 12; ++root)
        for (const auto& t : table)
        {
            ++combos;
            int iv[4];
            const int n3 = chordIntervals (t.rows, false, iv);
            bool ok3 = n3 == 3;
            for (int i = 0; i < 3 && ok3; ++i) ok3 = iv[i] == t.three[i];
            const int nA = chordIntervals (t.rows, true, iv);
            bool okA = nA == t.nAll;
            for (int i = 0; i < nA && okA; ++i) okA = iv[i] == t.all[i];
            CHECK (ok3 && okA, "chord root %d rows %d", root, t.rows);
            CHECK (std::string (chordShape (t.rows).suffix) == t.suffix, "suffix of rows %d", t.rows);
        }
    CHECK (combos == 84, "%d chords (84 expected)", combos);
    CHECK (normaliseRows (0) == RowMajor && normaliseRows (8) == RowMajor, "no row = major");
    CHECK (std::string (chordShape (0).suffix).empty(), "rows 0 reads as major");

    // The button order: circle of fifths from Db [V]
    const char* order[12] = { "Db", "Ab", "Eb", "Bb", "F", "C", "G", "D", "A", "E", "B", "F#" };
    for (int i = 0; i < 12; ++i)
        CHECK (std::string (kRootNames[kButtonRoots[i]]) == order[i], "button %d is %s", i, order[i]);
    std::printf ("chord table: %d chords (12 roots x 7 types), both note settings, button order\n", combos);
}

// ------------------------------------------------------------------------------------------------ 2. plate mapping

static void testPlateMapping()
{
    // The rule as data: C major, 3 notes, four octaves of three notes and the top root.
    const int cMajor[13] = { 48, 52, 55, 60, 64, 67, 72, 76, 79, 84, 88, 91, 96 };
    for (int k = 0; k < 13; ++k)
        CHECK (gateMidi (0, RowMajor, false, 0, k) == cMajor[k], "C major gate %d = %d", k, gateMidi (0, RowMajor, false, 0, k));
    const int c7all[13] = { 48, 52, 55, 58, 60, 64, 67, 70, 72, 76, 79, 82, 84 };    // 4 notes: four per octave
    for (int k = 0; k < 13; ++k)
        CHECK (gateMidi (0, RowSeventh, true, 0, k) == c7all[k], "C7 all notes gate %d", k);
    CHECK (gateMidi (7, RowMinor, false, 1, 12) == 48 + 7 + 12 + 0 + 48, "G minor, plate +1 octave, top gate");

    // Measured: the engine plays what the rule says, every gate, several chords, both note settings.
    int measured = 0;
    double worst = 0.0;
    const int roots[] = { 0, 3, 6, 11 };
    const int rowsList[] = { RowMajor, RowMinor, RowSeventh, RowMajor | RowSeventh, RowMajor | RowMinor | RowSeventh };
    for (double sr : { 44100.0, 48000.0 })
        for (int root : roots)
            for (int rows : rowsList)
                for (int all = 0; all < 2; ++all)
                    for (int gate = 0; gate < 13; gate += (sr == 48000.0 ? 1 : 6))
                    {
                        Rig r (sr);
                        Params p = cleanVoice();
                        p.chordNotes = all ? ChordNotesAll : ChordNotesThree;
                        r.set (p);
                        r.e.setChord (root, rows);
                        r.e.gateOn (gate, 1.0f);
                        const auto y = r.run (0.30);
                        const double expect = midiToHz (gateMidi (root, rows, all != 0, 0, gate));
                        const double got = estimateHz (y, sr, (size_t) (0.08 * sr), y.size());
                        const double err = std::fabs (cents (got, expect));
                        worst = std::max (worst, err);
                        CHECK (got > 0.0 && err < 3.0, "root %d rows %d all %d gate %d: %.2f Hz, expected %.2f Hz (%.2f cents)", root, rows, all, gate, got, expect, err);
                        ++measured;
                    }
    std::printf ("plate mapping: %d gates measured, worst pitch error %.2f cents\n", measured, worst);

    // Plate octave moves the whole plate by whole octaves; Tuning moves it by cents
    {
        Rig r;
        Params p = cleanVoice();
        p.plateOctave = -2;
        r.set (p);
        r.e.gateOn (6, 1.0f);
        auto y = r.run (0.3);
        CHECK (std::fabs (cents (estimateHz (y, 48000, 4000, y.size()), midiToHz (gateMidi (0, 1, false, -2, 6)))) < 3.0, "Plate octave -2");
        Rig q;
        p = cleanVoice();
        p.tuneCents = 100.0f;
        q.set (p);
        q.e.gateOn (6, 1.0f);
        y = q.run (0.3);
        CHECK (std::fabs (cents (estimateHz (y, 48000, 4000, y.size()), midiToHz (gateMidi (0, 1, false, 0, 6)) * std::pow (2.0, 100.0 / 1200.0))) < 3.0, "Tuning +100 cents");
    }
}

// ------------------------------------------------------------------------------------------------ 3. decay

// The decay time constant of one gate, measured from the engine's own output (RMS of two windows).
static double measureTau (const Params& pIn, int gate, double fs = 48000.0)
{
    Rig r (fs);
    Params p = pIn;
    p.heldNote = HeldRings;
    p.voice1 = 0.0f; p.voice2 = 1.0f; p.brightness = 1.0f; p.smear = 0.0f; p.velocity = 0.0f;
    r.set (p);
    r.e.gateOn (gate, 1.0f);
    r.e.gateOff (gate);
    const auto y = r.run (6.0);
    const double t1 = 0.08, t2 = std::min (4.0, 0.08 + 0.6 * decaySeconds (p.sustain, p.decayTilt, gateGroup (gate)));
    const double w = 0.04;
    const double a = rms (y, (size_t) ((t1 - w / 2) * fs), (size_t) ((t1 + w / 2) * fs));
    const double b = rms (y, (size_t) ((t2 - w / 2) * fs), (size_t) ((t2 + w / 2) * fs));
    if (b <= 0.0 || a <= b) return 0.0;
    return (t2 - t1) / std::log (a / b);
}

static void testDecay()
{
    // Sustain: monotonic, and the two ends are the constants in Params.h
    double prev = 0.0;
    for (float s : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        Params p; p.sustain = s;
        const double tau = measureTau (p, 3);          // group 1
        const double want = decaySeconds (s, 0.0f, 1);
        CHECK (tau > prev, "Sustain %.2f: time constant %.3f s rises (previous %.3f)", s, tau, prev);
        CHECK (std::fabs (tau / want - 1.0) < 0.06, "Sustain %.2f: measured %.3f s, wanted %.3f s", s, tau, want);
        prev = tau;
    }
    // Decay tilt: a power of two per octave group
    {
        Params p; p.sustain = 0.4f; p.decayTilt = 1.0f;
        const double t0 = measureTau (p, 0), t3 = measureTau (p, 9);    // group 0 and group 3
        std::printf ("decay tilt +1: group 0 %.3f s, group 3 %.3f s (ratio %.2f, expected 8)\n", t0, t3, t3 / t0);
        CHECK (std::fabs (t3 / t0 / 8.0 - 1.0) < 0.10, "tilt +1: ratio %.2f", t3 / t0);
        p.decayTilt = -1.0f;
        const double u0 = measureTau (p, 0), u3 = measureTau (p, 9);
        CHECK (std::fabs (u0 / u3 / 8.0 - 1.0) < 0.10, "tilt -1: ratio %.2f", u0 / u3);
        p.decayTilt = 0.0f;
        const double v0 = measureTau (p, 0), v3 = measureTau (p, 9);
        CHECK (std::fabs (v0 / v3 - 1.0) < 0.06, "tilt 0: all four octaves equal (%.3f, %.3f)", v0, v3);
    }
    // Held note: "Rings its own length" ignores the release; "Holds while touched" keeps the level until it lets go
    {
        Rig r;
        Params p = cleanVoice();
        p.sustain = 0.0f;                  // fast decay (0.12 s)
        p.heldNote = HeldRings;
        r.set (p);
        r.e.gateOn (4, 1.0f);
        auto y = r.run (0.5);
        const double ringsHeld = rms (y, (size_t) (0.4 * 48000), (size_t) (0.5 * 48000));
        Rig q;
        p.heldNote = HeldHolds;
        q.set (p);
        q.e.gateOn (4, 1.0f);
        y = q.run (0.5);
        const double holdsHeld = rms (y, (size_t) (0.4 * 48000), (size_t) (0.5 * 48000));
        q.e.gateOff (4);
        auto z = q.run (0.8);
        const double afterRelease = rms (z, (size_t) (0.6 * 48000), (size_t) (0.7 * 48000));
        CHECK (ringsHeld < 0.15 * holdsHeld, "touch held: rings mode has decayed (%.4f) while holds mode keeps its level (%.4f)", ringsHeld, holdsHeld);
        CHECK (holdsHeld > 0.05, "holds mode level %.4f", holdsHeld);
        CHECK (afterRelease < 0.05 * holdsHeld, "holds mode decays after the release (%.5f)", afterRelease);

        // Rings mode: releasing the touch changes nothing at all
        Rig a, b;
        p.heldNote = HeldRings;
        a.set (p); b.set (p);
        a.e.gateOn (4, 1.0f); b.e.gateOn (4, 1.0f);
        a.run (0.05); b.run (0.05);
        b.e.gateOff (4);
        const auto yb = b.run (0.05);
        const auto ya2 = a.run (0.05);
        double diff = 0.0;
        for (size_t i = 0; i < ya2.size(); ++i) diff = std::max (diff, (double) std::fabs (ya2[i] - yb[i]));
        CHECK (diff == 0.0, "rings mode: gateOff changes nothing (difference %.9f)", diff);
    }
    // A retrigger rises from where the level is, never from zero
    {
        Rig r;
        Params p = cleanVoice();
        p.heldNote = HeldRings; p.sustain = 0.6f;
        r.set (p);
        r.e.gateOn (5, 1.0f);
        r.run (0.4);
        const float before = r.e.gateLevel (5);
        r.e.gateOn (5, 1.0f);
        r.run (0.0005);
        const float after = r.e.gateLevel (5);
        CHECK (before > 0.05f && before < 0.9f, "level before the retrigger %.3f", before);
        CHECK (after >= before, "retrigger rises from %.3f (now %.3f), no restart from zero", before, after);
        r.run (0.01);
        CHECK (r.e.gateLevel (5) > 0.97f, "and reaches full level (%.3f)", r.e.gateLevel (5));
    }
    // Smear: the neighbours open with a fraction of the level
    {
        Rig r;
        Params p = cleanVoice();
        p.smear = 0.4f; p.heldNote = HeldRings;
        r.set (p);
        r.e.gateOn (6, 1.0f);
        r.run (0.02);
        CHECK (std::fabs (r.e.gateLevel (5) - 0.4f * r.e.gateLevel (6)) < 0.03f && r.e.gateLevel (5) > 0.2f, "smear opens the lower neighbour (%.2f of %.2f)", r.e.gateLevel (5), r.e.gateLevel (6));
        CHECK (r.e.gateLevel (7) > 0.2f && r.e.gateLevel (4) == 0.0f && r.e.gateLevel (8) == 0.0f, "and the upper one, nobody else");
        Rig e;
        e.set (p);
        e.e.gateOn (0, 1.0f); e.e.gateOn (12, 1.0f);
        e.run (0.02);
        CHECK (e.e.gateLevel (1) > 0.2f && e.e.gateLevel (11) > 0.2f, "smear at the two ends of the plate");
    }
    // Velocity: 0 = full level whatever the key does; 1 = follows the key
    {
        Rig a, b;
        Params p = cleanVoice();
        p.velocity = 0.0f; a.set (p);
        a.e.gateOn (3, 0.2f); a.run (0.02);
        p.velocity = 1.0f; b.set (p);
        b.e.gateOn (3, 0.2f); b.run (0.02);
        CHECK (a.e.gateLevel (3) > 0.97f && std::fabs (b.e.gateLevel (3) - 0.2f) < 0.02f, "velocity amount: %.2f and %.2f", a.e.gateLevel (3), b.e.gateLevel (3));
    }
}

// ------------------------------------------------------------------------------------------------ 4. chord state

static void testChordState()
{
    // Plate closed: nothing sounds (Chord hold off and no chord held)
    {
        Rig r;
        r.e.setChordState (false, false);
        r.e.gateOn (4, 1.0f);
        const auto y = r.run (0.2);
        CHECK (peakAbs (y) == 0.0, "no chord held and Chord hold off: the plate is silent");
        r.e.setChordState (true, true);
        r.e.gateOn (4, 1.0f);
        CHECK (peakAbs (r.run (0.1)) > 0.01, "a chord is held: the plate sounds");
    }
    // Organ: sounds while held, not after release; pitch = the chord's tones
    {
        Rig r;
        Params p;
        p.voice1 = 0.0f; p.voice2 = 0.0f; p.chordVolume = 1.0f; p.brightness = 1.0f;
        r.set (p);
        r.e.setChordState (false, true);
        CHECK (peakAbs (r.run (0.2)) == 0.0, "organ silent while no chord is held");
        r.e.setChordState (true, true);
        auto y = r.run (0.3);
        const double held = rms (y, (size_t) (0.1 * 48000), y.size());
        CHECK (held > 0.05, "organ sounds while a chord is held (%.3f)", held);
        r.e.setChordState (false, true);
        y = r.run (0.3);
        const double gone = rms (y, (size_t) (0.2 * 48000), y.size());
        CHECK (gone < 0.001 * held, "organ stops after the release (%.7f against %.4f held)", gone, held);
        // an organ chord of one tone, tested through a single root: C major organ has C3 E3 G3 + octave: spectrum peak at C3
        Rig s;
        s.set (p);
        s.e.setChord (9, RowMinor);              // A minor
        s.e.setChordState (true, true);
        y = s.run (0.5);
        // Goertzel at the A3 fundamental (MIDI 57 = 48 + 9) must be far above a note that is not in the chord (Bb)
        auto goertzel = [&] (double hz)
        {
            double re = 0, im = 0;
            for (size_t i = 12000; i < y.size(); ++i) { const double a = 2 * kPi * hz * (double) i / 48000.0; re += y[i] * std::cos (a); im += y[i] * std::sin (a); }
            return std::sqrt (re * re + im * im);
        };
        const double a3 = goertzel (midiToHz (57)), c4 = goertzel (midiToHz (60)), e4 = goertzel (midiToHz (64)), bb = goertzel (midiToHz (58));
        CHECK (a3 > 10.0 * bb && c4 > 10.0 * bb && e4 > 10.0 * bb, "organ plays A minor: A %.1f C %.1f E %.1f, Bb %.2f", a3, c4, e4, bb);
    }
    // Instant off: silent in 5 ms (plus the filter's own 1 ms), no click, and the instrument plays again
    {
        Rig r;
        Params p;
        p.chordVolume = 1.0f;
        r.set (p);
        r.e.setChordState (true, true);
        for (int k = 0; k < 13; k += 2) r.e.gateOn (k, 1.0f);
        const auto before = r.run (0.3);
        const double stepBefore = maxStep (before, 2000);
        r.e.instantOff();
        const auto fade = r.run (0.02);
        const size_t quiet = (size_t) (0.0075 * 48000);
        CHECK (peakAbs (fade, quiet, fade.size()) < 1.0e-4, "Instant off: silent after 7.5 ms (peak %.6f)", peakAbs (fade, quiet, fade.size()));
        CHECK (maxStep (fade) < 1.3 * stepBefore + 1.0e-3, "Instant off without a click (step %.4f against %.4f)", maxStep (fade), stepBefore);
        CHECK (r.e.display().organ.load() == 0.0f, "the organ is closed");
        const auto still = r.run (0.2);
        CHECK (peakAbs (still) < 1.0e-6, "the organ stays quiet while the same button is still held (%.6f)", peakAbs (still));
        r.e.setChordState (false, true);
        r.e.setChordState (true, true);
        r.e.gateOn (4, 1.0f);
        CHECK (peakAbs (r.run (0.2)) > 0.01, "after Instant off the instrument plays again");
    }
}

// ------------------------------------------------------------------------------------------------ 5. fuzz

static Params randomParams (std::mt19937& g)
{
    auto u = [&] (float a, float b) { return std::uniform_real_distribution<float> (a, b) (g); };
    auto i = [&] (int a, int b) { return std::uniform_int_distribution<int> (a, b) (g); };
    Params p;
    p.volume = u (0, 1); p.tuneCents = u (-100, 100); p.voice1 = u (0, 1); p.voice2 = u (0, 1);
    p.sustain = u (0, 1); p.chordVolume = u (0, 1); p.velocity = u (0, 1); p.decayTilt = u (-1, 1);
    p.smear = u (0, 1); p.vibratoRate = u (1, 10); p.vibratoDepth = u (0, 1); p.brightness = u (0, 1);
    p.heldNote = i (0, 1); p.plateOctave = i (-2, 2); p.chordNotes = i (0, 1); p.quality = i (0, 1);
    p.rhythmVolume = u (0, 1); p.bassVolume = u (0, 1);
    return p;
}

static void testFuzz()
{
    for (double sr : { 44100.0, 96000.0 })
    {
        Rig r (sr);
        std::mt19937 g ((unsigned) sr);
        double peak = 0.0;
        bool finite = true;
        const long total = (long) (60.0 * sr);
        std::vector<float> buf (512);
        long done = 0;
        int events = 0;
        while (done < total)
        {
            const int n = std::uniform_int_distribution<int> (1, 512) (g);
            if (std::uniform_int_distribution<int> (0, 2) (g) == 0)
            {
                Params np = randomParams (g);
                np.mode27 = std::uniform_int_distribution<int> (0, 7) (g) == 0 ? 1 - r.p.mode27 : r.p.mode27;     // (flips now and then)
                r.set (np, false);
            }
            for (int k = 0, m = std::uniform_int_distribution<int> (0, 3) (g); k < m; ++k)
            {
                ++events;
                switch (std::uniform_int_distribution<int> (0, 9) (g))
                {
                    case 7: { RhythmSettings s; s.mode27 = r.p.mode27 != 0; s.pattern2 = std::uniform_int_distribution<int> (0, 8) (g) - 1;
                              s.pattern = std::uniform_int_distribution<int> (0, 12) (g) - 1; s.run = std::uniform_int_distribution<int> (0, 2) (g) != 0;
                              s.syncStart = std::uniform_int_distribution<int> (0, 3) (g) == 0; s.autoBass = std::uniform_int_distribution<int> (0, 1) (g) != 0;
                              s.bpm = std::uniform_real_distribution<double> (10.0, 500.0) (g); r.e.setRhythm (s); break; }
                    case 8: r.e.setHostTransport (std::uniform_int_distribution<int> (0, 1) (g) != 0, std::uniform_real_distribution<double> (-50.0, 5000.0) (g)); break;
                    case 9: r.e.chordPressed(); break;
                    case 0: case 1: r.e.gateOn (std::uniform_int_distribution<int> (0, 13) (g), std::uniform_real_distribution<float> (0, 1) (g)); break;
                    case 2: r.e.gateOff (std::uniform_int_distribution<int> (0, 12) (g)); break;
                    case 3: r.e.setChord (std::uniform_int_distribution<int> (0, 11) (g), std::uniform_int_distribution<int> (0, 7) (g)); break;
                    case 4: r.e.setChordState (std::uniform_int_distribution<int> (0, 1) (g) != 0, std::uniform_int_distribution<int> (0, 5) (g) != 0); break;
                    case 5: if (std::uniform_int_distribution<int> (0, 12) (g) == 0) r.e.instantOff(); break;
                    default: break;
                }
            }
            r.e.process (buf.data(), std::min<long> (n, total - done));
            for (int i = 0; i < n && done + i < total; ++i)
            {
                if (! std::isfinite (buf[(size_t) i])) finite = false;
                peak = std::max (peak, (double) std::fabs (buf[(size_t) i]));
            }
            done += n;
        }
        CHECK (finite && peak <= 1.0001, "60 s of random controls and notes at %.0f Hz (%d events): finite, peak %.3f", sr, events, peak);
        std::printf ("stability: 60 s fuzz at %.0f Hz, %d events, peak %.3f\n", sr, events, peak);
    }
}

// ------------------------------------------------------------------------------------------------ 6. click check

static void testClicks()
{
    auto scene = [] (Rig& r)
    {
        Params p;
        p.voice1 = 0.8f; p.voice2 = 0.8f; p.volume = 0.7f; p.brightness = 0.4f; p.smear = 0.0f; p.velocity = 0.0f;
        p.heldNote = HeldHolds; p.chordVolume = 0.8f; p.vibratoDepth = 0.8f;
        r.set (p);
        r.e.setChord (7, RowMajor | RowSeventh);
        r.e.setChordState (true, true);
        for (int k : { 0, 3, 5, 8, 10, 12 }) r.e.gateOn (k, 1.0f);
        r.run (0.5);
    };
    for (double sr : { 44100.0, 96000.0 })
    {
        Rig base (sr);
        scene (base);
        const auto steady = base.run (3.0);
        const double s0 = maxStep (steady, (size_t) sr);

        Rig r (sr);
        scene (r);
        std::mt19937 g (5);
        std::vector<float> out;
        const int slice = 32;
        for (long done = 0; done < (long) (4.0 * sr); done += slice)
        {
            Params p = randomParams (g);
            p.voice1 = std::uniform_real_distribution<float> (0.2f, 0.8f) (g);
            p.voice2 = std::uniform_real_distribution<float> (0.2f, 0.8f) (g);
            p.volume = std::uniform_real_distribution<float> (0.2f, 0.7f) (g);
            p.chordVolume = std::uniform_real_distribution<float> (0.2f, 0.8f) (g);
            p.vibratoDepth = std::uniform_real_distribution<float> (0.0f, 0.8f) (g);
            p.brightness = std::uniform_real_distribution<float> (0.3f, 0.4f) (g);
            p.heldNote = HeldHolds; p.smear = 0.0f; p.velocity = 0.0f; p.quality = QualityNormal; p.plateOctave = 0;
            r.e.setParams (p);
            std::vector<float> b ((size_t) slice);
            r.e.process (b.data(), slice);
            out.insert (out.end(), b.begin(), b.end());
        }
        const double s1 = maxStep (out, (size_t) sr / 4);
        std::printf ("click check %.0f Hz: steady sound largest step %.4f, with every control jumping every %d samples %.4f (ratio %.2f)\n", sr, s0, slice, s1, s1 / s0);
        CHECK (s1 < 1.35 * s0, "fast automation of every control: step %.4f against steady %.4f", s1, s0);
    }
}

// One control jumps from one end to the other: the step it makes must not be larger than the steady sound's own.
static void testJumps()
{
    struct Jump { const char* name; std::function<void (Params&, bool)> set; };
    const Jump jumps[] = {
        { "volume",        [] (Params& p, bool hi) { p.volume = hi ? 0.9f : 0.1f; } },
        { "tuning",        [] (Params& p, bool hi) { p.tuneCents = hi ? 100.0f : -100.0f; } },
        { "voice 1",       [] (Params& p, bool hi) { p.voice1 = hi ? 1.0f : 0.0f; } },
        { "voice 2",       [] (Params& p, bool hi) { p.voice2 = hi ? 1.0f : 0.0f; } },
        { "chord volume",  [] (Params& p, bool hi) { p.chordVolume = hi ? 1.0f : 0.0f; } },
        { "brightness",    [] (Params& p, bool hi) { p.brightness = hi ? 0.5f : 0.1f; } },
        { "vibrato depth", [] (Params& p, bool hi) { p.vibratoDepth = hi ? 1.0f : 0.0f; } },
        { "vibrato rate",  [] (Params& p, bool hi) { p.vibratoRate = hi ? 10.0f : 1.0f; } },
        { "sustain",       [] (Params& p, bool hi) { p.sustain = hi ? 1.0f : 0.0f; } },
        { "decay tilt",    [] (Params& p, bool hi) { p.decayTilt = hi ? 1.0f : -1.0f; } },
    };
    double worstRatio = 0.0;
    for (const auto& j : jumps)
        for (bool up : { true, false })
        {
            Params base;
            base.voice1 = 0.6f; base.voice2 = 0.6f; base.volume = 0.5f; base.brightness = 0.3f; base.chordVolume = 0.5f;
            base.smear = 0.0f; base.velocity = 0.0f; base.heldNote = HeldHolds; base.vibratoDepth = 0.5f; base.sustain = 0.9f;
            auto scene = [&] (Rig& r, const Params& p)
            {
                r.set (p);
                r.e.setChord (2, RowMajor);
                r.e.setChordState (true, true);
                for (int k : { 1, 4, 6, 9, 12 }) r.e.gateOn (k, 1.0f);
                r.run (0.4);
            };
            Params from = base, to = base;
            j.set (from, ! up); j.set (to, up);
            Rig a, b, c;
            scene (a, from); scene (b, to);
            const double sa = maxStep (a.run (0.4)), sb = maxStep (b.run (0.4));
            scene (c, from);
            c.e.setParams (to);
            const double sj = maxStep (c.run (0.2));
            const double ratio = sj / std::max (sa, sb);
            worstRatio = std::max (worstRatio, ratio);
            CHECK (ratio < 1.12, "%s jumps %s: largest step %.4f, steady sound's %.4f / %.4f", j.name, up ? "up" : "down", sj, sa, sb);
        }
    std::printf ("jump check: every control jumped from one end to the other, worst step %.2f x the steady sound's\n", worstRatio);
}

// ------------------------------------------------------------------------------------------------ 7. aliasing

static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * kPi / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1);
            for (size_t j = 0; j < len / 2; ++j)
            {
                const auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

// Energy between 20 Hz and 20 kHz that is not at a harmonic of the note, in dB below the note itself.
static double foldedDb (double sr, int quality, int gate, int root, int plateOct)
{
    Rig r (sr, quality);
    Params p = cleanVoice();
    p.plateOctave = plateOct;
    p.quality = quality;
    r.set (p);
    r.e.setChord (root, RowMajor);
    r.e.gateOn (gate, 1.0f);
    r.run (0.2);
    const auto y = r.run (0.5);
    const size_t n = 16384;
    std::vector<std::complex<double>> a (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double w = 0.35875 - 0.48829 * std::cos (2 * kPi * (double) i / (double) (n - 1)) + 0.14128 * std::cos (4 * kPi * (double) i / (double) (n - 1)) - 0.01168 * std::cos (6 * kPi * (double) i / (double) (n - 1));
        a[i] = (double) y[i] * w;
    }
    fft (a);
    const double f0 = midiToHz (gateMidi (root, RowMajor, false, plateOct, gate));
    const double binHz = sr / (double) n;
    double harmonic = 0.0, folded = 0.0;
    for (size_t k = (size_t) (20.0 / binHz); k < (size_t) (20000.0 / binHz) && k < n / 2; ++k)
    {
        const double f = (double) k * binHz;
        const double e = std::norm (a[k]);
        const double h = std::round (f / f0);
        const bool nearHarmonic = h >= 1.0 && std::fabs (f - h * f0) < 6.0 * binHz;
        (nearHarmonic ? harmonic : folded) += e;
    }
    return 10.0 * std::log10 (std::max (1.0e-30, folded) / std::max (1.0e-30, harmonic));
}

static void testAliasing()
{
    for (int quality : { QualityNormal, QualityHigh })
        for (double sr : { 44100.0, 48000.0 })
        {
            const double top = foldedDb (sr, quality, 12, 11, 0);          // B, top gate: MIDI 107, 3951 Hz
            const double high = foldedDb (sr, quality, 12, 11, 1);         // one octave up: 7902 Hz
            std::printf ("aliasing, %s, %.0f Hz: top note %.1f dB, an octave higher %.1f dB (energy off the harmonics, below the note)\n", quality ? "High 4x" : "Normal 2x", sr, top, high);
            CHECK (top < (quality ? -68.0 : -55.0), "%s %.0f Hz top note: %.1f dB", quality ? "High" : "Normal", sr, top);
            CHECK (high < (quality ? -55.0 : -42.0), "%s %.0f Hz an octave higher: %.1f dB", quality ? "High" : "Normal", sr, high);
        }
}

// ------------------------------------------------------------------------------------------------ 8. quality

static void testQuality()
{
    // same pitch and level in both qualities
    {
        Rig a (48000.0, QualityNormal), b (48000.0, QualityHigh);
        Params p = cleanVoice();
        a.set (p);
        p.quality = QualityHigh;
        b.set (p);
        a.e.gateOn (7, 1.0f); b.e.gateOn (7, 1.0f);
        const auto ya = a.run (0.5), yb = b.run (0.5);
        const double ra = rms (ya, 8000, ya.size()), rb = rms (yb, 8000, yb.size());
        CHECK (std::fabs (20.0 * std::log10 (ra / rb)) < 0.3, "Normal and High have the same level (%.4f, %.4f)", ra, rb);
        CHECK (std::fabs (cents (estimateHz (ya, 48000, 8000, ya.size()), estimateHz (yb, 48000, 8000, yb.size()))) < 1.0, "and the same pitch");
        CHECK (a.e.currentFactor() == 2 && b.e.currentFactor() == 4, "oversampling 2x and 4x");
    }
    // the switch while playing: cross-fade over 10 ms, no click
    {
        Rig r;
        Params p = cleanVoice();
        p.voice1 = 0.8f; p.brightness = 0.5f; p.heldNote = HeldHolds; p.quality = QualityNormal;
        r.set (p);
        r.e.setChordState (true, true);
        for (int k : { 1, 4, 7, 10 }) r.e.gateOn (k, 1.0f);
        r.run (0.3);
        const auto steady = r.run (0.5);
        const double s0 = maxStep (steady);
        double worst = 0.0;
        for (int round = 0; round < 6; ++round)
        {
            p.quality = (round % 2 == 0) ? QualityHigh : QualityNormal;
            r.e.setParams (p);
            auto y = r.run (0.05);
            worst = std::max (worst, maxStep (y));
            CHECK (! r.e.crossfading() && r.e.currentFactor() == (p.quality == QualityHigh ? 4 : 2), "round %d: switched to %dx", round, r.e.currentFactor());
        }
        std::printf ("quality switch: largest step %.4f against steady %.4f\n", worst, s0);
        CHECK (worst < 1.5 * s0, "quality switch without a click: %.4f against %.4f", worst, s0);
    }
}

// ------------------------------------------------------------------------------------------------ 9. rates

static void testRates()
{
    for (double sr : { 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (int quality : { 0, 1 })
        {
            Rig r (sr, quality);
            Params p;
            p.chordVolume = 1.0f; p.brightness = 1.0f;
            r.set (p);
            r.e.setChordState (true, true);
            for (int k = 0; k < 13; ++k) r.e.gateOn (k, 1.0f);
            const auto y = r.run (0.5, 333);
            CHECK (allFinite (y) && peakAbs (y) <= 1.0001 && peakAbs (y) > 0.1, "%.0f Hz quality %d: finite and bounded (peak %.3f)", sr, quality, peakAbs (y));
        }
}

// ------------------------------------------------------------------------------------------------ 10. CPU

static void testCpu()
{
    for (int quality : { QualityNormal, QualityHigh })
    {
        Rig r (48000.0, quality);
        Params p;
        p.chordVolume = 1.0f; p.sustain = 1.0f; p.heldNote = HeldHolds; p.vibratoDepth = 1.0f; p.smear = 0.5f;
        r.set (p);
        r.e.setChordState (true, true);
        for (int k = 0; k < 13; ++k) r.e.gateOn (k, 1.0f);       // all 13 gates held open, organ on
        r.run (0.2);
        const auto t0 = std::chrono::steady_clock::now();
        r.run (20.0, 512);
        const double pct = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 20.0 * 100.0;
        std::printf ("engine cpu, 13 gates + organ, %s, 48 kHz: %.2f%% of one core\n", quality ? "High 4x" : "Normal 2x", pct);
        CHECK (pct < (quality ? 12.0 : 6.0), "engine CPU %.2f%%", pct);
    }
}

// ------------------------------------------------------------------------------------------------ 11. frozen ids

static std::vector<std::string> readLines (const std::string& path)
{
    std::ifstream f (path);
    std::vector<std::string> v;
    for (std::string line; std::getline (f, line);)
    {
        while (! line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (! line.empty()) v.push_back (line);
    }
    return v;
}

static void testFrozenIds()
{
    const auto g1 = readLines (std::string (HQH_GOLDEN_DIR) + "/params-1.txt");
    const auto g2 = readLines (std::string (HQH_GOLDEN_DIR) + "/params-2.txt");
    CHECK (! g1.empty() && ! g2.empty(), "check/golden/params-1.txt and params-2.txt exist");
    CHECK ((int) g1.size() == kNumParamsV1, "%d ids in params-1.txt", (int) g1.size());
    CHECK ((int) g2.size() == kNumParamsV2, "%d ids in params-2.txt", (int) g2.size());
    const auto g3 = readLines (std::string (HQH_GOLDEN_DIR) + "/params-3.txt");
    CHECK ((int) g3.size() == kNumParams, "%d ids in params-3.txt", (int) g3.size());
    int same3 = 0;
    for (int i = 0; i < kNumParams && i < (int) g3.size(); ++i)
        if (g3[(size_t) i] == kParamIds[i]) ++same3; else std::printf ("id %d differs: golden %s, now %s\n", i, g3[(size_t) i].c_str(), kParamIds[i]);
    CHECK (same3 == kNumParams, "control ids: %d of %d identical to params-3.txt", same3, kNumParams);
    int same1 = 0, same2 = 0;
    for (int i = 0; i < kNumParamsV1 && i < (int) g1.size(); ++i)
    {
        if (g1[(size_t) i] == kParamIds[i]) ++same1;
        else std::printf ("id %d differs: golden %s, now %s\n", i, g1[(size_t) i].c_str(), kParamIds[i]);
    }
    for (int i = 0; i < kNumParamsV2 && i < (int) g2.size(); ++i)
    {
        if (g2[(size_t) i] == kParamIds[i]) ++same2;
        else std::printf ("id %d differs: golden %s, now %s\n", i, g2[(size_t) i].c_str(), kParamIds[i]);
    }
    CHECK (same1 == kNumParamsV1, "control ids: %d of %d of the first build are identical", same1, kNumParamsV1);
    CHECK (same2 == kNumParamsV2, "control ids: %d of %d identical to params-2.txt", same2, kNumParamsV2);
    std::printf ("control ids: %d of %d identical to check/golden/params-1.txt, %d of %d to params-2.txt\n", same1, kNumParamsV1, same2, kNumParamsV2);
}


// ------------------------------------------------------------------------------------------------ 12. plate loudness

static void testPlateLevels()
{
    float gain[kNumGates];
    gateGains (gain);
    // the table: 1/R, groups of 4, 3, 3, 3
    const double kOhm[4] = { 33.0, 24.0, 18.0, 10.0 };
    const int groupOf[13] = { 0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3 };
    for (int k = 0; k < kNumGates; ++k)
    {
        CHECK (levelGroup (k) == groupOf[k], "bar %d is in resistor group %d", k + 1, groupOf[k]);
        CHECK (std::fabs (gain[k] / gain[12] - 10.0 / kOhm[groupOf[k]]) < 1.0e-5, "bar %d gain is 10K / %.0fK of the top bar", k + 1, kOhm[groupOf[k]]);
    }
    double meanPower = 0.0;
    for (float g : gain) meanPower += (double) g * g;
    CHECK (std::fabs (meanPower / kNumGates - 1.0) < 1.0e-5, "mean power of the 13 bars stays one (%.5f)", meanPower / kNumGates);
    const double endToEnd = 20.0 * std::log10 ((double) gain[12] / gain[0]);
    CHECK (endToEnd > 9.5 && endToEnd < 11.0, "lowest to highest bar: %.2f dB", endToEnd);

    // Measured from the engine's own output: each bar alone, same strike, same everything else
    double rmsOf[13];
    for (int k = 0; k < kNumGates; ++k)
    {
        Rig r;
        r.set (cleanVoice());
        r.e.gateOn (k, 1.0f);
        const auto y = r.run (0.4);
        rmsOf[k] = rms (y, (size_t) (0.1 * 48000), y.size());
    }
    double worst = 0.0;
    for (int k = 0; k < kNumGates; ++k)
    {
        const double got = 20.0 * std::log10 (rmsOf[k] / rmsOf[12]), want = 20.0 * std::log10 ((double) gain[k] / gain[12]);
        worst = std::max (worst, std::fabs (got - want));
        CHECK (std::fabs (got - want) < 0.8, "bar %d: %.2f dB from the top bar, wanted %.2f dB", k + 1, got, want);
    }
    const double measuredEnds = 20.0 * std::log10 (rmsOf[12] / rmsOf[0]);
    CHECK (measuredEnds > 9.0 && measuredEnds < 11.5, "measured lowest to highest bar: %.2f dB", measuredEnds);
    std::printf("plate levels: bars 1 to 13 measured %.2f dB end to end (the resistor table says %.2f), worst bar off by %.2f dB\n", measuredEnds, endToEnd, worst);

    // Decay stays equal across the bars (Decay tilt 0): one bar from every resistor group
    {
        Params p; p.sustain = 0.4f; p.decayTilt = 0.0f;
        const double a = measureTau (p, 0), b = measureTau (p, 5), c = measureTau (p, 8), d = measureTau (p, 12);
        const double lo = std::min (std::min (a, b), std::min (c, d)), hi = std::max (std::max (a, b), std::max (c, d));
        CHECK (hi / lo < 1.06, "decay time constant is the same in every resistor group (%.3f %.3f %.3f %.3f s)", a, b, c, d);
    }
}

// ------------------------------------------------------------------------------------------------ 13. rhythm

struct Fire { long sample; int step; };

// Runs a bare Rhythm for `samples`, calling `hook` at the start of every `block` samples; records every step that fires.
static std::vector<Fire> runClock (Rhythm& r, long samples, long& t, const std::function<void (long)>& hook = {}, int block = 256)
{
    std::vector<Fire> v;
    long last = r.stats().stepsFired;
    for (long i = 0; i < samples; ++i, ++t)
    {
        if (hook && i % block == 0) hook (t);
        float d, b;
        r.tick (d, b);
        if (r.stats().stepsFired != last)
        {
            v.push_back ({ t, r.stats().lastStep });
            last = r.stats().stepsFired;
        }
    }
    return v;
}

static Rhythm makeRhythm (double fs = 48000.0)
{
    Rhythm r;
    r.prepare (fs);
    r.setChord (0, RowMajor, true);
    return r;
}

static RhythmSettings rs (int pattern, double bpm, bool run = true, bool sync = false, bool bass = false)
{
    RhythmSettings s;
    s.pattern = pattern; s.bpm = bpm; s.run = run; s.syncStart = sync; s.autoBass = bass;
    return s;
}

static void testRhythm()
{
    const double fs = 48000.0;

    // ---- the patterns as data
    {
        std::ifstream f (std::string (HQH_GOLDEN_DIR) + "/layout-0.1.0.txt");
        std::string line, names;
        while (std::getline (f, line))
            if (line.find (" rhythm84 ") != std::string::npos)
            {
                const auto k = line.find ("choices ");
                if (k != std::string::npos) names = line.substr (k + 8);
                while (! names.empty() && (names.back() == '\r' || names.back() == ' ')) names.pop_back();
            }
        std::string have;
        int badRows = 0, badChars = 0;
        for (int i = 0; i < kNumRhythms84; ++i)
        {
            const PatternDef& d = kPatterns84[i];
            have += (i ? ";" : "") + std::string (d.name);
            const char* rows[7] = { d.bd, d.sd, d.hh, d.cl, d.cy, d.bass, d.chord };
            for (int r = 0; r < 7; ++r)
            {
                if ((int) std::string (rows[r]).size() != d.steps) { ++badRows; std::printf ("  %s row %d has %d characters, %d steps\n", d.name, r, (int) std::string (rows[r]).size(), d.steps); }
                for (const char* c = rows[r]; *c; ++c)
                {
                    const bool drum = r < 5, bassRow = r == 5;
                    const bool ok = *c == '.' || (drum && (*c == 'o' || *c == 'x' || *c == 'X')) || (bassRow && std::string ("RTFSO").find (*c) != std::string::npos) || (! drum && ! bassRow && *c == 'x');
                    if (! ok) ++badChars;
                }
            }
            CHECK (d.steps == 8 || d.steps == 12 || d.steps == 16, "%s: %d steps", d.name, d.steps);
            CHECK (d.stabSteps >= 1 && d.bassSteps >= 1 && d.shuffle >= 0.0f && d.shuffle <= 1.0f, "%s: lengths and shuffle in range", d.name);
        }
        CHECK (badRows == 0 && badChars == 0, "every pattern row has one valid character per step (%d wrong lengths, %d wrong characters)", badRows, badChars);
        CHECK (names == have, "pattern names match the frozen Rhythm control: \"%s\" against \"%s\"", have.c_str(), names.c_str());
        CHECK (std::string (kPatterns84[9].name) == "Waltz" && kPatterns84[9].steps == 12 && std::string (kPatterns84[5].name) == "March" && kPatterns84[5].steps == 8, "Waltz is 3/4 and March is 2/4");
    }

    // ---- the clock, free running
    {
        Rhythm r = makeRhythm();
        long t = 0;
        r.setSettings (rs (0, 120.0));
        const auto v = runClock (r, (long) (4.0 * fs), t);
        CHECK (v.size() >= 31 && v.size() <= 33, "4 s at 120 bpm: %d steps (8 a second)", (int) v.size());
        CHECK (! v.empty() && v[0].step == 0 && v[0].sample <= 2, "starts on step 0 at once (sample %ld)", v.empty() ? -1 : v[0].sample);
        int wrong = 0, wrongStep = 0;
        for (size_t i = 1; i < v.size(); ++i)
        {
            if (std::labs (v[i].sample - v[i - 1].sample - 6000) > 2) ++wrong;
            if (v[i].step != (v[i - 1].step + 1) % 16) ++wrongStep;
        }
        CHECK (wrong == 0 && wrongStep == 0, "steps 6000 samples apart (a sixteenth at 120 bpm), in order (%d off, %d out of order)", wrong, wrongStep);
        // a tempo change: 90 bpm = 8000 samples a step
        r.setSettings (rs (0, 90.0));
        const auto w = runClock (r, (long) (3.0 * fs), t);
        int off = 0;
        for (size_t i = 1; i < w.size(); ++i) if (std::labs (w[i].sample - w[i - 1].sample - 8000) > 2) ++off;
        CHECK (w.size() >= 17 && off == 0, "90 bpm: steps 8000 samples apart (%d steps, %d off)", (int) w.size(), off);
        // a tempo change takes effect in the middle of a step without a repeat or a skip
        int skipped = 0;
        for (size_t i = 1; i < w.size(); ++i) if (w[i].step != (w[i - 1].step + 1) % 16) ++skipped;
        CHECK (skipped == 0, "no step repeated or skipped (%d)", skipped);
    }
    // bar lengths: 4/4 has 16 steps, Waltz 12, March 8
    for (int pat : { 0, 9, 5 })
    {
        Rhythm r = makeRhythm();
        long t = 0;
        r.setSettings (rs (pat, 150.0));
        const auto v = runClock (r, (long) (5.0 * fs), t);
        int maxStep = 0;
        for (const auto& f : v) maxStep = std::max (maxStep, f.step);
        CHECK (maxStep == kPatterns84[pat].steps - 1, "%s: steps run 0 to %d (saw %d)", kPatterns84[pat].name, kPatterns84[pat].steps - 1, maxStep);
    }
    // shuffle: Swing at 120 bpm: the "and" (step 2) comes two thirds of a step late
    {
        Rhythm r = makeRhythm();
        long t = 0;
        r.setSettings (rs (8, 120.0));
        const auto v = runClock (r, (long) (2.0 * fs), t);
        long at[16] = {}; bool seen[16] = {};
        for (const auto& f : v) if (! seen[f.step]) { seen[f.step] = true; at[f.step] = f.sample; }
        CHECK (seen[1] && seen[2] && seen[3] && std::labs ((at[2] - at[1]) - 10000) < 4 && std::labs ((at[3] - at[2]) - 2000) < 4,
               "Swing: step 2 is late (%ld samples after step 1, %ld before step 3; wanted 10000 and 2000)", at[2] - at[1], at[3] - at[2]);
        CHECK (std::labs ((at[4] - at[0]) - 24000) < 4, "and the beat itself does not move (%ld)", at[4] - at[0]);
    }
    // a pattern change while running keeps going: no storm, no stop
    {
        Rhythm r = makeRhythm();
        long t = 0;
        r.setSettings (rs (0, 120.0));
        runClock (r, (long) (0.77 * fs), t);
        r.setSettings (rs (9, 120.0));
        const auto v = runClock (r, (long) (2.0 * fs), t);
        int maxStep = 0;
        for (const auto& f : v) maxStep = std::max (maxStep, f.step);
        CHECK (v.size() >= 15 && v.size() <= 17 && maxStep <= 11, "Rock 1 to Waltz while running: %d steps in 2 s, highest step %d", (int) v.size(), maxStep);
    }
    // start, stop, start again from step 0
    {
        Rhythm r = makeRhythm();
        long t = 0;
        r.setSettings (rs (0, 120.0));
        runClock (r, 20000, t);
        r.setSettings (rs (0, 120.0, false));
        const auto still = runClock (r, 48000, t);
        CHECK (still.empty() && ! r.running(), "stopped: no more steps (%d)", (int) still.size());
        r.setSettings (rs (0, 120.0));
        const auto again = runClock (r, 20000, t);
        CHECK (! again.empty() && again[0].step == 0, "started again: from step 0");
    }

    // ---- Sync start: waits for a chord, then starts at once
    {
        Rhythm r = makeRhythm();
        long t = 0;
        r.setSettings (rs (0, 120.0, true, true));
        const auto quiet = runClock (r, 48000, t);
        CHECK (quiet.empty() && r.waiting() && ! r.running(), "Sync start: waiting, nothing plays (%d steps)", (int) quiet.size());
        r.chordPressed();
        const long t0 = t;
        const auto go = runClock (r, 12000, t);
        CHECK (r.running() && ! go.empty() && go[0].step == 0 && go[0].sample - t0 <= 2, "a chord press starts it on step 0 at once");
        // pressing chords while running changes nothing
        const long before = r.stats().stepsFired;
        r.chordPressed();
        runClock (r, 6000, t);
        CHECK (r.stats().stepsFired - before <= 2, "chord presses while running do not restart it");
        // switching Sync start off while waiting starts it
        Rhythm q = makeRhythm();
        q.setSettings (rs (0, 120.0, true, true));
        runClock (q, 1000, t);
        q.setSettings (rs (0, 120.0, true, false));
        CHECK (q.running() && ! q.waiting(), "Sync start switched off while waiting: it starts");
        // Stop while waiting cancels
        Rhythm w = makeRhythm();
        w.setSettings (rs (0, 120.0, true, true));
        w.setSettings (rs (0, 120.0, false, true));
        w.chordPressed();
        CHECK (! w.running() && ! w.waiting(), "stopped while waiting: a chord does not start it");
    }

    // ---- locked to the host's position
    {
        Rhythm r = makeRhythm();
        long t = 0;
        auto hostAt = [&] (long s) { return 5.5 + (double) s / 6000.0; };
        r.setHost (true, hostAt (0));
        r.setSettings (rs (0, 120.0));
        const auto v = runClock (r, (long) (6.0 * fs), t, [&] (long s) { r.setHost (true, hostAt (s)); });
        CHECK (! v.empty() && v[0].step == 6 && std::labs (v[0].sample - 3000) <= 3, "host at step 5.5: the first hit is step 6, half a step later (step %d at sample %ld)", v.empty() ? -1 : v[0].step, v.empty() ? -1L : v[0].sample);
        double worst = 0.0; int wrongStep = 0;
        for (const auto& f : v)
        {
            const double h = hostAt (f.sample);
            worst = std::max (worst, std::fabs (h - std::round (h)));
            if (((int) std::lround (h)) % 16 != f.step) ++wrongStep;
        }
        CHECK (worst < 0.02 && wrongStep == 0, "every hit lands on the host's grid and carries the host's step number (worst %.4f of a step, %d wrong)", worst, wrongStep);
        CHECK (r.locked(), "locked while the host plays");
    }
    // the host loops back (a jump), then stops
    {
        Rhythm r = makeRhythm();
        long t = 0;
        double base = 37.0, jumpAt = 30000;
        auto hostAt = [&] (long s) { return s < jumpAt ? base + (double) s / 6000.0 : 48.0 + (double) (s - jumpAt) / 6000.0 + 0.0; };
        r.setHost (true, hostAt (0));
        r.setSettings (rs (0, 120.0));
        // the hook reports the host at block starts; the jump lands on the first block start after 30000
        std::vector<Fire> v;
        {
            long last = r.stats().stepsFired;
            long jumpBlockStart = -1;
            for (long i = 0; i < 90000; ++i, ++t)
            {
                if (i % 256 == 0)
                {
                    const bool jumped = t >= (long) jumpAt;
                    if (jumped && jumpBlockStart < 0) jumpBlockStart = t;
                    const double h = jumped ? 48.0 + (double) (t - jumpBlockStart) / 6000.0 : hostAt (t);
                    r.setHost (true, h);
                }
                float d, b;
                r.tick (d, b);
                if (r.stats().stepsFired != last) { v.push_back ({ t, r.stats().lastStep }); last = r.stats().stepsFired; }
            }
            // after the jump the host is at step 48 = 0 (mod 16): the first hit there is step 0, at the very start of that block
            bool found = false;
            for (const auto& f : v) if (f.sample >= jumpBlockStart) { found = (f.step == 0 && f.sample - jumpBlockStart <= 2); break; }
            CHECK (jumpBlockStart > 0 && found, "the host jumps: the rhythm goes with it, step 0 at once");
            double worst = 0.0; int wrongStep = 0;
            for (const auto& f : v)
            {
                if (f.sample < jumpBlockStart) continue;
                const double h = 48.0 + (double) (f.sample - jumpBlockStart) / 6000.0;
                worst = std::max (worst, std::fabs (h - std::round (h)));
                if (((int) std::lround (h)) % 16 != f.step) ++wrongStep;
            }
            CHECK (worst < 0.02 && wrongStep == 0, "after the jump the grid is the host's again (%.4f, %d wrong)", worst, wrongStep);
        }
        // the host stops: the rhythm goes on by itself, in order, at its own tempo
        r.setHost (false, 0.0);
        const long lastBefore = r.stats().stepsFired;
        const int lastStep = r.stats().lastStep;
        const auto free = runClock (r, 40000, t);
        CHECK (! r.locked() && free.size() >= 6 && free[0].step == (lastStep + 1) % 16 + 0 * lastBefore, "host stopped: it runs on free (first step %d after %d)", free.empty() ? -1 : free[0].step, lastStep);
    }
    // not locked: a Sync start from step 0 even with the host's position known but not locked
    {
        Rhythm r = makeRhythm();
        long t = 0;
        r.setHost (false, 12.5);
        r.setSettings (rs (0, 120.0));
        const auto v = runClock (r, 12000, t);
        CHECK (! v.empty() && v[0].step == 0, "no host lock: it starts from step 0");
    }

    // ---- the auto bass follows the chord
    {
        std::vector<int> notes;
        auto collect = [&] (int pat, int root, int rows, bool bass, bool active) {
            Rhythm r = makeRhythm();
            r.setChord (root, rows, active);
            r.setSettings (rs (pat, 120.0, true, false, bass));
            long last = 0; notes.clear(); long t = 0;
            for (long i = 0; i < (long) (2.2 * fs); ++i, ++t)
            {
                float d, b; r.tick (d, b);
                if (r.stats().bassNotes != last) { notes.push_back (r.stats().lastBassMidi); last = r.stats().bassNotes; }
            }
            return notes;
        };
        auto n = collect (0, 0, RowMajor, true, true);
        const std::vector<int> rock1 = { 36, 36, 43, 36, 36, 36, 43, 36 };      // R R F R R R F R
        CHECK (n.size() >= 8 && std::equal (rock1.begin(), rock1.end(), n.begin()), "Rock 1 over C major: root, root, fifth ... (%d notes)", (int) n.size());
        n = collect (7, 9, RowMinor, true, true);
        const std::vector<int> blues = { 45, 48, 52, 54, 57, 54, 52, 48 };      // A minor: R T F S O S F T, the third is the minor third
        CHECK (n.size() >= 8 && std::equal (blues.begin(), blues.end(), n.begin()), "Blues over A minor walks root, minor third, fifth, sixth, octave");
        n = collect (7, 0, RowMajor, true, true);
        CHECK (n.size() >= 2 && n[1] == 40, "the same walk over C major has the major third (%d)", n.size() > 1 ? n[1] : -1);
        CHECK (Rhythm::bassOffset ('F', RowMajor | RowMinor) == 6 && Rhythm::bassOffset ('F', RowMajor | RowMinor | RowSeventh) == 8 && Rhythm::bassOffset ('T', RowMajor | RowMinor) == 3,
              "the fifth of a diminished chord is 6 semitones, of an augmented chord 8");
        CHECK (collect (0, 0, RowMajor, false, true).empty(), "Auto bass off: no bass notes");
        CHECK (collect (0, 0, RowMajor, true, false).empty(), "no chord active (Chord hold off, nothing held): no bass notes");
        n = collect (0, 2, RowMajor, true, true);
        CHECK (! n.empty() && n[0] == 38, "bass follows the chord root (D = MIDI 38, got %d)", n.empty() ? -1 : n[0]);
    }

    // ---- organ stabs: open about 45% of the time in Rock 1 (4 stabs of 1.8 steps in 16)
    {
        Rhythm r = makeRhythm();
        r.setSettings (rs (0, 120.0));
        long open = 0, total = 0;
        for (long i = 0; i < 4 * 96000; ++i)
        {
            float d, b; r.tick (d, b);
            if (i >= 96000) { ++total; if (r.stabOpen()) ++open; }
        }
        const double frac = (double) open / (double) total;
        CHECK (std::fabs (frac - 0.45) < 0.03, "organ stabs open %.1f%% of the bar (Rock 1: 45%%)", frac * 100.0);
        r.setSettings (rs (0, 120.0, false));
        float d, b; r.tick (d, b);
        CHECK (! r.stabOpen(), "stopped: no stabs");
    }

    // ---- the sound that comes out of the engine
    {
        // every pattern: finite, bounded, audible, with the bass and the organ stabs
        for (int pat = 0; pat < kNumRhythms84; ++pat)
        {
            Rig r;
            Params p; p.chordVolume = 0.7f; p.rhythmVolume = 1.0f; p.bassVolume = 1.0f;
            r.set (p);
            r.e.setChord (7, RowMinor | RowSeventh);
            r.e.setChordState (true, true);
            r.e.setRhythm (rs (pat, 140.0, true, false, true));
            const auto y = r.run (4.0);
            CHECK (allFinite (y) && peakAbs (y) <= 0.97 && peakAbs (y) > 0.1 && rms (y, 24000, y.size()) > 0.02, "%s: finite, peak %.3f, rms %.3f", kPatterns84[pat].name, peakAbs (y), rms (y, 24000, y.size()));
        }
        // volumes: Rhythm vol 0 = no drums, Bass vol 0 = no bass; the two are separate
        auto level = [&] (float rv, float bv, bool bass) {
            Rig r; Params p; p.rhythmVolume = rv; p.bassVolume = bv; r.set (p);
            r.e.setChord (0, RowMajor); r.e.setChordState (false, true);
            r.e.setRhythm (rs (0, 120.0, true, false, bass));
            return peakAbs (r.run (2.0));
        };
        CHECK (level (0.0f, 0.0f, true) == 0.0, "both volumes 0: silent");
        CHECK (level (0.0f, 1.0f, true) > 0.02 && level (0.0f, 1.0f, false) == 0.0, "Rhythm vol 0 leaves only the bass, and Auto bass off silences it");
        CHECK (level (1.0f, 0.0f, true) > 0.1, "Bass vol 0 leaves the drums");
        CHECK (level (1.0f, 0.0f, false) > level (0.5f, 0.0f, false) * 1.6, "Rhythm vol 1 is louder than 0.5");
        // stop: the drums ring out and then it is exactly silent
        {
            Rig r; Params p; p.rhythmVolume = 1.0f; p.bassVolume = 1.0f; r.set (p);
            r.e.setChord (0, RowMajor); r.e.setChordState (false, true);
            r.e.setRhythm (rs (2, 120.0, true, false, true));
            r.run (1.5);
            r.e.setRhythm (rs (2, 120.0, false, false, true));
            const auto tail = r.run (4.0);
            CHECK (peakAbs (tail, 0, 24000) > 0.0 && peakAbs (tail, 3 * 48000, tail.size()) < 1.0e-6, "stop: the last hits ring out, then silence (%.8f)", peakAbs (tail, 3 * 48000, tail.size()));
        }
        // Instant off silences the drums and the bass; the clock keeps going
        {
            Rig r; Params p; p.rhythmVolume = 1.0f; p.bassVolume = 1.0f; r.set (p);
            r.e.setChord (0, RowMajor); r.e.setChordState (false, true);
            r.e.setRhythm (rs (3, 90.0, true, false, true));
            r.run (1.0);
            r.e.instantOff();
            const auto y = r.run (0.03);
            CHECK (peakAbs (y, (size_t) (0.01 * 48000), y.size()) < 0.05, "Instant off fades the rhythm too (%.4f)", peakAbs (y, (size_t) (0.01 * 48000), y.size()));
            const long before = r.e.rhythmState().stats().stepsFired;
            r.run (1.0);
            CHECK (r.e.rhythmState().running() && r.e.rhythmState().stats().stepsFired > before + 5, "and the rhythm's clock keeps running");
        }
        // with the rhythm running the organ plays stabs: it is shorter than a held block
        {
            auto organLevel = [&] (bool running) {
                Rig r; Params p; p.voice1 = 0.0f; p.voice2 = 0.0f; p.chordVolume = 1.0f; p.rhythmVolume = 0.0f; p.bassVolume = 0.0f; r.set (p);
                r.e.setChord (0, RowMajor); r.e.setChordState (true, true);
                r.e.setRhythm (rs (0, 120.0, running));
                const auto y = r.run (4.0);
                double sum = 0.0; for (size_t i = 48000; i < y.size(); ++i) sum += (double) y[i] * y[i];
                return std::sqrt (sum / (double) (y.size() - 48000));
            };
            const double stab = organLevel (true), block = organLevel (false);
            std::printf ("organ rms: stabs %.4f, held block %.4f\n", stab, block);
            CHECK (stab > 0.3 * block && stab < 0.85 * block, "organ stabs: %.4f against a held block %.4f", stab, block);
        }
        // host lock through the engine
        {
            Rig r; r.set (Params());
            r.e.setHostTransport (true, 3.0);
            r.e.setRhythm (rs (0, 100.0));
            r.run (0.1);
            CHECK (r.e.rhythmState().locked() && std::fabs (r.e.rhythmState().bpm() - 100.0) < 1e-9, "the engine locks to the host and runs at the given tempo");
        }
    }
}


// ------------------------------------------------------------------------------------------------ 14. the 27-chord mode

static long stepsOver (Rhythm& r, double seconds, double fs, const RhythmSettings& s, bool hostLock = false, double hostSteps = 0.0)
{
    r.setSettings (s);
    if (hostLock) r.setHost (true, hostSteps);
    const long n = (long) (seconds * fs);
    const long before = r.stats().stepsFired;
    for (long i = 0; i < n; ++i) { float d, b; r.tick (d, b); }
    return r.stats().stepsFired - before;
}

static void testMode27()
{
    const double fs = 48000.0;

    // ---- the six rhythms as data, and the frozen control's names
    {
        std::ifstream f (std::string (HQH_GOLDEN_DIR) + "/layout-0.1.0.txt");
        std::string line, names27, names27b;
        auto choices = [] (const std::string& l) { std::string n = l.substr (l.find ("choices ") + 8); while (! n.empty() && (n.back() == '\r' || n.back() == ' ')) n.pop_back(); return n; };
        while (std::getline (f, line))
        {
            if (line.find (" rhythm27 ") != std::string::npos) names27 = choices (line);
            if (line.find (" rhythm27b ") != std::string::npos) names27b = choices (line);
        }
        std::string have;
        int bad = 0;
        for (int i = 0; i < kNumRhythms27; ++i)
        {
            const PatternDef& d = kPatterns27[i];
            have += (i ? ";" : "") + std::string (d.name);
            const char* rows[7] = { d.bd, d.sd, d.hh, d.cl, d.cy, d.bass, d.chord };
            for (int r = 0; r < 7; ++r)
            {
                if ((int) std::string (rows[r]).size() != d.steps) { ++bad; std::printf ("  %s row %d has %d characters, %d steps\n", d.name, r, (int) std::string (rows[r]).size(), d.steps); }
                for (const char* c = rows[r]; *c; ++c)
                {
                    const bool drum = r < 5, bassRow = r == 5;
                    const bool ok = *c == '.' || (drum && (*c == 'o' || *c == 'x' || *c == 'X')) || (bassRow && std::string ("RTFSO").find (*c) != std::string::npos) || (! drum && ! bassRow && *c == 'x');
                    if (! ok) ++bad;
                }
            }
            CHECK (d.steps == 8 || d.steps == 12 || d.steps == 16, "%s: %d steps", d.name, d.steps);
            CHECK (d.stabSteps >= 1 && d.bassSteps >= 1 && d.shuffle >= 0.0f && d.shuffle <= 1.0f, "%s: lengths and shuffle in range", d.name);
        }
        CHECK (bad == 0, "27 mode: every pattern row has one valid character per step (%d wrong)", bad);
        CHECK (names27 == have, "27 mode: pattern names match the frozen control: \"%s\" against \"%s\"", have.c_str(), names27.c_str());
        CHECK (names27b == "None;" + have, "the second-rhythm control is None plus the same six (\"%s\")", names27b.c_str());
        CHECK (std::string (kPatterns27[1].name) == "Waltz" && kPatterns27[1].steps == 12, "27 mode: Waltz is 3/4");
    }

    // ---- nine roots in three rows
    {
        int count = 0;
        for (int pc = 0; pc < 12; ++pc) count += root27Available (pc) ? 1 : 0;
        CHECK (count == 9, "nine chord roots in the 27 mode (%d)", count);
        const char* want[9] = { "Eb", "Bb", "F", "C", "G", "D", "A", "E", "B" };
        int wrong = 0;
        for (int i = 0; i < 9; ++i) if (std::string (kRootNames[kButtonRoots[i + 2]]) != want[i] || ! root27Available (kButtonRoots[i + 2])) ++wrong;
        CHECK (wrong == 0 && ! root27Available (1) && ! root27Available (8) && ! root27Available (6),
               "they are Eb Bb F C G D A E B, the middle nine columns; Db, Ab and F# are not there (%d wrong)", wrong);
        CHECK (single27 (0) == RowMajor && single27 (RowMajor) == RowMajor && single27 (RowMinor) == RowMinor && single27 (RowSeventh) == RowSeventh
               && single27 (RowMajor | RowMinor) == RowMinor && single27 (RowMinor | RowSeventh) == RowSeventh && single27 (7) == RowSeventh,
               "one type at a time: 7th wins, then Minor");
        CHECK (gateMidi (0, RowSeventh, false, 0, 2) == 58 && gateMidi (0, RowSeventh, false, 0, 1) == 52, "7th puts the 7th where the 5th was: C7 plate is C E Bb");
    }

    // ---- plate loudness: groups of three
    {
        float g[kNumGates];
        gateGains27 (g);
        double power = 0.0;
        for (int k = 0; k < kNumGates27; ++k) power += (double) g[k] * g[k];
        CHECK (g[12] == 0.0f, "the 13th bar has no gain in the 27 mode");
        CHECK (std::fabs (power / kNumGates27 - 1.0) < 1e-4, "12 bars keep the mean power (%.5f)", power / kNumGates27);
        CHECK (std::fabs (20.0 * std::log10 ((double) g[11] / g[0]) - 20.0 * std::log10 (33.0 / 10.0)) < 0.01, "lowest to highest bar is the resistor ratio, 33K to 10K");
        CHECK (g[0] == g[1] && g[1] == g[2] && g[3] == g[4] && g[5] == g[3] && g[6] == g[8] && g[9] == g[11] && g[2] < g[3] && g[5] < g[6] && g[8] < g[9], "four groups of three bars");
    }

    // ---- measured: the pitch of every bar, bar 13 silent, always three notes
    {
        double worst = 0.0;
        int measured = 0;
        for (int root : { 0, 3, 11 })
            for (int rows : { RowMajor, RowMinor, RowSeventh })
                for (int all = 0; all < 2; ++all)
                    for (int gate = 0; gate < kNumGates27; ++gate)
                    {
                        Rig r;
                        Params p = cleanVoice();
                        p.mode27 = 1; p.chordNotes = all ? ChordNotesAll : ChordNotesThree;
                        r.set (p);
                        r.run (0.02);                                  // (the mode change fades first)
                        r.e.setChord (root, rows);
                        r.e.gateOn (gate, 1.0f);
                        const auto y = r.run (0.30);
                        const double expect = midiToHz (gateMidi (root, rows, false, 0, gate));
                        const double got = estimateHz (y, fs, (size_t) (0.08 * fs), y.size());
                        const double err = std::fabs (cents (got, expect));
                        worst = std::max (worst, err);
                        CHECK (got > 0.0 && err < 3.0, "27 mode root %d rows %d all %d bar %d: %.2f Hz, expected %.2f (%.2f cents)", root, rows, all, gate + 1, got, expect, err);
                        ++measured;
                    }
        std::printf ("27 mode plate: %d bars measured, worst pitch error %.2f cents\n", measured, worst);

        Rig r;
        Params p = cleanVoice();
        p.mode27 = 1;
        r.set (p);
        r.run (0.02);
        r.e.gateOn (12, 1.0f);
        const auto y = r.run (0.2);
        CHECK (peakAbs (y) < 1e-6f && r.e.gateLevel (12) == 0.0f, "27 mode: the 13th bar does nothing (peak %.2g)", (double) peakAbs (y));
        // smear at the top bar does not reach a bar that is not there
        p.smear = 1.0f; r.set (p); r.e.gateOn (11, 1.0f);
        r.run (0.1);
        CHECK (r.e.gateLevel (12) == 0.0f && r.e.gateLevel (10) > 0.0f, "27 mode: smear from bar 12 reaches bar 11 but not a 13th");
    }

    // ---- one voice
    {
        Params p = cleanVoice();
        p.voice1 = 1.0f; p.voice2 = 0.0f;
        double lvl84 = 0.0, lvl27 = 0.0;
        for (int m = 0; m < 2; ++m)
        {
            Rig r;
            Params q = p; q.mode27 = m;
            r.set (q); r.run (0.02);
            r.e.gateOn (5, 1.0f);
            const auto y = r.run (0.3);
            (m ? lvl27 : lvl84) = rms (y, 4000, y.size());
        }
        CHECK (lvl84 > 0.02 && lvl27 < 1e-6, "Voice 1 sounds in the 84 mode (%.4f) and is not in the 27 mode (%.2g): the OM-27 has one voice", lvl84, lvl27);
        Params q = cleanVoice(); q.mode27 = 1;
        Rig r; r.set (q); r.run (0.02);
        r.e.gateOn (5, 1.0f);
        const auto y = r.run (0.3);
        CHECK (rms (y, 4000, y.size()) > 0.02, "Voice 2 is the harp in the 27 mode (%.4f)", rms (y, 4000, y.size()));
    }

    // ---- chord memory: the organ latches (27 mode, Chord hold on), Instant off ends it
    {
        auto organRms = [&] (Rig& r, double from, double to) { const auto y = r.run (to); return rms (y, (size_t) (from * fs), y.size()); };
        for (int m = 0; m < 2; ++m)
        {
            Params p; p.mode27 = m; p.voice1 = 0.0f; p.voice2 = 0.0f;
            Rig r; r.set (p); r.run (0.02);
            r.e.setChord (0, RowMajor);
            r.e.setChordState (true, true);
            r.run (0.15);
            r.e.setChordState (false, true);                 // the button is let go, Chord hold (memory) on
            const double after = organRms (r, 0.2, 0.4);
            if (m) CHECK (after > 0.05, "27 mode, memory on: the chord keeps sounding after the button is let go (%.4f)", after);
            else   CHECK (after < 1e-4, "84 mode: the organ stops when the button is let go (%.2g)", after);
            if (m)
            {
                r.e.setChord (7, RowMinor);                  // another button: the latched chord changes
                r.e.setChordState (true, true);
                r.run (0.1);
                r.e.setChordState (false, true);
                CHECK (organRms (r, 0.2, 0.4) > 0.05, "a new press keeps it latched on the new chord");
                r.e.instantOff();
                r.run (0.03);
                CHECK (organRms (r, 0.1, 0.3) < 1e-4, "Instant off ends the latched chord");
                r.e.setChordState (true, true);              // pressing again starts it again
                r.run (0.1);
                r.e.setChordState (false, true);
                CHECK (organRms (r, 0.2, 0.4) > 0.05, "and the next press latches again");
            }
            // memory off (Chord hold off): only while held
            Rig q; q.set (p); q.run (0.02);
            q.e.setChord (0, RowMajor);
            q.e.setChordState (true, true);
            q.run (0.15);
            q.e.setChordState (false, false);
            CHECK (organRms (q, 0.2, 0.4) < 1e-4, "memory off: the chord sounds only while held (mode %d)", m);
            // switching memory off while latched stops it
            if (m)
            {
                Rig z; z.set (p); z.run (0.02);
                z.e.setChord (0, RowMajor);
                z.e.setChordState (true, true); z.run (0.1);
                z.e.setChordState (false, true); z.run (0.1);
                z.e.setChordState (false, false);
                CHECK (organRms (z, 0.2, 0.4) < 1e-4, "switching memory off ends a latched chord");
            }
        }
    }

    // ---- changing mode fades everything out first (no click) and the plate then plays in the new mode
    {
        Rig r;
        Params p = cleanVoice();
        r.set (p);
        r.e.gateOn (5, 1.0f);
        r.run (0.2);
        Params q = p; q.mode27 = 1;
        r.set (q, false);
        const auto y = r.run (0.1);
        double worstStep = 0.0;
        for (size_t i = 1; i < y.size(); ++i) worstStep = std::max (worstStep, (double) std::fabs (y[i] - y[i - 1]));
        CHECK (peakAbs (y, (size_t) (0.02 * fs), y.size()) < 1e-6f, "after a mode change the old sound is gone (%.2g)", (double) peakAbs (y, (size_t) (0.02 * fs), y.size()));
        CHECK (worstStep < 0.35, "and it faded without a click (largest step %.3f)", worstStep);
        r.e.gateOn (4, 1.0f);
        const auto z = r.run (0.2);
        CHECK (rms (z, 4000, z.size()) > 0.02, "the instrument plays again in the new mode (%.4f)", rms (z, 4000, z.size()));
    }

    // ---- two rhythms together
    {
        // alone: Rock is 16 steps, so 6 s at 120 bpm (8 steps a second) is 3 bars = 48 steps
        { Rhythm r = makeRhythm(); RhythmSettings s = rs (0, 120.0); s.mode27 = true;
          const long n = stepsOver (r, 6.0, fs, s);
          CHECK (std::labs (n - 48) <= 1, "27 mode Rock alone: %ld steps in 6 s at 120 bpm (48)", n); }
        // Rock (16) with Waltz (12): the common cycle is 48 steps; in 6 s Rock fires 48 steps and Waltz 48 (four bars of 12)
        { Rhythm r = makeRhythm(); RhythmSettings s = rs (0, 120.0); s.mode27 = true; s.pattern2 = 1;
          const long n = stepsOver (r, 6.0, fs, s);
          CHECK (std::labs (n - 96) <= 2, "Rock with Waltz: %ld steps in 6 s (96: both rhythms keep their own length)", n);
          CHECK (std::fabs (r.position() - 0.0) < 1.0 || std::fabs (r.position() - 48.0) < 1.0, "and the cycle is 48 steps long (clock at %.2f)", r.position()); }
        // the same rhythm twice is one rhythm
        { Rhythm r = makeRhythm(); RhythmSettings s = rs (3, 120.0); s.mode27 = true; s.pattern2 = 3;
          const long n = stepsOver (r, 6.0, fs, s);
          CHECK (std::labs (n - 48) <= 1, "the same rhythm twice is one: %ld steps (48)", n); }
        // the 84 mode ignores a second rhythm
        { Rhythm r = makeRhythm(); RhythmSettings s = rs (0, 120.0); s.pattern2 = 3;
          const long n = stepsOver (r, 6.0, fs, s);
          CHECK (std::labs (n - 48) <= 1, "84 mode ignores the second rhythm: %ld steps (48)", n); }
        // more drum hits with two rhythms than with one
        { Rhythm a = makeRhythm(), b = makeRhythm();
          RhythmSettings s = rs (0, 120.0); s.mode27 = true;
          stepsOver (a, 6.0, fs, s);
          s.pattern2 = 3;                                   // Latin
          stepsOver (b, 6.0, fs, s);
          CHECK (b.stats().drumHits > a.stats().drumHits, "two rhythms hit more drums than one (%ld against %ld)", b.stats().drumHits, a.stats().drumHits); }
        // the bass follows the first rhythm only: count Rock's bass notes in a bar (from the data), 3 bars in 6 s
        { int perBar = 0;
          for (const char* c = kPatterns27[0].bass; *c; ++c) perBar += *c != '.' ? 1 : 0;
          Rhythm r = makeRhythm(); RhythmSettings s = rs (0, 120.0, true, false, true); s.mode27 = true; s.pattern2 = 1;
          stepsOver (r, 6.0, fs, s);
          CHECK (std::labs (r.stats().bassNotes - 3L * perBar) <= 1, "the bass follows the first rhythm only: %ld notes (%d)", r.stats().bassNotes, 3 * perBar); }
        // a lock to the host over the 48-step cycle
        { Rhythm r = makeRhythm(); RhythmSettings s = rs (0, 120.0); s.mode27 = true; s.pattern2 = 1;
          r.setSettings (s);
          r.setHost (true, 50.0);                           // the host is 50 sixteenths in: 2 steps into the cycle
          for (int i = 0; i < 3; ++i) { float d, b; r.tick (d, b); }
          CHECK (r.locked() && std::fabs (r.position() - 2.0) < 0.2, "locked over the 48-step cycle: host at 50 is cycle step %.2f (2)", r.position());
          r.setHost (true, 50.0 + 3.0 * 48.0 + 7.0);        // a jump of whole cycles and 7 more
          CHECK (std::fabs (r.position() - 9.0) < 0.2, "after a jump it follows: %.2f (9)", r.position()); }
        // choosing a second rhythm while running keeps the clock going
        { Rhythm r = makeRhythm(); RhythmSettings s = rs (0, 120.0); s.mode27 = true;
          stepsOver (r, 1.0, fs, s);
          const long before = r.stats().stepsFired;
          s.pattern2 = 4;
          const long n = stepsOver (r, 3.0, fs, s);
          CHECK (r.running() && n >= 40 && n <= 56 && r.stats().stepsFired > before, "a second rhythm added while running: %ld steps in 3 s (about 48)", n); }
    }

    // ---- the sound of the whole thing: finite, bounded, quiet after stop
    {
        Rig r;
        Params p; p.mode27 = 1;
        r.set (p); r.run (0.02);
        RhythmSettings s = rs (4, 110.0, true, false, true); s.mode27 = true; s.pattern2 = 2;
        r.e.setChord (0, RowMinor); r.e.setChordState (true, true);
        r.e.setRhythm (s);
        const auto y = r.run (8.0);
        CHECK (allFinite (y) && peakAbs (y) <= 0.97 && peakAbs (y) > 0.05, "27 mode, Fox Trot with Slow Rock and bass: finite, peak %.3f", (double) peakAbs (y));
        s.run = false;
        r.e.setRhythm (s);
        r.e.setChordState (false, false);
        r.run (2.5);                                           // (the cymbal rings out)
        const auto z = r.run (0.3);
        CHECK (peakAbs (z) < 1e-4f, "and silent after stop (%.2g)", (double) peakAbs (z));
    }
}


// ------------------------------------------------------------------------------------------------ 15. the bass sequencer (milestone 4)

static const PatternDef& anyPattern (int i) { return i < kNumRhythms84 ? kPatterns84[i] : kPatterns27[i - kNumRhythms84]; }
static long long posModLL (long long a, long long m) { return ((a % m) + m) % m; }

// The bass offsets exactly as milestones 2 and 3 wrote them (a second, independent copy of the rule, so this test cannot agree
// with a broken change by sharing its code).
static int oldBassOffset (char letter, int rows)
{
    const int r = normaliseRows (rows);
    switch (letter)
    {
        case 'T': return chordShape (r).three[1];
        case 'F': return r == 3 ? 6 : (r == 7 ? 8 : 7);
        case 'S': return 9;
        case 'O': return 12;
        default:  return 0;
    }
}

// What the plain bass of milestones 2 and 3 played on a step of a pattern: the letter's note, or a rest.
static BassNote plainNote (const PatternDef& d, int step, int root, int rows)
{
    BassNote n;
    const char c = d.bass[step];
    n.play = c != '.';
    n.midi = 36 + root + (n.play ? oldBassOffset (c, rows) : 0);
    return n;
}

static bool sameNote (const BassNote& a, const BassNote& b) { return a.play == b.play && (! a.play || a.midi == b.midi); }


// ================================================================================================ the step lanes (second slice)

static void testSeqLanes()
{
    std::printf ("--- sequenced bass: step lanes\n");
    const PatternDef& d = kPatterns84[0];
    const int root = 0, rows = RowMajor;

    // starting patterns: 4 of them, 16 in all, the first is the plain bass's first pattern shape
    {
        const SeqPattern p0 (0);
        CHECK (p0.v[LanePitch][0] == 0 && p0.v[LaneProb][0] == 100 && p0.v[LaneProb][1] == 0, "starting pattern 1: a note on step 1, a rest on step 2");
        CHECK (p0.v[LaneAccent][0] == 100 && p0.v[LaneAccent][1] == 0 && p0.v[LaneGate][0] == 75, "starting pattern 1: accent on every fourth step, gate 75");
        CHECK (p0.v[LanePitch][4] == 29 && SeqPattern (4) == SeqPattern (0), "the sixteen patterns repeat the four starting shapes");
        CHECK (! (SeqPattern (1) == SeqPattern (0)), "starting patterns 1 and 2 differ");
    }
    // pitch pool: chord pool, 2 octaves
    {
        int pool[32];
        const int n = seqPitchPool (rows, false, 0, pool);
        CHECK (n == 7 && pool[0] == 0 && pool[6] == 24, "chord pool: 7 notes from the root up two octaves (%d)", n);
        CHECK (seqPitchMidi (0, 0, rows, false, 0, -1) == kSeqBase, "pitch 0 = the root, C2 (%d)", seqPitchMidi (0, 0, rows, false, 0, -1));
        CHECK (seqPitchMidi (100, 0, rows, false, 0, -1) == kSeqBase + 24, "pitch 100 = two octaves up (%d)", seqPitchMidi (100, 0, rows, false, 0, -1));
        CHECK (seqPitchMidi (50, 0, rows, false, 0, -1) == kSeqBase + 12, "pitch 50 = the octave");
        CHECK (seqPitchMidi (0, 7, rows, false, 0, -1) == kSeqBase + 7 && seqPitchMidi (0, 7, rows, false, 0, 2) == kSeqBase + 7
                   && seqPitchMidi (0, 7, rows, true, 0, -1) == kSeqBase + 7 && seqPitchMidi (0, 7, rows, true, 0, 2) == kSeqBase + 2,
               "Root menu: it sets the scale's root (D), only with Notes = Chord + scale; otherwise pitch 0 follows the chord (G)");
        const int ns = seqPitchPool (rows, true, 0, pool);
        CHECK (ns == 15 && pool[0] == 0 && pool[ns - 1] == 24, "scale pool (C major): the 15 scale notes in two octaves (%d)", ns);
        for (int v = 0; v <= 100; ++v)
        {
            const int m = seqPitchMidi (v, 5, rows, false, 0, -1);
            if (m < kSeqBase || m > kSeqBase + 11 + 24) { CHECK (false, "pitch %d out of range (%d)", v, m); break; }
        }
    }
    // gate and level
    {
        CHECK (std::fabs (seqGateSteps (50, 0.5f) - 1.0f) < 1.0e-5f, "gate lane 50, knob centre: one step");
        CHECK (seqGateSteps (100, 1.0f) == kSeqGateMaxSteps && seqGateSteps (0, 0.0f) == kSeqGateMinSteps, "gate is kept between 0.1 and 4 steps");
        CHECK (seqLevel (100, 1.0f) == 1.0f && std::fabs (seqLevel (0, 1.0f) - 0.4f) < 1.0e-5f && seqLevel (0, 0.0f) == 1.0f,
               "accent: full at 100, 40%% at 0 with the knob up, no effect with the knob down");
    }

    // ---- through bassSlot
    {
        BassSettings b;
        b.seqOn = true;
        b.seq = SeqPattern (0);
        int plays = 0, bad = 0;
        for (long long k = 0; k < 64; ++k)
        {
            const auto n = bassSlot (d, k, root, rows, b);
            const int st = (int) (k % d.steps);
            if (n.play != (b.seq.v[LaneProb][st] > 0)) ++bad;
            if (n.play) { ++plays; if (n.midi != seqPitchMidi (b.seq.v[LanePitch][st], root, rows, false, 0, -1)) ++bad; }
        }
        CHECK (bad == 0 && plays > 0, "Sequenced bass follows the lanes (%d notes in 64 steps, %d wrong)", plays, bad);

        // Prob 50: the chance is fixed by the seed and the step count (same twice), about half the notes play
        BassSettings h = b;
        for (int s = 0; s < kSeqSteps; ++s) { h.seq.v[LaneProb][s] = 100; h.seq.v[LanePitch][s] = 0; }
        h.prob = 0.5f;
        int played = 0, differ = 0;
        for (long long k = 0; k < 2000; ++k)
        {
            const auto a = bassSlot (d, k, root, rows, h), c = bassSlot (d, k, root, rows, h);
            if (a.play) ++played;
            if (a.play != c.play) ++differ;
        }
        CHECK (differ == 0, "Prob: the same step count gives the same answer every time");
        CHECK (played > 800 && played < 1200, "Prob 50%%: about half of 2000 steps play (%d)", played);
        h.prob = 0.0f;
        int none = 0;
        for (long long k = 0; k < 200; ++k) if (bassSlot (d, k, root, rows, h).play) ++none;
        CHECK (none == 0, "Prob knob at 0: nothing plays");
        h.prob = 1.0f;
        int all = 0;
        for (long long k = 0; k < 200; ++k) if (bassSlot (d, k, root, rows, h).play) ++all;
        CHECK (all == 200, "Prob knob at 100%% and every step at 100: everything plays");

        // switched off, the bass is the plain bass again (the lanes are ignored)
        BassSettings off = b; off.seqOn = false; off.seq = SeqPattern (2);
        int same = 0;
        for (long long k = 0; k < 64; ++k)
        {
            const auto p = bassSlot (d, k, root, rows, BassSettings());
            const auto q = bassSlot (d, k, root, rows, off);
            if (p.play == q.play && (! p.play || (p.midi == q.midi && p.gate == q.gate && p.level == q.level))) ++same;
        }
        CHECK (same == 64, "Sequenced bass off: the plain bass, whatever the lanes hold (%d of 64)", same);
        // Vary still works on top, and added notes are one step long and plain
        BassSettings v = b; v.vary = 1.0f; v.seed = 7;
        int added = 0, addedBad = 0, changed = 0;
        for (long long k = 1; k < 400; ++k)
        {
            if (k % d.steps == 0) continue;
            const auto n = bassSlot (d, k, root, rows, v), m = bassSlot (d, k, root, rows, b);
            if (n.play != m.play || n.midi != m.midi) ++changed;
            if (n.play && ! m.play) { ++added; if (n.gate != 1.0f || n.level != seqPlainLevel (v.accentAmt)) ++addedBad; }
        }
        CHECK (changed > 50 && added > 5 && addedBad == 0, "Vary works on the lanes: %d steps changed, %d added (all one step, plain), %d wrong", changed, added, addedBad);
        // Root menu in scale mode changes the passing notes' scale, not the lanes' chord root
        BassSettings sc = v; sc.notes = BassNotesScale; sc.scale = 0; sc.scaleRoot = 2;
        bool inRange = true;
        for (long long k = 0; k < 400; ++k) { const auto n = bassSlot (d, k, root, rows, sc); if (n.play && (n.midi < 24 || n.midi > 96)) inRange = false; }
        CHECK (inRange, "scale mode with a Root: every note stays in range");
    }

    // ---- through the Rhythm: the notes, their length and strength
    {
        Rhythm r = makeRhythm();
        RhythmSettings s = rs (0, 120.0, true, false, true);
        s.bass.seqOn = true;
        s.bass.seq = SeqPattern (0);
        for (int st = 0; st < kSeqSteps; ++st) { s.bass.seq.v[LaneGate][st] = 100; s.bass.seq.v[LaneAccent][st] = 0; }
        s.bass.accentAmt = 1.0f;       // accent 0 -> 40% level
        r.setSettings (s);
        double peak = 0.0;
        bool finite = true;
        for (long i = 0; i < 6 * 48000; ++i)
        {
            float d = 0.0f, b = 0.0f;
            r.tick (d, b);
            if (! std::isfinite (b)) finite = false;
            peak = std::max (peak, (double) std::fabs (b));
        }
        CHECK (finite && peak > 0.001 && peak < 2.0, "Rhythm with Sequenced bass sounds and is finite (peak %.3f)", peak);
        CHECK (r.stats().lastBassIdx >= 0 && r.stats().lastBassIdx < kSeqSteps, "the play marker reports a lane step (%d)", r.stats().lastBassIdx);
    }
}


// ================================================================================================ the third slice: Ratch, Oct, Cond lanes and the edit buttons

static void testSeqLanes3()
{
    std::printf ("--- sequenced bass: Ratch, Oct and Cond lanes, edit buttons\n");
    const PatternDef& d = kPatterns84[0];
    const int root = 0, rows = RowMajor;
    const double fs = 48000.0;

    // ---- the data: seven lanes, the saved forms, the starting values
    {
        CHECK (kSeqLanes == 7 && kSeqBytes == 16 * 7 * 16 && kSeqBytesV1 == 1024, "seven lanes: %d bytes saved, 1024 in the older form", kSeqBytes);
        CHECK (std::string (kSeqLaneNames[LaneRatch]) == "RATCH" && std::string (kSeqLaneNames[LaneOct]) == "OCT" && std::string (kSeqLaneNames[LaneCond]) == "COND", "lane names");
        std::vector<int> seen ((size_t) kSeqBytes, 0);
        for (int p = 0; p < kSeqPatterns; ++p) for (int l = 0; l < kSeqLanes; ++l) for (int st = 0; st < kSeqSteps; ++st) seen[(size_t) seqIndex (p, l, st)]++;
        bool once = true; for (int c : seen) if (c != 1) once = false;
        CHECK (once, "every (pattern, lane, step) has its own byte");
        const SeqPattern p0 (0), p3 (3);
        bool defaults = true;
        for (int st = 0; st < kSeqSteps; ++st)
            if (p0.v[LaneRatch][st] != 1 || p0.v[LaneOct][st] != 2 || p0.v[LaneCond][st] != 0 || p3.v[LaneRatch][st] != 1 || p3.v[LaneOct][st] != 2 || p3.v[LaneCond][st] != 0) defaults = false;
        CHECK (defaults, "starting patterns: one hit, no octave shift, every pass");
        CHECK (seqClamp (LaneRatch, 0) == 1 && seqClamp (LaneRatch, 9) == 4 && seqClamp (LaneOct, -3) == 0 && seqClamp (LaneOct, 9) == 4
                   && seqClamp (LaneCond, 99) == kSeqNumConds - 1 && seqClamp (LanePitch, 101) == 100 && seqClamp (LaneProb, -1) == 0, "lane values are kept in range");
        // an older project (1024 bytes, four lanes): the four lanes keep their place and values, the new three get the starting values
        std::uint8_t v1[kSeqBytesV1], v2[kSeqBytes];
        for (int i = 0; i < kSeqBytesV1; ++i) v1[i] = (std::uint8_t) ((i * 37 + 11) % 101);
        seqUpgradeV1 (v1, v2);
        bool kept = true, news = true;
        for (int p = 0; p < kSeqPatterns; ++p)
            for (int l = 0; l < kSeqLanes; ++l)
                for (int st = 0; st < kSeqSteps; ++st)
                {
                    if (l < kSeqLanesV1 && v2[seqIndex (p, l, st)] != v1[seqIndexV1 (p, l, st)]) kept = false;
                    if (l >= kSeqLanesV1 && v2[seqIndex (p, l, st)] != SeqPattern (p).v[l][st]) news = false;
                }
        CHECK (kept && news, "an older project's four lanes are kept, the new lanes start at their defaults");
    }

    // ---- Cond: which passes play
    {
        auto passes = [] (int cond, long long first, long long last) { std::string o; for (long long p = first; p <= last; ++p) o += seqCondPasses (cond, p) ? '1' : '0'; return o; };
        CHECK (passes (0, 0, 7) == "11111111", "Cond '-': every pass");
        CHECK (passes (1, 0, 7) == "10101010", "Cond 1:2: passes 1, 3, 5, 7 (counting from 1)");
        CHECK (passes (2, 0, 7) == "01010101", "Cond 2:2: passes 2, 4, 6, 8");
        CHECK (passes (3, 0, 8) == "100100100" && passes (4, 0, 8) == "010010010" && passes (5, 0, 8) == "001001001", "Cond 1:3, 2:3, 3:3");
        CHECK (passes (6, 0, 7) == "10001000" && passes (7, 0, 7) == "01000100" && passes (8, 0, 7) == "00100010" && passes (9, 0, 7) == "00010001", "Cond 1:4 .. 4:4");
        CHECK (passes (10, 0, 6) == "0111111" && seqCondPasses (10, -1), "Cond !1: every pass but the first (a count-in plays)");
        CHECK (std::string (kSeqConds[0].name) == "-" && std::string (kSeqConds[1].name) == "1:2" && std::string (kSeqConds[10].name) == "!1", "condition names");
        CHECK (seqFloorDiv (-1, 16) == -1 && seqFloorDiv (-16, 16) == -1 && seqFloorDiv (-17, 16) == -2 && seqFloorDiv (0, 16) == 0 && seqFloorDiv (31, 16) == 1, "pass number from the step count, also before bar 1");

        // through bassSlot: step 1 of the pattern (a note on every pass) with each condition, over 8 bars; locked to the step count
        BassSettings b; b.seqOn = true; b.seq = SeqPattern (0);
        for (int cond : { 0, 1, 2, 5, 9, 10 })
        {
            b.seq.v[LaneCond][0] = (std::uint8_t) cond;
            std::string got, want;
            for (long long bar = -2; bar < 8; ++bar)
            {
                got += bassSlot (d, bar * d.steps, root, rows, b).play ? '1' : '0';
                want += seqCondPasses (cond, bar) ? '1' : '0';
            }
            CHECK (got == want, "Cond %s through the bass: %s (wanted %s)", kSeqConds[cond].name, got.c_str(), want.c_str());
        }
        // the other steps of the bar are not touched by step 1's condition; Prob 0 stays a rest whatever the condition says
        b.seq.v[LaneCond][0] = 1;
        int other = 0;
        for (long long k = 1; k < 16; ++k) if (bassSlot (d, k, root, rows, b).play != (b.seq.v[LaneProb][k] > 0)) ++other;
        CHECK (other == 0, "a condition on one step leaves the other steps alone");
        BassSettings q = b; q.seq.v[LaneCond][2] = 10; q.seq.v[LaneProb][2] = 0;
        CHECK (! bassSlot (d, 2, root, rows, q).play && ! bassSlot (d, 16 + 2, root, rows, q).play, "a rest stays a rest (Prob 0) whatever the condition says");
        // with a loop of the host (the same step count again) the answer is the same
        BassSettings c2 = b; c2.seq.v[LaneCond][0] = 3;     // 1:3
        bool same = true;
        for (long long bar = 0; bar < 12; ++bar) if (bassSlot (d, bar * 16, root, rows, c2).play != bassSlot (d, bar * 16, root, rows, c2).play) same = false;
        CHECK (same, "a condition is a pure function of the step count");
        // Waltz (12 steps): a pass is its bar of 12
        const PatternDef& w = kPatterns84[9];
        BassSettings wz = b; wz.seq.v[LaneCond][0] = 1;
        CHECK (bassSlot (w, 0, root, rows, wz).play && ! bassSlot (w, w.steps, root, rows, wz).play && bassSlot (w, 2 * w.steps, root, rows, wz).play, "Cond counts the rhythm's own bar (Waltz: %d steps)", w.steps);
    }

    // ---- Oct
    {
        BassSettings b; b.seqOn = true; b.seq = SeqPattern (0);
        const int plain = bassSlot (d, 0, root, rows, b).midi;
        int bad = 0;
        for (int oct = 0; oct <= 4; ++oct)
        {
            b.seq.v[LaneOct][0] = (std::uint8_t) oct;
            const int m = bassSlot (d, 0, root, rows, b).midi;
            const int want = plain + 12 * (oct - 2);
            const bool inside = want >= kSeqOctLowest && want <= kSeqOctHighest;
            if (inside ? m != want : (m % 12 != plain % 12 || m < kSeqOctLowest || m > kSeqOctHighest)) { ++bad; std::printf ("  oct value %d gave %d (plain %d)\n", oct, m, plain); }
        }
        CHECK (bad == 0, "Oct moves the note by whole octaves, and a note that would leave the bass range is brought back (%d wrong)", bad);
        b.seq.v[LaneOct][0] = 2;
        CHECK (bassSlot (d, 0, root, rows, b).midi == plain, "Oct 0 changes nothing");
        // every combination of pitch, chord, root, octave stays in 28 .. 83 and keeps its pitch class
        bool ok = true;
        for (int pv = 0; pv <= 100; pv += 5) for (int r = 0; r < 12; ++r) for (int oct = 0; oct <= 4; ++oct)
        {
            const int base = seqPitchMidi (pv, r, RowMinor, false, 0, -1);
            const int m = seqApplyOctave (base, oct);
            if (m % 12 != base % 12) ok = false;
            if (oct != 2 && (m < kSeqOctLowest || m > kSeqOctHighest)) ok = false;
        }
        CHECK (ok, "Oct: pitch class kept, range kept, for every pitch, root and octave");
        // the note a Vary passing note aims at includes the octave of the next step (it only has to stay in range)
        BassSettings v = b; v.vary = 1.0f; v.seed = 9; v.notes = BassNotesScale; v.seq.v[LaneOct][4] = 4;
        bool inRange = true;
        for (long long k = 0; k < 400; ++k) { const auto n = bassSlot (d, k, root, rows, v); if (n.play && (n.midi < 24 || n.midi > 96)) inRange = false; }
        CHECK (inRange, "Oct with Vary and scale notes: every note stays in range");
    }

    // ---- Ratch: pure function side (the slot reports the number of hits) and the clock side (hits are evenly spaced inside the step)
    {
        BassSettings b; b.seqOn = true; b.seq = SeqPattern (0);
        b.seq.v[LaneRatch][0] = 3; b.seq.v[LaneRatch][2] = 4; b.seq.v[LaneRatch][9] = 2;
        CHECK (bassSlot (d, 0, root, rows, b).ratchet == 3 && bassSlot (d, 2, root, rows, b).ratchet == 4 && bassSlot (d, 4, root, rows, b).ratchet == 1, "the slot reports its hits");
        CHECK (bassSlot (d, 0, root, rows, BassSettings()).ratchet == 1, "the plain bass strikes once");
        BassSettings vv = b; vv.vary = 1.0f; vv.seed = 3;
        bool addedOnce = true;
        for (long long k = 1; k < 600; ++k) { if (k % 16 == 0) continue; const auto n = bassSlot (d, k, root, rows, vv), m = bassSlot (d, k, root, rows, b); if (n.play && ! m.play && n.ratchet != 1) addedOnce = false; }
        CHECK (addedOnce, "a note that Vary adds is struck once");
        CHECK (std::fabs (seqRatchetHitSteps (2.0f, 4) - 0.25f) < 1e-6f && std::fabs (seqRatchetHitSteps (0.4f, 2) - 0.2f) < 1e-6f && std::fabs (seqRatchetHitSteps (0.0f, 3) - 1.0f / 3.0f) < 1e-6f,
               "each hit lasts the gate, never more than its own slot");

        // the clock: a bass line of ONE note per bar with 3 hits, at 120 bpm (a step is 6000 samples), 4 bars, free-running
        auto hitTimes = [&] (std::uint8_t ratch, int bars, bool stopHalfway, bool bassOff) {
            Rhythm r = makeRhythm();
            RhythmSettings s = rs (0, 120.0, true, false, true);
            s.bass.seqOn = true; s.bass.seq = SeqPattern (0);
            for (int st = 0; st < kSeqSteps; ++st) { s.bass.seq.v[LaneProb][st] = 0; s.bass.seq.v[LaneRatch][st] = ratch; }
            s.bass.seq.v[LaneProb][4] = 100;                            // one note, on step 5
            r.setSettings (s);
            r.setChord (0, RowMajor, true);
            std::vector<long> t;
            long last = 0;
            const long total = (long) (bars * 16 * 6000);
            for (long i = 0; i < total; ++i)
            {
                if (stopHalfway && i == 4 * 6000 + 2000) { s.run = false; r.setSettings (s); }
                if (bassOff && i == 4 * 6000 + 2000) { s.autoBass = false; r.setSettings (s); }
                float dd, bb; r.tick (dd, bb);
                if (r.stats().bassNotes != last) { for (long j = last; j < r.stats().bassNotes; ++j) t.push_back (i); last = r.stats().bassNotes; }
            }
            return t;
        };
        const auto t3 = hitTimes (3, 4, false, false);
        CHECK (t3.size() == 12, "3 hits a bar for 4 bars: %d notes", (int) t3.size());
        if (t3.size() == 12)
        {
            bool spaced = true;
            for (int bar = 0; bar < 4; ++bar)
            {
                const long a = t3[(size_t) bar * 3], c = t3[(size_t) bar * 3 + 1], e = t3[(size_t) bar * 3 + 2];
                if (std::labs ((c - a) - 2000) > 2 || std::labs ((e - c) - 2000) > 2) spaced = false;
                if (std::labs (a - (bar * 16 * 6000 + 4 * 6000)) > 2) spaced = false;
            }
            CHECK (spaced, "the three hits of a step are 2000 samples apart (a third of the step) and the first is on the step");
        }
        const auto t1 = hitTimes (1, 4, false, false), t4 = hitTimes (4, 4, false, false);
        CHECK (t1.size() == 4 && t4.size() == 16, "1 hit and 4 hits a bar: %d and %d notes", (int) t1.size(), (int) t4.size());
        const auto ts = hitTimes (4, 4, true, false), tb = hitTimes (4, 4, false, true);
        CHECK (ts.size() == 2 && tb.size() == 2, "Stop (or Auto bass off) in the middle of a 4-hit step: only the two hits before it sound (%d and %d notes)", (int) ts.size(), (int) tb.size());
        bool tail = true; for (long t : ts) if (t > 4 * 6000 + 2000 + 2) tail = false;
        for (long t : tb) if (t > 4 * 6000 + 2000 + 2) tail = false;
        CHECK (tail, "no hit after Stop or after Auto bass is switched off");
    }

    // ---- the edit buttons
    {
        auto same = [] (const SeqPattern& a, const SeqPattern& b) { return a == b; };
        SeqPattern p (2);
        for (int l = 0; l < kSeqLanes; ++l) for (int s = 0; s < kSeqSteps; ++s) p.v[l][s] = (std::uint8_t) seqClamp (l, (l * 13 + s * 7 + 3) % 101);

        // Reverse: whole steps, every lane, only the steps the rhythm uses
        SeqPattern r = p; seqApplyEdit (r, SeqEditReverse, 12, 7, 1);
        bool rev = true, tailKept = true;
        for (int l = 0; l < kSeqLanes; ++l) { for (int s = 0; s < 12; ++s) if (r.v[l][s] != p.v[l][11 - s]) rev = false; for (int s = 12; s < 16; ++s) if (r.v[l][s] != p.v[l][s]) tailKept = false; }
        CHECK (rev && tailKept, "Reverse: steps 1..12 backwards in every lane, steps 13..16 untouched");
        seqApplyEdit (r, SeqEditReverse, 12, 7, 1);
        CHECK (same (r, p), "Reverse twice is the pattern again");

        // Inverse: PITCH upside down inside its own range; OCT turned round; twice = the pattern
        SeqPattern iv = p; seqApplyEdit (iv, SeqEditInverse, 16, 7, 1);
        int lo = 100, hi = 0; for (int s = 0; s < 16; ++s) { lo = std::min (lo, (int) p.v[LanePitch][s]); hi = std::max (hi, (int) p.v[LanePitch][s]); }
        bool inv = true;
        for (int s = 0; s < 16; ++s) { if (iv.v[LanePitch][s] != lo + hi - p.v[LanePitch][s]) inv = false; if (iv.v[LaneOct][s] != 4 - p.v[LaneOct][s]) inv = false; if (iv.v[LaneProb][s] != p.v[LaneProb][s] || iv.v[LaneGate][s] != p.v[LaneGate][s]) inv = false; }
        CHECK (inv, "Inverse: PITCH mirrored inside its range (%d..%d), OCT turned round, other lanes untouched", lo, hi);
        seqApplyEdit (iv, SeqEditInverse, 16, 7, 1);
        CHECK (same (iv, p), "Inverse twice is the pattern again");
        SeqPattern flat (0); for (int s = 0; s < 16; ++s) flat.v[LanePitch][s] = 40;
        SeqPattern flat2 = flat; seqApplyEdit (flat2, SeqEditInverse, 16, 7, 1);
        CHECK (same (flat, flat2), "Inverse of a flat line changes nothing");

        // Transpose: one note of the pool up, round at the top, other lanes untouched
        CHECK (seqPitchMove (0, 7, 1, true) == 17 && seqPitchMove (100, 7, 1, true) == 0 && seqPitchMove (100, 7, 1, false) == 100 && seqPitchMove (0, 7, -1, false) == 0, "pool steps: up one note, round or stop at the ends");
        SeqPattern tr = p; seqApplyEdit (tr, SeqEditTranspose, 16, 15, 1);
        bool up = true;
        for (int s = 0; s < 16; ++s) { if (tr.v[LanePitch][s] != seqPitchMove (p.v[LanePitch][s], 15, 1, true)) up = false; for (int l = 1; l < kSeqLanes; ++l) if (tr.v[l][s] != p.v[l][s]) up = false; }
        CHECK (up, "Transpose: every PITCH one note of the pool up (15-note scale pool), other lanes untouched");
        SeqPattern t7 = p; for (int i = 0; i < 7; ++i) seqApplyEdit (t7, SeqEditTranspose, 16, 7, 1);
        bool snapped = true; for (int s = 0; s < 16; ++s) if (t7.v[LanePitch][s] != seqPitchMove (p.v[LanePitch][s], 7, 0, false)) snapped = false;
        CHECK (snapped, "Transpose seven times through a seven-note pool comes back to the (snapped) start");
        // what the ear hears: the note moves up by one chord note
        {
            SeqPattern a (0); SeqPattern b = a; seqApplyEdit (b, SeqEditTranspose, 16, 7, 1);
            const int m0 = seqPitchMidi (a.v[LanePitch][0], 0, RowMajor, false, 0, -1), m1 = seqPitchMidi (b.v[LanePitch][0], 0, RowMajor, false, 0, -1);
            CHECK (m0 == 36 && m1 == 40, "Transpose in a major chord: the root goes up to the third (%d to %d)", m0, m1);
        }

        // Mutate: seeded, the same key the same result, a new key a new one, ranges kept, other lanes and steps beyond the bar untouched
        SeqPattern m1 = p, m2 = p, m3 = p;
        seqApplyEdit (m1, SeqEditMutate, 16, 7, 100); seqApplyEdit (m2, SeqEditMutate, 16, 7, 100); seqApplyEdit (m3, SeqEditMutate, 16, 7, 101);
        CHECK (same (m1, m2) && ! same (m1, m3), "Mutate: the same key gives the same result, another key another");
        int pitchChanged = 0, gateChanged = 0, toggled = 0, steps = 0, rangeBad = 0, otherBad = 0, tailBad = 0;
        for (std::uint64_t key = 0; key < 400; ++key)
        {
            SeqPattern m = SeqPattern (0); for (int s = 0; s < 16; ++s) { m.v[LanePitch][s] = (std::uint8_t) (s * 6); m.v[LaneProb][s] = 100; m.v[LaneGate][s] = 55; }
            const SeqPattern o = m;
            seqApplyEdit (m, SeqEditMutate, 12, 7, key);
            for (int s = 0; s < 16; ++s)
            {
                if (s < 12) { ++steps; if (m.v[LanePitch][s] != o.v[LanePitch][s]) ++pitchChanged; if (m.v[LaneGate][s] != o.v[LaneGate][s]) ++gateChanged; if (m.v[LaneProb][s] != o.v[LaneProb][s]) ++toggled; }
                else for (int l = 0; l < kSeqLanes; ++l) if (m.v[l][s] != o.v[l][s]) ++tailBad;
                for (int l = 0; l < kSeqLanes; ++l) if (m.v[l][s] < seqLaneMin (l) || m.v[l][s] > seqLaneMax (l)) ++rangeBad;
                if (m.v[LaneRatch][s] != o.v[LaneRatch][s] || m.v[LaneOct][s] != o.v[LaneOct][s] || m.v[LaneCond][s] != o.v[LaneCond][s] || m.v[LaneAccent][s] != o.v[LaneAccent][s]) ++otherBad;
            }
        }
        const double pc = (double) pitchChanged / steps, gc = (double) gateChanged / steps, tc = (double) toggled / steps;
        CHECK (pc > 0.45 && pc < 0.70, "Mutate changes about 60%% of the notes (%.0f%%)", pc * 100.0);
        CHECK (gc > 0.10 && gc < 0.25 && tc > 0.03 && tc < 0.11, "Mutate changes about 25%% of the gates: %.0f%% a new length, %.0f%% on / off", gc * 100.0, tc * 100.0);
        CHECK (rangeBad == 0 && otherBad == 0 && tailBad == 0, "Mutate keeps every value in range and leaves Accent, Ratch, Oct, Cond and the steps beyond the bar alone (%d, %d, %d)", rangeBad, otherBad, tailBad);
    }

    // ---- fuzz: random lanes (all seven) with random settings for 40 s, one bass line, finite and bounded; and silent after Stop
    {
        std::mt19937 g (11);
        Rhythm r = makeRhythm();
        RhythmSettings s = rs (0, 140.0, true, false, true);
        s.bass.seqOn = true;
        r.setSettings (s); r.setChord (0, RowMinor, true);
        bool finite = true; double mx = 0.0;
        for (long i = 0; i < (long) (40.0 * fs); ++i)
        {
            if (i % 2048 == 0)
            {
                s = rs ((int) (g() % 10), 80.0 + (double) (g() % 120), true, false, true);
                s.bass.seqOn = true; s.bass.direction = (int) (g() % 5); s.bass.vary = (float) (g() % 101) / 100.0f; s.bass.seed = (int) (g() % 1000);
                s.bass.prob = (float) (g() % 101) / 100.0f; s.bass.gateAmt = (float) (g() % 101) / 100.0f; s.bass.accentAmt = (float) (g() % 101) / 100.0f;
                s.bass.notes = (int) (g() % 2); s.bass.scale = (int) (g() % 28);
                for (int l = 0; l < kSeqLanes; ++l) for (int st = 0; st < kSeqSteps; ++st) s.bass.seq.v[l][st] = (std::uint8_t) (seqLaneMin (l) + (int) (g() % (unsigned) (seqLaneMax (l) - seqLaneMin (l) + 1)));
                r.setSettings (s);
                if (g() % 40 == 0) r.setChord ((int) (g() % 12), (int) (1 + g() % 7), true);
            }
            float dd, bb; r.tick (dd, bb);
            if (! std::isfinite (dd) || ! std::isfinite (bb)) finite = false;
            mx = std::max (mx, (double) std::fabs (bb));
        }
        CHECK (finite && mx < 2.0, "fuzz: all seven lanes, random settings, 40 s: finite, bass peak %.3f", mx);
        s.run = false; r.setSettings (s);
        double tailPeak = 0.0;
        for (long i = 0; i < (long) (0.5 * fs); ++i) { float dd, bb; r.tick (dd, bb); if (i > (long) (0.1 * fs)) tailPeak = std::max (tailPeak, (double) std::fabs (bb)); }
        CHECK (tailPeak < 1.0e-4, "after Stop the bass is silent (%.2g)", tailPeak);
    }
}


// ================================================================================================ the fourth slice: Chain

static void testChain()
{
    std::printf ("--- sequenced bass: Chain\n");
    const PatternDef& d = kPatterns84[0];
    const int root = 0, rows = RowMajor;

    // ---- which pattern plays on which pass
    {
        std::uint8_t plays[kSeqPatterns] = {};
        CHECK (seqChainPattern (plays, 0) == -1 && seqChainTotal (plays) == 0, "no plays anywhere: no chain");
        plays[0] = 1; plays[2] = 2; plays[5] = 1;                       // patterns 1, 3, 3, 6 (numbers on the panel)
        std::string got;
        for (long long p = 0; p < 12; ++p) got += std::to_string (seqChainPattern (plays, p)) + ",";
        CHECK (got == "0,2,2,5,0,2,2,5,0,2,2,5,", "plays 1, 0, 2, 0, 0, 1: the order is 1 3 3 6 and round again (%s)", got.c_str());
        CHECK (seqChainPattern (plays, -1) == 5 && seqChainPattern (plays, -4) == 0 && seqChainPattern (plays, -5) == 5, "a count-in before bar 1 counts back from the end");
        plays[15] = 200;
        CHECK (seqChainTotal (plays) == 4 + kChainMaxPlays, "plays above %d count as %d", kChainMaxPlays, kChainMaxPlays);
        std::uint8_t one[kSeqPatterns] = {}; one[7] = 3;
        bool all = true; for (long long p = -5; p < 20; ++p) if (seqChainPattern (one, p) != 7) all = false;
        CHECK (all, "one pattern alone just keeps playing");
    }

    // ---- through the bass line: every pattern has its own first note, so we can hear which one plays
    {
        BassSettings b; b.seqOn = true; b.seq = SeqPattern (0);
        const int firstPitch[4] = { 0, 14, 29, 50 };
        for (int i = 0; i < kSeqPatterns; ++i)
        {
            b.chainPats[i] = SeqPattern (i);
            b.chainPats[i].v[LaneProb][0] = 100;
            b.chainPats[i].v[LanePitch][0] = (std::uint8_t) firstPitch[i % 4];
            b.chainPats[i].v[LaneCond][0] = 0; b.chainPats[i].v[LaneOct][0] = 2;
        }
        b.seq.v[LanePitch][0] = 100; b.seq.v[LaneProb][0] = 100;        // the chosen pattern: the highest note
        auto first = [&] (long long bar, const PatternDef& pd) { return bassSlot (pd, bar * pd.steps, root, rows, b); };
        auto want = [&] (int pat) { return seqPitchMidi (firstPitch[pat % 4], root, rows, false, 0, -1); };

        // chain off: the chosen pattern
        b.chainPlays[1] = 1; b.chainPlays[2] = 2;
        CHECK (first (0, d).midi == seqPitchMidi (100, root, rows, false, 0, -1) && first (3, d).midi == first (0, d).midi, "Chain off: the chosen pattern plays, whatever the plays say");
        b.chainOn = true;
        bool ok = true; std::string order;
        const int expect[9] = { 1, 2, 2, 1, 2, 2, 1, 2, 2 };
        for (int bar = 0; bar < 9; ++bar)
        {
            const auto n = first (bar, d);
            if (! n.play || n.midi != want (expect[bar])) ok = false;
            order += std::to_string (bassChainPattern ((long long) bar * d.steps + 5, d.steps, b)) + ",";
        }
        CHECK (ok, "Chain on, plays 1 and 2 on patterns 2 and 3: the bass follows 2 3 3 2 3 3 ...");
        CHECK (order == "1,2,2,1,2,2,1,2,2,", "bassChainPattern says the same (%s)", order.c_str());
        CHECK (bassChainPattern (5, d.steps, b) == 1 && bassChainPattern (d.steps - 1, d.steps, b) == 1 && bassChainPattern (d.steps, d.steps, b) == 2, "a pattern changes exactly on the bar line");
        ok = true;
        for (long long bar = -3; bar < 0; ++bar) { const auto n = first (bar, d); const int pat = seqChainPattern (b.chainPlays, bar); if (! n.play || n.midi != want (pat)) ok = false; }
        CHECK (ok, "also in the count-in before bar 1");
        // the same step count gives the same answer (locked to the host, loops and jumps)
        bool same = true;
        for (long long bar = 0; bar < 30; ++bar) if (first (bar, d).midi != first (bar + 3 * 7, d).midi - (first (bar + 21, d).midi - first (bar + 21, d).midi)) same = false;
        CHECK (same, "a pure function of the step count");
        // a rhythm with another bar length: a pass is its own bar
        const PatternDef& w = kPatterns84[9];
        ok = true;
        for (int bar = 0; bar < 6; ++bar) if (first (bar, w).midi != want (expect[bar])) ok = false;
        CHECK (ok, "Waltz (%d steps a bar): one pattern a bar", w.steps);
        // no plays: back to the chosen pattern; chain on but Sequenced bass off: the plain bass, untouched
        BassSettings none = b; for (auto& x : none.chainPlays) x = 0;
        CHECK (bassSlot (d, 0, root, rows, none).midi == seqPitchMidi (100, root, rows, false, 0, -1) && bassChainPattern (0, d.steps, none) == -1, "Chain on with no plays: the chosen pattern plays");
        BassSettings plain; plain.chainOn = true; plain.chainPlays[3] = 2;
        CHECK (bassChainPattern (0, d.steps, plain) == -1 && ! (plain.seqOn), "Sequenced bass off: the chain is not looked at");
        // Cond counts passes from the step count, not from the pattern: 1:2 in two chained patterns
        BassSettings c = b; for (int i : { 1, 2 }) c.chainPats[i].v[LaneCond][0] = 1;
        std::string played; for (int bar = 0; bar < 6; ++bar) played += first (bar, d).play ? '1' : '0';
        (void) played;
        bool condOk = true;
        for (int bar = 0; bar < 6; ++bar) if (bassSlot (d, (long long) bar * d.steps, root, rows, c).play != seqCondPasses (1, bar)) condOk = false;
        CHECK (condOk, "Cond keeps counting bars across the chain");
    }

    // ---- the clock: the pattern shown by the stats follows the bars, and stopping / jumping keeps it locked
    {
        Rhythm r = makeRhythm();
        RhythmSettings s = rs (0, 120.0, true, false, true);
        s.bass.seqOn = true; s.bass.chainOn = true;
        for (int i = 0; i < kSeqPatterns; ++i) s.bass.chainPats[i] = SeqPattern (i);
        s.bass.chainPlays[4] = 1; s.bass.chainPlays[9] = 2;
        r.setSettings (s); r.setChord (0, RowMajor, true);
        std::string seen; int last = -2;
        for (long i = 0; i < (long) (5.5 * 16 * 6000); ++i)            // five and a half bars at 120 bpm (6000 samples a step)
        {
            float dd, bb; r.tick (dd, bb);
            const int p = r.stats().lastBassPat;
            if (p != last) { seen += std::to_string (p) + ","; last = p; }
        }
        CHECK (seen == "4,9,4,9,", "the running rhythm walks the chain 5 10 10 5 10 10 (the stats change at %s)", seen.c_str());
        // host lock: jumping to bar 5 of the host plays the pattern of bar 5
        Rhythm h = makeRhythm();
        h.setHost (true, 63.5);
        h.setSettings (s); h.setChord (0, RowMajor, true);
        for (long i = 0; i < 12000; ++i) { h.setHost (true, 63.5 + (double) i / 6000.0); float dd, bb; h.tick (dd, bb); }
        const int want = seqChainPattern (s.bass.chainPlays, 4);
        CHECK (h.stats().lastBassPat == want, "locked to the host at bar 5: pattern %d plays (wanted %d)", h.stats().lastBassPat, want);
    }

    // ---- fuzz: plays, patterns and settings change every block
    {
        std::mt19937 g (21);
        Rhythm r = makeRhythm();
        RhythmSettings s = rs (0, 140.0, true, false, true);
        r.setSettings (s); r.setChord (0, RowMinor, true);
        bool finite = true; double mx = 0.0;
        for (long i = 0; i < (long) (30.0 * 48000.0); ++i)
        {
            if (i % 1024 == 0)
            {
                s = rs ((int) (g() % 10), 80.0 + (double) (g() % 120), true, false, true);
                s.bass.seqOn = true; s.bass.chainOn = (g() % 4) != 0;
                for (int p = 0; p < kSeqPatterns; ++p)
                {
                    s.bass.chainPlays[p] = (std::uint8_t) (g() % 12);
                    for (int l = 0; l < kSeqLanes; ++l) for (int st = 0; st < kSeqSteps; ++st)
                        s.bass.chainPats[p].v[l][st] = (std::uint8_t) (seqLaneMin (l) + (int) (g() % (unsigned) (seqLaneMax (l) - seqLaneMin (l) + 1)));
                }
                s.bass.vary = (float) (g() % 101) / 100.0f; s.bass.seed = (int) (g() % 1000);
                r.setSettings (s);
            }
            float dd, bb; r.tick (dd, bb);
            if (! std::isfinite (dd) || ! std::isfinite (bb)) finite = false;
            mx = std::max (mx, (double) std::fabs (bb));
        }
        CHECK (finite && mx < 2.0, "fuzz: chain, plays and lanes changed at random for 30 s: finite, bass peak %.3f", mx);
    }
}

static void testBassSeq()
{
    // ---- the 28 scales as data
    {
        CHECK (kNumScales == 28, "28 scales (%d)", kNumScales);
        CHECK (std::string (kScaleNames[0]) == "Major (Ionian)" && std::string (kScaleNames[17]) == "Minor Pentatonic"
               && std::string (kScaleNames[27]) == "Chromatic" && std::string (kScaleNames[26]) == "Prometheus", "scale names and order are the Fractal-Garden list");
        const int size[28] = { 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 5, 5, 6, 5, 5, 5, 5, 6, 8, 8, 6, 12 };
        int badRoot = 0, badSize = 0;
        for (int sc = 0; sc < kNumScales; ++sc)
        {
            if ((scaleMask (sc) & 1u) == 0 || scaleMask (sc) >= 4096u) ++badRoot;
            if (scaleSize (sc) != size[sc]) { ++badSize; std::printf ("  scale %d has %d notes, expected %d\n", sc, scaleSize (sc), size[sc]); }
        }
        CHECK (badRoot == 0 && badSize == 0, "every scale has its root and the right number of notes (%d, %d wrong)", badRoot, badSize);
        CHECK (scaleMask (0) == ((1u << 0) | (1u << 2) | (1u << 4) | (1u << 5) | (1u << 7) | (1u << 9) | (1u << 11)), "Major is 0 2 4 5 7 9 11");
        CHECK (scaleMask (17) == ((1u << 0) | (1u << 3) | (1u << 5) | (1u << 7) | (1u << 10)), "Minor Pentatonic is 0 3 5 7 10");
        CHECK (stepInScale (0, 0, 60, 1) == 62 && stepInScale (0, 0, 60, -1) == 59, "C major: a step above C is D, below is B");
        CHECK (stepInScale (17, 9, 57, 1) == 60 && stepInScale (17, 9, 57, -1) == 55, "A minor pentatonic: above A is C, below is G");
        CHECK (stepInScale (0, 0, 61, 1) == 62 && stepInScale (0, 0, 61, -1) == 60, "a note outside the scale goes to the next scale note either way");
        CHECK (stepInScale (27, 5, 50, 1) == 51 && stepInScale (27, 5, 50, -1) == 49, "Chromatic: one semitone");
    }

    // ---- the play orders
    {
        BassSettings b;
        int badForward = 0;
        for (int L : { 8, 12, 16 })
            for (long long k = -40; k < 200; ++k)
                if (bassStepIndex (k, L, b) != (int) posModLL (k, L)) ++badForward;
        CHECK (badForward == 0, "Forward is the step count modulo the length, also before bar 1 (%d wrong)", badForward);

        b.direction = DirPendulum;
        {
            std::string got, want;
            for (int k = 0; k < 32; ++k) got += std::to_string (bassStepIndex (k, 16, b)) + " ";
            for (int k = 0; k < 16; ++k) want += std::to_string (k) + " ";
            for (int k = 14; k >= 1; --k) want += std::to_string (k) + " ";
            want += "0 1 ";
            CHECK (got == want, "Pendulum 16: %s", got.c_str());
        }
        for (int dir = 0; dir < kNumDirections; ++dir)
            for (int L : { 8, 12, 16 })
            {
                b.direction = dir; b.seed = 41;
                int bad = 0, notSame = 0;
                for (long long k = -20; k < 700; ++k)
                {
                    const int i = bassStepIndex (k, L, b);
                    if (i < 0 || i >= L) ++bad;
                    if (bassStepIndex (k, L, b) != i) ++notSame;
                }
                CHECK (bad == 0 && notSame == 0, "%s, %d steps: always inside the bar, always the same answer for the same count (%d, %d wrong)", kDirectionNames[dir], L, bad, notSame);
            }
        // Random no-repeat: every step exactly once per pass, and the passes differ
        {
            b.direction = DirRandomNoRepeat; b.seed = 7;
            int bad = 0, same = 0;
            std::vector<int> prev;
            for (int pass = 0; pass < 30; ++pass)
            {
                std::vector<int> seen (16, 0), cur;
                for (int i = 0; i < 16; ++i) { const int v = bassStepIndex (pass * 16 + i, 16, b); ++seen[(size_t) v]; cur.push_back (v); }
                for (int c : seen) if (c != 1) ++bad;
                if (cur == prev) ++same;
                prev = cur;
            }
            CHECK (bad == 0 && same == 0, "Random no-repeat plays every step once per pass, a new order each pass (%d, %d wrong)", bad, same);
        }
        // Drunk walk: inside a 256-step stretch each move is one left, one right or stay (round the loop)
        {
            b.direction = DirDrunk; b.seed = 9;
            int bad = 0, moves[3] = { 0, 0, 0 };
            for (int k = 1; k < 256; ++k)
            {
                int d = bassStepIndex (k, 16, b) - bassStepIndex (k - 1, 16, b);
                if (d > 8) d -= 16;
                if (d < -8) d += 16;
                if (d < -1 || d > 1) ++bad; else ++moves[d + 1];
            }
            CHECK (bad == 0 && moves[0] > 50 && moves[2] > 50 && moves[1] > 15, "Drunk walk moves by one or stays (left %d, stay %d, right %d, %d too far)", moves[0], moves[1], moves[2], bad);
        }
        // Chance mix reaches every step, and the seed changes the random orders
        {
            b.direction = DirChanceMix; b.seed = 3;
            std::vector<int> seen (16, 0);
            for (int k = 0; k < 3000; ++k) ++seen[(size_t) bassStepIndex (k, 16, b)];
            int missing = 0;
            for (int c : seen) if (c == 0) ++missing;
            CHECK (missing == 0, "Chance mix visits every step (%d missing)", missing);
        }
        for (int dir : { (int) DirDrunk, (int) DirRandomNoRepeat, (int) DirChanceMix })
        {
            BassSettings a, c; a.direction = c.direction = dir; a.seed = 1; c.seed = 2;
            int diff = 0;
            for (int k = 0; k < 200; ++k) if (bassStepIndex (k, 16, a) != bassStepIndex (k, 16, c)) ++diff;
            CHECK (diff > 20, "%s: a different seed gives a different order (%d of 200 steps differ)", kDirectionNames[dir], diff);
        }
    }

    // ---- the plain bass is note for note the milestone 3 bass (every rhythm, every root, every chord type)
    {
        long compared = 0, bad = 0;
        BassSettings plain;
        BassSettings idle; idle.seed = 321; idle.scale = 9; idle.notes = BassNotesScale;       // everything but Direction and Vary set: still plain
        for (int pat = 0; pat < kNumRhythms84 + kNumRhythms27; ++pat)
            for (int root = 0; root < 12; ++root)
                for (int rows = 1; rows <= 7; ++rows)
                {
                    const PatternDef& d = anyPattern (pat);
                    for (long long k = 0; k < 2 * d.steps + 3; ++k)
                    {
                        const auto want = plainNote (d, (int) (k % d.steps), root, rows);
                        ++compared;
                        if (! sameNote (bassSlot (d, k, root, rows, plain), want) || ! sameNote (bassSlot (d, k, root, rows, idle), want)) ++bad;
                    }
                }
        CHECK (bad == 0, "plain bass (Forward, Vary 0): %ld slots identical to the milestone 3 bass (%ld differ)", compared, bad);
    }

    // ---- Vary
    {
        const PatternDef& d = kPatterns84[0];            // Rock 1: R.R.F.R.R.R.F.R.
        const int root = 0, rows = RowMajor;
        const int L = d.steps, bars = 64;
        auto altered = [&] (const BassSettings& b, long long k)
        {
            return ! sameNote (bassSlot (d, k, root, rows, b), plainNote (d, (int) (k % L), root, rows));
        };
        for (int notes : { (int) BassNotesChord, (int) BassNotesScale })
        {
            BassSettings lo, mid, hi;
            lo.vary = 0.25f; mid.vary = 0.5f; hi.vary = 1.0f;
            for (BassSettings* b : { &lo, &mid, &hi }) { b->notes = notes; b->scale = 17; b->seed = 3; }
            int nestBad = 0, downbeatBad = 0, dropped = 0, moved = 0, added = 0, rangeBad = 0;
            int pool[4] = { 0, chordShape (rows).three[1], 7, 12 };
            int chordBad = 0, scaleBad = 0;
            for (long long k = 0; k < (long long) L * bars; ++k)
            {
                if (altered (lo, k) && ! altered (mid, k)) ++nestBad;
                if (altered (mid, k) && ! altered (hi, k)) ++nestBad;
                if (k % L == 0 && (altered (lo, k) || altered (mid, k) || altered (hi, k))) ++downbeatBad;
                const auto n = bassSlot (d, k, root, rows, hi);
                const auto p = plainNote (d, (int) (k % L), root, rows);
                if (n.play && (n.midi < kBassLowest || n.midi > kBassHighest)) ++rangeBad;
                if (p.play && ! n.play) ++dropped;
                else if (p.play && n.play && n.midi != p.midi)
                {
                    ++moved;
                    if (notes == BassNotesChord) { bool ok = false; for (int o : pool) if (n.midi == kBassBase + root + o) ok = true; if (! ok) ++chordBad; }
                    else if (! inScale (17, root, n.midi)) ++scaleBad;
                }
                else if (! p.play && n.play)
                {
                    ++added;
                    if (notes == BassNotesChord) { bool ok = false; for (int o : pool) if (n.midi == kBassBase + root + o) ok = true; if (! ok) ++chordBad; }
                    else if (! inScale (17, root, n.midi)) ++scaleBad;
                }
            }
            const int noteSlots = 7 * bars, restSlots = 8 * bars;      // not counting the first slot of each bar
            CHECK (nestBad == 0, "Vary (%s): a slot changed at a low setting stays changed at a higher one (%d break this)", kBassNotesNames[notes], nestBad);
            CHECK (downbeatBad == 0, "Vary (%s): the first slot of a bar is never touched (%d touched)", kBassNotesNames[notes], downbeatBad);
            CHECK (rangeBad == 0, "Vary (%s): every note is inside MIDI %d to %d (%d outside)", kBassNotesNames[notes], kBassLowest, kBassHighest, rangeBad);
            CHECK (dropped > noteSlots * 0.2 && dropped < noteSlots * 0.4, "Vary 1 (%s): %d of %d notes dropped (about 30%%)", kBassNotesNames[notes], dropped, noteSlots);
            CHECK (moved > noteSlots * 0.2 && moved < noteSlots * 0.4, "Vary 1 (%s): %d of %d notes moved (about 30%%)", kBassNotesNames[notes], moved, noteSlots);
            CHECK (added > restSlots * 0.35 && added < restSlots * 0.55, "Vary 1 (%s): %d of %d rests filled (about 45%%)", kBassNotesNames[notes], added, restSlots);
            CHECK (chordBad == 0 && scaleBad == 0, "Vary (%s): every moved or added note is %s (%d, %d wrong)", kBassNotesNames[notes],
                   notes == BassNotesChord ? "a chord note" : "a note of the scale", chordBad, scaleBad);
            std::printf ("bass vary 1, %s, %d bars of Rock 1: %d dropped, %d moved, %d added\n", kBassNotesNames[notes], bars, dropped, moved, added);
        }
        // Vary 0 changes nothing, whatever else is set
        {
            BassSettings b; b.vary = 0.0f; b.notes = BassNotesScale; b.scale = 5; b.seed = 77;
            int bad = 0;
            for (long long k = 0; k < 200; ++k) if (altered (b, k)) ++bad;
            CHECK (bad == 0, "Vary 0 changes nothing (%d changed)", bad);
        }
        // a passing note is a scale step from the note that comes next (Rock 1, C major chord, C major scale)
        {
            BassSettings b; b.vary = 1.0f; b.notes = BassNotesScale; b.scale = 0; b.seed = 5;
            int checked = 0, bad = 0;
            for (long long k = 0; k < (long long) L * bars; ++k)
            {
                const auto p = plainNote (d, (int) (k % L), root, rows);
                const auto n = bassSlot (d, k, root, rows, b);
                if (p.play || ! n.play) continue;
                int next = -1;                                               // the next note of the written line
                for (int j = 1; j <= L && next < 0; ++j) if (d.bass[(k + j) % L] != '.') next = 36 + root + oldBassOffset (d.bass[(k + j) % L], rows);
                ++checked;
                if (n.midi != stepInScale (0, root, next, 1) && n.midi != stepInScale (0, root, next, -1)) ++bad;
            }
            CHECK (checked > 100 && bad == 0, "passing notes sit one scale step above or below the next note (%d checked, %d wrong)", checked, bad);
        }
        // the seed repeats and changes the dice
        {
            BassSettings a, b, c; a.vary = b.vary = c.vary = 0.7f; a.seed = b.seed = 12; c.seed = 13;
            int same = 0, diff = 0;
            for (long long k = 0; k < 400; ++k)
            {
                if (sameNote (bassSlot (d, k, root, rows, a), bassSlot (d, k, root, rows, b))) ++same;
                if (! sameNote (bassSlot (d, k, root, rows, a), bassSlot (d, k, root, rows, c))) ++diff;
            }
            CHECK (same == 400 && diff > 20, "the same seed gives the same line (%d of 400), another seed a different one (%d differ)", same, diff);
        }
        // every root, every chord type, every scale: always a sane note
        {
            int bad = 0;
            for (int sc = 0; sc < kNumScales; ++sc)
                for (int root2 = 0; root2 < 12; ++root2)
                    for (int rows2 : { 1, 2, 4, 7 })
                        for (int dir = 0; dir < kNumDirections; ++dir)
                            for (long long k = 0; k < 40; ++k)
                            {
                                BassSettings b; b.vary = 1.0f; b.notes = BassNotesScale; b.scale = sc; b.direction = dir; b.seed = 99;
                                const auto n = bassSlot (kPatterns84[3], k, root2, rows2, b);
                                if (n.play && (n.midi < kBassLowest || n.midi > kBassHighest)) ++bad;
                            }
            CHECK (bad == 0, "all 28 scales, 12 roots, 4 chord types, 5 directions: every note inside the bass range (%d outside)", bad);
        }
    }

    // ---- the bass through the Rhythm
    const double fs = 48000.0;
    // free-running: what plays on step number i is bassSlot (i), also with an order that is not a whole number of bars (Pendulum: 30 steps)
    for (int dir : { (int) DirForward, (int) DirPendulum, (int) DirDrunk, (int) DirChanceMix })
    {
        Rhythm r = makeRhythm();
        RhythmSettings s = rs (0, 120.0, true, false, true);
        s.bass.direction = dir; s.bass.vary = 0.6f; s.bass.notes = BassNotesScale; s.bass.scale = 17; s.bass.seed = 21;
        r.setSettings (s);
        long steps = 0, bad = 0, notes = 0;
        long lastFired = 0, lastBass = 0;
        for (long i = 0; i < (long) (24.0 * fs); ++i)
        {
            float d, b;
            r.tick (d, b);
            if (r.stats().stepsFired != lastFired)
            {
                const long idx = lastFired;                       // 0-based number of the step that just fired
                lastFired = r.stats().stepsFired;
                const bool played = r.stats().bassNotes != lastBass;
                lastBass = r.stats().bassNotes;
                const auto want = bassSlot (kPatterns84[0], idx, 0, RowMajor, s.bass);
                ++steps;
                if (played) ++notes;
                if (played != want.play || (played && r.stats().lastBassMidi != want.midi)) ++bad;
            }
        }
        CHECK (steps >= 190 && bad == 0 && notes > 40, "free-running, %s: %ld steps, every one plays what the step count says (%ld wrong, %ld notes)", kDirectionNames[dir], steps, bad, notes);
    }
    // the plain bass keeps the old rule across rhythm changes while running (the pass count is rebuilt for each cycle)
    {
        Rhythm r = makeRhythm();
        RhythmSettings s = rs (0, 150.0, true, false, true);
        r.setSettings (s);
        long lastFired = 0, lastBass = 0, bad = 0, steps = 0;
        int pat = 0;
        for (long i = 0; i < (long) (30.0 * fs); ++i)
        {
            if (i % (long) (5.0 * fs) == 0) { pat = (pat + 3) % 10; s.pattern = pat; r.setSettings (s); }
            float d, b;
            r.tick (d, b);
            if (r.stats().stepsFired != lastFired)
            {
                lastFired = r.stats().stepsFired;
                const bool played = r.stats().bassNotes != lastBass;
                lastBass = r.stats().bassNotes;
                const auto want = plainNote (kPatterns84[pat], r.stats().lastStep, 0, RowMajor);
                ++steps;
                if (played != want.play || (played && r.stats().lastBassMidi != want.midi)) ++bad;
            }
        }
        CHECK (steps > 150 && bad == 0, "plain bass while the rhythm changes (Rock 2, Latin, Tango...): %ld steps, %ld differ from the old rule", steps, bad);
    }
    // locked to a host: the line depends on the host's own step count, so it is the same after a loop, a jump, or when another
    // instance joins late
    {
        BassSettings bs; bs.direction = DirPendulum; bs.vary = 0.5f; bs.notes = BassNotesScale; bs.scale = 0; bs.seed = 8;
        auto observe = [&] (Rhythm& r, double& host, double toHost, std::vector<long long>& keys, std::vector<BassNote>& notes)
        {
            const double inc = 120.0 / (15.0 * fs);
            long lastFired = r.stats().stepsFired, lastBass = r.stats().bassNotes;
            long n = 0;
            while (host < toHost)
            {
                if (n++ % 64 == 0) r.setHost (true, host);
                float d, b;
                r.tick (d, b);
                host += inc;
                if (r.stats().stepsFired != lastFired)
                {
                    lastFired = r.stats().stepsFired;
                    const bool played = r.stats().bassNotes != lastBass;
                    lastBass = r.stats().bassNotes;
                    const int step = r.stats().lastStep;
                    BassNote nn; nn.play = played; nn.midi = played ? r.stats().lastBassMidi : 0;
                    keys.push_back (16 * (long long) std::llround ((host - step) / 16.0) + step);
                    notes.push_back (nn);
                }
            }
        };
        auto verify = [&] (const char* what, const std::vector<long long>& keys, const std::vector<BassNote>& notes)
        {
            long bad = 0;
            for (size_t i = 0; i < keys.size(); ++i)
                if (! sameNote (bassSlot (kPatterns84[0], keys[i], 0, RowMajor, bs), notes[i])) ++bad;
            CHECK (keys.size() > 60 && bad == 0, "%s: %d steps, each plays what the host's step count says (%ld wrong)", what, (int) keys.size(), bad);
        };
        {   // starts with the host at 0, runs past 300 steps, then the host loops back to step 100
            Rhythm r = makeRhythm();
            RhythmSettings s = rs (0, 120.0, true, false, true); s.bass = bs;
            double host = 0.0;
            r.setHost (true, host);
            r.setSettings (s);
            std::vector<long long> keys; std::vector<BassNote> notes;
            observe (r, host, 300.0, keys, notes);
            verify ("host from 0", keys, notes);
            const size_t firstPart = keys.size();
            host = 100.0;                                          // a loop
            observe (r, host, 330.0, keys, notes);
            verify ("after a loop back to step 100", keys, notes);
            // the same host step plays the same note on both visits
            long compared = 0, differ = 0;
            for (size_t i = 0; i < firstPart; ++i)
                for (size_t j = firstPart; j < keys.size(); ++j)
                    if (keys[i] == keys[j]) { ++compared; if (! sameNote (notes[i], notes[j])) ++differ; }
            CHECK (compared > 40 && differ == 0, "host step N plays the same note on both visits (%ld compared, %ld differ)", compared, differ);
            host = 5000.0;                                         // a jump far away
            observe (r, host, 5100.0, keys, notes);
            verify ("after a jump to step 5000", keys, notes);
        }
        {   // a second instance that starts late, with the host already at step 1000.5, plays the same line from there
            Rhythm r = makeRhythm();
            RhythmSettings s = rs (0, 120.0, true, false, true); s.bass = bs;
            double host = 1000.5;
            r.setHost (true, host);
            r.setSettings (s);
            std::vector<long long> keys; std::vector<BassNote> notes;
            observe (r, host, 1200.0, keys, notes);
            verify ("an instance started late at host step 1000", keys, notes);
            CHECK (! keys.empty() && keys.front() >= 1001 && keys.front() <= 1002, "and its first step is on the host's grid (step %lld)", keys.empty() ? -1LL : keys.front());
        }
    }
    // the drums are never touched: same hits, bit for bit, whatever the bass is doing
    {
        auto drumsOf = [&] (const BassSettings& bs, std::vector<float>& out, long& hits, long& stepsFired, long& bassNotes)
        {
            Rhythm r = makeRhythm();
            RhythmSettings s = rs (8, 140.0, true, false, true); s.bass = bs;      // Swing, with its shuffle
            r.setSettings (s);
            for (long i = 0; i < (long) (12.0 * fs); ++i) { float d, b; r.tick (d, b); out.push_back (d); }
            hits = r.stats().drumHits; stepsFired = r.stats().stepsFired; bassNotes = r.stats().bassNotes;
        };
        BassSettings wild; wild.direction = DirChanceMix; wild.vary = 1.0f; wild.notes = BassNotesScale; wild.scale = 3; wild.seed = 500;
        std::vector<float> a, b;
        long ha, hb, sa, sb, na, nb;
        drumsOf (BassSettings(), a, ha, sa, na);
        drumsOf (wild, b, hb, sb, nb);
        double worst = 0.0;
        for (size_t i = 0; i < a.size() && i < b.size(); ++i) worst = std::max (worst, (double) std::fabs (a[i] - b[i]));
        CHECK (ha == hb && sa == sb && worst == 0.0, "Direction and Vary leave the drums alone: %ld and %ld hits, largest difference %.1g", ha, hb, worst);
        CHECK (na != nb, "while the bass line itself changes (%ld notes against %ld)", na, nb);
    }
    // 27 mode: two rhythms together, the bass follows the first with the new settings
    {
        Rhythm r = makeRhythm();
        RhythmSettings s = rs (0, 120.0, true, false, true); s.mode27 = true; s.pattern2 = 1;
        s.bass.direction = DirPendulum; s.bass.vary = 0.5f; s.bass.notes = BassNotesScale; s.bass.seed = 4;
        r.setSettings (s);
        for (long i = 0; i < (long) (12.0 * fs); ++i) { float d, b; r.tick (d, b); }
        CHECK (r.stats().bassNotes > 10 && r.stats().lastBassMidi >= kBassLowest && r.stats().lastBassMidi <= kBassHighest, "27 mode, two rhythms, Pendulum and Vary: the bass plays (%ld notes)", r.stats().bassNotes);
    }
    // fuzz: settings change at every block while it runs; everything stays finite and bounded
    {
        std::mt19937 g (5);
        Rig r;
        Params p; p.chordVolume = 0.5f;
        r.set (p);
        r.e.setChord (0, RowMajor); r.e.setChordState (true, true);
        double mx = 0.0; bool finite = true;
        for (int block = 0; block < 4000; ++block)
        {
            RhythmSettings s = rs ((int) (g() % 10), 90.0 + (double) (g() % 90), true, false, true);
            s.bass.direction = (int) (g() % 5); s.bass.vary = (float) (g() % 101) / 100.0f; s.bass.seed = (int) (g() % 1000);
            s.bass.scale = (int) (g() % 28); s.bass.notes = (int) (g() % 2);
            r.e.setRhythm (s);
            if (g() % 50 == 0) r.e.setChord ((int) (g() % 12), (int) (1 + g() % 7));
            const auto y = r.run (256.0 / 48000.0, 256);
            for (float v : y) { if (! std::isfinite (v)) finite = false; mx = std::max (mx, (double) std::fabs (v)); }
        }
        CHECK (finite && mx <= 0.97, "fuzz: bass settings, rhythms and chords change every block for 21 s: finite, peak %.3f", mx);
    }
}

int main()
{
    testFrozenIds();
    testChordTable();
    testPlateMapping();
    testDecay();
    testChordState();
    testQuality();
    testClicks();
    testJumps();
    testAliasing();
    testRates();
    testFuzz();
    testPlateLevels();
    testRhythm();
    testMode27();
    testBassSeq();
    testSeqLanes();
    testSeqLanes3();
    testChain();
    testCpu();
    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
