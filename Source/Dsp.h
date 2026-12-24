#pragma once
// Filter design and processing. Plain C++, no JUCE, so it can be tested alone.
#include <algorithm>
#include <array>
#include <cmath>

namespace qbot
{
constexpr int numBands = 16;
constexpr double pi = 3.14159265358979323846;

enum Type { Bell, LowShelf, HighShelf, LowCut, HighCut, Notch, BandPass, Tilt, Range, numTypes };
enum Channel { Stereo, Mid, Side, Left, Right, numChannels };

constexpr std::array<int, 7> slopesDb { 6, 12, 24, 36, 48, 72, 96 };

inline bool hasGain  (int t) { return t == Bell || t == LowShelf || t == HighShelf || t == Tilt || t == Range; }
inline bool hasQ     (int t) { return t != Tilt && t != Range; }
inline bool hasWidth (int t) { return t == Range; }
inline bool canBeDynamic (int t) { return hasGain (t) && t != Tilt; }
inline bool hasSlope (int t) { return t == LowCut || t == HighCut || t == Range; }

struct Band
{
    int type = Bell;
    float freq = 1000.0f, gain = 0.0f, q = 1.0f;
    float width = 2.0f;             // octaves between the edges of a Range band
    int slope = 1;                  // index into slopesDb
    int channel = Stereo;
    bool used = false, on = true;
    bool dynamic = false;           // act only while this area sticks out
    float trigger = -18.0f;         // how loud the area must be next to the whole sound, dB

    float low()  const { return freq * std::exp2 (-width * 0.5f); }
    float high() const { return freq * std::exp2 ( width * 0.5f); }
    bool operator== (const Band&) const = default;
};

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    // Squared magnitude, written with sin^2 so it stays accurate at low frequencies.
    double magSquared (double phi) const
    {
        auto part = [phi] (double c0, double c1, double c2)
        {
            const double s = c0 + c1 + c2;
            return s * s - 4.0 * (c0 * c1 + 4.0 * c0 * c2 + c1 * c2) * phi + 16.0 * c0 * c2 * phi * phi;
        };
        return std::max (0.0, part (b0, b1, b2)) / std::max (1e-30, part (1.0, a1, a2));
    }
};

struct Cascade
{
    std::array<Biquad, 8> s;
    int n = 0;

    void add (const Biquad& b) { if (n < (int) s.size()) s[(size_t) n++] = b; }

    double db (double freq, double fs) const
    {
        const double sn = std::sin (pi * std::min (freq, fs * 0.5) / fs), phi = sn * sn;
        double m = 1.0;
        for (int i = 0; i < n; ++i) m *= s[(size_t) i].magSquared (phi);
        return 10.0 * std::log10 (std::max (m, 1e-16));
    }
};

namespace design
{
    inline double warp (double f, double fs) { return std::tan (pi * std::clamp (f, 1.0, fs * 0.49) / fs); }

    // Second-order analogue section, s normalised to the corner frequency.
    inline Biquad second (double B2, double B1, double B0, double A2, double A1, double A0, double K)
    {
        const double k2 = K * K, a = 1.0 / (A2 + A1 * K + A0 * k2);
        return { (B2 + B1 * K + B0 * k2) * a, 2.0 * (B0 * k2 - B2) * a, (B2 - B1 * K + B0 * k2) * a,
                 2.0 * (A0 * k2 - A2) * a, (A2 - A1 * K + A0 * k2) * a };
    }

    inline Biquad first (double B1, double B0, double A1, double A0, double K)
    {
        const double a = 1.0 / (A1 + A0 * K);
        return { (B1 + B0 * K) * a, (B0 * K - B1) * a, 0.0, (A0 * K - A1) * a, 0.0 };
    }

