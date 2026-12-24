#include "Pages.h"

namespace qbot
{
using namespace juce;
using namespace look;

static String pct (float v) { return String (roundToInt (v)) + "%"; }
static String msec (float v) { return v < 10 ? String (v, 1) + " ms" : v < 1000 ? String (roundToInt (v)) + " ms" : String (v / 1000, 2) + " s"; }

Knob& PageView::knob (const char* label, const char* id, Knob::Format f, const char* tip, int section)
{
    knobs.push_back (std::make_unique<Knob> (proc, label, proc.state.getParameter (id), std::move (f), tip)); auto& k = *knobs.back();
    if (section >= 0) k.onTouch = [this, section] { proc.setValue (Processor::sectionId (section), 1); };       // touching a control wakes its robot
    addAndMakeVisible (k); return k;
}
static void rowOf (Rectangle<int> r, std::initializer_list<Component*> c, int maxW = 96)
{
    const int w = jmin (maxW, r.getWidth() / (int) c.size()); r = r.withSizeKeepingCentre (w * (int) c.size(), r.getHeight()); for (auto* k : c) k->setBounds (r.removeFromLeft (w).reduced (2, 0));
}
static void frame (Graphics& g, Rect r, float cut = 14)
{
    const auto p = poly ({ { r.getX() + cut, r.getY() }, { r.getRight() - cut, r.getY() }, { r.getRight(), r.getY() + cut }, { r.getRight(), r.getBottom() - cut }, { r.getRight() - cut, r.getBottom() }, { r.getX() + cut, r.getBottom() }, { r.getX(), r.getBottom() - cut }, { r.getX(), r.getY() + cut } });
    glow (g, p, line, 1.4f, 0.8f);
}

// ================================================================== EQ
EqPage::Shape::Shape (EqPage& p, int t) : HexButton (typeName (t)), page (p), type (t)
{
    setTooltip ("Drag onto the screen, or click to drop it in the middle.");
    icon = [t] (Graphics& g, Rect r, Colour c)
    {
        Band b; b.type = t; b.used = true; b.freq = 640; b.gain = 11; b.q = t == Notch ? 1.2f : 1.0f; b.slope = 2; b.width = 4; const auto cs = design::make (b, 1, 96000); Path q;
        for (int i = 0; i <= 22; ++i) { const float x = r.getX() + (float) i, y = r.getCentreY() - (float) jlimit (-1.0, 1.0, cs.db (20 * std::pow (1000.0, i / 22.0), 96000) / 12) * r.getHeight() * 0.5f; if (i == 0) q.startNewSubPath (x, y); else q.lineTo (x, y); }
        g.setColour (c); g.strokePath (q, PathStrokeType (1.5f));
    };
}
void EqPage::Shape::mouseDrag (const MouseEvent& e)
{
    if (e.getDistanceFromDragStart() < 5) return; pulling = true; const auto p = e.getEventRelativeTo (&page.display).position; page.display.shapeOver (type, p, page.display.getLocalBounds().toFloat().contains (p)); setMouseCursor (MouseCursor::DraggingHandCursor);
}
void EqPage::Shape::mouseUp (const MouseEvent& e)
{
    setMouseCursor (MouseCursor::NormalCursor); const auto p = e.getEventRelativeTo (&page.display).position; page.display.shapeOver (type, p, false);
    if (pulling) { if (page.display.getLocalBounds().toFloat().contains (p)) page.display.shapeDropped (type, p); }
    else if (isMouseOver()) { const float f = type == LowShelf ? 0.25f : type == HighShelf ? 0.85f : type == LowCut ? 0.12f : type == HighCut ? 0.93f : 0.5f; page.display.shapeDropped (type, { (float) page.display.getWidth() * f, (float) page.display.getHeight() * 0.5f }); }
    pulling = false; setState (buttonNormal);
}

EqPage::EqPage (Processor& p) : PageView (p), display (p), scope (p, display)
{
    addAndMakeVisible (display); addAndMakeVisible (scope);
    for (int t : { (int) Bell, (int) Range, (int) LowShelf, (int) HighShelf, (int) LowCut, (int) HighCut, (int) Notch, (int) BandPass, (int) Tilt }) { shapes.push_back (std::make_unique<Shape> (*this, t)); addAndMakeVisible (*shapes.back()); }
    freq = std::make_unique<Knob> (p, "Freq", p.param (0, Processor::Freq), hz, "Where the band sits. Double-click to type, for example 3.2k.");
    gain = std::make_unique<Knob> (p, "Gain", p.param (0, Processor::Gain), db, "How much louder or quieter.");
    q = std::make_unique<Knob> (p, "Q", p.param (0, Processor::Q), [] (float v) { return String (v, 2); }, "How narrow the band is. On the screen, Shift + drag does the same.");
    trigger = std::make_unique<Knob> (p, "Trigger", p.param (0, Processor::Trig), [] (float v) { return String (v, 1) + " dB"; }, "How far this area must stick out before the band acts. The bar beside it shows where it is now.");
    amount = std::make_unique<Knob> (p, "Amount", p.state.getParameter ("amount"), pct, "Scales every gain at once: less or more of the whole setting.");
    output = std::make_unique<Knob> (p, "EQ output", p.state.getParameter ("output"), db, "Level after the EQ.");
    for (auto* k : { &freq, &gain, &q, &trigger, &amount, &output }) addAndMakeVisible (**k);
    for (auto* b : { &shape, &channel, &slope, &power, &listen, &dynamic, &remove, &match }) addAndMakeVisible (b);
    dynamic.setTooltip ("The band rests until this area sticks out from the rest of the sound."); listen.setTooltip ("Hear only the area this band covers."); match.setTooltip ("Sets EQ output so the result is as loud as the original.");
    auto sel = [this] { return display.selected; };
    power.onClick = [this, sel] { if (sel() >= 0) { proc.mark(); proc.setField (sel(), Processor::On, proc.band (sel()).on ? 0.0f : 1.0f); } };
    dynamic.onClick = [this, sel] { if (sel() >= 0) { proc.mark(); proc.setField (sel(), Processor::Dyn, proc.band (sel()).dynamic ? 0.0f : 1.0f); } };
    listen.onClick = [this, sel] { display.listenLatch = display.listenLatch == sel() ? -1 : sel(); };
    remove.onClick = [this, sel] { display.removeBand (sel()); };
    match.onClick = [this] { if (proc.loudOut > -60 && proc.loudIn > -60) { proc.mark(); proc.setValue ("output", jlimit (-24.0f, 24.0f, proc.value ("output") + proc.loudIn - proc.loudOut)); } };
    auto menu = [this, sel] (HexButton& b, Processor::Field f, StringArray names)
    {
        b.onClick = [this, sel, &b, f, names]
        {
            const int i = sel(); if (i < 0) return; PopupMenu m; const int now = roundToInt (proc.param (i, f)->convertFrom0to1 (proc.param (i, f)->getValue())); for (int k = 0; k < names.size(); ++k) m.addItem (k + 1, names[k], true, k == now);
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (b).withParentComponent (getTopLevelComponent()), [safe = SafePointer<EqPage> (this), i, f] (int r) { if (safe != nullptr && r > 0) { safe->proc.mark(); safe->proc.setField (i, f, (float) (r - 1)); } });
        };
    };
    StringArray t, c, s; for (int i = 0; i < numTypes; ++i) t.add (typeName (i)); for (int i = 0; i < numChannels; ++i) c.add (channelName (i)); for (int d : slopesDb) s.add (String (d) + " dB/oct");
    menu (shape, Processor::TypeF, t); menu (channel, Processor::Chan, c); menu (slope, Processor::Slope, s);
}

