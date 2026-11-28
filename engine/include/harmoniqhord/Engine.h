// The HarmoniQhord sound engine: the 13-gate strum voice (two voices), the chord organ, a soft limiter and the
// oversampling with its decimator. Plain C++17, no JUCE, no plugin code. Mono output (the wrapper sends it to both sides).
//
// Threads: every method except prepare() is for the audio thread only. prepare() allocates; nothing else does.
//
// The sound, in one paragraph. A touched gate opens (2 ms rise) and then closes by itself as its capacitor discharges
// (exponential decay, Sustain sets the time constant, Decay tilt makes the four octaves of the plate differ) [V-circuit,
// shapes I]. Each open gate sounds its note on two band-limited square waves: Voice 2 plain, Voice 1 with pitch vibrato.
// The chord organ plays while a chord button or key is held. Everything is summed, low-passed (Brightness), passed through a
// soft limiter and decimated; all of that runs at 2x (Normal) or 4x (High) the project rate.

#pragma once

#include <array>
#include <atomic>
#include <vector>
#include "Chords.h"
#include "Params.h"
#include "Rhythm.h"

namespace hqh
{
    // The decimator: a long linear-phase low-pass (Kaiser) followed by taking every F-th sample.
    class Decimator
    {
    public:
        void allocate (int maxTaps);            // not for the audio thread
        void init (const float* taps, int numTaps);
        void push (float x)
        {
            buf[(size_t) w] = x;
            buf[(size_t) (w + n)] = x;
            if (++w == n) w = 0;
        }
        float output() const;
        static void design (std::vector<float>& taps, int factor);
        int numTaps() const { return n; }
    private:
        std::vector<float> buf;
        const float* h = nullptr;
        int n = 1, w = 0;
    };

    // What the panel draws (written by the audio thread, read by the panel; plain atomics).
    struct Display
    {
        std::array<std::atomic<float>, kNumGates> level;
        std::atomic<float> organ { 0.0f };
        std::atomic<bool> killing { false };
        Display() { for (auto& l : level) l.store (0.0f); }
    };

    class Engine
    {
    public:
        Engine();

        void prepare (double sampleRate);        // allocates; call before playing and whenever the rate changes
        void reset();                            // silence, smoothers at their targets

        void setParams (const Params&);
        void snapSmoothers();                    // the smoothed controls jump to their targets (tests, loading)

        // The chord the plate and organ follow. "held" = a chord button or key is down (the organ sounds only then).
        // "active" = the plate may be struck (Chord hold on, or a chord is held).
        void setChord (int root, int rows);
        void setChordState (bool held, bool active);

        // The rhythm section (milestone 2). Once per block: the settings, then the host's position.
        void setRhythm (const RhythmSettings& s) { rhythm.setSettings (s); }
        void setHostTransport (bool lock, double hostSteps) { rhythm.setHost (lock, hostSteps); }
        void chordPressed() { rhythm.chordPressed(); }       // a chord button or chord key went down (starts a Sync start)
        const Rhythm& rhythmState() const { return rhythm; }

        void gateOn (int gate, float velocity01);
        void gateOff (int gate);
        void instantOff();

        void process (float* out, int numSamples);

        const Display& display() const { return disp; }
        double sampleRate() const { return fs; }
        int currentFactor() const { return paths[cur].factor; }
        bool crossfading() const { return fading; }
        double tailSeconds() const;
        float gateLevel (int gate) const { return paths[cur].core.gates[gate].level; }

    private:
        struct Gate
        {
            float level = 0.0f, target = 0.0f;
            float phase1 = 0.0f, phase2 = 0.0f;
            float freqHz = 261.63f;
            int touch = 0;
            bool rising = false;
        };
        struct OrganSlot { float env = 0.0f; float ph[2] = { 0.0f, 0.0f }; };
        struct Core
        {
            Gate gates[kNumGates];
            OrganSlot organ[4];
            float lp1 = 0.0f, lp2 = 0.0f;
        };
        struct Path
        {
            Core core;
            Decimator dec;
            int factor = 2;
        };
        // Everything the voice needs for one project-rate sample, worked out once per sample.
        struct Frame
        {
            float incScale = 0.0f;       // tuning / oversampled rate
            float vib = 1.0f;            // Voice 1 pitch multiplier
            float g1 = 0, g2 = 0, og = 0, master = 0;
            float lpA = 0;
            float decay[kNumGroups] = {};
            float atk = 0;
            float organAtk = 0, organRel = 0;
            float organFreq[4] = {};
            int organN = 0;
            bool organOn = false, hold = false;
        };

        struct Smooth
        {
            float v = 0.0f, t = 0.0f;
            void snap() { v = t; }
            void step (float a) { v += (t - v) * a; if (std::fabs (t - v) < 1.0e-7f) v = t; }
        };

        template <class F> void forEachCore (F&& f)
        {
            f (paths[cur].core);
            if (fading) f (paths[1 - cur].core);
        }

        Frame makeFrame (int factor) const;
        float renderBase (Path&, const Frame&, float ext);
        void trigger (Core&, int gate, float level, float freqHz);
        void gateOffInternal (int gate);
        void killAll();
        void syncRhythmChord() { rhythm.setChord (chordRoot, rowsNow(), chordActive); }
        void maybeStartQualityFade();
        static float limiter (float x);
        static float polyBlep (float t, float dt);
        static float square (float phase, float inc);

        double fs = 48000.0;
        Params P;
        Smooth sVolume, sTune, sV1, sV2, sSustain, sChordVol, sTilt, sVibRate, sVibDepth, sBright, sRhythmVol, sBassVol;
        float gateGain[kNumGates] = {};          // the 84 mode: 13 bars
        float gateGain27[kNumGates] = {};        // the 27 mode: 12 bars, groups of three
        int numGates() const { return P.mode27 ? kNumGates27 : kNumGates; }
        int rowsNow() const { return P.mode27 ? single27 (chordRows) : chordRows; }    // 27 mode: one button type at a time
        bool allNotesNow() const { return P.chordNotes == ChordNotesAll && ! P.mode27; }   // 27 mode: always three notes
        Rhythm rhythm;
        float smoothA = 0.0f;

        Path paths[2];
        int cur = 0;
        bool fading = false;
        float fadeT = 0.0f, fadeStep = 0.0f;
        std::vector<float> taps2, taps4;

        int chordRoot = 0, chordRows = 1;
        bool chordHeld = false, chordActive = true, organMuted = false;
        bool latched = false;                    // 27 mode, chord memory on: a chord press keeps the organ sounding [V-manual]
        bool srcDown[kNumGates] = {};
        float srcSmear[kNumGates] = {};

        bool killing = false;
        float killGain = 1.0f, killStep = 0.0f;
        float lfo = 0.0f, vibNow = 1.0f;

        Display disp;
    };
}
