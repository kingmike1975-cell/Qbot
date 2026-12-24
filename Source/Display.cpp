#include "Display.h"

namespace qbot
{
using namespace juce;
using namespace look;

static constexpr int step = 2;    // pixels per drawn column

Display::Display (Processor& p) : proc (p) { setTitle ("EQ screen"); setOpaque (true); }

void Display::select (int i) { if (selected != i) { selected = i; if (onSelect) onSelect(); } }

void Display::fitScale()
{
    float top = 0;
    for (int i = 0; i < numBands; ++i) { auto b = proc.band (i); if (b.used && hasGain (b.type)) top = jmax (top, std::abs (b.gain)); }
    if (top > scale) scale = top > 12 ? 24.0f : 12.0f;
}

// ------------------------------------------------------------------ numbers
void Display::columns (const std::vector<float>& power, std::vector<float>& smooth, bool)
{
    const int n = getWidth() / step + 1; const double bin = proc.rate() / Spectrum::n;
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double a = fOf ((float) (i * step) - step * 0.5f) / bin, b = fOf ((float) (i * step) + step * 0.5f) / bin;
        double m = 0;
        if (b - a < 1.5)
        {
            const double x = jlimit (1.0, Spectrum::n / 2 - 2.0, (a + b) * 0.5); const int k = (int) x; const double t = x - k;
            m = power[(size_t) k] * (1 - t) + power[(size_t) k + 1] * t;
        }
        else for (int k = jmax (1, (int) a); k <= jmin (Spectrum::n / 2 - 1, (int) b); ++k) m = jmax (m, (double) power[(size_t) k]);
        const double f = std::sqrt (a * b) * bin;
        v[(size_t) i] = f > proc.rate() * 0.5 ? -120.0f : (float) (10 * std::log10 (m + 1e-13) + 4.5 * std::log2 (f / 1000));
    }
    if ((int) smooth.size() != n) smooth.assign ((size_t) n, -120.0f);
    for (int i = 0; i < n; ++i)
    {
        float s = 0; int c = 0;
        for (int j = jmax (0, i - 2); j <= jmin (n - 1, i + 2); ++j) { s += v[(size_t) j]; ++c; }
        s /= (float) c; auto& o = smooth[(size_t) i];
        o += (s - o) * (s > o ? 0.45f : 0.12f);
    }
}

void Display::curves()
{
    std::vector<double> k { proc.rate(), (double) getWidth(), proc.amount() };
    for (int i = 0; i < numBands; ++i)
    {
        const auto b = proc.band (i); now[(size_t) i] = b;
        const double dyn = b.dynamic && canBeDynamic (b.type) ? std::round (proc.dynNow[(size_t) i].load() * 100) / 100 : 1.0;
        for (double v : { (double) b.used, (double) b.on, (double) b.type, (double) b.freq, (double) b.gain, (double) b.q, (double) b.width,
                          (double) b.slope, (double) b.channel, dyn }) k.push_back (v);
    }
    if (k == key) return;
    key = k;

    const int n = getWidth() / step + 1; const double fs = proc.rate();
    total.assign ((size_t) n, 0.0f); usesChannel = {};
    for (auto& s : split) s.assign ((size_t) n, 0.0f);
    std::array<double, 3> mix {}; double weight = 0;
    for (int i = 0; i < numBands; ++i)
    {
        auto& e = each[(size_t) i]; const auto& b = now[(size_t) i];
        if (! b.used) { e.clear(); continue; }
        const auto c = design::make (b, proc.amount() * k[3 + (size_t) i * 10 + 9], fs);
        e.resize ((size_t) n); double sum = 0;
        for (int x = 0; x < n; ++x)
        {
            const float d = (float) c.db (fOf ((float) (x * step)), fs); e[(size_t) x] = d; sum += jmin (24.0f, std::abs (d));
            if (b.on) (b.channel == Stereo ? total : split[(size_t) b.channel])[(size_t) x] += d;
        }
        if (b.on)
        {
            if (b.channel != Stereo) usesChannel[(size_t) b.channel] = true;
            const auto c2 = band (i); mix[0] += c2.getFloatRed() * sum; mix[1] += c2.getFloatGreen() * sum; mix[2] += c2.getFloatBlue() * sum; weight += sum;
        }
    }
    dominant = weight > 1 ? Colour::fromFloatRGBA ((float) (mix[0] / weight), (float) (mix[1] / weight), (float) (mix[2] / weight), 1) : theme (0).line;
}

