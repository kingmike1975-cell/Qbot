// QbotTests audio          checks the whole plugin's sound
// QbotTests mouse          drives the real editor with mouse events
// QbotTests shots <folder> saves pictures of every section
#include "../Source/Editor.h"
#include <cstdio>
using namespace qbot; using namespace juce;

static int bad = 0;
static void check (bool ok, const String& name, double got = 0, double want = 0) { if (! ok) ++bad; printf ("%s %-58s %10.3f  (want %.3f)\n", ok ? "ok  " : "FAIL", name.toRawUTF8(), got, want); }

struct Source_                                     // music-like: pink-ish noise, bass notes, bursts, slightly wide
{
    Random r { 5 }; double a = 0, b = 0, c = 0, d = 0; int64 n = 0; float gain = 1;
    void fill (AudioBuffer<float>& buf, double fs)
    {
        for (int i = 0; i < buf.getNumSamples(); ++i, ++n)
        {
            const double w = r.nextDouble() * 2 - 1, w2 = r.nextDouble() * 2 - 1, t = (double) n / fs, beat = std::fmod (t, 0.5), e = std::exp (-beat * 12);
            a = 0.997 * a + w * 0.03; b = 0.95 * b + w * 0.10; c = 0.6 * c + w * 0.25; d = 0.9 * d + w2 * 0.12;
            const double m = 0.12 * (a + b + c) * (0.5 + e) + 0.22 * std::sin (2 * pi * 55 * t) * (0.3 + e) + 0.05 * std::sin (2 * pi * 440 * t), s = 0.05 * d * (0.4 + e);
            buf.setSample (0, i, gain * (float) (m + s)); buf.setSample (1, i, gain * (float) (m - s));
        }
    }
};

static float rms (const AudioBuffer<float>& b, int from) { return Decibels::gainToDecibels (b.getRMSLevel (0, from, b.getNumSamples() - from)); }
static AudioBuffer<float> render (Processor& p, double seconds, Source_& s, double fs, AudioBuffer<float>* dry = nullptr)
{
    const int total = (int) (seconds * fs); AudioBuffer<float> out (2, total); if (dry) dry->setSize (2, total); MidiBuffer midi; Random r (3);
    for (int at = 0; at < total;) { const int n = jmin (total - at, 1 + r.nextInt (900)); AudioBuffer<float> b (2, n); s.fill (b, fs); if (dry) for (int c = 0; c < 2; ++c) dry->copyFrom (c, at, b, c, 0, n); p.processBlock (b, midi); for (int c = 0; c < 2; ++c) out.copyFrom (c, at, b, c, 0, n); at += n; }
    return out;
}
static bool finite (const AudioBuffer<float>& b) { for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false; return true; }

