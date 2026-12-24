#pragma once
// "Ask Qbot": listens to a few seconds of sound and names likely problems.
// Plain C++ so it can be tested alone. It compares each area with its own
// surroundings, so a naturally dark or bright sound is not called a fault.
#include "Dsp.h"
#include <string>
#include <vector>

namespace qbot
{
struct Finding
{
    std::string name, why;
    Band fix;
    double severity = 0;
};

class Ask
{
public:
    static constexpr int fftSize = 8192, bins = fftSize / 2;
    static constexpr int perOct = 12, points = 10 * perOct;       // 20 Hz to 20 kHz

    void start (double sampleRate) { fs = sampleRate; frames = 0; avg.assign (bins, 0.0); floorDb.assign (bins, 200.0); }
    int numFrames() const { return frames; }

    // power: squared magnitude per bin, full-scale sine = 1. Returns false for silence.
    bool addFrame (const float* power)
    {
        double total = 0;
        for (int i = 1; i < bins; ++i) total += power[i];
        if (total < 1e-7) return false;
        for (int i = 0; i < bins; ++i)
        {
            avg[(size_t) i] += power[i];
            // Relative to the frame, so that fades do not hide steady tones.
            floorDb[(size_t) i] = std::min (floorDb[(size_t) i], 10 * std::log10 (power[i] / total + 1e-15));
        }
        ++frames;
        return true;
    }

    std::vector<Finding> finish() const
    {
        std::vector<Finding> out;
        if (frames < 8) return out;

        // Twelfth-octave picture with the usual 4.5 dB/octave musical slope flattened out.
        std::vector<double> v (points), base (points);
        for (int p = 0; p < points; ++p)
        {
            const double f = freqAt (p), a = f * std::exp2 (-1.0 / 12), b = f * std::exp2 (1.0 / 12);
            v[(size_t) p] = 10 * std::log10 (band (a, b) / (std::log2 (b / a)) + 1e-14) + 1.5 * std::log2 (f / 1000);
        }
        for (int p = 0; p < points; ++p)
        {
            // Judge against the higher of the two sides: a hill counts, a cliff edge does not.
            double side[2] { -300, -300 };
            for (int k = 0; k < 2; ++k)
            {
                double s = 0, w = 0;
                for (int j = k ? p + 1 : 0; j < (k ? points : p); ++j)
                {
                    const double d = std::abs (j - p) / (double) perOct;
                    if (d > 2.2 || d < 0.45) continue;             // the surroundings, not the spot itself
                    const double g = std::exp (-0.5 * d * d / 1.7);
                    s += g * v[(size_t) j]; w += g;
                }
                if (w > 0) side[k] = s / w;
            }
            const double hiSide = std::max (side[0], side[1]), loSide = std::min (side[0], side[1]);
            base[(size_t) p] = loSide < -200 ? hiSide : 0.75 * hiSide + 0.25 * std::max (loSide, hiSide - 12);
        }
        const double loudest = *std::max_element (v.begin(), v.end());

        const double humAt = hum (out);

        // Rumble: sub-bass that is not clearly below the bass it sits under.
        {
            const double sub = mean (v, 20, 36), bass = mean (v, 55, 160);
            if (sub > bass - 9 && sub > loudest - 24)
                out.push_back ({ "Rumble", "There is a lot of energy under 35 Hz that most speakers cannot play. It eats headroom.",
                                 cutBand (LowCut, 32, 2), 5 + (sub - bass + 9) * 0.4 });
        }

        struct Zone { double lo, hi; const char *name, *why; bool dynamic; double need; };
        const Zone zones[] = {
            { 60, 180, "Boom", "One low area is much louder than the lows around it, so some notes jump out.", false, 6.0 },
            { 180, 420, "Mud", "The low mids are piling up and covering detail.", false, 4.0 },
            { 420, 850, "Boxiness", "A bump here gives a cardboard-box sound.", false, 4.0 },
            { 850, 1900, "Honk", "A nasal, telephone-like bump.", false, 4.0 },
            { 1900, 5200, "Harsh mids", "The area where ears are most sensitive is sticking out.", true, 3.5 },
            { 5200, 10500, "Sibilance", "Esses and cymbals are sharper than the rest.", true, 4.0 } };

        for (const auto& z : zones)
        {
            int best = -1; double bump = 0;
            for (int p = 1; p < points - 1; ++p)
            {
                const double f = freqAt (p), d = v[(size_t) p] - base[(size_t) p];
                if (f < z.lo || f >= z.hi || v[(size_t) p] < loudest - 40) continue;
                if (v[(size_t) p] < v[(size_t) p - 1] || v[(size_t) p] < v[(size_t) p + 1]) continue;
                if (d > bump) { bump = d; best = p; }
            }
            if (best < 0 || bump < z.need) continue;
            if (humAt > 0)      // already explained by the hum and its overtones
            {
                const double k = freqAt (best) / humAt;
                if (k < 5 && std::abs (k - std::round (k)) < 0.12) continue;
            }

            int a = best, b = best;                                // width at half the height
            while (a > 0 && v[(size_t) a] - base[(size_t) a] > bump * 0.5) --a;
            while (b < points - 1 && v[(size_t) b] - base[(size_t) b] > bump * 0.5) ++b;
            const double oct = std::max (0.2, (b - a) / (double) perOct);

            Finding fd { z.name, z.why, {}, bump };
            fd.fix.used = true;
            fd.fix.freq = (float) freqAt (best);
            fd.fix.gain = (float) -std::clamp (std::round (bump * 0.7 * 2) / 2, 1.5, 8.0);
            fd.fix.q = (float) std::clamp (std::sqrt (std::exp2 (oct)) / (std::exp2 (oct) - 1), 0.7, 5.0);
            fd.fix.dynamic = z.dynamic;
            if (z.dynamic) fd.fix.trigger = (float) std::clamp (relative (fd.fix) - 1.0, -45.0, -3.0);
            out.push_back (fd);
        }

        // Dull: the top octave falls far faster than the mids suggest.
        if (const double air = mean (v, 7000, 13000), mids = mean (v, 800, 3000); air < mids - 14 && air > mids - 45)
        {
            Finding fd { "Dull top", "The highs fall away quickly. A gentle shelf opens it up.", {}, 3.5 };
            fd.fix.used = true; fd.fix.type = HighShelf; fd.fix.freq = 7000; fd.fix.gain = 3; fd.fix.q = 0.7f;
            out.push_back (fd);
        }

        std::stable_sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.severity > b.severity; });
        if (out.size() > 4) out.resize (4);
        return out;
    }