Colour Display::colourAt (float x, float* strength) const
{
    const auto i = (size_t) jlimit (0, jmax (0, (int) total.size() - 1), (int) (x / step)); float r = 0, g = 0, b = 0, s = 0;
    for (int k = 0; k < numBands; ++k)
    {
        const auto& e = each[(size_t) k]; if (! now[(size_t) k].used || ! now[(size_t) k].on || i >= e.size()) continue;
        const float a = jmin (30.0f, std::abs (e[i])); const auto c = band (k);
        r += c.getFloatRed() * a; g += c.getFloatGreen() * a; b += c.getFloatBlue() * a; s += a;
    }
    if (strength) *strength = jlimit (0.0f, 1.0f, s / 4.0f);
    return s < 0.05f ? theme (0).line : Colour::fromFloatRGBA (r / s, g / s, b / s, 1);
}

void Display::updateFace()
{
    if (out.empty()) return;
    auto avg = [&] (float lo, float hi)
    {
        double s = 0; int c = 0;
        for (int i = (int) (xOf (lo) / step); i <= (int) (xOf (hi) / step) && i < (int) out.size(); ++i) { s += std::pow (10.0, out[(size_t) jmax (0, i)] / 10); ++c; }
        return (float) (10 * std::log10 (s / jmax (1, c) + 1e-13));
    };
    const float v[] { avg (30, 200), avg (200, 2000), avg (2000, 14000) };
    for (size_t i = 0; i < 3; ++i) { const float t = jlimit (0.0f, 1.0f, jmap (v[i], -62.0f, -18.0f, 0.0f, 1.0f)); face.eyes[i] += (t - face.eyes[i]) * 0.35f; }
    // Harsh: the ear's touchy zone stands above what is on both sides of it.
    const float harsh = avg (2200, 5000) - jmax (avg (500, 1600), avg (6500, 13000));
    const float flare = v[2] > -60 ? jlimit (0.0f, 1.0f, (harsh - 4) / 6) : 0.0f;
    face.flare += (flare - face.flare) * 0.3f;
}

void Display::tick()
{
    curves();
    if (! frozen && getWidth() > 10)
    {
        const auto end = proc.after.position();
        columns (spec.analyse (proc.before, end), in, true);
        columns (spec.analyse (proc.after, end), out, true);
        updateFace();
    }
    if (dragging && drag.band >= 0) proc.soloBand = ModifierKeys::currentModifiers.isAltDown() ? drag.band : listenLatch;
    else proc.soloBand = listenLatch;
    repaint();
}

// ------------------------------------------------------------------ drawing
void Display::drawGrid()
{
    grid = Image (Image::RGB, getWidth(), getHeight(), true); Graphics g (grid);
    g.fillAll (ground);
    for (int dec : { 10, 100, 1000, 10000 }) for (int m = 1; m < 10; ++m)
    {
        const float f = (float) (dec * m); if (f < 20 || f > 20000) continue;
        g.setColour (look::grid.withMultipliedAlpha (m == 1 ? 1.0f : 0.5f)); g.fillRect (xOf (f), 0.0f, 1.0f, h());
    }
    const float unit = scale / 4;
    g.setFont (font (13));
    for (int i = -4; i <= 4; ++i)
    {
        const float y = yOf (i * unit);
        g.setColour (i == 0 ? wire : look::grid.withMultipliedAlpha (0.8f)); g.fillRect (0.0f, y, w(), 1.0f);
    }
    // Plain words for where things live
    const std::tuple<float, float, const char*> zones[] { { 20, 60, "Rumble" }, { 60, 180, "Bass" }, { 180, 500, "Mud" }, { 500, 2000, "Mids" }, { 2000, 5000, "Harsh" }, { 5000, 9500, "Esses" }, { 9500, 20000, "Air" } };
    for (auto& [a, b, s] : zones)
    {
        g.setColour (dim.withAlpha (0.75f)); g.drawText (s, Rect (xOf (a), 4, xOf (b) - xOf (a), 16), Justification::centred);
        g.setColour (wire); g.fillRect (xOf (a), 0.0f, 1.0f, 8.0f);
    }
}