static void audio()
{
    const double fs = 48000;
    { Processor p; p.prepareToPlay (fs, 512); Source_ s; AudioBuffer<float> dry; auto o = render (p, 1, s, fs, &dry); float d = 0; for (int i = 0; i < o.getNumSamples(); ++i) d = jmax (d, std::abs (o.getSample (0, i) - dry.getSample (0, i)), std::abs (o.getSample (1, i) - dry.getSample (1, i))); check (d < 1e-6f, "fresh plugin changes nothing", d); check (p.getLatencySamples() == 0, "fresh plugin adds no delay", p.getLatencySamples()); }
    { // everything on at rest: only a delay, matching what the host is told
        Processor p; for (int i = 1; i < 4; ++i) p.setValue (Processor::sectionId (i), 1); p.setValue ("comp_thr", 0); p.setValue ("comp_ratio", 1); p.setValue ("glue_drive", 0); p.setValue ("lim_ceil", 0); p.prepareToPlay (fs, 512); Source_ s; AudioBuffer<float> dry; auto o = render (p, 1, s, fs, &dry); const int L = p.getLatencySamples(); float d = 0; for (int i = 4000; i < o.getNumSamples(); ++i) d = jmax (d, std::abs (o.getSample (0, i) - dry.getSample (0, i - L))); check (d < 3e-3f, "all sections at rest line up with reported delay of " + String (L), d);
        p.compare = true; auto w = render (p, 4, s, fs, &dry); d = 0; for (int i = w.getNumSamples() / 2; i < w.getNumSamples(); ++i) d = jmax (d, std::abs (w.getSample (0, i) - dry.getSample (0, i - L))); check (d < 3e-3f, "original stays in time when comparing", d); }
    for (double sr : { 44100.0, 96000.0 })
    {
        bool fin = true, under = true, sane = true; float worst = -99, hi = -99, lo = 99;
        for (int i = 0; i < (int) presets().size(); ++i)
        {
            Processor p; p.prepareToPlay (sr, 512); Source_ s; render (p, 0.7, s, sr); p.loadPreset (i, false); p.prepareToPlay (sr, 512); auto o = render (p, 1.2, s, sr); fin &= finite (o); const auto& q = presets()[(size_t) i]; const float pk = Decibels::gainToDecibels (o.getMagnitude (0, o.getNumSamples()));
            if (q.useLimiter) { under &= pk <= q.ceiling + 0.02f; worst = jmax (worst, pk - q.ceiling); }
            if (q.bank != EqSounds && q.bank != MasterBank) { AudioBuffer<float> dry; Processor z; z.prepareToPlay (sr, 512); Source_ s2; render (z, 0.7, s2, sr); auto o2 = render (z, 1.2, s2, sr); const float d = rms (o, 8000) - rms (o2, 8000); hi = jmax (hi, d); lo = jmin (lo, d); if (std::abs (d) > 4) { sane = false; printf ("   %s changes level by %.1f dB\n", q.name, d); } }
        }
        check (fin, "all presets give clean numbers at " + String (sr)); check (under, "mastering chains stay under their ceiling", worst); check (sane, "mastering, comp and glue presets keep a similar level (low)", lo); printf ("     highest %.1f dB\n", hi);
    }
    { Processor p; p.prepareToPlay (fs, 512); Band b; b.type = Bell; b.freq = 55; b.gain = 12; p.addBand (b); Source_ s; render (p, 6, s, fs); const float loud = p.loudOut - p.loudIn; auto a = render (p, 2, s, fs); p.compare = true; render (p, 1, s, fs); render (p, 2, s, fs); check (loud > 2, "boost raises measured loudness", loud); AudioBuffer<float> tmp; Processor m; m.prepareToPlay (fs, 512); auto feed = [&] (Processor& q, float target) { ignoreUnused (target); return q.loudOut.load(); }; ignoreUnused (feed, m); 
      // measure what is heard while comparing with the same loudness weighting
      Loudness L1, L2; L1.prepare (fs); L2.prepare (fs); p.compare = true; auto dryHeard = render (p, 4, s, fs); p.compare = false; render (p, 1, s, fs); auto wet = render (p, 4, s, fs); for (int i = 0; i < wet.getNumSamples(); ++i) { L1.process (dryHeard.getSample (0, i), dryHeard.getSample (1, i)); L2.process (wet.getSample (0, i), wet.getSample (1, i)); } check (std::abs (L1.integrated - L2.integrated) < 0.5, "original and processed are matched in loudness", L1.integrated - L2.integrated); }
    { Processor p; p.prepareToPlay (fs, 512); p.loadPreset (3, false); p.mark(); p.setField (0, Processor::Freq, 777); p.setValue ("glue_room", 7); p.page = 2; MemoryBlock m; p.getStateInformation (m); Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); bool same = true; for (int i = 0; i < p.getParameters().size(); ++i) same &= std::abs (p.getParameters()[i]->getValue() - q.getParameters()[i]->getValue()) < 1e-5f; check (same, "saved project restores every setting"); check (q.page == 2 && q.currentPreset[0] == 3, "and the open section and preset name"); p.undo(); check (std::abs (p.band (0).freq - presets()[3].bands[0].freq) < 0.5f, "undo", p.band (0).freq); p.redo(); check (std::abs (p.band (0).freq - 777) < 0.5f, "redo", p.band (0).freq, 777); }
    { // zipper and click check: switch sections and presets while a pure tone plays
        Processor p; p.prepareToPlay (fs, 512); MidiBuffer midi; double ph = 0, last = 0, lastD = 0, kink = 0; for (int k = 0; k < 1500; ++k) { AudioBuffer<float> b (2, 128); for (int i = 0; i < 128; ++i) { const float v = 0.2f * (float) std::sin (ph += 2 * pi * 200 / fs); b.setSample (0, i, v); b.setSample (1, i, v); } if (k % 60 == 30) p.setValue (Processor::sectionId ((k / 60) % 3), p.sectionOn ((k / 60) % 3) ? 0.0f : 1.0f); if (k % 150 == 100) p.loadPreset ((k * 7) % 60, false); p.processBlock (b, midi); for (int i = 0; i < 128; ++i) { const double v = b.getSample (0, i), d = v - last; kink = jmax (kink, std::abs (d - lastD)); lastD = d; last = v; } } check (kink < 0.02, "no clicks while switching presets and sections", kink); }
    { Processor p; p.prepareToPlay (fs, 512); p.loadPreset (106, false); p.prepareToPlay (fs, 512); for (int i = 0; i < 16; ++i) { Band b; b.type = qbot::Range; b.freq = 500; b.gain = -4; b.dynamic = true; p.addBand (b); } Source_ s; AudioBuffer<float> b (2, 512); s.fill (b, fs); MidiBuffer midi; const auto t = Time::getHighResolutionTicks(); for (int i = 0; i < 1000; ++i) { auto c = b; p.processBlock (c, midi); } const double sec = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t); check (sec / (512000 / fs) < 0.30, "worst case processor load, share of one core", sec / (512000 / fs)); }
}

