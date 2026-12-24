#include "Scope.h"

namespace qbot
{
using namespace juce;
using namespace look;

void Scope::tick()
{
    if (display.frozen) { repaint(); return; }
    const double fs = proc.rate(); length = jlimit (64, 24000, (int) (ms * 0.001 * fs));
    const int search = jmin (Tap::size - length - 64, (int) (fs * 0.05)), n = length + search;
    in.resize ((size_t) n); out.resize ((size_t) n);
    const auto end = proc.after.position(); proc.before.read (end, in.data(), n); proc.after.read (end, out.data(), n);

    // Hold the picture still: start where the low part of the input crosses zero going up.
    double lp = 0; const double k = 1 - std::exp (-2 * pi * 250 / fs); double prev = 0, bestSlope = 0; int at = 0;
    for (int i = 0; i < search; ++i)
    {
        lp += (in[(size_t) i] - lp) * k;
        if (i > search / 5 && prev <= 0 && lp > 0 && lp - prev > bestSlope) { bestSlope = lp - prev; at = i; }
        prev = lp;
    }
    in.erase (in.begin(), in.begin() + at); out.erase (out.begin(), out.begin() + at); in.resize ((size_t) length); out.resize ((size_t) length);

    float pk = 0.02f; for (int i = 0; i < length; ++i) pk = jmax (pk, std::abs (in[(size_t) i]), std::abs (out[(size_t) i]));
    const float want = 0.9f / pk; zoom += (want - zoom) * (want < zoom ? 0.5f : 0.04f);
    repaint();
}

void Scope::paint (Graphics& g)
{
    use (*this);
    const auto r = getLocalBounds().toFloat().reduced (3); const float cut = jmin (46.0f, r.getHeight() * 0.4f);
    const auto lips = hex (r, cut); const auto inner = r.reduced (18, jmin (12.0f, r.getHeight() * 0.09f)); const auto teeth = hex (inner, cut * 0.8f);
    g.setColour (ground); g.fillPath (lips); glow (g, lips, line, 1.5f);
    {
        Graphics::ScopedSaveState s (g); g.reduceClipRegion (teeth);
        const float w = inner.getWidth() / 9, level = display.face.mouth;
        for (int i = 0; i < 9; ++i)       // teeth brighten with the level
        {
            const float from = std::abs ((float) i - 4) / 5, on = jlimit (0.0f, 1.0f, (level - from) * 4);
            g.setColour (line.withAlpha (0.13f * on)); g.fillRect (inner.getX() + (float) i * w + 2, inner.getY(), w - 4, inner.getHeight());
        }
        g.setColour (wire.withAlpha (0.6f)); for (int i = 1; i < 9; ++i) g.fillRect (inner.getX() + (float) i * w, inner.getY(), 1.0f, inner.getHeight());
        g.fillRect (inner.getX(), inner.getCentreY(), inner.getWidth(), 1.0f);

        if (length > 8 && in.size() >= (size_t) length && out.size() >= (size_t) length)
        {
            const int cols = (int) inner.getWidth(); const float half = inner.getHeight() * 0.5f * zoom, cy = inner.getCentreY(); const auto c = display.mainColour();
            Path a, b; const float per = (float) length / (float) cols;
            if (per > 3)                   // zoomed out: tall slices from lowest to highest point
                for (int x = 0; x < cols; ++x)
                {
                    float l0 = 9, h0 = -9, l1 = 9, h1 = -9;
                    for (int i = (int) ((float) x * per); i <= jmin (length - 1, (int) ((float) (x + 1) * per)); ++i)
                    { l0 = jmin (l0, in[(size_t) i]); h0 = jmax (h0, in[(size_t) i]); l1 = jmin (l1, out[(size_t) i]); h1 = jmax (h1, out[(size_t) i]); }
                    const float px = inner.getX() + (float) x;
                    g.setColour (dim.withAlpha (0.45f)); g.fillRect (px, cy - h0 * half, 1.0f, jmax (1.0f, (h0 - l0) * half));
                    g.setColour (c.withAlpha (0.85f)); g.fillRect (px, cy - h1 * half, 1.0f, jmax (1.2f, (h1 - l1) * half));
                }
            else
            {
                for (int x = 0; x < cols; ++x)
                {
                    const float p = jmin ((float) (length - 2), (float) x * per), t = p - std::floor (p); const auto i = (size_t) p; const float px = inner.getX() + (float) x;
                    const float y0 = cy - (in[i] * (1 - t) + in[i + 1] * t) * half, y1 = cy - (out[i] * (1 - t) + out[i + 1] * t) * half;
                    if (std::abs (y0 - y1) > 1) { g.setColour (c.withAlpha (0.30f)); g.fillRect (px, jmin (y0, y1), 1.0f, std::abs (y0 - y1)); }
                    if (x == 0) { a.startNewSubPath (px, y0); b.startNewSubPath (px, y1); } else { a.lineTo (px, y0); b.lineTo (px, y1); }
                }
                g.setColour (dim.withAlpha (0.7f)); g.strokePath (a, PathStrokeType (1.0f));
                glow (g, b, c.interpolatedWith (Colours::white, 0.25f), 1.7f, 0.9f);
            }
        }
    }
    g.setColour (wire); g.strokePath (teeth, PathStrokeType (1.1f));
    g.setFont (font (13)); g.setColour (dim); const auto lab = inner.reduced (cut * 0.8f + 4, 3);
    g.drawText ("Before", lab, Justification::topLeft);
    g.setColour (display.mainColour().interpolatedWith (Colours::white, 0.3f)); g.drawText ("After", lab.withTrimmedLeft (50), Justification::topLeft);
    g.setColour (dim); g.drawText (String (roundToInt (ms)) + " ms", lab, Justification::topRight);
}

void Scope::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) { ms = jlimit (4.0f, 400.0f, ms * std::exp2 (-w.deltaY * 1.5f)); }
void Scope::mouseUp (const MouseEvent& e)
{
    if (! e.mouseWasClicked()) return;
    const float steps[] { 10, 25, 60, 150, 400 }; for (float s : steps) if (s > ms + 1) { ms = s; return; } ms = steps[0];
}
}