// Drawn over the sound, each on its own dark plate, so bright colours never hide them.
void Display::drawLabels (Graphics& g)
{
    g.setFont (font (13));
    auto label = [&] (const String& t, Rect r)
    {
        g.setColour (ground.withAlpha (0.78f)); g.fillPath (hex (r, 5)); g.setColour (text); g.drawText (t, r, Justification::centred);
    };
    const float unit = scale / 4;
    for (int i = -4; i <= 4; ++i) label ((i > 0 ? "+" : "") + String (i * unit, unit < 2 ? 1 : 0), { 3, yOf (i * unit) - 17, 38, 16 });
    const std::pair<float, const char*> marks[] { { 50.0f, "50" }, { 100.0f, "100" }, { 200.0f, "200" }, { 500.0f, "500" }, { 1000.0f, "1k" }, { 2000.0f, "2k" }, { 5000.0f, "5k" }, { 10000.0f, "10k" } };
    for (auto& [f, t] : marks) label (t, Rect (38, 16).withCentre ({ xOf (f), h() - 10 }));
}

Point<float> Display::nodeAt (const Band& b) const
{
    const float y = hasGain (b.type) ? yOf (b.gain) : yOf (0);
    return { jlimit (12.0f, w() - 12, xOf (b.freq)), jlimit (24.0f, h() - 26, y) };
}

void Display::readout (Graphics& g, int i)
{
    const auto b = proc.band (i); const auto p = nodeAt (b);
    String s = b.type == Range ? hz (b.low()) + " to " + hz (b.high()) : hz (b.freq);
    if (hasGain (b.type)) s << "   " << db (b.gain);
    if (hasQ (b.type)) s << "   Q " << String (b.q, 2);
    if (b.type == LowCut || b.type == HighCut) s << "   " << slopesDb[(size_t) b.slope] << " dB/oct";
    g.setFont (font (15, true));
    const float tw = GlyphArrangement::getStringWidth (g.getCurrentFont(), s) + 34;
    auto r = Rect (tw, 28).withCentre ({ p.x, p.y > 70 ? p.y - 36 : p.y + 36 });
    r.setX (jlimit (4.0f, jmax (4.0f, w() - tw - 4), r.getX()));
    const auto hx = hex (r, 10);
    g.setColour (panel.withAlpha (0.94f)); g.fillPath (hx); g.setColour (band (i)); g.strokePath (hx, PathStrokeType (1.3f));
    g.setColour (Colours::white); g.drawText (s, r, Justification::centred);
}

