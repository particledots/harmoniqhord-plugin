// The rhythm section: the step clock, the five drum voices, the auto bass and the organ stabs. Plain C++17, no JUCE.
//
// What it does, in one paragraph. When started it steps through the chosen pattern (RhythmPatterns.h) at the tempo it is
// given. Each step can hit the five drums (BD, SD, HH, CL, CY), play a bass note that follows the chord, and open the
// organ for a stab. The drums are made from noise and sine pulses, the way the original's circuit describes (noise through a
// gate for the hats, cymbal and snare; pulse generators for the bass drum, claves and snare); the sounds themselves are
// original. The bass is a soft square wave. Everything runs at the project sample rate; the engine adds the result to its
// oversampled path before the limiter, so there is no extra non-linear stage.
//
// Tempo and the host. The wrapper gives the tempo (the knob, or the host's when "Follow host tempo" is on). When it also
// gives the host's position (host playing), the clock is locked to it: a start waits for the next step of the host's grid,
// the pattern's beats line up with the host's beats, and when the host jumps (a loop, a relocate) the clock jumps with it.
// With the host stopped, or in the Standalone, the clock runs free from step 0.
//
// Sync start: the rhythm is armed and waits for the next chord press (a chord button or a chord root key), then starts.
// [I] the manuals I may use do not say more than that; the sync-start behaviour is an inference.
//
// Threads: audio thread only (prepare() once before).

#pragma once

#include "BassLine.h"
#include "Chords.h"
#include "Params.h"
#include "RhythmPatterns.h"

namespace hqh
{
    struct RhythmSettings
    {
        bool mode27 = false;        // which table `pattern` and `pattern2` index (milestone 3)
        int pattern = 0;
        int pattern2 = -1;          // a second rhythm played together with the first (27 mode only; -1 = none)
        bool run = false;           // the Start / stop control
        bool syncStart = false;
        bool autoBass = false;
        double bpm = 120.0;
        BassSettings bass;          // the bass sequencer (milestone 4): Direction, Vary, Notes, Scale, Seed, Root, and the Sequenced bass lanes
    };

    // What happened (read by the self-test and the panel; never by the sound).
    struct RhythmStats
    {
        long stepsFired = 0;
        int lastStep = -1;
        long bassNotes = 0;
        int lastBassMidi = -1;
        int lastBassPat = -1;      // the pattern the chain is playing (-1: no chain), for the panel
        int lastBassIdx = -1;      // the lane step the Sequenced bass read last (after Direction): the panel's play marker
        long drumHits = 0;
    };

    class Rhythm
    {
    public:
        void prepare (double sampleRate);
        void reset();                                         // everything off, not running
        void silence();                                       // the voices only (Instant off); the clock keeps its state

        void setSettings (const RhythmSettings&);             // once per block
        // lock: the host is playing and its position is known; hostSteps = host position in sixteenth notes
        void setHost (bool lock, double hostSteps);
        void setChord (int root, int rows, bool active);      // what the bass follows ("active": a chord may sound)
        void chordPressed();                                  // a chord button or key went down (starts a Sync start)

        // One project-rate sample. drums and bass are at their own full level (the engine applies the two volumes).
        void tick (float& drums, float& bass);

        bool running() const { return running_; }
        bool waiting() const { return armed_; }
        bool stabOpen() const { return stabLeft_ > 0; }
        double bpm() const { return bpm_; }
        double position() const { return pos_; }              // in steps, 0 .. steps in the pattern
        bool locked() const { return lockedRun_; }
        const RhythmStats& stats() const { return stats_; }

        // The semitones above the chord's root of a bass letter (R T F S O).
        static int bassOffset (char letter, int rows);
        // When inside its step a step sounds: the "and" of a beat comes late in a shuffle.
        static double stepTime (const PatternDef&, int step);

