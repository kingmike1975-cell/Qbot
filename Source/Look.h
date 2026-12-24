#pragma once
// Colours, type, glowing vector lines and the robot. Change the look here.
#include "Processor.h"
#include <BinaryData.h>

namespace qbot
{
namespace look
{
    using juce::Colour; using juce::Graphics; using juce::Path; using juce::Point;
    using Rect = juce::Rectangle<float>;

    // One palette per robot: body lines, eyes, then quieter versions for grids and labels.
    struct Theme { Colour line, eye, wire, grid, dim, text, ground, panel; std::array<Colour, 3> eyes; const char* name; };
    inline const Theme& theme (int page)
    {
        using C = Colour;
        static const std::array<Theme, 4> t { {
            { C (0xffb44dff), C (0xffff2a1a), C (0xff5d3388), C (0xff2a1a40), C (0xffa893c6), C (0xffeee4ff), C (0xff030409), C (0xff0b0814), { C (0xffff2a1a), C (0xffff2a1a), C (0xffff2a1a) }, "EQ" },
            { C (0xffff8a1f), C (0xff2aa8ff), C (0xff8a4a14), C (0xff3a2010), C (0xffd0a988), C (0xfffff0e0), C (0xff080402), C (0xff140b05), { C (0xff2aa8ff), C (0xff2aa8ff), C (0xff2aa8ff) }, "Comp" },
            { C (0xff2fe6b0), C (0xffff4fa3), C (0xff1c7a62), C (0xff0f3029), C (0xff8fc7b6), C (0xffe2fff6), C (0xff020806), C (0xff06120e), { C (0xffff4fa3), C (0xffff4fa3), C (0xffff4fa3) }, "Glue" },
            { C (0xffdfe8ff), C (0xffffc933), C (0xff66739a), C (0xff1d2233), C (0xffa9b3cc), C (0xfff4f7ff), C (0xff04050a), C (0xff0c0f18), { C (0xffb44dff), C (0xffff8a1f), C (0xff2fe6b0) }, "Master" } } };
        return t[(size_t) juce::jlimit (0, 3, page)];
    }

    // The palette in use while painting. Every paint() starts with use (*this).
    inline Colour ground, panel, line, eye, text, dim, grid, wire;
    inline int current = -1;
    inline void use (int page)
    {
        const auto& t = theme (page); current = page; line = t.line; eye = t.eye; wire = t.wire; grid = t.grid; dim = t.dim; text = t.text; ground = t.ground; panel = t.panel;
    }
    struct PageHolder { virtual ~PageHolder() = default; int page = 0; };
    inline void use (const juce::Component& c)
    {
        auto* p = dynamic_cast<const PageHolder*> (&c); if (p == nullptr) p = c.findParentComponentOfClass<PageHolder>();
        use (p != nullptr ? p->page : 0);
    }

    inline Colour band (int i)
    {
        static const juce::uint32 c[] { 0xff3ee0ff, 0xffffd23f, 0xff4cf08a, 0xffff8a3c, 0xffff6fb5, 0xff5c8dff, 0xffc8f04a, 0xffff9e9e,
                                        0xff2fd6b5, 0xfff3b0ff, 0xffe8c08a, 0xff9fd0ff, 0xff8cc152, 0xfffff2a0, 0xffd98cb3, 0xffb0fff0 };
        return Colour (c[i & 15]);
    }

    inline juce::Font font (float size, bool bold = false)
    {
        static auto m = juce::Typeface::createSystemTypefaceFor (BinaryData::QbotVectorRegular_ttf, BinaryData::QbotVectorRegular_ttfSize);
        static auto b = juce::Typeface::createSystemTypefaceFor (BinaryData::QbotVectorBold_ttf, BinaryData::QbotVectorBold_ttfSize);
        return juce::Font (juce::FontOptions (bold ? b : m).withPointHeight (size * 0.80f));
    }

