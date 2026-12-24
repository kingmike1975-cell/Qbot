#include "Processor.h"
#include "Editor.h"

namespace qbot
{
using namespace juce;

static const char* fieldIds[] { "used", "on", "type", "freq", "gain", "q", "width", "slope", "chan", "dyn", "trig" };

static NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float a, float b, float n) { return a * std::pow (b / a, n); },
             [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
             [] (float a, float b, float v) { return jlimit (a, b, v); } };
}

static AudioProcessorValueTreeState::ParameterLayout layout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    const StringArray types { "Bell", "Low shelf", "High shelf", "Low cut", "High cut", "Notch", "Band pass", "Tilt", "Range" };
    const StringArray chans { "Stereo", "Mid", "Side", "Left", "Right" };
    StringArray slopes; for (int s : slopesDb) slopes.add (String (s) + " dB/oct");
    auto fmt = [] (int places, const char* unit)
    {
        return AudioParameterFloatAttributes().withLabel (unit)
            .withStringFromValueFunction ([places] (float v, int) { return String (v, places); });
    };
    const float freqs[] { 100, 250, 600, 1200, 2500, 5000, 8000, 12000 };

    for (int i = 0; i < numBands; ++i)
    {
        const String n = "Band " + String (i + 1) + " ";
        auto id = [i] (int f) { return ParameterID { "b" + String (i + 1) + "_" + fieldIds[f], 1 }; };
        l.add (std::make_unique<AudioParameterBool> (id (0), n + "Used", false),
               std::make_unique<AudioParameterBool> (id (1), n + "On", true),
               std::make_unique<AudioParameterChoice> (id (2), n + "Shape", types, 0),
               std::make_unique<AudioParameterFloat> (id (3), n + "Frequency", logRange (20, 20000), freqs[i % 8], fmt (0, "Hz")),
               std::make_unique<AudioParameterFloat> (id (4), n + "Gain", NormalisableRange<float> (-24, 24), 0.0f, fmt (1, "dB")),
               std::make_unique<AudioParameterFloat> (id (5), n + "Q", logRange (0.1f, 40), 1.0f, fmt (2, "")),
               std::make_unique<AudioParameterFloat> (id (6), n + "Width", logRange (0.5f, 10), 2.0f, fmt (2, "oct")),
               std::make_unique<AudioParameterChoice> (id (7), n + "Slope", slopes, 2),
               std::make_unique<AudioParameterChoice> (id (8), n + "Channel", chans, 0),
               std::make_unique<AudioParameterBool> (id (9), n + "Only when needed", false),
               std::make_unique<AudioParameterFloat> (id (10), n + "Trigger", NormalisableRange<float> (-48, 0), -18.0f, fmt (1, "dB")));
    }
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "amount", 1 }, "Amount", NormalisableRange<float> (0, 200), 100.0f, fmt (0, "%")),
           std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24, 24), 0.0f, fmt (1, "dB")),
           std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));

    auto num = [&] (const char* id, const char* name, NormalisableRange<float> r, float def, int places, const char* unit)
    { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, fmt (places, unit))); };
    auto flag = [&] (const char* id, const char* name, bool def) { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    using R = NormalisableRange<float>;
    flag ("eq_on", "EQ on", true); flag ("comp_on", "Compressor on", false); flag ("glue_on", "Glue on", false); flag ("lim_on", "Limiter on", false);
    num ("comp_thr", "Comp threshold", R (-60, 0), -18, 1, "dB");      num ("comp_ratio", "Comp ratio", logRange (1, 20), 2, 2, ":1");
    num ("comp_att", "Comp attack", logRange (0.1f, 200), 30, 1, "ms"); num ("comp_rel", "Comp release", logRange (10, 2000), 150, 0, "ms");
    num ("comp_knee", "Comp knee", R (0, 24), 6, 1, "dB");             num ("comp_cut", "Comp detector low cut", logRange (10, 500), 80, 0, "Hz");
    num ("comp_mix", "Comp mix", R (0, 100), 100, 0, "%");             num ("comp_up", "Comp make-up", R (-12, 24), 0, 1, "dB");
    flag ("comp_auto", "Comp automatic release", true);
    num ("glue_drive", "Glue drive", R (0, 100), 0, 0, "%");           num ("glue_colour", "Glue colour", R (0, 100), 40, 0, "%");
    num ("glue_mono", "Glue mono below", R (0, 300), 0, 0, "Hz");      num ("glue_width", "Glue width", R (0, 200), 100, 0, "%");
    num ("glue_air", "Glue air width", R (-6, 9), 0, 1, "dB");         num ("glue_room", "Glue room", R (0, 50), 0, 1, "%");
    num ("glue_decay", "Glue room decay", logRange (0.15f, 1.5f), 0.4f, 2, "s"); num ("glue_cut", "Glue room low cut", logRange (80, 1000), 300, 0, "Hz");
    num ("glue_tone", "Glue room tone", logRange (1000, 16000), 6000, 0, "Hz");
    num ("lim_push", "Limiter push", R (0, 24), 0, 1, "dB");           num ("lim_ceil", "Limiter ceiling", R (-6, 0), -1, 1, "dB");
    num ("lim_rel", "Limiter release", logRange (10, 1000), 80, 0, "ms"); num ("target", "Loudness target", R (-24, -5), -14, 1, "LUFS");
    return l;
}

