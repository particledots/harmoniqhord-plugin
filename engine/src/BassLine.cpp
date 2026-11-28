#include "harmoniqhord/BassLine.h"
#include "harmoniqhord/Chords.h"

#include <algorithm>

namespace hqh
{

namespace
{
    long long posMod (long long a, long long m) { return ((a % m) + m) % m; }

    // splitmix64 finaliser: a cheap, well-mixed 64-bit hash (from Dotriaconta-tone, via Fractal-Garden)
    std::uint64_t mix64 (std::uint64_t x)
    {
        x += 0x9e3779b97f4a7c15ULL;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        return x ^ (x >> 31);
    }

    // Uniform [0, 1) from (key, stream, step count). Stateless, so the result never depends on block size.
    double unitRandom (std::uint64_t key, std::uint64_t stream, long long k)
    {
        const std::uint64_t h = mix64 (mix64 (key ^ (stream * 0xd1342543de82ef95ULL)) ^ (std::uint64_t) k);
        return (double) (h >> 11) * (1.0 / 9007199254740992.0);      // 53 bits
    }

    // A small integer hash used by Drunk walk, Random no-repeat and Chance mix (from Dotriaconta-tone, via Fractal-Garden)
    std::uint32_t mix32 (std::uint32_t x)
    {
        x ^= x >> 16; x *= 0x7feb352dU;
        x ^= x >> 15; x *= 0x846ca68bU;
        x ^= x >> 16;
        return x;
    }
    std::uint32_t hash4 (std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d)
    {
        std::uint32_t h = mix32 (a + 0x9E3779B9U);
        h = mix32 (h ^ (b + 0x85EBCA6BU));
        h = mix32 (h ^ (c + 0xC2B2AE35U));
        return mix32 (h ^ (d + 0x27D4EB2FU));
    }

    constexpr long long kEpoch = 256;       // Drunk walk and Chance mix restart from a fresh position every 256 steps, so any step can be found quickly

    // Chance mix: six little orders, each with a weight (0 = never picked) and a run length of 4 to 16 steps (the defaults of
    // Fractal-Garden's Chance mix). Forward, Backward, Pendulum, Ping-pong, Random, Drunk.
    constexpr int kChanceModes = 6;
    constexpr int kChanceWeight[kChanceModes] = { 100, 60, 40, 0, 20, 0 };
    constexpr int kChanceRunMin = 4, kChanceRunMax = 16;

    std::uint32_t seedHash (int seed)
    {
        return (std::uint32_t) seed * 2654435761U + 0x5bd1e995U;
    }

    int directionStep (long long k, int L, int direction, std::uint32_t seed)
    {
        if (L <= 1) return 0;
        switch (direction)
        {
            case DirPendulum:              // 1-2-3-2-1-2-3...
            {
                const long long period = 2LL * L - 2;
                const long long n = posMod (k, period);
                return (int) (n < L ? n : period - n);
            }
            case DirRandomNoRepeat:        // every step once, in a new order each time round
            {
                const long long n = k < 0 ? 0 : k;
                int perm[kMaxSteps];
                for (int i = 0; i < L; ++i) perm[i] = i;
                const std::uint32_t cycleLo = (std::uint32_t) ((n / L) & 0xffffffffLL);
                for (int i = L - 1; i > 0; --i)
                {
                    const int j = (int) (hash4 (seed, cycleLo, (std::uint32_t) i, 2) % (std::uint32_t) (i + 1));
                    std::swap (perm[i], perm[j]);
                }
                return perm[n % L];
            }
            case DirDrunk:                 // each step moves one to the left (40 %), one to the right (40 %) or stays (20 %), round the loop
            {
                const long long n = k < 0 ? 0 : k;
                const std::uint32_t epoch = (std::uint32_t) ((n / kEpoch) & 0xffffffffLL);
                const int m = (int) (n % kEpoch);
                int c = (int) (hash4 (seed, epoch, 0, 3) % (std::uint32_t) L);
                for (int i = 1; i <= m; ++i)
                {
                    const std::uint32_t r = hash4 (seed, epoch, (std::uint32_t) i, 4) % 10;
                    c += r < 4 ? -1 : (r < 8 ? 1 : 0);
                    c = ((c % L) + L) % L;
                }
                return c;
            }
            case DirChanceMix:             // runs of random length, each in an order picked by the weights
            {
                const long long n = k < 0 ? 0 : k;
                const std::uint32_t epoch = (std::uint32_t) ((n / kEpoch) & 0xffffffffLL);
                const int m = (int) (n % kEpoch);
                auto draw = [&] (std::uint32_t q) { return hash4 (seed, epoch, q, 5); };
                std::uint32_t q = 0;
                int c = (int) (draw (q++) % (std::uint32_t) L), pdir = 1, mode = -1, remaining = 0;
                for (int i = 0; i <= m; ++i)
                {
                    if (remaining <= 0)
                    {
                        // pick the next order; the one just finished is left out unless it is the only one with a weight
                        int total = 0, others = 0;
                        for (int w = 0; w < kChanceModes; ++w)
                        {
                            total += kChanceWeight[w];
                            if (w != mode) others += kChanceWeight[w];
                        }
                        const int usable = others > 0 ? others : total;
                        int pick = 0;
                        if (usable > 0)
                        {
                            int r = (int) (draw (q++) % (std::uint32_t) usable);
                            for (int w = 0; w < kChanceModes; ++w)
                            {
                                const int wt = (others > 0 && w == mode) ? 0 : kChanceWeight[w];
                                if (r < wt) { pick = w; break; }
                                r -= wt;
                            }
                        }
                        mode = pick;
                        remaining = kChanceRunMin + (int) (draw (q++) % (std::uint32_t) (kChanceRunMax - kChanceRunMin + 1));
                    }
                    if (i > 0)
                    {
                        switch (mode)
                        {
                            case 1: c = (c + L - 1) % L; break;                                 // backward
                            case 2:                                                             // pendulum
                                c += pdir;
                                if (c >= L) { c = L - 2; pdir = -1; }
                                else if (c < 0) { c = 1; pdir = 1; }
                                break;
                            case 3:                                                             // ping-pong (ends played twice)
                                if (c + pdir >= L || c + pdir < 0) pdir = -pdir; else c += pdir;
                                break;
                            case 4: c = (int) (draw (q++) % (std::uint32_t) L); break;          // random
                            case 5:                                                             // drunk
                            {
                                const std::uint32_t r = draw (q++) % 10;
                                c += r < 4 ? -1 : (r < 8 ? 1 : 0);
                                c = ((c % L) + L) % L;
                                break;
                            }
                            default: c = (c + 1) % L; break;                                    // forward
                        }
                    }
                    --remaining;
                }
                return c;
            }
            default:                       // Forward
                return (int) posMod (k, L);
        }
    }

