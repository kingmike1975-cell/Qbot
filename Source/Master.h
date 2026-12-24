#pragma once
// Compressor, glue, limiter and loudness meter. Plain C++, no JUCE.
#include "Dsp.h"
#include <vector>

namespace qbot
{
inline double toDb (double g)  { return 20.0 * std::log10 (std::max (g, 1e-9)); }
inline double toGain (double d) { return std::pow (10.0, d / 20.0); }

// ---------------------------------------------------------------- compressor
struct CompSettings
{
    float threshold = -18, ratio = 2, attack = 30, release = 150, knee = 6, detectorCut = 80, mix = 100, makeup = 0;
    bool autoRelease = true;
};

class Compressor
{
public:
    void prepare (double sampleRate) { fs = sampleRate; hp.fill ({}); power = fast = slow = red = 0; cutNow = -1; }

    // How far the level is pushed down, for a level in dB. Also draws the curve on screen.
    static double reduction (double level, const CompSettings& s)
    {
        const double over = level - s.threshold, k = std::max (0.01f, s.knee), slope = 1.0 - 1.0 / std::max (1.0f, s.ratio);
        if (over <= -k / 2) return 0;
        if (over >= k / 2) return over * slope;
        return slope * (over + k / 2) * (over + k / 2) / (2 * k);
    }