void Display::paint (Graphics& g)
{
    use (*this);
    if (! grid.isValid() || grid.getWidth() != getWidth() || (float) grid.getProperties()->getWithDefault ("s", 0.0f) != scale)
    {
        drawGrid(); grid.getProperties()->set ("s", scale);
    }
    g.drawImageAt (grid, 0, 0);
    const int n = jmin ((int) in.size(), (int) out.size(), (int) total.size());
    if (n < 4) return;

    // What comes out, coloured by whichever band is shaping that spot. Where a band
    // took sound away or added some, the gap to the original is filled in its colour.
    Path pin, pout;
    for (int i = 0; i < n; ++i)
    {
        const float x = (float) (i * step), a = yLevel (in[(size_t) i]), b = yLevel (out[(size_t) i]); float s = 0; const auto c = colourAt (x, &s);
        const auto body = line.interpolatedWith (c, s);
        g.setColour (body.withAlpha (0.20f + 0.14f * s)); g.fillRect (x, b, (float) step, h() - b);
        if (b > a + 0.5f) { if (i % 3 != 0) { g.setColour (c.withAlpha (0.50f * s)); g.fillRect (x, a, (float) step, b - a); } }
        else if (a > b + 0.5f) { g.setColour (c.withAlpha (0.55f * s)); g.fillRect (x, b, (float) step, a - b); }
        if (i == 0) { pin.startNewSubPath (x, a); pout.startNewSubPath (x, b); } else { pin.lineTo (x, a); pout.lineTo (x, b); }
    }
    g.setColour (dim.withAlpha (0.65f)); g.strokePath (pin, PathStrokeType (1.0f));
    g.setColour (text.withAlpha (0.85f)); g.strokePath (pout, PathStrokeType (1.4f));
    drawLabels (g);

    auto toPath = [&] (const std::vector<float>& v, const std::vector<float>* plus = nullptr)
    {
        Path p;
        for (int i = 0; i < n && i < (int) v.size(); ++i)
        {
            const float y = yOf (jlimit (-60.0f, 60.0f, v[(size_t) i] + (plus ? (*plus)[(size_t) i] : 0.0f))); const float x = (float) (i * step);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };

    for (int i = 0; i < numBands; ++i)
    {
        const auto& b = now[(size_t) i]; if (! b.used || each[(size_t) i].empty()) continue;
        const bool hot = i == selected || (hover.band == i) || drag.band == i; const auto c = b.on ? band (i) : dim;
        auto p = toPath (each[(size_t) i]); auto fill = p;
        fill.lineTo ((float) ((n - 1) * step), yOf (0)); fill.lineTo (0, yOf (0)); fill.closeSubPath();
        g.setColour (c.withAlpha (! b.on ? 0.04f : hot ? 0.26f : 0.13f)); g.fillPath (fill);
        g.setColour (c.withAlpha (! b.on ? 0.3f : hot ? 0.95f : 0.5f)); g.strokePath (p, PathStrokeType (hot ? 1.6f : 1.0f));
        if (b.dynamic && canBeDynamic (b.type) && hot)      // where a sleeping band would go at full strength
        {
            const auto full = design::make (b, proc.amount(), proc.rate()); Path q;
            for (int x = 0; x < n; x += 2) { const float y = yOf (full.db (fOf ((float) (x * step)), proc.rate())); if (x == 0) q.startNewSubPath (0, y); else q.lineTo ((float) (x * step), y); }
            const float dash[] { 4, 4 }; Path d; PathStrokeType (1.2f).createDashedStroke (d, q, dash, 2); g.setColour (c.withAlpha (0.8f)); g.fillPath (d);
        }
        if (b.type == Range)
            for (float f : { b.low(), b.high() })
            {
                const float x = xOf (f), y = jlimit (24.0f, h() - 26, yOf (b.gain)); Path e; const float s = f == b.low() ? 7.0f : -7.0f;
                e.startNewSubPath (x + s, y - 14); e.lineTo (x, y - 8); e.lineTo (x, y + 8); e.lineTo (x + s, y + 14);
                if (hot) glow (g, e, c, 2.2f); else { g.setColour (c.withAlpha (0.8f)); g.strokePath (e, PathStrokeType (1.6f)); }
                g.setColour (c.withAlpha (hot ? 0.35f : 0.15f)); g.fillRect (x, 22.0f, 1.0f, h() - 44);
            }
    }

    glow (g, toPath (total), Colours::white, 1.8f, 0.9f);
    for (int c = 1; c < numChannels; ++c)
        if (usesChannel[(size_t) c])
        {
            auto p = toPath (total, &split[(size_t) c]); const float dash[] { 7, 4 }; Path d; PathStrokeType (1.5f).createDashedStroke (d, p, dash, 2);
            g.setColour (text); g.fillPath (d);
        }

    for (int i = 0; i < numBands; ++i)
    {
        const auto& b = now[(size_t) i]; if (! b.used) continue;
        const auto p = nodeAt (b); const bool hot = i == selected || hover.band == i; const auto c = b.on ? band (i) : dim;
        g.setColour (ground.withAlpha (0.8f)); g.fillPath (ngon (p, 17, 14, 0.2244f));
        glow (g, ngon (p, 17, 14, 0.2244f), hot ? c : c.withAlpha (0.55f), hot ? 1.8f : 1.1f, hot ? 1.0f : 0.3f);
        const auto o = ngon (p, 11, 8); g.setColour (c.withAlpha (hot ? 1.0f : 0.8f)); g.fillPath (o);
        g.setColour (ground); g.setFont (font (14, true)); g.drawText (String (i + 1), Rect (24, 18).withCentre (p), Justification::centred);
        if (b.dynamic && canBeDynamic (b.type))              // ring fills as the band wakes up
        {
            Path a; const float d = proc.dynNow[(size_t) i].load(); a.addCentredArc (p.x, p.y, 21, 21, 0, 0, MathConstants<float>::twoPi * d, true);
            g.setColour (c); g.strokePath (a, PathStrokeType (2.5f));
        }
        if (b.channel != Stereo) { g.setColour (c); g.setFont (font (13)); g.drawText (channelName (b.channel), Rect (50, 15).withCentre (p.translated (0, 27)), Justification::centred); }
    }

    if (ghostType >= 0)
    {
        glow (g, ngon (ghost, 17, 14, 0.2244f), text, 1.5f); g.setColour (text); g.setFont (font (15, true));
        g.drawText (String (typeName (ghostType)) + " at " + hz (jlimit (20.0f, 20000.0f, fOf (ghost.x))), Rect (240, 20).withCentre (ghost.translated (0, -30)), Justification::centred);
    }
    if (dragging && drag.band >= 0) readout (g, drag.band);
    else if (hover.band >= 0) readout (g, hover.band);

    const bool any = std::any_of (now.begin(), now.end(), [] (auto& b) { return b.used; });
    if (! any && ghostType < 0)
    {
        g.setColour (text); g.setFont (font (19, true)); g.drawText ("Double-click anywhere to make a band", getLocalBounds().withTrimmedBottom (getHeight() / 5), Justification::centred);
        g.setColour (dim); g.setFont (font (15)); g.drawText ("or Shift + drag across a stretch to grab a whole range", getLocalBounds().withTrimmedBottom (getHeight() / 5).translated (0, 26), Justification::centred);
    }
    if (proc.soloBand.load() >= 0)
    {
        const int i = proc.soloBand; g.setColour (band (i)); g.setFont (font (15, true));
        g.drawText ("Hearing only band " + String (i + 1), getLocalBounds().removeFromBottom (44).removeFromTop (20), Justification::centred);
    }
}

// ------------------------------------------------------------------ mouse
Display::Hit Display::find (Point<float> p) const
{
    Hit best; float d = 19;
    for (int pass = 0; pass < 2; ++pass)                    // the selected band wins when dots overlap
        for (int i = 0; i < numBands; ++i)
        {
            if ((pass == 0) != (i == selected)) continue;
            const auto b = proc.band (i); if (! b.used) continue;
            const float r = nodeAt (b).getDistanceFrom (p); if (r < d) { d = r - (pass == 0 ? 4 : 0); best = { Node, i }; }
        }
    if (best.part != None) return best;
    for (int i = 0; i < numBands; ++i)
    {
        const auto b = proc.band (i); if (! b.used || b.type != Range) continue;
        const float y = jlimit (24.0f, h() - 26, yOf (b.gain));
        if (std::abs (p.y - y) > 24) continue;
        if (std::abs (p.x - xOf (b.low())) < 9) return { EdgeLo, i };
        if (std::abs (p.x - xOf (b.high())) < 9) return { EdgeHi, i };
    }
    const int c = (int) (p.x / step);
    if (isPositiveAndBelow (c, (int) total.size()) && std::abs (yOf (total[(size_t) c]) - p.y) < 7) return { Curve, -1 };
    return {};
}

void Display::mouseMove (const MouseEvent& e)
{
    hover = find (e.position);
    setMouseCursor (hover.part == Node ? MouseCursor::DraggingHandCursor : hover.part == EdgeLo || hover.part == EdgeHi ? MouseCursor::LeftRightResizeCursor
                    : hover.part == Curve ? MouseCursor::PointingHandCursor : e.mods.isShiftDown() ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor);
}

void Display::begin (int i, Part part)
{
    drag = { part, i }; dragging = true; const auto b = proc.band (i);
    dLogF = std::log2 (b.freq); dGain = b.gain; dLogQ = std::log2 (b.q); dLogW = std::log2 (b.width);
    fixedEdge = std::log2 (part == EdgeLo ? b.high() : b.low());
    for (auto f : { Processor::Freq, Processor::Gain, Processor::Q, Processor::Width }) proc.beginDrag (i, f);
    select (i);
}

void Display::finish()
{
    if (dragging && drag.band >= 0)
        for (auto f : { Processor::Freq, Processor::Gain, Processor::Q, Processor::Width }) proc.endDrag (drag.band, f);
    dragging = false; drag = {}; rangePending = false;
}

void Display::mouseDown (const MouseEvent& e)
{
    const auto hit = find (e.position); last = startPoint = e.position; moved = false;
    if (e.mods.isPopupMenu()) { if (hit.band >= 0) { select (hit.band); bandMenu (hit.band, nullptr); } return; }
    if (hit.band >= 0) { proc.mark(); begin (hit.band, hit.part); return; }
    drag = { hit.part == Curve && ! e.mods.isShiftDown() ? Curve : None, -1 };
    rangePending = e.mods.isShiftDown();
}

void Display::mouseDrag (const MouseEvent& e)
{
    const auto d = e.position - last; last = e.position;
    if (! moved && startPoint.getDistanceFrom (e.position) < 4) { last = startPoint; return; }

    if (! dragging)
    {
        if (e.mods.isPopupMenu()) return;
        moved = true;
        if (rangePending)                                  // Shift + drag over empty space: grab a range
        {
            proc.mark(); Band b; b.type = Range; b.slope = 2;
            const float a = jlimit (20.0f, 20000.0f, fOf (startPoint.x)); b.freq = a; b.width = 0.5f;
            const int i = proc.addBand (b); if (i < 0) { rangePending = false; return; }
            begin (i, EdgeHi); fixedEdge = std::log2 (a); dGain = 0;
        }
        else if (drag.part == Curve)                       // grab the line itself
        {
            proc.mark(); Band b; b.freq = jlimit (20.0f, 20000.0f, fOf (startPoint.x));
            const int i = proc.addBand (b); if (i < 0) { drag = {}; return; }
            begin (i, Node);
        }
        else return;
    }
    moved = true;
    const int i = drag.band; auto b = proc.band (i);
    const double fine = e.mods.isCommandDown() ? 0.2 : 1.0, octaves = std::log2 (1000.0) * d.x / w() * fine, gain = -d.y / (h() * 0.5f - 26) * scale * fine;
    const double lo = std::log2 (20.0), hi = std::log2 (20000.0);

    if (drag.part == EdgeLo || drag.part == EdgeHi)
    {
        // Pull an edge to stretch the range; up and down still changes its gain.
        const double edge = jlimit (lo, hi, std::log2 ((double) fOf (jlimit (0.0f, w(), e.position.x))));
        const double a = jmin (edge, fixedEdge), z = jmax (edge, fixedEdge, a + 0.5);
        proc.setField (i, Processor::Freq, (float) std::exp2 (jlimit (lo, hi, (a + z) / 2)));
        proc.setField (i, Processor::Width, (float) (z - a));
        dGain = jlimit (-24.0, 24.0, dGain + gain);
        proc.setField (i, Processor::Gain, std::abs (dGain) < 0.25 && fine == 1.0 ? 0.0f : (float) dGain);
        return;
    }
    if (e.mods.isShiftDown())                              // Shift + drag: up is narrower, down is wider
    {
        if (b.type == Range) { dLogW = jlimit (-1.0, std::log2 (10.0), dLogW + d.y / 90.0 * fine); proc.setField (i, Processor::Width, (float) std::exp2 (dLogW)); }
        else if (hasQ (b.type)) { dLogQ = jlimit (std::log2 (0.1), std::log2 (40.0), dLogQ - d.y / 45.0 * fine); proc.setField (i, Processor::Q, (float) std::exp2 (dLogQ)); }
        return;
    }
    dLogF = jlimit (lo, hi, dLogF + octaves); proc.setField (i, Processor::Freq, (float) std::exp2 (dLogF));
    if (hasGain (b.type))
    {
        dGain = jlimit (-24.0, 24.0, dGain + gain);
        proc.setField (i, Processor::Gain, (float) dGain);
        if (std::abs (dGain) > scale + 0.5 && scale < 24) scale = scale < 12 ? 12.0f : 24.0f;
    }
}

void Display::mouseUp (const MouseEvent& e) { finish(); hover = find (e.position); }

void Display::mouseDoubleClick (const MouseEvent& e)
{
    const auto hit = find (e.position); proc.mark();
    if (hit.band >= 0) { proc.setField (hit.band, Processor::On, proc.band (hit.band).on ? 0.0f : 1.0f); return; }
    Band b; b.freq = jlimit (20.0f, 20000.0f, fOf (e.position.x));
    b.gain = hit.part == Curve ? 0.0f : jlimit (-scale, scale, dbOf (e.position.y));
    const int i = proc.addBand (b); if (i >= 0) select (i);
}

void Display::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& wd)
{
    const auto hit = find (e.position); const int i = hit.band >= 0 ? hit.band : selected;
    if (i < 0 || ! proc.band (i).used) return;
    const auto t = Time::getMillisecondCounter(); if (t - lastWheel > 600) proc.mark(); lastWheel = t;
    const float raw = std::abs (wd.deltaY) > std::abs (wd.deltaX) ? wd.deltaY : wd.deltaX, v = wd.isReversed ? -raw : raw; const auto b = proc.band (i);
    if (b.type == Range) proc.setField (i, Processor::Width, jlimit (0.5f, 10.0f, b.width * std::exp2 (-v)));
    else if (hasQ (b.type)) proc.setField (i, Processor::Q, jlimit (0.1f, 40.0f, b.q * std::exp2 (v * 1.5f)));
}