Processor::Processor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo()).withOutput ("Output", AudioChannelSet::stereo())),
      state (*this, nullptr, "Qbot", layout())
{
    for (int i = 0; i < numBands; ++i)
        for (int f = 0; f < numFields; ++f)
        {
            const String id = "b" + String (i + 1) + "_" + fieldIds[f];
            fields[(size_t) i][(size_t) f] = state.getParameter (id);
            raw[(size_t) i][(size_t) f] = state.getRawParameterValue (id);
        }
    amountP = state.getRawParameterValue ("amount");
    outputP = state.getRawParameterValue ("output");
    bypassP = state.getRawParameterValue ("bypass");
    for (int i = 0; i < 4; ++i) onP[(size_t) i] = state.getRawParameterValue (sectionId (i));
    const char* cs[] { "comp_thr", "comp_ratio", "comp_att", "comp_rel", "comp_knee", "comp_cut", "comp_mix", "comp_up", "comp_auto" };
    const char* gs[] { "glue_drive", "glue_colour", "glue_mono", "glue_width", "glue_air", "glue_room", "glue_decay", "glue_cut", "glue_tone" };
    for (size_t i = 0; i < 9; ++i) { compP[i] = state.getRawParameterValue (cs[i]); glueP[i] = state.getRawParameterValue (gs[i]); }
    autoP = compP[8];
    limP = { state.getRawParameterValue ("lim_push"), state.getRawParameterValue ("lim_ceil"), state.getRawParameterValue ("lim_rel") };
    startTimerHz (10);
    bypassParam = dynamic_cast<AudioParameterBool*> (state.getParameter ("bypass"));
}

// ---------------------------------------------------------------- bands
Band Processor::band (int i) const
{
    auto v = [&] (Field f) { return raw[(size_t) i][f]->load (std::memory_order_relaxed); };
    Band b;
    b.used = v (Used) > 0.5f; b.on = v (On) > 0.5f; b.type = jlimit (0, numTypes - 1, roundToInt (v (TypeF)));
    b.freq = v (Freq); b.gain = v (Gain); b.q = v (Q); b.width = v (Width);
    b.slope = jlimit (0, (int) slopesDb.size() - 1, roundToInt (v (Slope))); b.channel = jlimit (0, numChannels - 1, roundToInt (v (Chan)));
    b.dynamic = v (Dyn) > 0.5f; b.trigger = v (Trig);
    return b;
}

void Processor::setField (int i, Field f, float value)
{
    auto* p = param (i, f);
    const float n = jlimit (0.0f, 1.0f, p->convertTo0to1 (value));
    if (n != p->getValue()) p->setValueNotifyingHost (n);
}

void Processor::setBand (int i, const Band& b)
{
    const float v[] { b.used ? 1.0f : 0.0f, b.on ? 1.0f : 0.0f, (float) b.type, b.freq, b.gain, b.q, b.width,
                      (float) b.slope, (float) b.channel, b.dynamic ? 1.0f : 0.0f, b.trigger };
    // Values first, "used" last, so a new band never sounds at its old settings.
    for (int f = numFields; --f >= 0;) setField (i, (Field) f, v[f]);
}