    // Returns the gain for this sample, both channels linked so the image stays put.
    void process (double& l, double& r, const CompSettings& s)
    {
        if (s.detectorCut != cutNow)
        {
            cutNow = s.detectorCut; Band b; b.type = LowCut; b.freq = std::max (10.0f, cutNow); b.slope = 1; b.q = 0.71f;
            for (auto& f : hp) f.c = design::make (b, 1, fs);
        }
        const double a = hp[0].run (l), b = hp[1].run (r);
        power += (2.0 * std::max (a * a, b * b) - power) * coef (4);
        const double want = reduction (10 * std::log10 (power + 1e-12), s);

        const double rel = s.autoRelease ? 90.0 : s.release;
        fast += (want - fast) * coef (want > fast ? s.attack : rel);
        if (s.autoRelease) slow += (want - slow) * coef (want > slow ? 350.0 : 1200.0); else slow = 0;
        red = std::max (fast, slow);

        const double wet = toGain (s.makeup - red), m = s.mix * 0.01, g = m * wet + (1 - m);
        l *= g; r *= g;
    }
    double reductionDb() const { return red; }

private:
    double coef (double ms) const { return 1.0 - std::exp (-1000.0 / (std::max (0.05, ms) * fs)); }
    double fs = 48000, power = 0, fast = 0, slow = 0, red = 0; float cutNow = -1;
    std::array<Filter1, 2> hp;
};

// ---------------------------------------------------------------- 4x oversampling
template <int Taps>       // Taps = 8 * whole-sample delay + 1
struct Sinc4
{
    static const std::array<double, Taps>& kernel()
    {
        static const auto k = []
        {
            std::array<double, Taps> h {}; const int c = Taps / 2;
            auto bessel = [] (double x) { double s = 1, t = 1; for (int i = 1; i < 30; ++i) { t *= (x / (2 * i)) * (x / (2 * i)); s += t; } return s; };
            for (int i = 0; i < Taps; ++i)
            {
                const double x = (i - c) / 4.0, w = bessel (5.0 * std::sqrt (std::max (0.0, 1 - double ((i - c) * (i - c)) / (c * c)))) / bessel (5.0);
                h[(size_t) i] = (i == c ? 1.0 : std::sin (pi * x) / (pi * x)) * w;
            }
            for (int p = 0; p < 4; ++p)         // every phase passes steady signals unchanged
            {
                double s = 0; for (int i = p; i < Taps; i += 4) s += h[(size_t) i];
                for (int i = p; i < Taps; i += 4) h[(size_t) i] /= s;
            }
            return h;
        }();
        return k;
    }
};

template <int Taps>
class Up4
{
    static constexpr int len = Taps / 4 + 1; std::array<double, len * 2> z {}; int p = 0;
public:
    void process (double x, double* out)
    {
        const auto& h = Sinc4<Taps>::kernel(); p = (p + len - 1) % len; z[(size_t) p] = z[(size_t) (p + len)] = x;
        for (int ph = 0; ph < 4; ++ph) { double s = 0; int j = p; for (int i = ph; i < Taps; i += 4) s += h[(size_t) i] * z[(size_t) j++]; out[ph] = s; }
    }
};

template <int Taps>
class Down4
{
    std::array<double, Taps * 2> z {}; int p = 0;
public:
    double process (const double* in)
    {
        const auto& h = Sinc4<Taps>::kernel(); double y = 0;
        for (int i = 0; i < 4; ++i)
        {
            p = (p + Taps - 1) % Taps; z[(size_t) p] = z[(size_t) (p + Taps)] = in[i];
            if (i == 0) for (int k = 0; k < Taps; ++k) y += h[(size_t) k] * z[(size_t) (p + k)];
        }
        return y * 0.25;
    }
};

// ---------------------------------------------------------------- glue
struct GlueSettings
{
    float drive = 0, colour = 30;                               // saturation, percent
    float monoBelow = 0, width = 100, airWidth = 0;             // Hz (0 = off), percent, dB
    float room = 0, decay = 0.5f, roomCut = 250, roomTone = 6000;   // percent, seconds, Hz, Hz
};

// A small, dense room: smearing filters into eight cross-fed delays.
class Room
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; const double ms[] { 11.3, 13.7, 17.1, 19.9, 23.3, 27.7, 31.1, 36.7 }, ap[] { 2.1, 3.4, 5.3, 7.9 };
        for (int i = 0; i < 8; ++i) { line[(size_t) i].assign ((size_t) (ms[i] * 0.001 * fs) | 1, 0.0); at[(size_t) i] = 0; damp[(size_t) i] = 0; }
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 4; ++i) { smear[(size_t) c][(size_t) i].assign ((size_t) ((ap[i] + c * 0.37) * 0.001 * fs) | 1, 0.0); sat[(size_t) c][(size_t) i] = 0; }
        for (auto& p : pre) p.assign ((size_t) (0.007 * fs) + 1, 0.0);
        preAt = 0; hp.fill ({}); key = {};
    }

    void process (double l, double r, double& ol, double& or_, const GlueSettings& s)
    {
        if (key[0] != s.decay || key[1] != s.roomCut || key[2] != s.roomTone)
        {
            key = { s.decay, s.roomCut, s.roomTone };
            for (size_t i = 0; i < 8; ++i) fb[i] = std::pow (10.0, -3.0 * (double) line[i].size() / (fs * std::max (0.05f, s.decay)));
            Band b; b.type = LowCut; b.freq = s.roomCut; b.slope = 1; b.q = 0.71f; for (auto& f : hp) f.c = design::make (b, 1, fs);
            tone = 1 - std::exp (-2 * pi * std::min ((double) s.roomTone, fs * 0.45) / fs);
        }
        double in[2] { hp[0].run (l), hp[1].run (r) };
        for (size_t c = 0; c < 2; ++c)
        {
            std::swap (in[c], pre[c][preAt]);
            for (size_t i = 0; i < 4; ++i)
            {
                auto& b = smear[c][i]; auto& p = sat[c][i]; const double d = b[p], v = in[c] - 0.62 * d;
                b[p] = v; in[c] = d + 0.62 * v; p = (p + 1) % b.size();
            }
        }
        preAt = (preAt + 1) % pre[0].size();

        double x[8], sum = 0;
        for (size_t i = 0; i < 8; ++i) { damp[i] += (line[i][at[i]] - damp[i]) * tone; x[i] = damp[i] * fb[i]; sum += x[i]; }
        sum *= 0.25; ol = or_ = 0;
        for (size_t i = 0; i < 8; ++i)
        {
            const double sign = (i & 2) ? -1.0 : 1.0;
            if (i & 1) or_ += sign * damp[i]; else ol += sign * damp[i];
            line[i][at[i]] = in[i & 1] * ((i & 4) ? -1.0 : 1.0) + x[i] - sum;
            at[i] = (at[i] + 1) % line[i].size();
        }
        ol *= 0.45; or_ *= 0.45;
    }

private:
    double fs = 48000, tone = 1; std::array<float, 3> key {};
    std::array<std::vector<double>, 8> line; std::array<size_t, 8> at {}; std::array<double, 8> damp {}, fb {};
    std::array<std::array<std::vector<double>, 4>, 2> smear; std::array<std::array<size_t, 4>, 2> sat {};
    std::array<std::vector<double>, 2> pre; size_t preAt = 0; std::array<Filter1, 2> hp;
};

class Glue
{
public:
    static constexpr int taps = 129, delay = 32;                // whole samples, reported to the host

    void prepare (double sampleRate)
    {
        fs = sampleRate; up.fill ({}); down.fill ({}); sideCut.clear(); sideAir.clear(); room.prepare (fs); for (auto& d : plain) d.fill (0); plainAt = 0; key = { -1, -1 }; monoMix = roomMix = driveNow = 0; w = 1; dcX = dcY = { 0, 0 };
    }

