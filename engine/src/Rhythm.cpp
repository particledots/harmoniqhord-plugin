#include "harmoniqhord/Rhythm.h"

#include <algorithm>
#include <cmath>

namespace hqh
{
    namespace
    {
        constexpr double kPi = 3.14159265358979323846;

        // Drum and bass sounds: starting values [D], each one number in one place.
        constexpr double kAttack     = 0.0004;     // every drum hit rises over 0.4 ms (no click)
        constexpr double kBdDecay    = 0.16;       // bass drum
        constexpr double kBdPitchTau = 0.030;      // its pitch falls from kBdHigh to kBdLow with this time constant
        constexpr double kBdLow = 48.0, kBdHigh = 150.0;
        constexpr double kSdDecay = 0.085, kSdToneDecay = 0.055, kSdToneHz = 190.0, kSdHpHz = 1100.0;
        constexpr double kHhDecay = 0.022, kHhHpHz = 7500.0;
        constexpr double kClDecay = 0.016, kClHz = 2450.0;
        constexpr double kCyDecay = 0.28, kCyHpHz = 4500.0;
        constexpr float kGainBD = 1.0f, kGainSD = 0.8f, kGainHH = 0.28f, kGainCL = 0.55f, kGainCY = 0.30f;

        constexpr double kBassAttack = 0.003, kBassDecay = 0.30, kBassRelease = 0.020, kBassLpHz = 480.0;
        constexpr double kGateFraction = 0.9;      // notes and stabs stop a tenth of a step before the next

        double tauToK (double tau, double fs) { return std::exp (-1.0 / (tau * fs)); }
        float hpA (double hz, double fs) { return (float) (1.0 - std::exp (-2.0 * kPi * hz / fs)); }

        float polyBlep (float t, float dt)
        {
            if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
            if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
            return 0.0f;
        }
        float square (float phase, float inc)
        {
            float v = phase < 0.5f ? 1.0f : -1.0f;
            v += polyBlep (phase, inc);
            float p2 = phase + 0.5f;
            if (p2 >= 1.0f) p2 -= 1.0f;
            v -= polyBlep (p2, inc);
            return v;
        }
    }

    // ------------------------------------------------------------------------------------------------ pattern helpers

    int Rhythm::bassOffset (char letter, int rows) { return bassOffsetOf (letter, rows); }

    double Rhythm::stepTime (const PatternDef& d, int step)
    {
        return (double) step + ((step % 4) == 2 ? (double) d.shuffle * (2.0 / 3.0) : 0.0);
    }

    int Rhythm::firstStepAtOrAfter (int l, double pos) const
    {
        const PatternDef& d = layer (l);
        for (int s = 0; s < cycle_; ++s)
            if (stepTime (d, s) >= pos) return s;
        return cycle_;
    }

    void Rhythm::resyncNext()
    {
        for (int l = 0; l < nLayers_; ++l) nextStep_[l] = firstStepAtOrAfter (l, pos_);
    }

    namespace
    {
        int gcd (int a, int b) { while (b != 0) { const int t = a % b; a = b; b = t; } return a; }
    }

    void Rhythm::rebasePass()
    {
        const double n = (double) steps();
        passBase_ = (hostLock_ && running_ && n > 0.0) ? (long long) std::floor (hostSteps_ / n) * (long long) n : 0;
    }

    void Rhythm::applyLayers (bool mode27, int a, int b)
    {
        const int n = numRhythms (mode27);
        a = std::min (n - 1, std::max (0, a));
        if (! mode27 || b < 0 || b == a) b = -1;             // two together is a 27-mode thing; the same one twice is one
        else b = std::min (n - 1, b);
        curMode27_ = mode27; curA_ = a; curB_ = b;
        layerPat_[0] = &patternDef (mode27, a);
        layerPat_[1] = b >= 0 ? &patternDef (mode27, b) : nullptr;
        nLayers_ = b >= 0 ? 2 : 1;
        cycle_ = layerPat_[0]->steps;
        if (nLayers_ == 2)
        {
            const int la = layerPat_[0]->steps, lb = layerPat_[1]->steps;
            cycle_ = la / gcd (la, lb) * lb;
        }
    }