    inline void glow (Graphics& g, const Path& p, Colour c, float w = 1.5f, float strength = 1.0f)
    {
        using S = juce::PathStrokeType;
        g.setColour (c.withMultipliedAlpha (0.10f * strength)); g.strokePath (p, S (w * 6, S::curved, S::rounded));
        g.setColour (c.withMultipliedAlpha (0.22f * strength)); g.strokePath (p, S (w * 3, S::curved, S::rounded));
        g.setColour (c); g.strokePath (p, S (w, S::curved, S::rounded));
    }

    inline Path poly (std::initializer_list<Point<float>> pts, bool close = true)
    {
        Path p; bool first = true;
        for (auto q : pts) { if (first) p.startNewSubPath (q); else p.lineTo (q); first = false; }
        if (close) p.closeSubPath();
        return p;
    }

    inline Path ngon (Point<float> c, float r, int n, float start = 0)
    {
        Path p;
        for (int i = 0; i < n; ++i)
        {
            const float a = start + juce::MathConstants<float>::twoPi * (float) i / (float) n;
            const auto q = c + Point<float> (std::sin (a) * r, -std::cos (a) * r);
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        p.closeSubPath(); return p;
    }

    // The robot's mouth shape, used for buttons and panels.
    inline Path hex (Rect r, float cut)
    {
        cut = juce::jmin (cut, r.getHeight() * 0.5f);
        const float y = r.getCentreY();
        return poly ({ { r.getX(), y }, { r.getX() + cut, r.getY() }, { r.getRight() - cut, r.getY() },
                       { r.getRight(), y }, { r.getRight() - cut, r.getBottom() }, { r.getX() + cut, r.getBottom() } });
    }

    // One robot eye: also the handle for every band and the centre of every knob.
    inline void drawEye (Graphics& g, Point<float> c, float r, Colour col, float power = 1, float angle = 0)
    {
        const auto o = ngon (c, r, 8);
        g.setColour (col.withAlpha (0.22f + 0.45f * power)); g.fillPath (o);
        glow (g, o, col, juce::jmax (1.2f, r * 0.13f), 0.5f + power);
        Path bar; bar.startNewSubPath (-r * 0.48f, 0); bar.lineTo (r * 0.48f, 0);
        bar.applyTransform (juce::AffineTransform::rotation (angle).translated (c));
        g.setColour (col.interpolatedWith (juce::Colours::white, 0.3f + 0.6f * power));
        g.strokePath (bar, juce::PathStrokeType (juce::jmax (1.4f, r * 0.16f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    struct Face { std::array<float, 3> eyes { 0.3f, 0.3f, 0.3f }; float mouth = 0, flare = 0; bool blink = false; };


    // Traced from the original drawing, in its own coordinates.
    inline void drawBot (Graphics& g, Rect area, const Face& f, const Theme& th, float weight = 1.6f)
    {
        const auto line = th.line, eye = th.eye;
        const Rect art (148, 70, 1636, 1814);
        const auto t = juce::RectanglePlacement (juce::RectanglePlacement::centred).getTransformToFit (art, area);
        const float k = std::sqrt (std::abs (t.getDeterminant()));
        auto P = [&] (float x, float y) { return Point<float> (x, y).transformedBy (t); };
        auto L = [&] (std::initializer_list<Point<float>> pts, bool close) { auto p = poly (pts, close); p.applyTransform (t); glow (g, p, line, weight); };
        L ({ { 257, 248 }, { 575, 70 }, { 1357, 70 }, { 1677, 248 }, { 1500, 390 }, { 433, 390 } }, true);
        L ({ { 433, 390 }, { 1500, 390 }, { 1500, 1492 }, { 433, 1492 } }, true);
        L ({ { 257, 248 }, { 219, 925 }, { 148, 1278 }, { 379, 1386 }, { 326, 1600 } }, false);
        L ({ { 1677, 248 }, { 1713, 925 }, { 1784, 1278 }, { 1553, 1386 }, { 1606, 1600 } }, false);
        L ({ { 219, 925 }, { 433, 995 } }, false); L ({ { 1713, 925 }, { 1500, 995 } }, false);
        L ({ { 433, 1492 }, { 717, 1884 } }, false); L ({ { 1500, 1492 }, { 1215, 1884 } }, false);
        L ({ { 779, 675 }, { 873, 512 }, { 1060, 512 }, { 1153, 675 }, { 1060, 838 }, { 873, 838 } }, true);
        L ({ { 851, 675 }, { 909, 574 }, { 1023, 574 }, { 1081, 675 }, { 1023, 775 }, { 909, 775 } }, true);
        for (float x : { 664.0f, 1268.0f }) glow (g, ngon (P (x, 1031), 134 * k, 14, 0.2244f), line, weight);
        L ({ { 523, 1341 }, { 611, 1225 }, { 1323, 1225 }, { 1411, 1341 }, { 1323, 1458 }, { 611, 1458 } }, true);
        const auto inner = [&] { auto p = poly ({ { 601, 1341 }, { 663, 1270 }, { 1270, 1270 }, { 1331, 1341 }, { 1270, 1413 }, { 663, 1413 } }); p.applyTransform (t); return p; }();

        // Teeth light from the middle outwards with the level.
        {
            Graphics::ScopedSaveState s (g); g.reduceClipRegion (inner);
            const float xs[] { 601, 700, 789, 878, 966, 1056, 1145, 1234, 1331 };
            for (int i = 0; i < 8; ++i)
            {
                const float from = (float) (i < 4 ? 3 - i : i - 4) / 4.0f, on = juce::jlimit (0.0f, 1.0f, (f.mouth - from) * 4);
                g.setColour ((from > 0.7f ? eye : line).withAlpha (0.75f * on));
                g.fillRect (Rect (P (xs[i], 1270), P (xs[i + 1], 1413)).reduced (weight * 0.7f));
            }
        }
        glow (g, inner, line, weight * 0.8f);
        for (float x : { 700.f, 789.f, 878.f, 966.f, 1056.f, 1145.f, 1234.f }) L ({ { x, 1270 }, { x, 1413 } }, false);
        L ({ { 620, 1341 }, { 1313, 1341 } }, false);

        const Point<float> at[] { { 664, 1031 }, { 966, 675 }, { 1268, 1031 } }; const float size[] { 56, 48, 56 };
        for (int i = 0; i < 3; ++i)
        {
            const float p = juce::jlimit (0.0f, 1.0f, f.eyes[(size_t) i]), hot = i == 1 ? f.flare : 0.0f;
            const auto c = P (at[i].x, at[i].y); const float r = size[i] * k * (0.82f + 0.4f * p + 0.35f * hot);
            if (f.blink) { Path b; b.startNewSubPath (c.translated (-r, 0)); b.lineTo (c.translated (r, 0)); glow (g, b, th.eyes[(size_t) i], weight * 1.2f); continue; }
            const auto lamp = th.eyes[(size_t) i];
            const float halo = r * (2.0f + 2.0f * p + 2.0f * hot);
            g.setGradientFill (juce::ColourGradient (lamp.withAlpha (0.12f + 0.40f * p + 0.3f * hot), c, lamp.withAlpha (0.0f), c.translated (halo, 0), true));
            g.fillEllipse (Rect (halo * 2, halo * 2).withCentre (c));
            drawEye (g, c, r, lamp.interpolatedWith (juce::Colours::yellow, hot * 0.6f), p);
        }
    }

    inline juce::String hz (float f)
    {
        if (f < 1000) return (f < 100 ? juce::String (f, 1) : juce::String (juce::roundToInt (f))) + " Hz";
        return juce::String (f / 1000, f < 10000 ? 2 : 1) + " kHz";
    }
    inline juce::String db (float v) { return (v > 0.04f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; }
    inline const char* typeName (int t)
    {
        static const char* n[] { "Bell", "Low shelf", "High shelf", "Low cut", "High cut", "Notch", "Band pass", "Tilt", "Range" };
        return n[juce::jlimit (0, 8, t)];
    }
    inline const char* channelName (int c) { static const char* n[] { "Stereo", "Mid", "Side", "Left", "Right" }; return n[juce::jlimit (0, 4, c)]; }

    // Small picture of a set of bands, each in its own colour.
    inline void drawCurve (Graphics& g, Rect r, const std::vector<Band>& bands, float dbRange, float w)
    {
        const int n = juce::jmax (8, (int) r.getWidth() / 2); Path sum;
        std::vector<Cascade> c; for (auto& b : bands) c.push_back (design::make (b, 1, 96000));
        auto y = [&] (double v) { return r.getCentreY() - (float) juce::jlimit (-1.0, 1.0, v / dbRange) * r.getHeight() * 0.5f; };
        std::vector<Path> each (bands.size());
        for (int i = 0; i <= n; ++i)
        {
            const double f = 20 * std::pow (1000.0, i / (double) n); const float x = r.getX() + r.getWidth() * (float) i / (float) n; double t = 0;
            for (size_t j = 0; j < c.size(); ++j)
            {
                const double v = c[j].db (f, 96000); t += v;
                if (i == 0) { each[j].startNewSubPath (x, y (0)); } each[j].lineTo (x, y (v)); if (i == n) { each[j].lineTo (x, y (0)); each[j].closeSubPath(); }
            }
            if (i == 0) sum.startNewSubPath (x, y (t)); else sum.lineTo (x, y (t));
        }
        for (size_t j = 0; j < c.size(); ++j) { g.setColour (band ((int) j).withAlpha (0.45f)); g.fillPath (each[j]); }
        g.setColour (text); g.strokePath (sum, juce::PathStrokeType (w));
    }
}

class Style : public juce::LookAndFeel_V4
{
public:
    Style() { apply (0); }
    void apply (int page)
    {
        const auto& t = look::theme (page);
        setColour (juce::PopupMenu::backgroundColourId, t.panel); setColour (juce::PopupMenu::textColourId, t.text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, t.line.withAlpha (0.35f)); setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::TextEditor::backgroundColourId, t.panel); setColour (juce::TextEditor::textColourId, t.text);
        setColour (juce::TextEditor::outlineColourId, t.wire); setColour (juce::TextEditor::focusedOutlineColourId, t.line);
        setColour (juce::TextEditor::highlightColourId, t.line.withAlpha (0.5f)); setColour (juce::CaretComponent::caretColourId, t.eye);
        setColour (juce::ScrollBar::thumbColourId, t.wire);
        setColour (juce::TooltipWindow::backgroundColourId, t.panel); setColour (juce::TooltipWindow::textColourId, t.text); setColour (juce::TooltipWindow::outlineColourId, t.wire);
    }
    juce::Font getPopupMenuFont() override { return look::font (15); }
};

// Button in the shape of the robot's mouth.
class HexButton : public juce::Button
{
public:
    explicit HexButton (const juce::String& t) : Button (t) { setButtonText (t); }
    juce::Colour own;          // transparent = follow the robot's palette
    bool strong = false, bare = false; std::function<void (juce::Graphics&, look::Rect, juce::Colour)> icon;

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        look::use (*this); const auto colour = own.isTransparent() ? look::line : own;
        const bool lit = getToggleState() || strong;
        const auto r = getLocalBounds().toFloat().reduced (2); const auto p = look::hex (r, r.getHeight() * 0.36f);
        const float a = isEnabled() ? 1.0f : 0.35f;
        g.setColour (colour.withAlpha ((lit ? 0.42f : over ? 0.22f : 0.07f) * a + (down ? 0.2f : 0.0f))); g.fillPath (p);
        g.setColour (colour.withAlpha ((lit || over || hasKeyboardFocus (true) ? 1.0f : 0.55f) * a)); g.strokePath (p, juce::PathStrokeType (lit ? 1.8f : 1.2f));
        const auto ink = (lit ? juce::Colours::white : look::text).withAlpha (a);
        auto t = r.reduced (r.getHeight() * 0.3f, 0);
        if (icon && ! bare) { icon (g, getButtonText().isEmpty() ? t.withSizeKeepingCentre (22, 14) : (t.getWidth() > 40 ? t.removeFromLeft (24) : t).withSizeKeepingCentre (22, 14), ink); }
        g.setColour (ink); g.setFont (look::font (14.5f));
        g.drawFittedText (getButtonText(), t.toNearestInt(), juce::Justification::centred, 1, 0.85f);
    }
};
}
