#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace gc
{
struct ChordDef { const char* name; int n; int iv[6]; };

inline const ChordDef* chordDefs()
{
    static const ChordDef d[] = {
        {"Major", 3, {0, 4, 7}},
        {"Minor", 3, {0, 3, 7}},
        {"7",     4, {0, 4, 7, 10}},
        {"Maj7",  4, {0, 4, 7, 11}},
        {"Min7",  4, {0, 3, 7, 10}},
        {"Sus2",  3, {0, 2, 7}},
        {"Sus4",  3, {0, 5, 7}},
        {"Dim",   3, {0, 3, 6}},
        {"Aug",   3, {0, 4, 8}},
        {"Add9",  4, {0, 4, 7, 14}},
    };
    return d;
}
constexpr int kNumChords = 10;

struct RenderParams
{
    int wave = 0;
    float glideMs = 250, attackMs = 15, releaseMs = 400, cutoff = 6000,
          detuneCents = 8, spread = 0.6f, gain = 0.5f;
};

class Engine
{
public:
    void prepare (double sampleRate) { sr = sampleRate; reset(); }
    void reset() { for (auto& v : voices) v = Voice(); }
    void release() { for (auto& v : voices) v.gate = false; }

    // Core idea: on a chord change, find the voice->note assignment with the
    // smallest total pitch travel (brute force, <=6 voices), then glide each voice.
    void setChord (int root, int quality, int lowEdge)
    {
        quality = std::clamp (quality, 0, kNumChords - 1);
        const auto& cd = chordDefs()[quality];
        const int n = cd.n;
        int pcs[6];
        for (int i = 0; i < n; ++i) pcs[i] = (root + cd.iv[i]) % 12;

        auto basePitch = [&] (int pc) { return (double) (lowEdge + (((pc - lowEdge) % 12) + 12) % 12); };
        auto nearest = [&] (int pc, double from)
        {
            const double c0 = basePitch (pc), c1 = c0 + 12.0;
            return std::abs (from - c0) <= std::abs (from - c1) ? c0 : c1;
        };

        int act[kMax]; int na = 0; double oldPitch[kMax];
        for (int v = 0; v < kMax; ++v) { oldPitch[v] = voices[v].pitch; if (voices[v].gate) act[na++] = v; }

        bool used[kMax] = {};
        for (int i = 0; i < na; ++i) used[act[i]] = true;

        if (na == 0)
        {
            double t[6];
            for (int i = 0; i < n; ++i) t[i] = basePitch (pcs[i]);
            std::sort (t, t + n);
            for (int i = 0; i < n; ++i) startVoice (allocate (used), t[i], t[i], true);
            return;
        }

        const int N = std::max (na, n);
        int perm[6], bestPerm[6];
        std::iota (perm, perm + N, 0);
        double best = 1e18;
        do
        {
            double c = 0;
            for (int i = 0; i < N; ++i)
                if (i < na && perm[i] < n)
                    c += std::abs (oldPitch[act[i]] - nearest (pcs[perm[i]], oldPitch[act[i]]));
            if (c < best) { best = c; std::copy (perm, perm + N, bestPerm); }
        } while (std::next_permutation (perm, perm + N));

        for (int i = 0; i < N; ++i)
        {
            const int j = bestPerm[i];
            if (i < na)
            {
                auto& vc = voices[act[i]];
                if (j < n)
                    vc.target = nearest (pcs[j], oldPitch[act[i]]);
                else // more voices than notes: glide to the closest note and fade out
                {
                    double bd = 1e9, bt = vc.pitch;
                    for (int k = 0; k < n; ++k)
                    {
                        const double c = nearest (pcs[k], oldPitch[act[i]]);
                        if (std::abs (c - oldPitch[act[i]]) < bd) { bd = std::abs (c - oldPitch[act[i]]); bt = c; }
                    }
                    vc.target = bt;
                    vc.gate = false;
                }
            }
            else if (j < n) // more notes than voices: new voice splits off the nearest one
            {
                double bd = 1e9, sp = oldPitch[act[0]], tgt = sp;
                for (int a = 0; a < na; ++a)
                {
                    const double c = nearest (pcs[j], oldPitch[act[a]]);
                    if (std::abs (c - oldPitch[act[a]]) < bd) { bd = std::abs (c - oldPitch[act[a]]); sp = oldPitch[act[a]]; tgt = c; }
                }
                startVoice (allocate (used), sp, tgt, false);
            }
        }
    }

    void render (float* L, float* R, int ns, const RenderParams& p)
    {
        const double glideSec = p.glideMs * 0.001;
        const double gco = glideSec > 0.0003 ? 1.0 - std::exp (-3.0 / (glideSec * sr)) : 1.0;
        const float attInc = (float) (1.0 / (std::max (0.0005, p.attackMs * 0.001) * sr));
        const float relDec = (float) (1.0 / (std::max (0.0005, p.releaseMs * 0.001) * sr));
        const float a = (float) (1.0 - std::exp (-6.283185307179586 * p.cutoff / sr));
        const double ratio = std::exp2 (p.detuneCents / 1200.0);

        for (int v = 0; v < kMax; ++v)
        {
            auto& vc = voices[v];
            if (! vc.inUse()) continue;
            const float panPos = 0.5f + 0.5f * p.spread * std::sin ((float) v * 2.4f);
            const float gl = std::cos (panPos * 1.5707963f), gr = std::sin (panPos * 1.5707963f);

            for (int s = 0; s < ns; ++s)
            {
                vc.pitch += (vc.target - vc.pitch) * gco;
                if (vc.gate) vc.env = std::min (1.0f, vc.env + attInc);
                else         vc.env = std::max (0.0f, vc.env - relDec);

                const double f = 440.0 * std::exp2 ((vc.pitch - 69.0) / 12.0);
                const double d1 = f * ratio / sr, d2 = f / ratio / sr;
                vc.ph1 += d1; if (vc.ph1 >= 1.0) vc.ph1 -= 1.0;
                vc.ph2 += d2; if (vc.ph2 >= 1.0) vc.ph2 -= 1.0;

                const float x = 0.5f * (osc (p.wave, vc.ph1, d1) + osc (p.wave, vc.ph2, d2));
                vc.lp += a * (x - vc.lp);
                const float o = vc.lp * vc.env * p.gain * 0.3f;
                L[s] += o * gl;
                R[s] += o * gr;
            }
        }
    }

private:
    static constexpr int kMax = 8;
    struct Voice
    {
        double pitch = 60, target = 60, ph1 = 0, ph2 = 0.5;
        float env = 0, lp = 0;
        bool gate = false;
        bool inUse() const { return gate || env > 0.0005f; }
    };
    Voice voices[kMax];
    double sr = 44100.0;

    int allocate (bool* used)
    {
        int best = 0; float be = 1e9f;
        for (int v = 0; v < kMax; ++v)
        {
            if (used[v] || voices[v].gate) continue;
            if (voices[v].env < be) { be = voices[v].env; best = v; }
        }
        used[best] = true;
        return best;
    }

    void startVoice (int v, double startPitch, double targetPitch, bool)
    {
        auto& vc = voices[v];
        const bool idle = ! vc.inUse();
        vc.pitch = startPitch; vc.target = targetPitch; vc.gate = true;
        if (idle) { vc.env = 0; vc.lp = 0; vc.ph1 = 0; vc.ph2 = 0.5; }
    }

    static float blep (double t, double dt)
    {
        if (t < dt)       { t /= dt; return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }

    static float osc (int w, double t, double dt)
    {
        switch (w)
        {
            case 0: return (float) (2.0 * t - 1.0) - blep (t, dt);
            case 1: { float v = t < 0.5 ? 1.0f : -1.0f; v += blep (t, dt);
                      double t2 = t + 0.5; if (t2 >= 1.0) t2 -= 1.0; v -= blep (t2, dt); return v; }
            case 2: return (float) (2.0 * std::abs (2.0 * t - 1.0) - 1.0);
            default: return (float) std::sin (6.283185307179586 * t);
        }
    }
};
} // namespace gc