void Display::shapeOver (int type, Point<float> p, bool inside) { ghostType = inside ? type : -1; ghost = p; }

int Display::shapeDropped (int type, Point<float> p)
{
    ghostType = -1; proc.mark();
    Band b; b.type = type; b.freq = jlimit (20.0f, 20000.0f, fOf (p.x)); b.q = type == Bell || type == BandPass ? 1.0f : type == Notch ? 8.0f : 0.71f;
    if (hasGain (type)) b.gain = jlimit (-scale, scale, dbOf (p.y));
    if (type == Range) b.width = 2;
    if (hasSlope (type)) b.slope = 2;
    const int i = proc.addBand (b); if (i >= 0) select (i);
    return i;
}

void Display::removeBand (int i)
{
    if (i < 0) return;
    proc.mark(); proc.setField (i, Processor::Used, 0); if (listenLatch == i) listenLatch = -1;
    hover = {}; select (-1);
}

void Display::bandMenu (int i, Component* at)
{
    const auto b = proc.band (i); PopupMenu m, shape, chan;
    for (int t = 0; t < numTypes; ++t) shape.addItem (100 + t, typeName (t), true, b.type == t);
    for (int c = 0; c < numChannels; ++c) chan.addItem (200 + c, channelName (c), true, b.channel == c);
    m.addSubMenu ("Shape", shape); m.addSubMenu ("Affects", chan);
    m.addItem (1, "Only when needed", canBeDynamic (b.type), b.dynamic);
    m.addItem (2, b.on ? "Turn off" : "Turn on"); if (hasGain (b.type)) m.addItem (3, "Set gain to 0"); m.addItem (5, "Duplicate"); m.addSeparator(); m.addItem (4, "Remove band");
    auto o = PopupMenu::Options().withParentComponent (getTopLevelComponent()); if (at) o = o.withTargetComponent (at); else o = o.withMousePosition();
    m.showMenuAsync (o, [safe = SafePointer<Display> (this), i] (int r)
    {
        if (safe == nullptr || r == 0) return; auto& p = safe->proc;
        if (r == 4) { safe->removeBand (i); return; }
        p.mark();
        if (r >= 200) p.setField (i, Processor::Chan, (float) (r - 200));
        else if (r >= 100) p.setField (i, Processor::TypeF, (float) (r - 100));
        else if (r == 1) p.setField (i, Processor::Dyn, p.band (i).dynamic ? 0.0f : 1.0f);
        else if (r == 2) p.setField (i, Processor::On, p.band (i).on ? 0.0f : 1.0f);
        else if (r == 3) p.setField (i, Processor::Gain, 0);
        else if (r == 5) { auto b2 = p.band (i); b2.freq = jmin (20000.0f, b2.freq * 1.3f); const int k = p.addBand (b2); if (k >= 0) safe->select (k); }
        if (safe->onSelect) safe->onSelect();
    });
}
}