    // Bell matched to the analogue curve right up to Nyquist (after M. Vicanek,
    // "Matched Second Order Digital Filters"), so high bells do not cramp.
    inline Biquad bell (double f, double gainDb, double Q, double fs)
    {
        if (gainDb < 0.0)       // a cut is the exact mirror of the boost
        {
            const auto m = bell (f, -gainDb, Q, fs);
            return { 1.0 / m.b0, m.a1 / m.b0, m.a2 / m.b0, m.b1 / m.b0, m.b2 / m.b0 };
        }
        const double G = std::pow (10.0, gainDb / 20.0);
        const double w0 = 2.0 * pi * std::clamp (f, 1.0, fs * 0.49) / fs;
        const double q = 1.0 / (2.0 * Q * std::sqrt (G)), e = std::exp (-q * w0);
        const double a1 = -2.0 * e * (q <= 1.0 ? std::cos (std::sqrt (1.0 - q * q) * w0)
                                               : std::cosh (std::sqrt (q * q - 1.0) * w0));
        const double a2 = e * e;
        const double A0 = (1 + a1 + a2) * (1 + a1 + a2), A1 = (1 - a1 + a2) * (1 - a1 + a2), A2 = -4 * a2;
        const double sn = std::sin (w0 / 2), p1 = sn * sn, p0 = 1 - p1, p2 = 4 * p0 * p1;
        const double G2 = G * G;
        const double R1 = (A0 * p0 + A1 * p1 + A2 * p2) * G2;
        const double R2 = (-A0 + A1 + 4 * (p0 - p1) * A2) * G2;
        const double B0 = A0;
        const double B2 = (R1 - R2 * p1 - B0) / (4 * p1 * p1);
        const double B1 = std::max (0.0, R2 + B0 + 4 * (p1 - p0) * B2);
        const double W = 0.5 * (std::sqrt (B0) + std::sqrt (B1));
        const double b0 = 0.5 * (W + std::sqrt (std::max (0.0, W * W + B2)));
        const double b1 = 0.5 * (std::sqrt (B0) - std::sqrt (B1));
        return { b0, b1, -B2 / (4 * b0), a1, a2 };
    }

    // Butterworth low shelf of even order, centred on the half-gain point.
    inline void shelfN (Cascade& c, double f, double gainDb, int order, double fs)
    {
        const double g = std::pow (10.0, gainDb / 20.0 / order), rg = std::sqrt (g), K = warp (f, fs);
        for (int m = 1; m <= order / 2; ++m)
        {
            const double z = 2.0 * std::sin ((2 * m - 1) * pi / (2.0 * order));
            c.add (second (g, z * g * rg, g * g, g, z * rg, 1.0, K));
        }
    }

    inline Cascade range (const Band& b, double gainDb, double fs)
    {
        const double lo = b.low(), hi = std::min ((double) b.high(), fs * 0.49), mid = std::sqrt (lo * hi);
        Cascade c;
        // Narrow spans overlap and lose height, so push until the middle hits the
        // target, and use steeper edges if pushing alone cannot reach it.
        for (int order = (slopesDb[(size_t) b.slope] <= 12 ? 2 : slopesDb[(size_t) b.slope] <= 36 ? 4 : 8); order <= 8; order *= 2)
        {
            double g = gainDb;
            for (int i = 0; i < 6; ++i)
            {
                c.n = 0;
                shelfN (c, lo, -g, order, fs);
                shelfN (c, hi, g, order, fs);
                const double got = c.db (mid, fs);
                if (std::abs (got - gainDb) < 0.05 || std::abs (got) < 1e-6) return c;
                g = std::clamp (g * gainDb / got, -48.0, 48.0);
            }
        }
        return c;
    }

    // The part of the spectrum a band is responsible for: used to listen to it on
    // its own and to decide when a dynamic band should act.
    inline Cascade region (const Band& b, double fs)
    {
        Cascade c;
        const double r2 = std::sqrt (2.0);
        auto lp = [&] (double f) { c.add (second (0, 0, 1, 1, r2, 1, warp (f, fs))); };
        auto hp = [&] (double f) { c.add (second (1, 0, 0, 1, r2, 1, warp (f, fs))); };
        switch (b.type)
        {
            case LowShelf:  case LowCut:  lp (b.freq); lp (b.freq); break;
            case HighShelf: case HighCut: hp (b.freq); hp (b.freq); break;
            case Range:     hp (b.low()); lp (b.high()); break;
            case Tilt:      break;
            default:        c.add (second (0, 1 / std::max (0.4, (double) b.q), 0, 1, 1 / std::max (0.4, (double) b.q), 1, warp (b.freq, fs)));
        }
        return c;
    }