    // ------------------------------------------------------------------------------------------------ setup

    void Rhythm::prepare (double sampleRate)
    {
        fs_ = sampleRate > 1000.0 ? sampleRate : 48000.0;
        atk_ = (float) (1.0 / (kAttack * fs_));
        kBD_ = (float) tauToK (kBdDecay, fs_);
        kPitch_ = (float) tauToK (kBdPitchTau, fs_);
        kSD_ = (float) tauToK (kSdDecay, fs_);
        kSDtone_ = (float) tauToK (kSdToneDecay, fs_);
        kHH_ = (float) tauToK (kHhDecay, fs_);
        kCL_ = (float) tauToK (kClDecay, fs_);
        kCY_ = (float) tauToK (kCyDecay, fs_);
        aSD_ = hpA (kSdHpHz, fs_);
        aHH_ = hpA (kHhHpHz, fs_);
        aCY_ = hpA (kCyHpHz, fs_);
        aBass_ = (float) (1.0 - std::exp (-2.0 * kPi * kBassLpHz / fs_));
        bassAtk_ = (float) (1.0 / (kBassAttack * fs_));
        bassDecay_ = (float) tauToK (kBassDecay, fs_);
        bassRel_ = (float) tauToK (kBassRelease, fs_);
        bpm_ = 0.0;                 // worked out again by the next setSettings
        reset();
    }

    void Rhythm::silence()
    {
        envBD_ = envPitch_ = envSD_ = envSDtone_ = envHH_ = envCL_ = envCY_ = Env();
        for (auto& b : bass_) b = BassVoice();
        bassLp_ = 0.0f;
        stabLeft_ = 0;
        ratchLeft_ = 0;
    }

    void Rhythm::reset()
    {
        silence();
        runRequested_ = running_ = armed_ = lockedRun_ = false;
        pos_ = 0.0;
        passBase_ = 0;
        nextStep_[0] = nextStep_[1] = 0;
        hostLock_ = false;
        hostSteps_ = 0.0;
        phBD_ = phSD_ = phCL_ = 0.0f;
        lpSD_ = hh1_ = hh2_ = cy1_ = cy2_ = 0.0f;
        noiseState_ = 22222u;
        stats_ = RhythmStats();
        if (bpm_ > 0.0)
        {
            stepsPerSample_ = bpm_ / (15.0 * fs_);
            stepSamples_ = fs_ * 15.0 / bpm_;
        }
    }

    void Rhythm::setChord (int root, int rows, bool active)
    {
        root_ = ((root % kNumRoots) + kNumRoots) % kNumRoots;
        rows_ = normaliseRows (rows);
        chordActive_ = active;
    }

    void Rhythm::setHost (bool lock, double hostSteps)
    {
        hostLock_ = lock;
        if (! lock) { lockedRun_ = false; return; }
        hostSteps_ = hostSteps;
        if (running_)
        {
            // Locked: follow the host. A small difference is a tempo change that integrated a little differently: take it up
            // at once (the clock moves a hair; steps already fired are not repeated). A big one is a jump (loop, relocate):
            // go to the new place and fire from there.
            const double n = (double) steps();
            double target = std::fmod (hostSteps, n);
            if (target < 0.0) target += n;
            double d = target - pos_;
            if (d > n * 0.5) d -= n;
            if (d < -n * 0.5) d += n;
            if (std::fabs (d) > 0.5)
            {
                ratchLeft_ = 0;
                pos_ = target;
                resyncNext();
                rebasePass();
            }
            else
                pos_ += d;
            lockedRun_ = true;
        }
    }