void EqPage::showBand()
{
    const int i = display.selected; const bool any = i >= 0 && proc.band (i).used; const auto b = any ? proc.band (i) : Band {};
    if (i == shownFor && b == shownBand) return; const bool relayout = i != shownFor || b.type != shownBand.type || b.dynamic != shownBand.dynamic; shownFor = i; shownBand = b;
    for (auto* c : std::initializer_list<Component*> { freq.get(), &shape, &channel, &power, &listen, &remove }) c->setVisible (any);
    gain->setVisible (any && hasGain (b.type)); q->setVisible (any && (hasQ (b.type) || hasWidth (b.type))); slope.setVisible (any && hasSlope (b.type)); dynamic.setVisible (any && canBeDynamic (b.type)); trigger->setVisible (any && canBeDynamic (b.type) && b.dynamic);
    if (! any) { repaint(); return; }
    freq->setParam (proc.param (i, Processor::Freq)); gain->setParam (proc.param (i, Processor::Gain)); trigger->setParam (proc.param (i, Processor::Trig));
    const bool wide = b.type == Range; q->setParam (proc.param (i, wide ? Processor::Width : Processor::Q)); q->setLabel (wide ? "Width" : "Q"); q->format = wide ? Knob::Format ([] (float v) { return String (v, 1) + " oct"; }) : Knob::Format ([] (float v) { return String (v, 2); });
    const auto c = band (i); for (auto* k : { &freq, &gain, &q, &trigger }) (*k)->own = c; for (auto* x : { &shape, &channel, &slope, &power, &listen, &dynamic, &remove }) x->own = c;
    shape.setButtonText (typeName (b.type)); channel.setButtonText (channelName (b.channel)); slope.setButtonText (String (slopesDb[(size_t) b.slope]) + " dB/oct"); power.setButtonText (b.on ? "On" : "Off"); power.setToggleState (b.on, dontSendNotification); dynamic.setToggleState (b.dynamic, dontSendNotification);
    if (relayout) resized(); repaint();
}

