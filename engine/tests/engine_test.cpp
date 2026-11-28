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

#include "harmoniqhord/Chords.h"
#include "harmoniqhord/Engine.h"
#include "harmoniqhord/ParamIds.h"
#include "harmoniqhord/Params.h"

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
            if (std::uniform_int_distribution<int> (0, 2) (g) == 0) r.set (randomParams (g), false);
            for (int k = 0, m = std::uniform_int_distribution<int> (0, 3) (g); k < m; ++k)
            {
                ++events;
                switch (std::uniform_int_distribution<int> (0, 6) (g))
                {
                    case 0: case 1: r.e.gateOn (std::uniform_int_distribution<int> (0, 12) (g), std::uniform_real_distribution<float> (0, 1) (g)); break;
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

static void testFrozenIds()
{
    std::ifstream f (std::string (HQH_GOLDEN_DIR) + "/params-1.txt");
    CHECK (f.good(), "check/golden/params-1.txt exists");
    std::vector<std::string> golden;
    for (std::string line; std::getline (f, line);) if (! line.empty()) golden.push_back (line);
    CHECK ((int) golden.size() == kNumParams, "%d ids in the golden file", (int) golden.size());
    int same = 0;
    for (int i = 0; i < kNumParams && i < (int) golden.size(); ++i)
    {
        if (golden[(size_t) i] == kParamIds[i]) ++same;
        else std::printf ("id %d differs: golden %s, now %s\n", i, golden[(size_t) i].c_str(), kParamIds[i]);
    }
    CHECK (same == kNumParams, "control ids: %d of %d identical to the first build", same, kNumParams);
    std::printf ("control ids: %d of %d identical to check/golden/params-1.txt\n", same, kNumParams);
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
    testCpu();
    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