int Processor::addBand (const Band& b)
{
    for (int i = 0; i < numBands; ++i)
        if (! band (i).used) { auto n = b; n.used = n.on = true; setBand (i, n); return i; }
    return -1;
}

void Processor::setValue (const char* id, float v)
{
    auto* p = state.getParameter (id); const float n = jlimit (0.0f, 1.0f, p->convertTo0to1 (v));
    if (n != p->getValue()) p->setValueNotifyingHost (n);
}

CompSettings Processor::compSettings() const
{
    CompSettings c; auto v = [this] (size_t i) { return compP[i]->load (std::memory_order_relaxed); };
    c.threshold = v (0); c.ratio = v (1); c.attack = v (2); c.release = v (3); c.knee = v (4); c.detectorCut = v (5); c.mix = v (6); c.makeup = v (7); c.autoRelease = autoP->load() > 0.5f;
    return c;
}

GlueSettings Processor::glueSettings() const
{
    auto v = [this] (size_t i) { return glueP[i]->load (std::memory_order_relaxed); };
    return { v (0), v (1), v (2), v (3), v (4), v (5), v (6), v (7), v (8) };
}

void Processor::loadPreset (int index, bool addToCurrent)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    mark();
    const auto& p = presets()[(size_t) index];
    const bool eq = p.bank == EqSounds || p.bank == EqMastering;

    if (eq || p.bank == MasterBank)
    {
        setValue ("eq_on", 1);
        if (addToCurrent && eq) for (auto& b : p.bands) addBand (b);
        else
        {
            for (int i = 0; i < numBands; ++i)
            {
                if (i < (int) p.bands.size()) setBand (i, p.bands[(size_t) i]);
                else setField (i, Used, 0);
            }
            setValue ("amount", 100);
            if (p.bank == MasterBank) setValue ("output", 0);
        }
    }
    if (p.useComp)
    {
        const auto& c = p.comp;
        const float heard = c.detectorCut < 60 ? rawIn.load() : loudIn.load();        // match what the detector will hear
        const float level = heard > -60 ? heard : -18.0f;
        setValue ("comp_thr", level + c.threshold); setValue ("comp_ratio", c.ratio); setValue ("comp_att", c.attack); setValue ("comp_rel", c.release);
        setValue ("comp_auto", c.autoRelease); setValue ("comp_knee", c.knee); setValue ("comp_cut", c.detectorCut); setValue ("comp_mix", c.mix); setValue ("comp_up", c.makeup);
        setValue ("comp_on", 1);
    }
    if (p.useGlue)
    {
        const auto& g = p.glue; const float v[] { g.drive, g.colour, g.monoBelow, g.width, g.airWidth, g.room, g.decay, g.roomCut, g.roomTone };
        const char* ids[] { "glue_drive", "glue_colour", "glue_mono", "glue_width", "glue_air", "glue_room", "glue_decay", "glue_cut", "glue_tone" };
        for (int i = 0; i < 9; ++i) setValue (ids[i], v[i]);
        setValue ("glue_on", 1);
    }
    if (p.useLimiter) { setValue ("lim_push", p.push); setValue ("lim_ceil", p.ceiling); setValue ("target", p.target); setValue ("lim_on", 1); resetLoudness = true; }
    currentPreset[(size_t) (eq ? EqPageId : p.bank == CompBank ? CompPageId : p.bank == GlueBank ? GluePageId : MasterPageId)] = index;
}

// ---------------------------------------------------------------- undo and A/B
Processor::Snapshot Processor::snapshot() const
{
    Snapshot s;
    for (auto* p : getParameters()) s.push_back (p->getValue());
    return s;
}

void Processor::restore (const Snapshot& s)
{
    auto& ps = getParameters();
    for (int i = 0; i < jmin (ps.size(), (int) s.size()); ++i)
        if (ps[i] != bypassParam && ps[i]->getValue() != s[(size_t) i]) ps[i]->setValueNotifyingHost (s[(size_t) i]);
}

void Processor::mark()
{
    auto s = snapshot();
    if (! undos.empty() && undos.back() == s) return;
    undos.push_back (std::move (s)); redos.clear();
    if (undos.size() > 200) undos.erase (undos.begin());
}