    inline Cascade cut (const Band& b, bool lowCut, double fs)
    {
        Cascade c;
        const int order = slopesDb[(size_t) b.slope] / 6;
        const double K = warp (b.freq, fs);
        if (order == 1) { c.add (lowCut ? first (1, 0, 1, 1, K) : first (0, 1, 1, 1, K)); return c; }
        for (int m = 1; m <= order / 2; ++m)
        {
            double z = 2.0 * std::sin ((2 * m - 1) * pi / (2.0 * order));
            if (m == 1) z *= std::sqrt (0.5) / std::max (0.1f, b.q);   // Q = 0.71 is flat
            c.add (lowCut ? second (1, 0, 0, 1, z, 1, K) : second (0, 0, 1, 1, z, 1, K));
        }
        return c;
    }

    // One function feeds both the sound and the drawing, so the curve is what you hear.
    inline Cascade make (const Band& b, double amount, double fs)
    {
        Cascade c;
        const double gain = b.gain * amount, A = std::pow (10.0, gain / 40.0), rA = std::sqrt (A);
        const double f = b.freq, Q = std::max (0.05f, b.q), K = warp (f, fs);
        switch (b.type)
        {
            case Bell:      c.add (bell (f, gain, Q, fs)); break;
            case LowShelf:  c.add (second (A, A * rA / Q, A * A, A, rA / Q, 1, K)); break;
            case HighShelf: c.add (second (A * A, A * rA / Q, A, 1, rA / Q, A, K)); break;
            case LowCut:    return cut (b, true, fs);
            case HighCut:   return cut (b, false, fs);
            case Notch:     c.add (second (1, 0, 1, 1, 1 / Q, 1, K)); break;
            case BandPass:  c.add (second (0, 1 / Q, 0, 1, 1 / Q, 1, K)); break;
            case Tilt:      { const double t = A * A; c.add (first (t, 1, 1, t, K)); break; }
            case Range:     return range (b, gain, fs);
            default: break;
        }
        return c;
    }
}

struct Filter1
{
    Cascade c; std::array<std::array<double, 2>, 8> z {};
    double run (double x)
    {
        for (int i = 0; i < c.n; ++i)
        {
            auto& f = c.s[(size_t) i]; auto& s = z[(size_t) i];
            const double y = f.b0 * x + s[0];
            s[0] = f.b1 * x - f.a1 * y + s[1];
            s[1] = f.b2 * x - f.a2 * y;
            x = y;
        }
        return x;
    }
    void clear() { for (auto& s : z) s = { 0.0, 0.0 }; }
};

// Runs one band. Parameters glide, and switching type or channel cross-fades, so
// nothing clicks while you drag.
class BandRunner
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); }

    void reset()
    {
        cur = target; mix = active (target) ? 1.0 : 0.0; amt = targetAmt; dirty = true; clear();
        dyn = 1.0; bandEnergy = fullEnergy = 0.0; relDb = -99.0;
    }

    double dynamicAmount() const { return dyn; }     // 0 = resting, 1 = fully applied
    double relativeLevel() const { return relDb; }   // this area next to the whole sound, dB

    void set (const Band& b, double amount) { target = b; targetAmt = amount; }

    void process (double* l, double* r, int num)
    {
        const double glide = 1.0 - std::exp (-double (num) / (0.012 * fs));
        const bool swap = target.type != cur.type || target.channel != cur.channel || target.slope != cur.slope;
        const double want = active (target) && ! swap ? 1.0 : 0.0;

        if (mix <= 0.0 && want <= 0.0)
        {
            if (! active (target)) return;
            const auto keep = target; cur = keep; amt = targetAmt; dirty = true; clear();
            return process (l, r, num);
        }
        if (mix <= 0.0 && want > 0.0) { cur = target; amt = targetAmt; dirty = true; clear(); }

        moveLog (cur.freq, target.freq, glide);
        moveLog (cur.q, target.q, glide);
        moveLin (cur.gain, target.gain, glide);
        moveLin (cur.width, target.width, glide);
        if (std::abs (amt - targetAmt) > 1e-4) { amt += (targetAmt - amt) * glide; dirty = true; }
        const bool redesign = dirty;
        listen (l, r, num, redesign);
        if (dirty) { coef = design::make (cur, amt * dyn, fs); dirty = false; }

        const double step = (want > mix ? 1.0 : -1.0) / (0.010 * fs);
        for (int i = 0; i < num; ++i)
        {
            if (mix != want) mix = want > mix ? std::min (want, mix + step) : std::max (want, mix + step);
            double a = l[i], b = r[i];
            switch (cur.channel)
            {
                case Stereo: l[i] = blend (a, run (a, 0)); r[i] = blend (b, run (b, 1)); break;
                case Left:   l[i] = blend (a, run (a, 0)); break;
                case Right:  r[i] = blend (b, run (b, 1)); break;
                default:
                {
                    double m = 0.5 * (a + b), s = 0.5 * (a - b);
                    if (cur.channel == Mid) m = blend (m, run (m, 0)); else s = blend (s, run (s, 1));
                    l[i] = m + s; r[i] = m - s;
                }
            }
        }
    }