    // The chord notes a changed or added bass note may take: root, third, fifth, root an octave up (offsets above the root).
    int chordPool (int rows, int* out)
    {
        out[0] = 0;
        out[1] = bassOffsetOf ('T', rows);
        out[2] = bassOffsetOf ('F', rows);
        out[3] = 12;
        return 4;
    }

    int fold (int midi)
    {
        while (midi < kBassLowest) midi += 12;
        while (midi > kBassHighest) midi -= 12;
        return midi;
    }
}

int bassOffsetOf (char letter, int rows)
{
    const int r = normaliseRows (rows);
    switch (letter)
    {
        case 'T': return chordShape (r).three[1];                 // the chord's own third (minor, major, diminished ...)
        case 'F': return r == 3 ? 6 : (r == 7 ? 8 : 7);           // its fifth (diminished and augmented differ)
        case 'S': return 9;
        case 'O': return 12;
        default:  return 0;                                       // 'R'
    }
}

int bassStepIndex (long long k, int steps, const BassSettings& s)
{
    const int L = std::clamp (steps, 1, kMaxSteps);
    return directionStep (k, L, std::clamp (s.direction, 0, kNumDirections - 1), seedHash (std::clamp (s.seed, 0, kBassSeedMax)));
}

namespace
{
    // The note the step lanes give for lane step `i` (before Vary): the chance, the pitch, the gate and the strength of that step.
    // The chance is drawn from the seed and the step count k, so it is the same on every play.
    // L = the rhythm's bar length in steps: a "pass" of the Cond lane is one bar, counted from the step count k.
    // The lanes that play at slot k: the chosen pattern, or (Chain on) the pattern of this bar.
    const SeqPattern& seqFor (const BassSettings& s, long long k, int L)
    {
        if (s.chainOn)
        {
            const int c = seqChainPattern (s.chainPlays, seqFloorDiv (k, (long long) std::max (1, L)));
            if (c >= 0) return s.chainPats[c];
        }
        return s.seq;
    }

    bool seqCondOk (const BassSettings& s, int st, long long k, int L)
    {
        return seqCondPasses (seqFor (s, k, L).v[LaneCond][st], seqFloorDiv (k, (long long) std::max (1, L)));
    }