bool Processor::undo()
{
    const auto now = snapshot();
    while (! undos.empty())
    {
        auto s = undos.back(); undos.pop_back();
        if (s != now) { redos.push_back (now); restore (s); return true; }
    }
    return false;
}

bool Processor::redo()
{
    if (redos.empty()) return false;
    undos.push_back (snapshot()); restore (redos.back()); redos.pop_back(); return true;
}

void Processor::switchAB()
{
    auto now = snapshot();
    if (! other.empty()) { mark(); restore (other); }
    other = std::move (now); slotB = ! slotB;
}

// ---------------------------------------------------------------- audio
bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return (o == AudioChannelSet::mono() || o == AudioChannelSet::stereo()) && l.getMainInputChannelSet() == o;
}

int Processor::wantedLatency() const
{
    return (sectionOn (2) ? Glue::delay : 0) + (sectionOn (3) ? Limiter::lookahead (fs) + Limiter::interp : 0);
}

void Processor::timerCallback() { if (wantedLatency() != getLatencySamples()) setLatencySamples (wantedLatency()); }

void Processor::prepareToPlay (double sampleRate, int) { fs = sampleRate; reset(); setLatencySamples (wantedLatency()); }

void Processor::reset()
{
    const double sr = fs;
    for (int i = 0; i < numBands; ++i) { runners[(size_t) i].set (band (i), amount()); runners[(size_t) i].prepare (sr); }
    for (auto& w : weight)
    {
        // The two-stage weighting used by loudness meters, approximated.
        Cascade c; Band hs; hs.type = HighShelf; hs.freq = 1500; hs.gain = 4; hs.q = 0.71f;
        c.add (design::make (hs, 1, sr).s[0]);
        Band hp; hp.type = LowCut; hp.freq = 38; hp.q = 0.5f; hp.slope = 1;
        c.add (design::make (hp, 1, sr).s[0]);
        w.c = c; w.clear();
    }
    for (auto& s : solo) s.clear();
    comp.prepare (sr); glue.prepare (sr); limiter.prepare (sr); loud.prepare (sr);
    for (size_t i = 0; i < 4; ++i) sectionMix[i] = sectionOn ((int) i) ? 1 : 0;
    for (auto& d : dryLine) d.fill (0); dryAt = 0; push = Decibels::decibelsToGain ((double) limP[0]->load()); monoMix = histIn = histOut = limMax = 0; histCount = 0;
    outGain = Decibels::decibelsToGain ((double) outputP->load()); dryGain = 1; energyIn = energyOut = energyRaw = 0;
    bypassMix = bypassP->load() > 0.5f ? 1 : 0; soloMix = compareMix = 0; soloNow = -1;
}

// A short built-in loop for the tutorial: a chord, noise and a steady 2.7 kHz whistle to hunt for.
double Processor::demoSample()
{
    const double sr = fs, t = (double) demoPos++ / sr, beat = std::fmod (t, 0.5);
    double w = rng.nextDouble() * 2 - 1, n = 0;
    const double poles[] { 0.99765, 0.96300, 0.57000 }, gains[] { 0.0990460, 0.2965164, 1.0526913 };
    for (size_t i = 0; i < 3; ++i) { pink[i] = poles[i] * pink[i] + w * gains[i]; n += pink[i]; }
    double chord = 0; const double notes[] { 110.0, 164.81, 220.0, 277.18 };
    for (size_t i = 0; i < 4; ++i) { phase[i] = std::fmod (phase[i] + notes[i] / sr, 1.0); chord += phase[i] * 2 - 1; }
    demoLp += (chord - demoLp) * (1 - std::exp (-2 * pi * 1800 / sr));
    const double kick = std::sin (2 * pi * (55 * beat - 6 * std::exp (-beat * 28) / 4)) * std::exp (-beat * 9);
    return 0.018 * n + 0.028 * demoLp + 0.16 * kick + 0.022 * std::sin (2 * pi * 2700 * t);
}