void EqPage::tick()
{
    display.tick(); if (scope.isVisible()) scope.tick(); showBand(); listen.setToggleState (display.listenLatch >= 0 && display.listenLatch == display.selected, dontSendNotification);
    for (auto* k : { &freq, &gain, &q, &trigger, &amount, &output }) (*k)->tick();
    if (trigger->isVisible()) repaint (trigger->getBounds().expanded (14, 0));
}
void EqPage::resized()
{
    auto r = getLocalBounds(); row = r.removeFromTop (36); int total = 0; std::vector<int> w; for (auto& s : shapes) { const int x = 54 + (int) GlyphArrangement::getStringWidth (font (14.5f), s->getButtonText()); w.push_back (x); total += x; }
    const bool tight = total > row.getWidth(); if (tight) { total = 0; for (auto& x : w) { x -= 24; total += x; } }          // no room: words only
    for (auto& s : shapes) s->bare = tight;
    const float fit = jmin (1.0f, (float) row.getWidth() / (float) total); auto line_ = row.withSizeKeepingCentre ((int) ((float) total * fit), 34); for (size_t i = 0; i < shapes.size(); ++i) shapes[i]->setBounds (line_.removeFromLeft ((int) ((float) w[i] * fit)).reduced (1, 0));
    r.removeFromTop (4); chin = r.removeFromBottom (104); r.removeFromBottom (8);
    display.setVisible (view != 2); scope.setVisible (view != 0);
    if (view == 0) display.setBounds (r); else if (view == 2) scope.setBounds (r); else { scope.setBounds (r.removeFromBottom (jlimit (96, 200, r.getHeight() * 27 / 100))); r.removeFromBottom (4); display.setBounds (r); }
    auto c = chin.reduced (6, 0); const bool roomy = c.getWidth() > 840; const int kr = roomy ? 74 : 66; auto right = c.removeFromRight (kr * 2 + 74); match.setBounds (right.removeFromRight (74).withSizeKeepingCentre (74, 38)); output->setBounds (right.removeFromRight (kr)); amount->setBounds (right.removeFromRight (kr));
    c.removeFromRight (18); c.removeFromLeft (roomy ? 78 : 66); auto left = c.removeFromLeft (roomy ? 112 : 104); shape.setBounds (left.removeFromTop (34)); channel.setBounds (left.removeFromTop (34)); if (slope.isVisible()) slope.setBounds (left.removeFromTop (34)); else {}
    const int tw = roomy ? 146 : 138, kw = jmin (80, (c.getWidth() - tw - 8) / 4); for (auto* k : { &freq, &gain, &q }) if ((*k)->isVisible()) (*k)->setBounds (c.removeFromLeft (kw));
    c.removeFromLeft (4); auto t = c.removeFromLeft (tw); auto a = t.removeFromTop (34); power.setBounds (a.removeFromLeft (a.getWidth() * 45 / 100)); listen.setBounds (a); if (dynamic.isVisible()) dynamic.setBounds (t.removeFromTop (34)); remove.setBounds (t.removeFromTop (34));
    if (trigger->isVisible()) { c.removeFromLeft (4); trigger->setBounds (c.removeFromLeft (kw)); }
}
void EqPage::paint (Graphics& g)
{
    use (*this); const int i = display.selected; const auto c = chin.toFloat();
    if (i < 0) { g.setColour (dim); g.setFont (font (15)); g.drawFittedText ("Click a dot to see its controls. Shift + drag a dot for width. Hold " +
                 #if JUCE_MAC
                  String ("Option")
                 #else
                  String ("Alt")
                 #endif
                  + " while dragging to hear only that spot.", chin.withTrimmedRight (230).reduced (20, 20), Justification::centredLeft, 2); return; }
    const auto p = Point<float> (c.getX() + 34, c.getCentreY()); glow (g, ngon (p, 30, 14, 0.2244f), band (i), 1.8f); g.setColour (band (i)); g.fillPath (ngon (p, 20, 8)); g.setColour (ground); g.setFont (font (24, true)); g.drawText (String (i + 1), Rect (44, 30).withCentre (p), Justification::centred);
    if (trigger->isVisible())       // live level of this area against the trigger
    {
        const auto t = trigger->getBounds().toFloat(); const auto m = Rect (t.getRight() + 3, t.getY() + 18, 7, t.getHeight() - 36); g.setColour (wire); g.fillRect (m); const float v = jlimit (0.0f, 1.0f, (proc.relNow[(size_t) i].load() + 48) / 48), tr = (proc.band (i).trigger + 48) / 48;
        g.setColour (band (i)); g.fillRect (m.withTop (m.getBottom() - m.getHeight() * v)); g.setColour (Colours::white); g.fillRect (m.getX() - 2, m.getBottom() - m.getHeight() * tr - 1, m.getWidth() + 4, 2.0f);
    }
}
Rect EqPage::spot (int s) const { return s == 1 ? display.getBounds().toFloat() : s == 2 ? row.toFloat() : s == 3 ? (dynamic.isVisible() ? dynamic.getBounds().toFloat() : chin.toFloat()) : Rect(); }