    BassNote seqBase (const BassSettings& s, int i, long long k, int L, int root, int rows, std::uint64_t key)
    {
        const int st = std::clamp (i, 0, kSeqSteps - 1);
        BassNote n;
        const SeqPattern& sp = seqFor (s, k, L);
        const double p = std::clamp ((double) sp.v[LaneProb][st] / 100.0 * std::clamp ((double) s.prob, 0.0, 1.0), 0.0, 1.0);
        n.play = seqCondOk (s, st, k, L) && (p >= 1.0 ? true : (p <= 0.0 ? false : unitRandom (key, 13, k) < p));
        n.midi = seqApplyOctave (seqPitchMidi (sp.v[LanePitch][st], root, rows, s.notes == BassNotesScale, s.scale, s.scaleRoot),
                                 sp.v[LaneOct][st]);
        n.gate = seqGateSteps (sp.v[LaneGate][st], s.gateAmt);
        n.level = seqLevel (sp.v[LaneAccent][st], s.accentAmt);
        n.ratchet = seqRatchetOf (sp.v[LaneRatch][st]);
        return n;
    }

    // Does lane step i have any chance of playing at step count k? (Vary looks ahead for the note that comes next; it ignores the dice,
    // but not the condition: that is known for every step count.)
    bool seqCanPlay (const BassSettings& s, int i, long long k, int L)
    {
        const int st = std::clamp (i, 0, kSeqSteps - 1);
        return seqCondOk (s, st, k, L) && (double) seqFor (s, k, L).v[LaneProb][st] * std::clamp ((double) s.prob, 0.0, 1.0) > 0.0;
    }
}

int bassChainPattern (long long k, int steps, const BassSettings& s)
{
    if (! s.seqOn || ! s.chainOn) return -1;
    return seqChainPattern (s.chainPlays, seqFloorDiv (k, (long long) std::clamp (steps, 1, kMaxSteps)));
}

BassNote bassSlot (const PatternDef& d, long long k, int root, int rows, const BassSettings& s)
{
    const int L = std::clamp (d.steps, 1, kMaxSteps);
    const int idx = bassStepIndex (k, L, s);
    const std::uint64_t key = mix64 ((std::uint64_t) std::clamp (s.seed, 0, kBassSeedMax) + 0x1234567ULL);
    const int sroot = s.scaleRoot >= 0 ? s.scaleRoot % 12 : root;      // the root of the scale: the Root menu, or the chord's
    BassNote out;
    if (s.seqOn)
        out = seqBase (s, idx, k, L, root, rows, key);
    else
    {
        const char letter = d.bass[idx];
        out.play = letter != '.';
        out.midi = kBassBase + root + (out.play ? bassOffsetOf (letter, rows) : 0);
    }

    const double v = std::clamp ((double) s.vary, 0.0, 1.0);
    if (v <= 0.0) return out;
    if (posMod (k, L) == 0) return out;                          // the first slot of the bar is never touched

    const double r = unitRandom (key, 11, k);                    // what happens
    const double u = unitRandom (key, 12, k);                    // which note, which way
    const bool useScale = s.notes == BassNotesScale;
    const int scale = std::clamp (s.scale, 0, kNumScales - 1);

    if (out.play)
    {
        if (r < 0.30 * v)
            out.play = false;                                    // dropped
        else if (r < 0.60 * v)                                   // moved
        {
            if (useScale)
                out.midi = stepInScale (scale, sroot, out.midi, u < 0.5 ? -1 : 1);
            else
            {
                int pool[4];
                const int n = chordPool (rows, pool);
                int cand[4], c = 0;
                for (int i = 0; i < n; ++i)
                    if (kBassBase + root + pool[i] != out.midi) cand[c++] = pool[i];
                out.midi = kBassBase + root + cand[std::min (c - 1, (int) (u * c))];
            }
            out.midi = fold (out.midi);
        }
    }
    else if (r < 0.45 * v)                                       // added on a rest
    {
        out.play = true;
        if (useScale)
        {
            // a passing note: one step of the scale above or below the next note of the line
            int target = kBassBase + root;
            for (int j = 1; j <= L; ++j)
            {
                const int ni = bassStepIndex (k + j, L, s);
                if (s.seqOn)
                {
                    if (seqCanPlay (s, ni, k + j, L)) { target = seqBase (s, ni, k + j, L, root, rows, key).midi; break; }
                }
                else
                {
                    const char nx = d.bass[ni];
                    if (nx != '.') { target = kBassBase + root + bassOffsetOf (nx, rows); break; }
                }
            }
            out.midi = stepInScale (scale, sroot, target, u < 0.5 ? -1 : 1);
        }
        else
        {
            int pool[4];
            const int n = chordPool (rows, pool);
            out.midi = kBassBase + root + pool[std::min (n - 1, (int) (u * n))];
        }
        out.midi = fold (out.midi);
        if (s.seqOn) { out.gate = 1.0f; out.level = seqPlainLevel (s.accentAmt); out.ratchet = 1; }     // an added note is one step long, plain, struck once
    }
    return out;
}

}