struct Rig
{
    Processor p; std::unique_ptr<Editor> ed; Source_ s;
    Rig (int w = 1280, int h = 820) { p.prepareToPlay (48000, 512); ed.reset (new Editor (p)); ed->setSize (w, h); }
    void run (double seconds, bool demo = false) { AudioBuffer<float> b (2, 1200); MidiBuffer m; p.demo = p.demo || demo; for (int i = 0; i < (int) (seconds * 40); ++i) { s.fill (b, 48000); p.processBlock (b, m); ed->step(); } }
    void shot (const File& f) { auto im = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); FileOutputStream o (f); o.setPosition (0); o.truncate(); PNGImageFormat().writeImageToStream (im, o); }
    MouseEvent ev (Component& c, Point<float> at, Point<float> down, int mods, bool moved, int clicks = 1) { return { Desktop::getInstance().getMainMouseSource(), at, ModifierKeys (mods), 1.0f, 0, 0, 0, 0, &c, &c, Time::getCurrentTime(), down, Time::getCurrentTime(), clicks, moved }; }
    void drag (Component& c, Point<float> a, Point<float> b, int mods = 0) { const int m = mods | ModifierKeys::leftButtonModifier; c.mouseMove (ev (c, a, a, mods, false)); c.mouseDown (ev (c, a, a, m, false)); for (int i = 1; i <= 20; ++i) c.mouseDrag (ev (c, a + (b - a) * ((float) i / 20), a, m, true)); c.mouseUp (ev (c, b, a, m, true)); }
};

static void mouse()
{
    Rig r; auto& d = r.ed->eq.display; r.run (0.3); const float W = (float) d.getWidth(), H = (float) d.getHeight(); auto X = [&] (double f) { return (float) (std::log (f / 20) / std::log (1000.0)) * W; }; auto Y = [&] (double g) { return H * 0.5f - (float) g / d.scale * (H * 0.5f - 26); }; auto& p = r.p;
    d.mouseDoubleClick (r.ev (d, { X (1000), Y (6) }, { X (1000), Y (6) }, ModifierKeys::leftButtonModifier, false, 2)); auto b = p.band (0); check (b.used && std::abs (b.freq - 1000) < 5 && std::abs (b.gain - 6) < 0.1f, "double-click makes a band where you clicked", b.freq, 1000);
    r.drag (d, { X (1000), Y (6) }, { X (3000), Y (-5) }); b = p.band (0); check (std::abs (b.freq - 3000) < 30, "drag moves frequency", b.freq, 3000); check (std::abs (b.gain + 5) < 0.2f, "drag moves gain", b.gain, -5);
    r.drag (d, { X (3000), Y (-5) }, { X (3000), Y (-5) - 90 }, ModifierKeys::shiftModifier); auto c = p.band (0); check (c.q > 3.5f && c.q < 4.5f, "Shift + left-drag up narrows Q", c.q, 4); check (std::abs (c.freq - b.freq) < 1 && std::abs (c.gain - b.gain) < 0.01f, "and leaves frequency and gain alone", c.freq, b.freq);
    p.undo(); check (std::abs (p.band (0).q - 1) < 0.01f, "undo restores Q", p.band (0).q, 1); r.run (0.1);
    r.drag (d, { X (100), Y (8) }, { X (400), Y (3) }, ModifierKeys::shiftModifier); auto g = p.band (1); check (g.used && g.type == qbot::Range && std::abs (g.low() - 100) < 4 && std::abs (g.high() - 400) < 12, "Shift + drag on empty space grabs a range", g.low(), 100); check (std::abs (g.gain + 5) < 0.4f, "and up or down sets its gain", g.gain, -5);
    r.run (0.1); r.drag (d, { X (g.high()), Y (g.gain) }, { X (900), Y (g.gain) }); auto g2 = p.band (1); check (std::abs (g2.high() - 900) < 25 && std::abs (g2.low() - g.low()) < 4, "pulling a range edge moves only that edge", g2.high(), 900);
    r.run (0.1); r.drag (d, { X (18500), Y (0) }, { X (18500), Y (4) }); check (p.band (2).used && std::abs (p.band (2).gain - 4) < 0.3f, "pulling the line itself makes a band", p.band (2).gain, 4);
    { const int at = d.shapeDropped (LowCut, { X (80), Y (0) }); check (at == 3 && p.band (3).type == LowCut, "dropping a shape adds it"); d.removeBand (3); check (! p.band (3).used, "remove band"); }
    r.ed->show (1); r.run (0.2); { auto& v = r.ed->comp; p.setValue ("comp_thr", -20); p.setValue ("comp_ratio", 2); r.drag (v, { 300, 200 }, { 300, 250 }); check (p.value ("comp_thr") < -22 && p.sectionOn (1), "compressor: drag lowers threshold and wakes it", p.value ("comp_thr")); const float t = p.value ("comp_thr"); r.drag (v, { 300, 200 }, { 300, 270 }, ModifierKeys::shiftModifier); check (std::abs (p.value ("comp_ratio") - 4) < 0.2f && std::abs (p.value ("comp_thr") - t) < 0.01f, "compressor: Shift + drag changes ratio", p.value ("comp_ratio"), 4); }
    r.ed->show (2); r.run (0.2); { auto& v = r.ed->glue; r.drag (v, { 60, 200 }, { 60, 100 }); check (p.value ("glue_drive") > 20 && p.sectionOn (2), "glue: drag adds drive", p.value ("glue_drive")); }
    { // Lesson: settings come back; Ask: finds the whistle in the practice sound
        r.ed->show (0); const auto before = p.snapshot(); r.ed->showSide (1); check (! p.band (0).used, "lesson starts with a clear screen"); r.run (0.3); d.mouseDoubleClick (r.ev (d, { X (500), Y (3) }, {}, ModifierKeys::leftButtonModifier, false, 2)); r.ed->showSide (0); check (p.snapshot() == before, "leaving the lesson brings your settings back"); }
    { Rig q; q.p.demo = true; q.ed->showSide (2); q.ed->ask.start(); q.run (8, true); auto& f = q.ed->ask.found; for (auto& x : f) printf ("     heard: %s at %.0f Hz\n", x.name.c_str(), x.fix.freq); check (! f.empty() && std::any_of (f.begin(), f.end(), [] (auto& x) { return std::abs (x.fix.freq - 2700) < 150; }), "Ask Qbot finds the 2.7 kHz whistle in the practice sound"); }
}