// ================================================================== compressor
CompPage::CompPage (Processor& p) : PageView (p)
{
    knob ("Threshold", "comp_thr", db, "Level where it starts turning things down. Drag the line on the screen too.", 1);
    knob ("Ratio", "comp_ratio", [] (float v) { return String (v, v < 10 ? 1 : 0) + ":1"; }, "How firmly it turns things down.", 1);
    knob ("Knee", "comp_knee", db, "How gradually it starts around the threshold.", 1);
    knob ("Attack", "comp_att", msec, "How fast it grabs. Slower keeps drum hits.", 1); knob ("Release", "comp_rel", msec, "How fast it lets go.", 1);
    knob ("Ignore below", "comp_cut", hz, "Lows under this do not trigger the compressor.", 1); knob ("Mix", "comp_mix", pct, "Blend with the uncompressed sound.", 1); knob ("Make-up", "comp_up", db, "Level after compression.", 1);
    addAndMakeVisible (autoRel); addAndMakeVisible (match); autoRel.onClick = [this] { proc.mark(); proc.setValue ("comp_auto", proc.value ("comp_auto") > 0.5f ? 0.0f : 1.0f); };
    match.setTooltip ("Sets make-up to give back what compression took away, measured over the last few seconds."); match.onClick = [this] { proc.mark(); proc.setValue ("comp_up", slowRed); };
}
// Scale numbers sit on dark plates so they stay readable over a loud waveform
static void plate (Graphics& g, const String& t, Rect r) { g.setColour (ground.withAlpha (0.78f)); g.fillPath (hex (r, 5)); g.setColour (text); g.drawText (t, r, Justification::centred); }
static String turnedDown (float d) { return (d < 0.05f ? String ("0.0") : "-" + String (d, 1)) + " dB now"; }
void CompPage::tick()
{
    PageView::tick(); autoRel.setToggleState (proc.value ("comp_auto") > 0.5f, dontSendNotification); knobs[4]->setEnabled (proc.value ("comp_auto") < 0.5f); if (proc.compHistory.get (proc.compHistory.position(), 0, 0) > -50) slowRed += (proc.compRed.load() - slowRed) * 0.012f; repaint (getLocalBounds().withTrimmedBottom (112));
}
void CompPage::resized()
{
    auto r = getLocalBounds(); auto low = r.removeFromBottom (104); r.removeFromBottom (8); auto rf = r.toFloat(); const float side = jmin (rf.getHeight() * 0.75f, rf.getWidth() * 0.30f); auto rc = rf.removeFromRight (side); curve = rc.withHeight (side); screen = rf.withTrimmedRight (12);
    auto b = low.removeFromRight (136); autoRel.setBounds (b.removeFromTop (48).reduced (2, 6)); match.setBounds (b.removeFromTop (48).reduced (2, 6)); const int w = jmin (96, low.getWidth() / 8); for (auto& k : knobs) k->setBounds (low.removeFromLeft (w).reduced (2, 0));
}
void CompPage::paint (Graphics& g)
{
    use (*this); const auto s = proc.compSettings(); const bool on = proc.sectionOn (1); const float fade = on ? 1.0f : 0.45f;
    g.setColour (ground); g.fillRect (screen); g.setFont (font (13));
    for (int d = -10; d > -60; d -= 10) { g.setColour (grid); g.fillRect (screen.getX(), yOf ((float) d), screen.getWidth(), 1.0f); }
    const auto end = proc.compHistory.position(); const int cols = (int) screen.getWidth() / 2; Path out, inp;
    for (int i = 0; i < cols; ++i)
    {
        const float x = screen.getRight() - (float) i * 2 - 1, a = proc.compHistory.get (end, i, 0), b = proc.compHistory.get (end, i, 1), r = proc.compHistory.get (end, i, 2), ya = yOf (a), yb = yOf (b);
        g.setColour (dim.withAlpha (0.16f)); g.fillRect (x, ya, 2.0f, screen.getBottom() - ya); g.setColour (line.withAlpha (0.34f)); g.fillRect (x, yb, 2.0f, screen.getBottom() - yb);
        if (r > 0.02f) { g.setColour (eye.withAlpha (0.65f)); g.fillRect (x, screen.getY(), 2.0f, r * screen.getHeight() / 24); }
        if (i == 0) { inp.startNewSubPath (x, ya); out.startNewSubPath (x, yb); } else { inp.lineTo (x, ya); out.lineTo (x, yb); }
    }
    { Graphics::ScopedSaveState st (g); g.reduceClipRegion (screen.toNearestInt()); g.setColour (dim.withAlpha (0.6f)); g.strokePath (inp, PathStrokeType (1)); g.setColour (line); g.strokePath (out, PathStrokeType (1.5f)); }
    g.setFont (font (13)); for (int d = -10; d > -60; d -= 10) plate (g, String (d), { screen.getX() + 4, yOf ((float) d) - 17, 38, 16 });
    const float ty = yOf (s.threshold); Path t; t.startNewSubPath (screen.getX(), ty); t.lineTo (screen.getRight(), ty); glow (g, t, eye.withMultipliedAlpha (fade), 1.6f); drawEye (g, { screen.getX() + 60, ty }, 13, eye, dragging ? 1.0f : 0.5f);
    g.setFont (font (14.5f, true)); g.setColour (text); g.drawText ("Threshold " + db (s.threshold), Rect (screen.getX() + 82, ty + (ty > screen.getBottom() - 28 ? -24.0f : 5.0f), 260, 18), Justification::left);
    frame (g, screen);
    // The bend: level in along the bottom, level out up the side
    g.setColour (ground); g.fillRect (curve); auto cx = [&] (float d) { return jmap (d, -60.f, 0.f, curve.getX(), curve.getRight()); }; auto cy = [&] (float d) { return jmap (d, -60.f, 0.f, curve.getBottom(), curve.getY()); };
    g.setColour (grid); for (int d = -45; d < 0; d += 15) { g.fillRect (cx ((float) d), curve.getY(), 1.0f, curve.getHeight()); g.fillRect (curve.getX(), cy ((float) d), curve.getWidth(), 1.0f); } g.setColour (wire); g.drawLine ({ curve.getBottomLeft(), curve.getTopRight() }, 1);
    Path q; for (int i = 0; i <= 120; ++i) { const float l = -60 + (float) i * 0.5f, o = l - (float) Compressor::reduction (l, s); if (i == 0) q.startNewSubPath (cx (l), cy (o)); else q.lineTo (cx (l), cy (o)); } glow (g, q, line.withMultipliedAlpha (fade), 2);
    const float now = jlimit (-60.0f, 0.0f, proc.compHistory.get (end, 0, 0)); drawEye (g, { cx (now), cy (now - (float) Compressor::reduction (now, s)) }, 7, eye, 0.8f); frame (g, curve, 10);
    auto big = Rect (curve.getX(), curve.getBottom() + 10, curve.getWidth(), screen.getBottom() - curve.getBottom() - 10); g.setColour (dim); g.setFont (font (14)); g.drawText (on ? "Turning down" : "Compressor is off", big.removeFromTop (18), Justification::centred);
    g.setColour (on ? eye : dim); g.setFont (font (jmin (40.0f, big.getHeight() * 0.8f), true)); g.drawText (String (proc.compRed.load(), 1) + " dB", big.withHeight (52), Justification::centred);
}
void CompPage::mouseMove (const MouseEvent& e) { setMouseCursor (screen.contains (e.position) || curve.contains (e.position) ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor); }
void CompPage::mouseDown (const MouseEvent& e)
{
    if (! screen.contains (e.position) && ! curve.contains (e.position)) return; proc.mark(); dragging = true; last = e.position; thr = proc.value ("comp_thr"); ratio = std::log2 (proc.value ("comp_ratio")); proc.setValue ("comp_on", 1);
    for (auto* i : { "comp_thr", "comp_ratio" }) proc.state.getParameter (i)->beginChangeGesture();
}
void CompPage::mouseDrag (const MouseEvent& e)
{
    if (! dragging) return; const float d = last.y - e.position.y; last = e.position;
    if (e.mods.isShiftDown()) { ratio = jlimit (0.0, std::log2 (20.0), ratio - d / 70.0); proc.setValue ("comp_ratio", (float) std::exp2 (ratio)); } else { thr = jlimit (-60.0, 0.0, thr + d / screen.getHeight() * 60.0); proc.setValue ("comp_thr", (float) thr); }
}
void CompPage::mouseUp (const MouseEvent&) { if (dragging) for (auto* i : { "comp_thr", "comp_ratio" }) proc.state.getParameter (i)->endChangeGesture(); dragging = false; }
Rect CompPage::spot (int s) const { return s == 1 ? screen : s == 3 ? getLocalBounds().removeFromBottom (104).toFloat() : Rect(); }