private:
    static double freqAt (int p) { return 20.0 * std::exp2 ((p + 0.5) / perOct); }

    double band (double a, double b) const
    {
        const double w = fs / fftSize; double s = 0;
        const int i0 = std::max (1, (int) std::floor (a / w + 0.5)), i1 = std::min (bins - 1, (int) std::floor (b / w + 0.5));
        for (int i = i0; i <= i1; ++i)
        {
            const double lo = std::max (a, (i - 0.5) * w), hi = std::min (b, (i + 0.5) * w);
            if (hi > lo) s += avg[(size_t) i] * (hi - lo) / w;
        }
        return s / frames;
    }

    static double mean (const std::vector<double>& v, double lo, double hi)
    {
        double s = 0; int n = 0;
        for (int p = 0; p < points; ++p) if (freqAt (p) >= lo && freqAt (p) < hi) { s += v[(size_t) p]; ++n; }
        return s / std::max (1, n);
    }

    // What the dynamic detector will read for this band on this sound.
    double relative (const Band& b) const
    {
        const auto c = design::region (b, fs); double in = 0, all = 0;
        for (int i = 1; i < bins; ++i)
        {
            const double e = avg[(size_t) i];
            all += e; in += e * std::pow (10.0, c.db (i * fs / fftSize, fs) / 10);
        }
        return 10 * std::log10 (in / std::max (all, 1e-20) + 1e-12);
    }

    static Band cutBand (int type, float f, int slope)
    {
        Band b; b.used = true; b.type = type; b.freq = f; b.slope = slope; b.q = 0.71f; return b;
    }

    // Mains hum: steady narrow tones at 50 or 60 Hz with a harmonic, present in every frame.
    double hum (std::vector<Finding>& out) const
    {
        const double w = fs / fftSize;
        // A steady tone stands clear of both neighbours in the average and in the quietest frame.
        auto over = [&] (double f, auto level)
        {
            const int c = (int) std::lround (f / w), gap = std::max (3, (int) std::ceil (17.0 / w)); double pk = -300, side = -300;
            for (int i = std::max (1, c - 1); i <= c + 1; ++i) pk = std::max (pk, level (i));
            for (int s : { -gap - 1, -gap, gap, gap + 1 }) if (c + s > 0) side = std::max (side, level (c + s));
            return pk - side;
        };
        auto spike = [&] (double f)
        {
            return std::min (over (f, [&] (int i) { return 10 * std::log10 (avg[(size_t) i] / frames + 1e-15); }) + 4,
                             over (f, [&] (int i) { return floorDb[(size_t) i]; }));
        };
        for (double f : { 50.0, 60.0 })
        {
            const double a = spike (f), b = std::max (spike (2 * f), spike (3 * f));
            if (a > 9 && b > 9)
            {
                Finding fd { f < 55 ? "50 Hz hum" : "60 Hz hum", "A steady electrical tone that never stops, with matching overtones.", {}, 9 };
                fd.fix.used = true; fd.fix.type = Notch; fd.fix.freq = (float) f; fd.fix.q = 8;
                out.push_back (fd);
                return f;
            }
        }
        return 0;
    }

    double fs = 48000;
    int frames = 0;
    std::vector<double> avg, floorDb;
};
}