    void Rhythm::setSettings (const RhythmSettings& s)
    {
        const double bpm = std::min (400.0, std::max (20.0, s.bpm));
        if (bpm != bpm_)
        {
            bpm_ = bpm;
            stepsPerSample_ = bpm_ / (15.0 * fs_);
            stepSamples_ = fs_ * 15.0 / bpm_;
        }
        autoBass_ = s.autoBass;
        syncStart_ = s.syncStart;
        bassSet_.direction = std::min (kNumDirections - 1, std::max (0, s.bass.direction));
        bassSet_.vary = std::min (1.0f, std::max (0.0f, s.bass.vary));
        bassSet_.seed = std::min (kBassSeedMax, std::max (0, s.bass.seed));
        bassSet_.scale = std::min (kNumScales - 1, std::max (0, s.bass.scale));
        bassSet_.notes = s.bass.notes == BassNotesScale ? BassNotesScale : BassNotesChord;
        bassSet_.scaleRoot = std::min (11, std::max (-1, s.bass.scaleRoot));
        bassSet_.seqOn = s.bass.seqOn;
        bassSet_.prob = std::min (1.0f, std::max (0.0f, s.bass.prob));
        bassSet_.gateAmt = std::min (1.0f, std::max (0.0f, s.bass.gateAmt));
        bassSet_.accentAmt = std::min (1.0f, std::max (0.0f, s.bass.accentAmt));
        bassSet_.seq = s.bass.seq;
        bassSet_.chainOn = s.bass.chainOn;
        for (int i = 0; i < kSeqPatterns; ++i) bassSet_.chainPlays[i] = (std::uint8_t) std::min (kChainMaxPlays, (int) s.bass.chainPlays[i]);
        if (s.bass.chainOn) for (int i = 0; i < kSeqPatterns; ++i) bassSet_.chainPats[i] = s.bass.chainPats[i];     // (only copied while it is used)

        if (s.mode27 != curMode27_ || s.pattern != curA_ || s.pattern2 != curB_)
        {
            const bool m = s.mode27;
            const int a = std::min (numRhythms (m) - 1, std::max (0, s.pattern));
            const int b = (! m || s.pattern2 < 0 || s.pattern2 == a) ? -1 : std::min (numRhythms (m) - 1, s.pattern2);
            if (m != curMode27_ || a != curA_ || b != curB_)
            {
                applyLayers (m, a, b);
                if (running_)
                {
                    pos_ = std::fmod (pos_, (double) steps());
                    resyncNext();
                    rebasePass();
                    stabLeft_ = 0;
                }
            }
            // remember what was asked for, so an out-of-range value is not worked out again at every block
            curA_ = a; curB_ = b;
        }

        if (s.run && ! runRequested_)
        {
            runRequested_ = true;
            if (syncStart_) armed_ = true;
            else start();
        }
        else if (! s.run && runRequested_)
        {
            runRequested_ = false;
            running_ = false;
            armed_ = false;
            lockedRun_ = false;
            stabLeft_ = 0;
        }
        else if (s.run && armed_ && ! syncStart_)
        {
            armed_ = false;                  // Sync start switched off while waiting: go
            start();
        }
    }

    void Rhythm::chordPressed()
    {
        if (armed_)
        {
            armed_ = false;
            start();
        }
    }

    void Rhythm::start()
    {
        running_ = true;
        armed_ = false;
        stabLeft_ = 0;
        if (hostLock_)
        {
            const double n = (double) steps();
            pos_ = std::fmod (hostSteps_, n);
            if (pos_ < 0.0) pos_ += n;
            resyncNext();                                // the first hit is the next one on the host's grid
            lockedRun_ = true;
            rebasePass();
        }
        else
        {
            pos_ = 0.0;
            passBase_ = 0;
            nextStep_[0] = nextStep_[1] = 0;
            lockedRun_ = false;
        }
    }

    // ------------------------------------------------------------------------------------------------ steps