    // Soft clipping with a slope of one for quiet sounds. Colour leans it to one side, which adds even harmonics.
    static double shape (double x, double drive, double colour)
    {
        if (drive < 1e-4) return x;
        const double d = drive * 3.0, b = colour * 0.6, tb = std::tanh (b);
        return (std::tanh (d * x + b) - tb) / (d * (1 - tb * tb));
    }

    void process (double& l, double& r, const GlueSettings& s)
    {
        const double g = 1 - std::exp (-1 / (0.02 * fs));
        driveNow += (s.drive * 0.01 - driveNow) * g;
        double* ch[] { &l, &r };
        for (size_t c = 0; c < 2; ++c)
        {
            double o[4]; up[c].process (*ch[c], o);
            for (double& v : o) v = shape (v, driveNow, s.colour * 0.01);
            const double y = down[c].process (o), k = 1 - 2 * pi * 4 / fs;
            const double z = y - dcX[c] + k * dcY[c]; dcX[c] = y; dcY[c] = z;      // leaning creates an offset: remove it
            const double held = plain[c][plainAt]; plain[c][plainAt] = *ch[c];
            *ch[c] = held + (z - held) * std::min (1.0, driveNow * 20);          // no drive: the exact original, only delayed
        }
        plainAt = (plainAt + 1) % delay;

        if (key[0] != s.monoBelow || key[1] != s.airWidth)
        {
            key = { s.monoBelow, s.airWidth }; Band b;
            if (s.monoBelow >= 20) { b.type = LowCut; b.freq = s.monoBelow; b.slope = 2; b.q = 0.71f; sideCut.c = design::make (b, 1, fs); }
            b = {}; b.type = HighShelf; b.freq = 4000; b.gain = s.airWidth; b.q = 0.71f; sideAir.c = design::make (b, 1, fs);
        }
        monoMix += ((s.monoBelow >= 20 ? 1.0 : 0.0) - monoMix) * g; w += (s.width * 0.01 - w) * g;
        const double m = 0.5 * (l + r); double d = 0.5 * (l - r);
        d += monoMix * (sideCut.run (d) - d); d = sideAir.run (d) * w;
        l = m + d; r = m - d;

        roomMix += (s.room * 0.01 - roomMix) * g; double a, b; room.process (l, r, a, b, s);
        l += roomMix * a; r += roomMix * b;
    }

private:
    double fs = 48000, monoMix = 0, w = 1, roomMix = 0, driveNow = 0;
    std::array<Up4<taps>, 2> up; std::array<Down4<taps>, 2> down; std::array<double, 2> dcX {}, dcY {};
    std::array<std::array<double, delay>, 2> plain {}; size_t plainAt = 0;
    Filter1 sideCut, sideAir; std::array<float, 2> key { -1, -1 }; Room room;
};

// ---------------------------------------------------------------- limiter
class Limiter
{
public:
    static constexpr int interp = 12;                           // delay of the between-samples peak finder

    static int lookahead (double fs) { return std::max (16, (int) (0.0015 * fs)); }
    int delay() const { return look + interp; }

    void prepare (double sampleRate)
    {
        fs = sampleRate; look = lookahead (fs); n1 = look / 2; n2 = look - n1;
        up.fill ({}); for (auto& b : buf) b.assign ((size_t) delay(), 0.0); at = 0;
        const size_t q = (size_t) look + 2; vals.assign (q, 1.0); times.assign (q, 0); head = tail = 0; now = 0;
        box1.assign ((size_t) n1, 1.0); box2.assign ((size_t) n2, 1.0); s1 = n1; s2 = n2; p1 = p2 = 0; env = 1; hold = 0; gain = 1;
    }