// ================================================================== glue
GluePage::GluePage (Processor& p) : PageView (p), l (2048), r (2048)
{
    knob ("Drive", "glue_drive", pct, "How much saturation.", 2); knob ("Colour", "glue_colour", pct, "Low is edgy, high is round and full.", 2);
    knob ("Bass mono", "glue_mono", [] (float v) { return v < 20 ? String ("Off") : hz (v); }, "Bass under this point goes to the middle.", 2); knob ("Width", "glue_width", pct, "100% leaves it as it is. 0% is mono.", 2); knob ("Air", "glue_air", db, "Spreads or narrows only the highs.", 2);
    knob ("Room", "glue_room", [] (float v) { return v < 0.05f ? String ("Off") : String (v, 1) + "%"; }, "How much of the room you hear. A little goes a long way.", 2); knob ("Decay", "glue_decay", [] (float v) { return String (v, 2) + " s"; }, "How long the room rings.", 2); knob ("Low cut", "glue_cut", hz, "Keeps lows out of the room.", 2); knob ("Tone", "glue_tone", hz, "Darker to the left, brighter to the right.", 2);
    addAndMakeVisible (mono); mono.setTooltip ("Hear the final result in mono. Only for checking: it is never saved."); mono.onClick = [this] { proc.monoCheck = ! proc.monoCheck; };
}
void GluePage::tick()
{
    PageView::tick(); mono.setToggleState (proc.monoCheck, dontSendNotification); const auto end = proc.right.position(); proc.left.read (end, l.data(), (int) l.size()); proc.right.read (end, r.data(), (int) r.size());
    double lr = 0, ll = 1e-9, rr = 1e-9; for (size_t i = 0; i < l.size(); ++i) { lr += l[i] * r[i]; ll += l[i] * l[i]; rr += r[i] * r[i]; } const float c = ll + rr < 1e-6 ? 1.0f : (float) (lr / std::sqrt (ll * rr)); corr += (c - corr) * 0.12f; repaint (getLocalBounds().withTrimmedBottom (112));
}
void GluePage::resized()
{
    auto q = getLocalBounds(); auto low = q.removeFromBottom (104); q.removeFromBottom (8); auto f = q.toFloat(); const float w = f.getWidth(), gap = 12; box[0] = f.removeFromLeft (w * 0.27f); f.removeFromLeft (gap); box[1] = f.removeFromLeft (w * 0.42f - gap); f.removeFromLeft (gap); box[2] = f;
    auto cell = [&] (int i) { return low.withX ((int) box[(size_t) i].getX()).withWidth ((int) box[(size_t) i].getWidth()); };
    rowOf (cell (0), { knobs[0].get(), knobs[1].get() }); auto m = cell (1); mono.setBounds (m.removeFromRight (118).withSizeKeepingCentre (118, 38)); rowOf (m, { knobs[2].get(), knobs[3].get(), knobs[4].get() }); rowOf (cell (2), { knobs[5].get(), knobs[6].get(), knobs[7].get(), knobs[8].get() }); cloud = {};
}
void GluePage::paint (Graphics& g)
{
    use (*this); const auto s = proc.glueSettings(); const bool on = proc.sectionOn (2); const float fade = on ? 1.0f : 0.45f; const char* names[] { "Warmth", "Stereo", "Room" };
    for (auto& b : box) { g.setColour (ground); g.fillRect (b); }
    // Warmth: how the wave is bent, and the wave itself
    {
        auto b = box[0].reduced (14, 36); const auto top = b.removeFromTop (b.getHeight() * 0.58f).withTrimmedBottom (10); g.setColour (grid); for (int i = 0; i <= 4; ++i) { g.fillRect (top.getX() + top.getWidth() * (float) i / 4, top.getY(), 1.0f, top.getHeight()); g.fillRect (top.getX(), top.getY() + top.getHeight() * (float) i / 4, top.getWidth(), 1.0f); }
        g.setColour (wire); g.drawLine ({ top.getBottomLeft(), top.getTopRight() }, 1); const double lim = 1.0 / jmax (1.0, std::abs (Glue::shape (1, s.drive * 0.01, s.colour * 0.01)), std::abs (Glue::shape (-1, s.drive * 0.01, s.colour * 0.01)));
        Path q, w, d; for (int i = 0; i <= 80; ++i) { const float t = (float) i / 80, v = (float) (Glue::shape (t * 2 - 1, s.drive * 0.01, s.colour * 0.01) * lim), sn = std::sin (t * MathConstants<float>::twoPi * 2), sv = (float) (Glue::shape (sn, s.drive * 0.01, s.colour * 0.01) * lim); const Point<float> a (top.getX() + t * top.getWidth(), top.getCentreY() - v * top.getHeight() * 0.5f), c (b.getX() + t * b.getWidth(), b.getCentreY() - sv * b.getHeight() * 0.42f), e (c.x, b.getCentreY() - sn * b.getHeight() * 0.42f); if (i == 0) { q.startNewSubPath (a); w.startNewSubPath (c); d.startNewSubPath (e); } else { q.lineTo (a); w.lineTo (c); d.lineTo (e); } }
        glow (g, q, line.withMultipliedAlpha (fade), 2); g.setColour (dim.withAlpha (0.5f)); g.strokePath (d, PathStrokeType (1)); glow (g, w, eye.withMultipliedAlpha (fade), 1.8f);
    }
    // Stereo: the cloud. Straight up is centred, sideways is spread.
    {
        auto b = box[1].reduced (14, 36); auto meter = b.removeFromBottom (34); const float R = jmin (b.getWidth() * 0.5f, b.getHeight() * 0.5f) - 4; const auto c = b.getCentre(); Path dia; dia = poly ({ { c.x, c.y - R }, { c.x + R, c.y }, { c.x, c.y + R }, { c.x - R, c.y } }); g.setColour (wire); g.strokePath (dia, PathStrokeType (1.2f)); g.setColour (grid); g.drawLine (c.x, c.y - R, c.x, c.y + R); g.drawLine (c.x - R, c.y, c.x + R, c.y); g.drawLine (c.x - R / 2, c.y - R / 2, c.x + R / 2, c.y + R / 2); g.drawLine (c.x - R / 2, c.y + R / 2, c.x + R / 2, c.y - R / 2);
        float pk = 0.05f; for (size_t i = 0; i < l.size(); ++i) pk = jmax (pk, std::abs (l[i]) + std::abs (r[i])); const float k = R / pk;
        { Graphics::ScopedSaveState st (g); g.reduceClipRegion (dia); g.setColour (line.withAlpha (0.55f)); for (size_t i = 0; i < l.size(); ++i) g.fillRect (c.x - (l[i] - r[i]) * k * 0.98f - 1, c.y - (l[i] + r[i]) * k * 0.98f - 1, 2.2f, 2.2f); }
        g.setFont (font (13)); g.setColour (dim); g.drawText ("Left", Rect (c.x - R - 4, c.y - R * 0.62f - 8, 60, 15), Justification::left); g.drawText ("Right", Rect (c.x + R - 56, c.y - R * 0.62f - 8, 60, 15), Justification::right);
        auto bar = meter.withTrimmedTop (18).reduced (30, 3); g.drawText ("Clashes in mono", meter.withHeight (16), Justification::left); g.drawText ("Safe", meter.withHeight (16), Justification::right); g.setColour (wire); g.fillRect (bar); const float x = jmap (corr, -1.f, 1.f, bar.getX(), bar.getRight()), z = bar.getCentreX(); g.setColour (corr < 0 ? eye : line); g.fillRect (jmin (x, z), bar.getY(), jmax (2.0f, std::abs (x - z)), bar.getHeight()); g.setColour (Colours::white); g.fillRect (x - 1.5f, bar.getY() - 3, 3.0f, bar.getHeight() + 6);
    }
    // Room: echoes thinning out over one second
    {
        auto b = box[2].reduced (14, 36); Random rnd (7); const float lev = jlimit (0.0f, 1.0f, std::sqrt (s.room / 50)); g.setColour (grid); for (int i = 0; i <= 5; ++i) g.fillRect (b.getX() + b.getWidth() * (float) i / 5, b.getY(), 1.0f, b.getHeight()); g.setColour (Colours::white.withAlpha (0.9f)); g.fillRect (b.getX(), b.getY(), 3.0f, b.getHeight()); g.setFont (font (13)); g.setColour (dim); g.drawText ("Dry", b.withTrimmedLeft (8).withHeight (16), Justification::left); g.drawText ("1 s", b.withHeight (16), Justification::right); const auto c = line.withMultipliedBrightness (jmap (std::log2 (s.roomTone / 1000), 0.f, 4.f, 0.45f, 1.0f));
        for (float x = 6; x < b.getWidth(); x += 4) { const float t = x / b.getWidth(), a = lev * std::pow (10.0f, -3 * t / s.decay) * (0.55f + 0.45f * rnd.nextFloat()), h = jmax (1.0f, jlimit (0.0f, 1.0f, 1 + std::log10 (jmax (1e-4f, a)) / 2.4f) * b.getHeight() * 0.92f * (s.room < 0.05f ? 0.0f : 1.0f)); g.setColour (c.withMultipliedAlpha (fade * (1 - 0.6f * t))); g.fillRect (b.getX() + x, b.getBottom() - h, 2.4f, h); }
        if (s.room < 0.05f) { g.setColour (dim); g.setFont (font (15)); g.drawText ("Drag up for room", b, Justification::centred); }
    }
    for (int i = 0; i < 3; ++i) { frame (g, box[(size_t) i]); g.setColour (text); g.setFont (font (17, true)); g.drawText (names[i], box[(size_t) i].withHeight (30).reduced (18, 0), Justification::centredLeft); }
    if (! on) { g.setColour (dim); g.setFont (font (14)); g.drawText ("Off. Touch a control to start.", box[1].withTop (box[1].getY() + 32).withHeight (16).reduced (18, 0), Justification::centredLeft); }
}
static const char* dragIds[3][2] { { "glue_drive", "glue_colour" }, { "glue_width", "glue_mono" }, { "glue_room", "glue_decay" } };
void GluePage::mouseDown (const MouseEvent& e)
{
    for (int i = 0; i < 3; ++i) if (box[(size_t) i].contains (e.position)) drag = i; if (drag < 0) return; proc.mark(); proc.setValue ("glue_on", 1); last = e.position; for (auto* id : dragIds[drag]) proc.state.getParameter (id)->beginChangeGesture(); a = proc.state.getParameter (dragIds[drag][0])->getValue(); b = proc.state.getParameter (dragIds[drag][1])->getValue();
}
void GluePage::mouseDrag (const MouseEvent& e)
{
    if (drag < 0) return; const auto d = e.position - last; last = e.position; const double up = -d.y / 260.0, side = d.x / 260.0;
    if (e.mods.isShiftDown()) b = jlimit (0.0, 1.0, b + up + side); else if (drag == 1) a = jlimit (0.0, 1.0, a + side + up); else { a = jlimit (0.0, 1.0, a + up); b = jlimit (0.0, 1.0, b + side); }
    proc.state.getParameter (dragIds[drag][0])->setValueNotifyingHost ((float) a); proc.state.getParameter (dragIds[drag][1])->setValueNotifyingHost ((float) b);
}
void GluePage::mouseUp (const MouseEvent&) { if (drag >= 0) for (auto* id : dragIds[drag]) proc.state.getParameter (id)->endChangeGesture(); drag = -1; }
Rect GluePage::spot (int s) const { return s == 1 ? box[0].getUnion (box[2]) : Rect(); }