    void Rhythm::trigger (int drum, float vel)
    {
        ++stats_.drumHits;
        switch (drum)
        {
            case BD: envBD_.hit (vel); envPitch_.v = 1.0f; envPitch_.peak = 1.0f; envPitch_.rising = false; break;
            case SD: envSD_.hit (vel); envSDtone_.hit (vel); break;
            case HH: envHH_.hit (vel); break;
            case CL: envCL_.hit (vel); break;
            default: envCY_.hit (vel); break;
        }
    }

    void Rhythm::triggerBassMidi (int midi, float gateSteps, float level)
    {
        const PatternDef& d = layer (0);                         // the bass follows the first rhythm
        const float hz = (float) midiToHz ((double) midi);
        BassVoice& old = bass_[bassLast_];
        if (old.state != 0) old.state = 3;
        bassLast_ = 1 - bassLast_;
        BassVoice& v = bass_[bassLast_];
        v.inc = hz / (float) fs_;
        v.state = 1;
        v.level = level;
        v.gateLeft = (long) ((gateSteps > 0.0f ? (double) gateSteps : (double) d.bassSteps) * stepSamples_ * kGateFraction) + 1;
        ++stats_.bassNotes;
        stats_.lastBassMidi = midi;
    }

    void Rhythm::fire (int l, int absStep)
    {
        const PatternDef& d = layer (l);
        const int s = absStep % d.steps;
        ++stats_.stepsFired;
        stats_.lastStep = s;
        auto hit = [&] (const char* row, int drum)
        {
            const char c = row[s];
            if (c == '.') return;
            trigger (drum, c == 'X' ? 1.0f : (c == 'x' ? 0.7f : 0.4f));
        };
        hit (d.bd, BD); hit (d.sd, SD); hit (d.hh, HH); hit (d.cl, CL); hit (d.cy, CY);
        if (l == 0)
        {
            if (d.chord[s] != '.') stabLeft_ = (long) (d.stabSteps * stepSamples_ * kGateFraction) + 1;
            if (autoBass_ && chordActive_)
            {
                const BassNote n = bassSlot (d, passBase_ + absStep, root_, rows_, bassSet_);
                if (bassSet_.seqOn) { stats_.lastBassIdx = bassStepIndex (passBase_ + absStep, d.steps, bassSet_); stats_.lastBassPat = bassChainPattern (passBase_ + absStep, d.steps, bassSet_); }
                ratchLeft_ = 0;                                  // hits of the step before are over (they all fall inside it)
                if (n.play)
                {
                    const int hits = std::min (kSeqRatchMax, std::max (1, n.ratchet));
                    if (hits <= 1)
                        triggerBassMidi (n.midi, n.gate, n.level);
                    else
                    {
                        // a ratcheted step: the first hit now, the others evenly spaced inside the step (see SeqBass.h)
                        const float hit = seqRatchetHitSteps (n.gate, hits);
                        triggerBassMidi (n.midi, hit, n.level);
                        ratchLeft_ = hits - 1;
                        ratchInterval_ = std::max (1L, (long) (stepSamples_ / (double) hits));
                        ratchCountdown_ = ratchInterval_;
                        ratchMidi_ = n.midi;
                        ratchGate_ = hit;
                        ratchLevel_ = n.level;
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------------------------------------------ sound

    void Rhythm::tick (float& drumsOut, float& bassOut)
    {
        if (hostLock_) hostSteps_ += stepsPerSample_;

        if (running_)
        {
            const int n = steps();
            pos_ += stepsPerSample_;
            if (pos_ >= (double) n)
            {
                for (int l = 0; l < nLayers_; ++l)
                    while (nextStep_[l] < n) fire (l, nextStep_[l]++);      // anything still due before the bar line
                pos_ -= (double) n;
                passBase_ += (long long) n;
                if (pos_ >= (double) n) pos_ = std::fmod (pos_, (double) n);
                nextStep_[0] = nextStep_[1] = 0;
            }
            for (int l = 0; l < nLayers_; ++l)
            {
                const PatternDef& d = layer (l);
                while (nextStep_[l] < n && stepTime (d, nextStep_[l]) <= pos_) fire (l, nextStep_[l]++);
            }
            if (stabLeft_ > 0) --stabLeft_;
            if (ratchLeft_ > 0 && --ratchCountdown_ <= 0)
            {
                if (autoBass_ && chordActive_) triggerBassMidi (ratchMidi_, ratchGate_, ratchLevel_);
                if (--ratchLeft_ > 0) ratchCountdown_ = ratchInterval_;
            }
        }
        else if (stabLeft_ > 0)
            stabLeft_ = 0;

        if (! autoBass_ || ! running_)
        {
            ratchLeft_ = 0;
            for (auto& b : bass_) if (b.state == 1 || b.state == 2) b.state = 3;
        }

        // ---- drums
        float drums = 0.0f;
        if (envBD_.alive())
        {
            const float amp = envBD_.step (atk_, kBD_);
            const float pe = envPitch_.step (0.0f, kPitch_);
            const float hz = (float) kBdLow + (float) (kBdHigh - kBdLow) * pe;
            phBD_ += hz / (float) fs_;
            if (phBD_ >= 1.0f) phBD_ -= 1.0f;
            drums += kGainBD * amp * std::sin (2.0f * (float) kPi * phBD_);
        }
        if (envSD_.alive() || envSDtone_.alive())
        {
            const float a = envSD_.step (atk_, kSD_);
            const float t = envSDtone_.step (atk_, kSDtone_);
            const float nz = noise (noiseState_);
            lpSD_ += aSD_ * (nz - lpSD_);
            phSD_ += (float) kSdToneHz / (float) fs_;
            if (phSD_ >= 1.0f) phSD_ -= 1.0f;
            drums += kGainSD * (a * (nz - lpSD_) + 0.55f * t * std::sin (2.0f * (float) kPi * phSD_));
        }
        if (envHH_.alive())
        {
            const float a = envHH_.step (atk_, kHH_);
            const float nz = noise (noiseState_);
            hh1_ += aHH_ * (nz - hh1_);
            const float x1 = nz - hh1_;
            hh2_ += aHH_ * (x1 - hh2_);
            drums += kGainHH * a * (x1 - hh2_) * 1.6f;
        }
        if (envCL_.alive())
        {
            const float a = envCL_.step (atk_, kCL_);
            phCL_ += (float) kClHz / (float) fs_;
            if (phCL_ >= 1.0f) phCL_ -= 1.0f;
            drums += kGainCL * a * std::sin (2.0f * (float) kPi * phCL_);
        }
        if (envCY_.alive())
        {
            const float a = envCY_.step (atk_, kCY_);
            const float nz = noise (noiseState_);
            cy1_ += aCY_ * (nz - cy1_);
            const float x1 = nz - cy1_;
            cy2_ += aCY_ * (x1 - cy2_);
            drums += kGainCY * a * (x1 - cy2_) * 1.6f;
        }

        // ---- bass
        float b = 0.0f;
        bool any = false;
        for (auto& v : bass_)
        {
            if (v.state == 0) continue;
            any = true;
            if (v.state == 1) { v.env += bassAtk_; if (v.env >= 1.0f) { v.env = 1.0f; v.state = 2; } }
            else if (v.state == 2) { v.env *= bassDecay_; if (--v.gateLeft <= 0) v.state = 3; }
            else { v.env *= bassRel_; if (v.env < 1.0e-4f) { v.env = 0.0f; v.state = 0; continue; } }
            b += v.env * v.level * square (v.phase, v.inc);
            v.phase += v.inc;
            if (v.phase >= 1.0f) v.phase -= 1.0f;
        }
        if (any || std::fabs (bassLp_) > 1.0e-6f)
        {
            bassLp_ += aBass_ * (b - bassLp_);
            if (std::fabs (bassLp_) < 1.0e-20f) bassLp_ = 0.0f;
        }
        else bassLp_ = 0.0f;

        drumsOut = drums;
        bassOut = bassLp_;
    }
}