static void shots (const File& dir)
{
    dir.createDirectory(); auto pick = [] (const char* n) { for (int i = 0; i < (int) presets().size(); ++i) if (String (presets()[(size_t) i].name) == n) return i; return 0; };
    { Rig r; r.run (2); r.shot (dir.getChildFile ("1-empty.png")); r.p.loadPreset (pick ("Vocal clean-up"), false); Band b; b.type = qbot::Range; b.freq = 1200; b.gain = -5; b.width = 1.4f; b.slope = 2; r.p.addBand (b); r.p.setField (1, Processor::Gain, -7); r.p.setField (2, Processor::Gain, 6); r.p.setField (2, Processor::Dyn, 1); r.ed->eq.display.select (2); r.run (2); r.ed->presetPanel.reveal(); r.shot (dir.getChildFile ("2-eq.png")); r.ed->eq.display.select (4); r.ed->eq.setView (2); r.run (0.5); r.shot (dir.getChildFile ("3-scope.png")); }
    { Rig r; r.run (5); r.ed->show (1); r.p.loadPreset (pick ("Firm grip"), false); r.run (8); r.shot (dir.getChildFile ("4-comp.png")); r.ed->show (2); r.p.loadPreset (pick ("Glue everything"), false); r.run (1); r.shot (dir.getChildFile ("5-glue.png")); r.ed->show (3); r.p.loadPreset (pick ("Pop master"), false); r.run (25); r.shot (dir.getChildFile ("6-master.png")); }
    { Rig r; r.ed->showSide (1); r.p.demo = true; r.run (1, true); r.shot (dir.getChildFile ("7-lesson.png")); }
    { Rig r (1180, 700); r.p.loadPreset (pick ("Tame harsh mids"), false); r.ed->eq.display.select (0); r.run (1); r.shot (dir.getChildFile ("8-small-eq.png")); r.p.demo = true; r.ed->showSide (2); r.ed->ask.start(); r.run (8, true); r.shot (dir.getChildFile ("9-ask.png")); r.ed->show (3); r.run (1); r.shot (dir.getChildFile ("10-small-master.png")); r.ed->show (1); r.run (1); r.shot (dir.getChildFile ("11-small-comp.png")); r.ed->show (2); r.run (1); r.shot (dir.getChildFile ("12-small-glue.png")); }
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui; const String what = argc > 1 ? argv[1] : "audio";
    if (what == "audio") audio(); else if (what == "mouse") mouse(); else shots (File::getCurrentWorkingDirectory().getChildFile (argc > 2 ? argv[2] : "shots"));
    printf ("%d problems\n", bad); return bad;
}