private:
    // Measures how much this area sticks out. Being relative, it behaves the same on
    // quiet and loud tracks, so presets work without setting a level first.
    void listen (const double* l, const double* r, int num, bool redesign)
    {
        double want = 1.0;
        if (target.dynamic && canBeDynamic (cur.type))
        {
            if (redesign || ! detecting) detector.c = design::region (cur, fs);
            detecting = true;
            double e = 0, all = 0;
            for (int i = 0; i < num; ++i)
            {
                const double x = cur.channel == Left ? l[i] : cur.channel == Right ? r[i]
                               : cur.channel == Side ? 0.5 * (l[i] - r[i]) : 0.5 * (l[i] + r[i]);
                const double y = detector.run (x);
                e += y * y; all += x * x;
            }
            const double k = 1.0 - std::exp (-1.0 / (0.030 * fs) * num);
            bandEnergy += (e / num - bandEnergy) * k;
            fullEnergy += (all / num - fullEnergy) * k;
            relDb = fullEnergy > 1e-8 ? 10.0 * std::log10 (std::max (bandEnergy, 1e-12) / fullEnergy) : -99.0;
            want = std::clamp ((relDb - target.trigger) / 6.0 + 0.5, 0.0, 1.0);
        }
        else { detecting = false; relDb = -99.0; }

        const double tau = want > dyn ? 0.008 : 0.120;
        const double next = std::abs (want - dyn) < 1e-3 ? want : dyn + (want - dyn) * (1.0 - std::exp (-num / (tau * fs)));
        if (next != dyn) { dyn = next; dirty = true; }
    }

    static bool active (const Band& b) { return b.used && b.on; }
    double blend (double dry, double wet) const { return dry + mix * (wet - dry); }

    double run (double x, int ch)
    {
        for (int i = 0; i < coef.n; ++i)
        {
            auto& c = coef.s[(size_t) i]; auto& z = state[(size_t) ch][(size_t) i];
            const double y = c.b0 * x + z[0];
            z[0] = c.b1 * x - c.a1 * y + z[1];
            z[1] = c.b2 * x - c.a2 * y;
            x = y;
        }
        return x;
    }

    void moveLog (float& c, float t, double g)
    {
        if (c == t) return;
        const double ratio = std::log (t / c);
        c = std::abs (ratio) < 1e-4 ? t : float (c * std::exp (ratio * g)); dirty = true;
    }
    void moveLin (float& c, float t, double g)
    {
        if (c == t) return;
        c = std::abs (t - c) < 1e-3f ? t : float (c + (t - c) * g); dirty = true;
    }
    void clear() { detector.clear(); for (auto& c : state) for (auto& z : c) z = { 0.0, 0.0 }; }

    double fs = 48000, mix = 0, amt = 1, targetAmt = 1;
    double dyn = 1, bandEnergy = 0, fullEnergy = 0, relDb = -99;
    bool detecting = false;
    Filter1 detector;
    Band cur, target;
    Cascade coef;
    std::array<std::array<std::array<double, 2>, 8>, 2> state {};
    bool dirty = true;
};
}