template <typename T>
void Processor::run (AudioBuffer<T>& buffer)
{
    ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples(), chans = jmin (2, buffer.getNumChannels());
    if (chans == 0 || total == 0) return;

    const double sr = fs, ramp = 1.0 / (0.010 * sr), glide = ramp * 2;
    const bool isDemo = demo, bypassed = bypassP->load() > 0.5f, comparing = compare, mono = monoCheck;
    const double wantOut = Decibels::decibelsToGain ((double) outputP->load()), am = amount();
    const double wantPush = Decibels::decibelsToGain ((double) limP[0]->load()), ceiling = Decibels::decibelsToGain ((double) limP[1]->load()), limRel = limP[2]->load();
    const auto cs = compSettings(); const auto gs = glueSettings();
    const std::array<bool, 4> on { sectionOn (0), sectionOn (1), sectionOn (2), sectionOn (3) };
    const size_t lag = (size_t) wantedLatency();
    for (int i = 0; i < numBands; ++i) runners[(size_t) i].set (band (i), am);
    if (on[2] && sectionMix[2] <= 0) glue.prepare (sr);          // same sizes, so this does not allocate
    if (on[3] && sectionMix[3] <= 0) limiter.prepare (sr);
    if (on[1] && sectionMix[1] <= 0) comp.prepare (sr);
    if (resetLoudness.exchange (false)) loud.reset();

    const int want = soloBand.load();
    if (want >= 0)
    {
        const auto b = band (want);
        if (want != soloNow || ! (b == soloShape)) { soloShape = b; soloNow = want; for (auto& s : solo) s.c = design::region (b, sr); }
    }

    float pkIn = 0, pkOut = 0;
    const double k = 1.0 - std::exp (-1.0 / (1.5 * sr));
    auto approach = [ramp] (double& v, double t) { if (v != t) v = t > v ? jmin (t, v + ramp) : jmax (t, v - ramp); };

    for (int start = 0; start < total; start += 16)
    {
        const int n = jmin (16, total - start);
        double l[16], r[16], dl[16], dr[16];
        for (int i = 0; i < n; ++i)
        {
            if (isDemo) l[i] = r[i] = demoSample();
            else { l[i] = (double) buffer.getSample (0, start + i); r[i] = chans > 1 ? (double) buffer.getSample (1, start + i) : l[i]; }
            if (! std::isfinite (l[i])) l[i] = 0;
            if (! std::isfinite (r[i])) r[i] = 0;
            dl[i] = l[i]; dr[i] = r[i];
            before.push ((float) (0.5 * (l[i] + r[i])));
            pkIn = jmax (pkIn, (float) std::abs (l[i]), (float) std::abs (r[i]));
        }

        // 1. EQ
        for (auto& runner : runners) runner.process (l, r, n);
        for (int i = 0; i < n; ++i)
        {
            outGain += (wantOut - outGain) * glide; approach (sectionMix[0], on[0] ? 1.0 : 0.0);
            l[i] = dl[i] + sectionMix[0] * (l[i] * outGain - dl[i]); r[i] = dr[i] + sectionMix[0] * (r[i] * outGain - dr[i]);
            after.push ((float) (0.5 * (l[i] + r[i])));
        }

        for (int i = 0; i < n; ++i)
        {
            double x = l[i], y = r[i];
            // 2. Compressor
            const double preComp = jmax (std::abs (x), std::abs (y));
            approach (sectionMix[1], on[1] ? 1.0 : 0.0);
            if (sectionMix[1] > 0) { double a = x, b = y; comp.process (a, b, cs); x += sectionMix[1] * (a - x); y += sectionMix[1] * (b - y); }
            histIn = jmax (histIn, preComp); histOut = jmax (histOut, std::abs (x), std::abs (y));
            if (++histCount >= 256)
            {
                compHistory.push ({ (float) toDb (histIn), (float) toDb (histOut), on[1] ? (float) comp.reductionDb() : 0.0f });
                histIn = histOut = 0; histCount = 0;
            }

            // 3. Glue
            approach (sectionMix[2], on[2] ? 1.0 : 0.0);
            if (sectionMix[2] > 0) { double a = x, b = y; glue.process (a, b, gs); x += sectionMix[2] * (a - x); y += sectionMix[2] * (b - y); }

            // 4. Limiter
            approach (sectionMix[3], on[3] ? 1.0 : 0.0); push += (wantPush - push) * glide;
            if (sectionMix[3] > 0)
            {
                double a = x * push, b = y * push; limiter.process (a, b, ceiling, limRel); limMax = jmax (limMax, limiter.reductionDb());
                x += sectionMix[3] * (a - x); y += sectionMix[3] * (b - y);
            }

            // The untouched sound, delayed to line up with the processed one
            constexpr size_t mask = 8191; dryLine[0][dryAt] = dl[i]; dryLine[1][dryAt] = dr[i];
            const double dryL = dryLine[0][(dryAt - lag) & mask], dryR = dryLine[1][(dryAt - lag) & mask]; dryAt = (dryAt + 1) & mask;

            const double wi = weight[0].run (0.5 * (dryL + dryR)), wo = weight[1].run (0.5 * (x + y));
            if (std::abs (dryL) + std::abs (dryR) > 1e-4)       // hold the reading through silence
            {
                energyIn += (wi * wi - energyIn) * k; const double flat = 0.5 * (dryL + dryR); energyRaw += (flat * flat - energyRaw) * k; energyOut += (wo * wo - energyOut) * k;
            }
            if (loud.process (bypassed ? dryL : x, bypassed ? dryR : y))
            {
                loudHistory.push ({ (float) loud.shortTerm, (float) loud.momentary, on[3] ? (float) limMax : 0.0f }); limRed = (float) limMax; limMax = 0;
                momentary = (float) loud.momentary; shortTerm = (float) loud.shortTerm; integrated = (float) loud.integrated; truePeak = (float) toDb (loud.peak);
            }

            // Listening tools: solo, matched before/after, mono check, bypass
            approach (soloMix, want >= 0 ? 1.0 : 0.0);
            if (soloMix > 0) { x += soloMix * (solo[0].run (x) - x); y += soloMix * (solo[1].run (y) - y); }
            approach (compareMix, comparing ? 1.0 : 0.0);
            const double match = energyIn > 1e-9 && energyOut > 1e-9 ? jlimit (0.06, 16.0, std::sqrt (energyOut / energyIn)) : 1.0;
            dryGain += (match - dryGain) * ramp;
            x += compareMix * (dryL * dryGain - x); y += compareMix * (dryR * dryGain - y);
            approach (monoMix, mono ? 1.0 : 0.0);
            if (monoMix > 0) { const double m = 0.5 * (x + y); x += monoMix * (m - x); y += monoMix * (m - y); }
            approach (bypassMix, bypassed ? 1.0 : 0.0);
            x += bypassMix * (dryL - x); y += bypassMix * (dryR - y);

            left.push ((float) x); right.push ((float) y);
            pkOut = jmax (pkOut, (float) std::abs (x), (float) std::abs (y));
            buffer.setSample (0, start + i, (T) x);
            if (chans > 1) buffer.setSample (1, start + i, (T) y);
        }
    }

    if (want < 0 && soloMix <= 0) { soloNow = -1; for (auto& s : solo) s.clear(); }
    for (size_t i = 0; i < numBands; ++i)
    {
        dynNow[i].store ((float) runners[i].dynamicAmount(), std::memory_order_relaxed);
        relNow[i].store ((float) runners[i].relativeLevel(), std::memory_order_relaxed);
    }
    compRed = on[1] ? (float) comp.reductionDb() : 0.0f;
    if (pkIn > peakIn.load()) peakIn = pkIn;
    if (pkOut > peakOut.load()) peakOut = pkOut;
    rawIn = (float) (10 * std::log10 (energyRaw + 1e-12)); loudIn = (float) (10 * std::log10 (energyIn + 1e-12)); loudOut = (float) (10 * std::log10 (energyOut + 1e-12));
}

// ---------------------------------------------------------------- saving
void Processor::getStateInformation (MemoryBlock& m)
{
    auto copy = state.copyState();
    for (int i = 0; i < numPages; ++i) copy.setProperty ("preset" + String (i), currentPreset[(size_t) i], nullptr);
    copy.setProperty ("page", page, nullptr);
    if (auto xml = copy.createXml()) copyXmlToBinary (*xml, m);
}

void Processor::setStateInformation (const void* d, int n)
{
    if (auto xml = getXmlFromBinary (d, n))
        if (xml->hasTagName (state.state.getType()))
        {
            state.replaceState (ValueTree::fromXml (*xml));
            for (int i = 0; i < numPages; ++i) currentPreset[(size_t) i] = state.state.getProperty ("preset" + String (i), -1);
            page = jlimit (0, numPages - 1, (int) state.state.getProperty ("page", 0));
        }
}

AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new qbot::Processor(); }
