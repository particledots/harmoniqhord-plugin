#include "harmoniqhord/Engine.h"

#include <algorithm>
#include <cmath>

namespace hqh
{
    namespace
    {
        constexpr double kPi = 3.14159265358979323846;
        constexpr float kGateGain  = 0.16f;     // one gate, both voices at full level
        constexpr float kOrganGain = 0.10f;     // one organ tone (two squares) at full Chord level
        constexpr float kSilence   = 2.0e-5f;   // a gate quieter than this is closed (-94 dB)
        constexpr int kTapsPerFactor = 72;      // decimator length = 72 x factor + 1
        constexpr float kRhythmOut = 0.45f;     // the drums at full Rhythm volume (before the master Volume)
        constexpr float kBassOut   = 0.50f;     // the bass at full Bass volume

        double besselI0 (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 80; ++k)
            {
                const double h = x / (2.0 * k);
                term *= h * h;
                sum += term;
                if (term < 1.0e-16 * sum) break;
            }
            return sum;
        }
    }

    // ------------------------------------------------------------------------------------------------ decimator

    void Decimator::allocate (int maxTaps)
    {
        buf.assign ((size_t) maxTaps * 2, 0.0f);
    }

    void Decimator::init (const float* taps, int numTaps)
    {
        h = taps;
        n = numTaps;
        w = 0;
        std::fill (buf.begin(), buf.begin() + (size_t) (2 * n), 0.0f);
    }

    float Decimator::output() const
    {
        const float* b = buf.data() + w;
        float a0 = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
        int i = 0;
        for (; i + 3 < n; i += 4)
        {
            a0 += h[i] * b[i];
            a1 += h[i + 1] * b[i + 1];
            a2 += h[i + 2] * b[i + 2];
            a3 += h[i + 3] * b[i + 3];
        }
        for (; i < n; ++i) a0 += h[i] * b[i];
        return (a0 + a1) + (a2 + a3);
    }

    // Kaiser-window low-pass: passband to 0.46 of the project rate, stopband from 0.54, about 90 dB down.
    void Decimator::design (std::vector<float>& taps, int factor)
    {
        const int n = kTapsPerFactor * factor + 1;
        const int m = n - 1;
        const double fc = 0.46 / factor;                 // cycles per oversampled sample
        const double beta = 9.0, i0 = besselI0 (beta);
        std::vector<double> d ((size_t) n);
        double sum = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double x = i - m * 0.5;
            const double sinc = std::fabs (x) < 1.0e-12 ? 2.0 * fc : std::sin (2.0 * kPi * fc * x) / (kPi * x);
            const double r = 2.0 * i / m - 1.0;
            const double win = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0;
            d[(size_t) i] = sinc * win;
            sum += d[(size_t) i];
        }
        taps.resize ((size_t) n);
        for (int i = 0; i < n; ++i) taps[(size_t) i] = (float) (d[(size_t) i] / sum);
    }

    // ------------------------------------------------------------------------------------------------ engine

    Engine::Engine() { gateGains (gateGain); gateGains27 (gateGain27); }

    void Engine::prepare (double sampleRate)
    {
        fs = sampleRate > 1000.0 ? sampleRate : 48000.0;
        smoothA = (float) (1.0 - std::exp (-1.0 / (kSmoothSeconds * fs)));
        fadeStep = (float) (1.0 / (kQualityFadeSeconds * fs));
        killStep = (float) (1.0 / (kKillSeconds * fs));
        Decimator::design (taps2, 2);
        Decimator::design (taps4, 4);
        rhythm.prepare (fs);
        const int maxTaps = kTapsPerFactor * 4 + 1;
        for (auto& p : paths) p.dec.allocate (maxTaps);
        reset();
    }

    void Engine::reset()
    {
        for (auto& p : paths) p.core = Core();
        cur = 0;
        fading = false;
        killing = false;
        killGain = 1.0f;
        lfo = 0.0f;
        chordHeld = false;
        organMuted = false;
        latched = false;
        for (int k = 0; k < kNumGates; ++k) { srcDown[k] = false; srcSmear[k] = 0.0f; }
        paths[0].factor = P.quality == QualityHigh ? 4 : 2;
        const auto& t = paths[0].factor == 4 ? taps4 : taps2;
        if (! t.empty()) paths[0].dec.init (t.data(), (int) t.size());
        snapSmoothers();
        rhythm.reset();
        disp.killing.store (false);
        for (auto& l : disp.level) l.store (0.0f);
        disp.organ.store (0.0f);
    }

    void Engine::setParams (const Params& p)
    {
        // Changing mode: everything fades out in 5 ms first (the bars, the voices and the chord change meaning; no click).
        const bool modeChanged = p.mode27 != P.mode27;
        P = p;
        if (modeChanged) { instantOff(); syncRhythmChord(); }
        sVolume.t = p.volume;
        sTune.t = p.tuneCents;
        sV1.t = p.voice1;
        sV2.t = p.voice2;
        sSustain.t = p.sustain;
        sChordVol.t = p.chordVolume;
        sTilt.t = p.decayTilt;
        sVibRate.t = p.vibratoRate;
        sVibDepth.t = p.vibratoDepth;
        sBright.t = p.brightness;
        sRhythmVol.t = p.rhythmVolume;
        sBassVol.t = p.bassVolume;
    }

    void Engine::snapSmoothers()
    {
        for (Smooth* s : { &sVolume, &sTune, &sV1, &sV2, &sSustain, &sChordVol, &sTilt, &sVibRate, &sVibDepth, &sBright, &sRhythmVol, &sBassVol })
            s->snap();
    }

    void Engine::setChord (int root, int rows)
    {
        chordRoot = ((root % kNumRoots) + kNumRoots) % kNumRoots;
        chordRows = normaliseRows (rows);
        syncRhythmChord();
    }

    void Engine::setChordState (bool held, bool active)
    {
        // The OM-27's chord memory [V-manual]: with memory on, a chord keeps sounding after the button is let go. Here "memory on"
        // is Chord hold (active while nothing is held). A new press changes the chord; Instant off ends it.
        if (held && ! chordHeld && P.mode27) latched = true;
        chordHeld = held;
        chordActive = active;
        if (! active) latched = false;
        if (! held) organMuted = false;
        syncRhythmChord();
    }

    double Engine::tailSeconds() const
    {
        double longest = 0.0;
        for (int g = 0; g < kNumGroups; ++g) longest = std::max (longest, decaySeconds (sSustain.t, sTilt.t, g));
        return std::min (40.0, longest * 9.3);      // about -80 dB
    }

    // ------------------------------------------------------------------------------------------------ events

    void Engine::trigger (Core& c, int k, float level, float hz)
    {
        Gate& g = c.gates[k];
        if (g.level <= 0.0f)
        {
            g.phase1 = g.phase2 = 0.0f;
            g.level = 1.0e-6f;
        }
        g.freqHz = hz;
        ++g.touch;
        if (g.level < level)
        {
            g.target = level;
            g.rising = true;       // rises from where it is, never from zero
        }
    }

    void Engine::gateOn (int gate, float velocity01)
    {
        const int top = numGates();
        if (gate < 0 || gate >= top || killing || ! chordActive) return;
        if (srcDown[gate]) gateOffInternal (gate);
        const float a = strikeLevel (P.velocity, velocity01);
        const float sm = P.smear;
        const bool all = allNotesNow();
        const int rows = rowsNow();
        auto hz = [&] (int k) { return (float) midiToHz (gateMidi (chordRoot, rows, all, P.plateOctave, k)); };
        srcDown[gate] = true;
        srcSmear[gate] = sm;
        forEachCore ([&] (Core& c)
        {
            trigger (c, gate, a, hz (gate));
            if (sm > 0.0f)
            {
                if (gate > 0) trigger (c, gate - 1, a * sm, hz (gate - 1));
                if (gate < top - 1) trigger (c, gate + 1, a * sm, hz (gate + 1));
            }
        });
    }

    void Engine::gateOffInternal (int gate)
    {
        const float sm = srcSmear[gate];
        forEachCore ([&] (Core& c)
        {
            auto release = [&] (int k) { if (c.gates[k].touch > 0) --c.gates[k].touch; };
            release (gate);
            if (sm > 0.0f)
            {
                if (gate > 0) release (gate - 1);
                if (gate < kNumGates - 1) release (gate + 1);
            }
        });
        srcDown[gate] = false;
    }

    void Engine::gateOff (int gate)
    {
        if (gate < 0 || gate >= kNumGates || ! srcDown[gate]) return;
        gateOffInternal (gate);
    }

    void Engine::instantOff()
    {
        if (killing) return;
        killing = true;
        killGain = 1.0f;
        disp.killing.store (true);
    }

    void Engine::killAll()
    {
        for (auto& p : paths)
        {
            for (auto& g : p.core.gates) g = Gate();
            for (auto& o : p.core.organ) o = OrganSlot();
            p.core.lp1 = p.core.lp2 = 0.0f;
        }
        for (int k = 0; k < kNumGates; ++k) srcDown[k] = false;
        latched = false;                       // Instant off ends a latched chord (the manual: it silences the chord)
        organMuted = chordHeld;                // a held chord button stays quiet until it is pressed again
        rhythm.silence();                      // the drums and the bass go too; the rhythm's clock keeps running
    }

    // ------------------------------------------------------------------------------------------------ voice

    float Engine::polyBlep (float t, float dt)
    {
        if (t < dt)
        {
            t /= dt;
            return t + t - t * t - 1.0f;
        }
        if (t > 1.0f - dt)
        {
            t = (t - 1.0f) / dt;
            return t * t + t + t + 1.0f;
        }
        return 0.0f;
    }

    float Engine::square (float phase, float inc)
    {
        float v = phase < 0.5f ? 1.0f : -1.0f;
        v += polyBlep (phase, inc);
        float p2 = phase + 0.5f;
        if (p2 >= 1.0f) p2 -= 1.0f;
        v -= polyBlep (p2, inc);
        return v;
    }

    // Transparent below 0.6, then a smooth knee up to 0.96: the only nonlinear stage, and it runs oversampled. The ceiling sits
    // a little under 1.0 so the decimator's own overshoot (about 1%) never takes the output past full scale.
    float Engine::limiter (float x)
    {
        const float a = std::fabs (x);
        if (a <= 0.6f) return x;
        const float y = 0.6f + 0.36f * std::tanh ((a - 0.6f) * (1.0f / 0.36f));
        return x < 0.0f ? -y : y;
    }

    Engine::Frame Engine::makeFrame (int factor) const
    {
        Frame f;
        const double fsOs = fs * factor;
        f.incScale = (float) (std::exp2 ((double) sTune.v / 1200.0) / fsOs);
        f.vib = vibNow;
        f.g1 = P.mode27 ? 0.0f : sV1.v * kGateGain;       // the OM-27 has one voice (the harp): Voice 2's plain voice [I]
        f.g2 = sV2.v * kGateGain;
        f.og = sChordVol.v * kOrganGain;
        f.master = sVolume.v * killGain;
        const double bright = std::min (1.0, std::max (0.0, (double) sBright.v));
        double fc = kBrightLowHz * std::pow (kBrightHighHz / kBrightLowHz, bright);
        fc = std::min (fc, 0.45 * fsOs);
        f.lpA = (float) (1.0 - std::exp (-2.0 * kPi * fc / fsOs));
        for (int g = 0; g < kNumGroups; ++g)
            f.decay[g] = (float) std::exp (-1.0 / (decaySeconds (sSustain.v, sTilt.v, g) * fsOs));
        f.atk = (float) (1.0 / (kAttackSeconds * fsOs));
        f.organAtk = (float) (1.0 - std::exp (-1.0 / (kOrganAttack * fsOs)));
        f.organRel = (float) (1.0 - std::exp (-1.0 / (kOrganRelease * fsOs)));
        int iv[4];
        const int n = chordIntervals (rowsNow(), allNotesNow(), iv);
        f.organN = n;
        for (int i = 0; i < n; ++i)
            f.organFreq[i] = (float) midiToHz (kPlateBaseMidi + chordRoot + iv[i]);
        // With the rhythm running, the organ plays the pattern's stabs instead of a held block [brief, section 4]
        f.organOn = (chordHeld || (P.mode27 && latched)) && ! organMuted && (! rhythm.running() || rhythm.stabOpen());
        f.hold = P.heldNote == HeldHolds;
        return f;
    }

    float Engine::renderBase (Path& p, const Frame& fr, float ext)
    {
        Core& c = p.core;
        for (int j = 0; j < p.factor; ++j)
        {
            float s1 = 0.0f, s2 = 0.0f;
            const float* gains = P.mode27 ? gateGain27 : gateGain;
            for (int k = 0; k < kNumGates; ++k)
            {
                Gate& g = c.gates[k];
                if (g.level <= 0.0f) continue;
                if (g.rising)
                {
                    g.level += fr.atk;
                    if (g.level >= g.target) { g.level = g.target; g.rising = false; }
                }
                else if (! (fr.hold && g.touch > 0))
                {
                    g.level *= fr.decay[gateGroup (k)];
                    if (g.level < kSilence) { g.level = 0.0f; continue; }
                }
                const float inc2 = std::min (0.45f, g.freqHz * fr.incScale);
                const float inc1 = std::min (0.45f, inc2 * fr.vib);
                const float lv = g.level * gains[k];          // the bar's loudness (its output resistor group)
                s1 += lv * square (g.phase1, inc1);
                s2 += lv * square (g.phase2, inc2);
                g.phase1 += inc1; if (g.phase1 >= 1.0f) g.phase1 -= 1.0f;
                g.phase2 += inc2; if (g.phase2 >= 1.0f) g.phase2 -= 1.0f;
            }

            float org = 0.0f;
            for (int i = 0; i < 4; ++i)
            {
                OrganSlot& o = c.organ[i];
                const float tgt = (fr.organOn && i < fr.organN) ? 1.0f : 0.0f;
                if (o.env == 0.0f && tgt == 0.0f) continue;
                o.env += (tgt - o.env) * (tgt > o.env ? fr.organAtk : fr.organRel);
                if (tgt == 0.0f && o.env < 1.0e-5f) { o.env = 0.0f; continue; }
                const float inc = std::min (0.22f, fr.organFreq[i] * fr.incScale);
                org += o.env * (square (o.ph[0], inc) + square (o.ph[1], inc * 2.0f));
                o.ph[0] += inc;        if (o.ph[0] >= 1.0f) o.ph[0] -= 1.0f;
                o.ph[1] += inc * 2.0f; if (o.ph[1] >= 1.0f) o.ph[1] -= 1.0f;
            }

            const float x = s1 * fr.g1 + s2 * fr.g2 + org * fr.og;
            c.lp1 += fr.lpA * (x - c.lp1);
            c.lp2 += fr.lpA * (c.lp1 - c.lp2);
            if (std::fabs (c.lp1) < 1.0e-20f) c.lp1 = 0.0f;
            if (std::fabs (c.lp2) < 1.0e-20f) c.lp2 = 0.0f;
            // the rhythm joins here: after the plate voices' Brightness filter, before the limiter (one limiter for everything)
            p.dec.push (limiter ((c.lp2 + ext) * fr.master));
        }
        return p.dec.output();
    }

    void Engine::maybeStartQualityFade()
    {
        if (fading) return;
        const int want = P.quality == QualityHigh ? 4 : 2;
        if (paths[cur].factor == want) return;
        const int o = 1 - cur;
        paths[o].core = paths[cur].core;
        paths[o].factor = want;
        const auto& t = want == 4 ? taps4 : taps2;
        paths[o].dec.init (t.data(), (int) t.size());
        fading = true;
        fadeT = 0.0f;
    }

    void Engine::process (float* out, int numSamples)
    {
        maybeStartQualityFade();
        for (int i = 0; i < numSamples; ++i)
        {
            for (Smooth* s : { &sVolume, &sTune, &sV1, &sV2, &sSustain, &sChordVol, &sTilt, &sVibRate, &sVibDepth, &sBright, &sRhythmVol, &sBassVol })
                s->step (smoothA);

            lfo += sVibRate.v / (float) fs;
            lfo -= std::floor (lfo);
            vibNow = std::exp2 (sVibDepth.v * (float) (kVibratoMaxCents / 1200.0) * std::sin (2.0f * (float) kPi * lfo));

            if (killing)
            {
                killGain -= killStep;
                if (killGain <= 0.0f)
                {
                    killAll();
                    killGain = 1.0f;
                    killing = false;
                    disp.killing.store (false);
                }
            }

            float drums = 0.0f, bass = 0.0f;
            rhythm.tick (drums, bass);
            const float ext = drums * sRhythmVol.v * kRhythmOut + bass * sBassVol.v * kBassOut;

            const Frame fa = makeFrame (paths[cur].factor);
            float y = renderBase (paths[cur], fa, ext);
            if (fading)
            {
                const Frame fb = makeFrame (paths[1 - cur].factor);
                const float yb = renderBase (paths[1 - cur], fb, ext);
                y += (yb - y) * fadeT;
                fadeT += fadeStep;
                if (fadeT >= 1.0f) { cur = 1 - cur; fading = false; }
            }
            out[i] = y;
        }

        const Core& c = paths[cur].core;
        float organ = 0.0f;
        for (int k = 0; k < kNumGates; ++k) disp.level[(size_t) k].store (c.gates[k].level, std::memory_order_relaxed);
        for (const auto& o : c.organ) organ = std::max (organ, o.env);
        disp.organ.store (organ, std::memory_order_relaxed);
    }
}