// ================================================================== master
MasterPage::MasterPage (Processor& p) : PageView (p)
{
    knob ("Push", "lim_push", db, "Drives the track into the limiter. Louder, but squeeze too hard and it flattens.", 3); knob ("Ceiling", "lim_ceil", [] (float v) { return String (v, 1) + " dBTP"; }, "Nothing passes this level. -1 is safe for streaming.", 3); knob ("Release", "lim_rel", msec, "How fast the limiter recovers. It slows itself down when working hard.", 3); knob ("Target", "target", [] (float v) { return String (v, 1) + " LUFS"; }, "Loudness you are aiming for. Also the line on the graph.");
    for (auto* b : { &hit, &reset, &mono }) addAndMakeVisible (b); hit.setTooltip ("Play the loudest part, then press. Sets Push so the last three seconds meet the target."); reset.setTooltip ("Starts the whole-track measurement again.");
    hit.onClick = [this] { if (proc.shortTerm < -50) return; proc.mark(); proc.setValue ("lim_on", 1); proc.setValue ("lim_push", jlimit (0.0f, 24.0f, proc.value ("lim_push") + proc.value ("target") - proc.shortTerm)); proc.resetLoudness = true; };
    reset.onClick = [this] { proc.resetLoudness = true; }; mono.onClick = [this] { proc.monoCheck = ! proc.monoCheck; };
}
void MasterPage::tick() { PageView::tick(); mono.setToggleState (proc.monoCheck, dontSendNotification); hit.setEnabled (proc.shortTerm > -50); repaint (getLocalBounds().withTrimmedBottom (112)); }
void MasterPage::resized()
{
    auto q = getLocalBounds(); auto low = q.removeFromBottom (104); q.removeFromBottom (8); auto f = q.toFloat(); auto top = f.removeFromTop (jlimit (110.0f, 170.0f, f.getHeight() * 0.28f)); f.removeFromTop (12); const float gap = 34, w = (top.getWidth() - gap * 3) / 4; for (auto& s : stage) { s = top.removeFromLeft (w); top.removeFromLeft (gap); }
    figures = f.removeFromRight (jmax (190.0f, f.getWidth() * 0.26f)); graph = f.withTrimmedRight (12); auto b = low.removeFromRight (290); hit.setBounds (b.removeFromTop (48).reduced (2, 5)); mono.setBounds (b.removeFromLeft (145).withHeight (46).reduced (2, 5)); reset.setBounds (b.withHeight (46).reduced (2, 5)); rowOf (low, { knobs[0].get(), knobs[1].get(), knobs[2].get(), knobs[3].get() }, 118);
}
void MasterPage::paint (Graphics& g)
{
    use (*this); const char* names[] { "EQ", "Comp", "Glue", "Limiter" }; int bands = 0; for (int i = 0; i < numBands; ++i) bands += proc.band (i).used; const auto gs = proc.glueSettings(); String gl; if (gs.drive > 0.5f) gl << "Warmth "; if (gs.monoBelow >= 20 || std::abs (gs.width - 100) > 0.5f || std::abs (gs.airWidth) > 0.05f) gl << "Stereo "; if (gs.room > 0.05f) gl << "Room"; const String info[] { String (bands) + (bands == 1 ? " band" : " bands"), turnedDown (proc.compRed), gl.isEmpty() ? String ("Nothing set") : gl.trim(), turnedDown (proc.limRed) };
    for (int i = 0; i < 4; ++i)
    {
        auto s = stage[(size_t) i]; const auto& t = theme (i == 3 ? 3 : i); const auto col = i == 3 ? eye : t.line; const bool on = proc.sectionOn (i);
        if (i < 3) { Path a; const float x = s.getRight() + 6, y = s.getCentreY(); a.startNewSubPath (x, y); a.lineTo (x + 22, y); a.startNewSubPath (x + 14, y - 7); a.lineTo (x + 22, y); a.lineTo (x + 14, y + 7); glow (g, a, line, 1.6f, 0.6f); }
        const auto p = hex (s, 16); g.setColour (col.withAlpha (on ? 0.14f : hover == i ? 0.08f : 0.03f)); g.fillPath (p); if (on) glow (g, p, col, 1.5f, 0.7f); else { g.setColour (col.withAlpha (0.4f)); g.strokePath (p, PathStrokeType (1.1f)); }
        auto in = s.reduced (18, 10); auto pic = in.removeFromLeft (jmin (in.getHeight() * 0.92f, in.getWidth() * 0.45f)); if (i < 3) { Face f; const float v = on ? 0.85f : 0.0f; f.eyes = { v, v, v }; drawBot (g, pic, f, t, 1.1f); }
        else { const auto r = pic.withSizeKeepingCentre (pic.getWidth() * 0.8f, pic.getHeight() * 0.6f); Path w; for (int k = 0; k <= 60; ++k) { const float u = (float) k / 60, v = jlimit (-0.62f, 0.62f, std::sin (u * 19) * std::sin (u * 3.14f)); const Point<float> pt (r.getX() + u * r.getWidth(), r.getCentreY() - v * r.getHeight() * 0.7f); if (k == 0) w.startNewSubPath (pt); else w.lineTo (pt); } g.setColour (col.withAlpha (on ? 1.0f : 0.5f)); g.strokePath (w, PathStrokeType (1.6f)); g.fillRect (r.getX(), r.getCentreY() - r.getHeight() * 0.52f, r.getWidth(), 2.0f); g.fillRect (r.getX(), r.getCentreY() + r.getHeight() * 0.50f, r.getWidth(), 2.0f); }
        in.removeFromLeft (8); auto mid = in.withSizeKeepingCentre (in.getWidth(), 64); g.setColour (text.withAlpha (on ? 1.0f : 0.6f)); g.setFont (font (16, true)); g.drawFittedText (names[i], mid.removeFromTop (22).toNearestInt(), Justification::left, 1, 0.7f); g.setFont (font (13.5f)); g.setColour (on ? col.brighter (0.3f) : dim); g.drawText (on ? "On" : "Off", mid.removeFromTop (20), Justification::left); g.setColour (dim); if (on) g.drawFittedText (info[i], mid.toNearestInt(), Justification::topLeft, 1, 0.7f);
    }
    // Loudness over the last minutes; limiter work hangs from the top
    g.setColour (ground); g.fillRect (graph); g.setFont (font (13)); for (int d = -6; d > -36; d -= 6) { g.setColour (grid); g.fillRect (graph.getX(), yOf ((float) d), graph.getWidth(), 1.0f); }
    const auto end = proc.loudHistory.position(); const int cols = (int) graph.getWidth() / 2; Path sh; bool started = false; const float target = proc.value ("target");
    for (int i = 0; i < cols; ++i)
    {
        const float x = graph.getRight() - (float) i * 2 - 1, s = proc.loudHistory.get (end, i, 0), m = proc.loudHistory.get (end, i, 1), r = proc.loudHistory.get (end, i, 2); if (s <= -119) break; g.setColour (line.withAlpha (0.20f)); g.fillRect (x, yOf (m), 2.0f, graph.getBottom() - yOf (m)); if (s > target) { g.setColour (eye.withAlpha (0.35f)); g.fillRect (x, yOf (s), 2.0f, yOf (target) - yOf (s)); }
        if (r > 0.02f) { g.setColour (Colour (0xffff4a3a).withAlpha (0.75f)); g.fillRect (x, graph.getY(), 2.0f, r * graph.getHeight() / 18); } if (! started) sh.startNewSubPath (x, yOf (s)); else sh.lineTo (x, yOf (s)); started = true;
    }
    { Graphics::ScopedSaveState st (g); g.reduceClipRegion (graph.toNearestInt()); glow (g, sh, line, 1.8f, 0.7f); }
    g.setFont (font (13)); for (int d = -6; d > -36; d -= 6) plate (g, String (d), { graph.getX() + 4, yOf ((float) d) - 17, 38, 16 });
    const float ty = yOf (target); Path t; t.startNewSubPath (graph.getX(), ty); t.lineTo (graph.getRight(), ty); glow (g, t, eye, 1.5f); drawEye (g, { graph.getX() + 60, ty }, 12, eye, dragging ? 1.0f : 0.4f); g.setColour (text); g.setFont (font (14.5f, true)); g.drawText ("Target " + String (target, 1), Rect (graph.getX() + 80, ty - 22, 200, 18), Justification::left); frame (g, graph);
    // Figures
    auto num = [] (float v, int p = 1) { return v < -70 ? String ("--") : String (v, p); }; auto f = figures; const float I = proc.integrated; g.setColour (dim); g.setFont (font (14)); g.drawText ("Whole track, LUFS", f.removeFromTop (18), Justification::left); g.setColour (I > target + 1 ? eye : Colours::white); const float hs = jmin (62.0f, f.getHeight() * 0.32f); g.setFont (font (hs, true)); g.drawText (num (I), f.removeFromTop (hs * 1.1f), Justification::left);
    g.setFont (font (14)); g.setColour (dim); g.drawFittedText (I < -70 ? "Press play to measure" : std::abs (I - target) < 1 ? "On target" : String (std::abs (I - target), 1) + " dB " + (I > target ? "over" : "under") + " target", f.removeFromTop (22).toNearestInt(), Justification::left, 1, 0.8f); f.removeFromTop (6);
    const float tp = proc.truePeak; const std::pair<const char*, String> lines[] { { "Last 3 seconds", num (proc.shortTerm) }, { "Right now", num (proc.momentary) }, { "Highest peak", tp < -100 ? String ("--") : String (tp, 1) + " dBTP" } }; const float rowH = jmin (34.0f, f.getHeight() / 3);
    for (auto& [n, v] : lines) { auto w = f.removeFromTop (rowH); g.setColour (wire); g.fillRect (w.getX(), w.getY(), w.getWidth(), 1.0f); g.setColour (dim); g.setFont (font (14)); g.drawText (n, w, Justification::centredLeft); const bool hot = String (n).startsWith ("Highest") && tp > proc.value ("lim_ceil") + 0.3f && tp > -1.0f; g.setColour (hot ? Colour (0xffff4a3a) : text); g.setFont (font (16, true)); g.drawText (v, w, Justification::centredRight); }
}
void MasterPage::mouseMove (const MouseEvent& e) { hover = -1; for (int i = 0; i < 4; ++i) if (stage[(size_t) i].contains (e.position)) hover = i; setMouseCursor (hover >= 0 ? MouseCursor::PointingHandCursor : graph.contains (e.position) ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor); }
void MasterPage::mouseDown (const MouseEvent& e)
{
    for (int i = 0; i < 4; ++i) if (stage[(size_t) i].contains (e.position)) { if (e.getNumberOfClicks() > 1 && i < 3 && onVisit) { proc.setValue (Processor::sectionId (i), 1); onVisit (i); return; } proc.mark(); proc.setValue (Processor::sectionId (i), proc.sectionOn (i) ? 0.0f : 1.0f); return; }
    if (graph.contains (e.position)) { dragging = true; proc.mark(); proc.state.getParameter ("target")->beginChangeGesture(); mouseDrag (e); }
}
void MasterPage::mouseDrag (const MouseEvent& e) { if (dragging) proc.setValue ("target", std::round (jmap (jlimit (graph.getY(), graph.getBottom(), e.position.y), graph.getBottom() - 4, graph.getY() + 6, -36.0f, 0.0f) * 2) / 2); }
void MasterPage::mouseUp (const MouseEvent&) { if (dragging) proc.state.getParameter ("target")->endChangeGesture(); dragging = false; }
Rect MasterPage::spot (int s) const { return s == 1 ? stage[0].getUnion (stage[3]) : s == 3 ? getLocalBounds().removeFromBottom (104).toFloat() : Rect(); }
}