    // Drive is already applied. The peak between samples is what is held under the ceiling.
    void process (double& l, double& r, double ceiling, double releaseMs)
    {
        double a[4], b[4], pk = 0; up[0].process (l, a); up[1].process (r, b);
        for (int i = 0; i < 4; ++i) pk = std::max ({ pk, std::abs (a[i]), std::abs (b[i]) });
        const double need = pk > ceiling ? ceiling / pk : 1.0;

        // Smallest gain needed over the look-ahead window
        const size_t q = vals.size();
        while (head != tail && vals[(tail + q - 1) % q] >= need) tail = (tail + q - 1) % q;
        vals[tail] = need; times[tail] = now; tail = (tail + 1) % q;
        while (times[head] + look <= now) head = (head + 1) % q;
        const double floor_ = vals[head]; ++now;

        // Recover slower when it has been working hard, so it does not pump
        hold += ((1 - env) - hold) * (1 - std::exp (-1 / (0.4 * fs)));
        const double ms = releaseMs * (1 + 6 * hold);
        env = floor_ < env ? floor_ : env + (floor_ - env) * (1 - std::exp (-1000 / (ms * fs)));

        // Two running averages turn the steps into a smooth dip that lands exactly in time
        s1 += env - box1[p1]; box1[p1] = env; p1 = (p1 + 1) % box1.size(); const double m = s1 / n1;
        s2 += m - box2[p2]; box2[p2] = m; p2 = (p2 + 1) % box2.size(); gain = std::min (1.0, s2 / n2);

        std::swap (l, buf[0][at]); std::swap (r, buf[1][at]); at = (at + 1) % buf[0].size();
        l *= gain; r *= gain;
    }
    double reductionDb() const { return -toDb (gain); }

private:
    double fs = 48000, env = 1, s1 = 0, s2 = 0, hold = 0, gain = 1; int look = 72, n1 = 36, n2 = 36;
    std::array<Up4<97>, 2> up; std::array<std::vector<double>, 2> buf; size_t at = 0, head = 0, tail = 0, p1 = 0, p2 = 0; long long now = 0;
    std::vector<double> vals, box1, box2; std::vector<long long> times;
};

// ---------------------------------------------------------------- loudness, ITU-R BS.1770 / EBU R128
class Loudness
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; hop = (int) (fs * 0.1);
        for (auto& f : k) { f.c.n = 0; f.c.add (stage1()); f.c.add (stage2()); f.clear(); }
        up.fill ({}); reset();
    }
    void reset() { hist.fill (0); sums.fill (0); blocks = 0; acc = 0; count = 0; momentary = shortTerm = integrated = -120; peak = 0; }

    // True when a new reading is ready, ten times a second.
    bool process (double l, double r)
    {
        double o[4]; const double x[] { l, r };
        for (size_t c = 0; c < 2; ++c)
        {
            const double y = k[c].run (x[c]); acc += y * y; up[c].process (x[c], o);
            for (double v : o) peak = std::max (peak, std::abs (v));
        }
        if (++count < hop) return false;
        sums[(size_t) (blocks++ % 30)] = acc / count; acc = 0; count = 0;
        momentary = lufs (mean (4)); shortTerm = lufs (mean (30));
        if (blocks >= 4 && momentary > -70) { ++hist[(size_t) std::clamp ((int) ((momentary + 70) * 10), 0, 999)]; gate(); }
        return true;
    }
    double momentary = -120, shortTerm = -120, integrated = -120, peak = 0;

private:
    static double lufs (double p) { return -0.691 + 10 * std::log10 (p + 1e-12); }
    double mean (int n) const
    {
        double s = 0; const int m = (int) std::min<long long> (n, blocks);
        for (int i = 1; i <= m; ++i) s += sums[(size_t) ((blocks - i) % 30)];
        return s / std::max (1, n);
    }
    void gate()
    {
        auto avg = [this] (double from) { double s = 0, n = 0; for (int i = 0; i < 1000; ++i) { const double L = -70 + (i + 0.5) * 0.1; if (L >= from && hist[(size_t) i]) { s += hist[(size_t) i] * std::pow (10.0, (L + 0.691) / 10); n += hist[(size_t) i]; } } return n > 0 ? lufs (s / n) : -120.0; };
        integrated = avg (avg (-70) - 10);
    }
    Biquad stage1() const
    {
        const double K = std::tan (pi * 1681.974450955533 / fs), Q = 0.7071752369554196, V = std::pow (10.0, 3.999843853973347 / 20), Vb = std::pow (V, 0.4996667741545416), a = 1 + K / Q + K * K;
        return { (V + Vb * K / Q + K * K) / a, 2 * (K * K - V) / a, (V - Vb * K / Q + K * K) / a, 2 * (K * K - 1) / a, (1 - K / Q + K * K) / a };
    }
    Biquad stage2() const
    {
        const double K = std::tan (pi * 38.13547087602444 / fs), Q = 0.5003270373238773, a = 1 + K / Q + K * K;
        return { 1, -2, 1, 2 * (K * K - 1) / a, (1 - K / Q + K * K) / a };
    }
    double fs = 48000, acc = 0; int hop = 4800, count = 0; long long blocks = 0;
    std::array<Filter1, 2> k; std::array<Up4<49>, 2> up; std::array<double, 30> sums {}; std::array<unsigned, 1000> hist {};
};
}