    private:
        struct Env
        {
            float v = 0.0f, peak = 0.0f;
            bool rising = false;
            void hit (float p) { peak = p; rising = v < p; }
            float step (float atkInc, float k)
            {
                if (rising) { v += atkInc; if (v >= peak) { v = peak; rising = false; } }
                else if (v > 0.0f) { v *= k; if (v < 1.0e-5f) v = 0.0f; }
                return v;
            }
            bool alive() const { return v > 0.0f || rising; }
        };
        struct BassVoice
        {
            float phase = 0.0f, inc = 0.0f, env = 0.0f, level = 1.0f;     // level: the note's strength (accent); 1 = the plain bass
            int state = 0;                  // 0 idle, 1 attack, 2 sounding, 3 release
            long gateLeft = 0;
        };
        enum Drum { BD, SD, HH, CL, CY };

        void start();
        void fire (int layer, int step);
        void trigger (int drum, float vel);
        void triggerBassMidi (int midi, float gateSteps = 0.0f, float level = 1.0f);   // gateSteps 0 = the rhythm's own bass length
        int firstStepAtOrAfter (int layer, double pos) const;
        void resyncNext();                                   // each layer's next step, from pos_
        void rebasePass();                                   // the step count at the start of the pass the clock is in
        void applyLayers (bool mode27, int a, int b);        // choose the rhythm(s); works out the common cycle
        const PatternDef& layer (int i) const { return *layerPat_[i]; }
        int steps() const { return cycle_; }                 // the common cycle of the chosen rhythm(s), in steps
        static float noise (unsigned& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (int) s * (1.0f / 2147483648.0f); }

        double fs_ = 48000.0, bpm_ = 0.0, stepsPerSample_ = 0.0, stepSamples_ = 0.0;
        // The chosen rhythm(s): one layer (84 mode, or 27 mode with one rhythm) or two (27 mode). The clock counts steps over
        // the common cycle (the lowest common multiple of the two lengths); a layer's own step is the count modulo its length.
        const PatternDef* layerPat_[2] = { &kPatterns84[0], nullptr };
        int nLayers_ = 1, cycle_ = 16;
        bool curMode27_ = false;
        int curA_ = 0, curB_ = -1;
        bool runRequested_ = false, running_ = false, armed_ = false, syncStart_ = false, autoBass_ = false;
        bool lockedRun_ = false;
        double pos_ = 0.0;
        int nextStep_[2] = { 0, 0 };
        bool hostLock_ = false;
        double hostSteps_ = 0.0;
        long stabLeft_ = 0;
        // The bass sequencer reads slot k = passBase_ + (step within the cycle). With the host locked passBase_ is the host's own
        // step count at the start of the pass (so it follows loops and jumps); free-running it counts passes since Start.
        long long passBase_ = 0;
        BassSettings bassSet_;

        int root_ = 0, rows_ = RowMajor;
        bool chordActive_ = true;

        // voices
        Env envBD_, envPitch_, envSD_, envSDtone_, envHH_, envCL_, envCY_;
        float phBD_ = 0.0f, phSD_ = 0.0f, phCL_ = 0.0f;
        float lpSD_ = 0.0f, hh1_ = 0.0f, hh2_ = 0.0f, cy1_ = 0.0f, cy2_ = 0.0f;
        unsigned noiseState_ = 22222u;
        BassVoice bass_[2];
        int bassLast_ = 0;
        float bassLp_ = 0.0f;
        // A ratcheted bass step (third slice): the hits still to come inside the step, their spacing and what they play.
        int ratchLeft_ = 0;
        long ratchCountdown_ = 0, ratchInterval_ = 0;
        int ratchMidi_ = 0;
        float ratchGate_ = 0.0f, ratchLevel_ = 1.0f;

        // per-sample constants
        float atk_ = 0.0f, kBD_ = 0.0f, kPitch_ = 0.0f, kSD_ = 0.0f, kSDtone_ = 0.0f, kHH_ = 0.0f, kCL_ = 0.0f, kCY_ = 0.0f;
        float aSD_ = 0.0f, aHH_ = 0.0f, aCY_ = 0.0f, aBass_ = 0.0f;
        float bassAtk_ = 0.0f, bassDecay_ = 0.0f, bassRel_ = 0.0f;

        RhythmStats stats_;
    };
}
