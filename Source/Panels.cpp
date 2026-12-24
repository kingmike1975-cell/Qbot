#include "Panels.h"

namespace qbot
{
using namespace juce;
using namespace look;

// ------------------------------------------------------------------ text helpers
static TextLayout layoutFor (const String& s, float width, float size, Colour c)
{
    AttributedString a; a.append (s, font (size), c); a.setLineSpacing (size * 0.32f); a.setWordWrap (AttributedString::byWord);
    TextLayout t; t.createLayout (a, width); return t;
}
void look::paragraph (Graphics& g, const String& s, Rect r, float size, Colour c) { layoutFor (s, r.getWidth(), size, c).draw (g, r); }
float look::paragraphHeight (const String& s, float width, float size) { return layoutFor (s, width, size, Colours::white).getHeight(); }

void look::thumb (Graphics& g, Rect r, const Preset& p)
{
    g.setColour (ground); g.fillPath (hex (r, 7)); g.setColour (wire); g.strokePath (hex (r, 7), PathStrokeType (1.0f));
    const auto in = r.reduced (8, 3);
    if (p.bank == EqSounds || p.bank == MasterBank || p.bank == EqMastering)
    {
        drawCurve (g, in, p.bands, p.bank == EqSounds ? 10.0f : 4.0f, 1.3f);
        if (p.bank == MasterBank) for (int i = 0; i < 3; ++i) { g.setColour (theme (i).line); g.fillPath (ngon ({ in.getX() + 4 + (float) i * 9, in.getBottom() - 3 }, 3, 8)); }
    }
    else if (p.bank == CompBank)
    {
        auto s = p.comp; s.threshold = -24; Path q;
        for (int i = 0; i <= 30; ++i) { const float l = -48 + (float) i * 1.6f, o = l - (float) Compressor::reduction (l, s); const Point<float> pt (jmap (l, -48.f, 0.f, in.getX(), in.getRight()), jmap (o, -48.f, 0.f, in.getBottom(), in.getY())); if (i == 0) q.startNewSubPath (pt); else q.lineTo (pt); }
        g.setColour (line); g.strokePath (q, PathStrokeType (1.6f));
    }
    else
    {
        const float v[] { p.glue.drive / 40, std::abs (p.glue.width - 100) / 30 + p.glue.airWidth / 5 + p.glue.monoBelow / 400, p.glue.room / 12 };
        for (int i = 0; i < 3; ++i) { const float w = in.getWidth() / 3 - 4, h = jlimit (0.06f, 1.0f, v[i]) * in.getHeight(); g.setColour (i == 1 ? eye : line); g.fillRect (in.getX() + (float) i * (w + 5), in.getBottom() - h, w, h); }
    }
}

// ------------------------------------------------------------------ knob
Knob::Knob (Processor& p, String l, RangedAudioParameter* pr, Format f, const String& tip) : format (std::move (f)), proc (p), label (std::move (l)), param (pr)
{
    setTitle (label); setTooltip (tip); setMouseCursor (MouseCursor::UpDownResizeCursor);
}

void Knob::paint (Graphics& g)
{
    use (*this); if (param == nullptr) return;
    const auto col = own.isTransparent() ? line : own; const float v = param->getValue(), def = param->getDefaultValue(), a = isEnabled() ? 1.0f : 0.3f;
    auto r = getLocalBounds().toFloat(); const auto top = r.removeFromTop (17), low = r.removeFromBottom (18); const float R = jmin (r.getWidth(), r.getHeight()) * 0.5f - 4; const auto c = r.getCentre();
    g.setFont (font (13.5f)); g.setColour (dim.withMultipliedAlpha (a)); g.drawFittedText (label, top.toNearestInt(), Justification::centred, 1, 0.75f);
    g.setColour (ground); g.fillPath (ngon (c, R, 14, 0.2244f)); g.setColour (wire.withMultipliedAlpha (a)); g.strokePath (ngon (c, R, 14, 0.2244f), PathStrokeType (1.4f));
    const float from = -2.4f, to = 2.4f, ang = from + (to - from) * v, zero = param->convertFrom0to1 (0) < 0 && param->convertFrom0to1 (1) > 0 ? param->convertTo0to1 (0) : param->convertFrom0to1 (0) < 0 && param->convertFrom0to1 (1) <= 0 ? 1.0f : 0.0f;
    ignoreUnused (def); const float z = from + (to - from) * zero; Path arc; arc.addCentredArc (c.x, c.y, R, R, 0, jmin (z, ang), jmax (z, ang), true); glow (g, arc, col.withMultipliedAlpha (a), 2.6f, over || dragging ? 1.0f : 0.5f);
    drawEye (g, c, R * 0.52f, col.withMultipliedAlpha (a), over || dragging ? 0.8f : 0.25f, ang - MathConstants<float>::halfPi);
    if (entry == nullptr) { g.setColour (text.withMultipliedAlpha (a)); g.setFont (font (14.5f, true)); g.drawFittedText (format (param->convertFrom0to1 (v)), low.toNearestInt(), Justification::centred, 1, 0.8f); }
}

void Knob::mouseDown (const MouseEvent& e) { if (param == nullptr || ! isEnabled()) return; proc.mark(); at = param->getValue(); last = e.position; dragging = true; param->beginChangeGesture(); if (onTouch) onTouch(); }
void Knob::mouseDrag (const MouseEvent& e)
{
    if (! dragging) return; const auto d = e.position - last; last = e.position;
    at = jlimit (0.0f, 1.0f, at + (d.x - d.y) / (e.mods.isShiftDown() || e.mods.isCommandDown() ? 1000.0f : 190.0f)); param->setValueNotifyingHost (at); repaint();
}
void Knob::mouseUp (const MouseEvent&) { if (dragging) { param->endChangeGesture(); dragging = false; repaint(); } }
void Knob::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    if (param == nullptr || ! isEnabled()) return; const auto t = Time::getMillisecondCounter(); if (t - lastWheel > 600) proc.mark(); lastWheel = t;
    param->setValueNotifyingHost (jlimit (0.0f, 1.0f, param->getValue() + (w.isReversed ? -1 : 1) * (w.deltaY + w.deltaX) * 0.12f)); if (onTouch) onTouch();
}
void Knob::mouseDoubleClick (const MouseEvent&)
{
    if (param == nullptr || ! isEnabled()) return;
    entry = std::make_unique<TextEditor>(); addAndMakeVisible (*entry); entry->setBounds (getLocalBounds().removeFromBottom (24)); entry->setFont (font (14.5f)); entry->setJustification (Justification::centred);
    entry->setText (format (param->convertFrom0to1 (param->getValue())), false); entry->selectAll(); entry->grabKeyboardFocus();
    entry->onReturnKey = [this] { typed (entry->getText()); }; entry->onEscapeKey = [this] { typed ({}); }; entry->onFocusLost = [this] { typed (entry != nullptr ? entry->getText() : String()); };
}
void Knob::typed (const String& s)
{
    if (entry == nullptr) return;
    auto e = std::shared_ptr<TextEditor> (std::move (entry)); e->onFocusLost = nullptr; MessageManager::callAsync ([e] {});
    const auto t = s.trim().toLowerCase();
    if (t.containsAnyOf ("0123456789")) { float v = t.retainCharacters ("-.0123456789").getFloatValue(); if (t.contains ("k")) v *= 1000; proc.mark(); param->beginChangeGesture(); param->setValueNotifyingHost (jlimit (0.0f, 1.0f, param->convertTo0to1 (v))); param->endChangeGesture(); if (onTouch) onTouch(); }
    repaint();
}

// ------------------------------------------------------------------ robot
void BotView::tick (const Face& f)
{
    face.eyes = f.eyes; face.mouth = f.mouth; face.flare = f.flare;
    if (proc.page == CompPageId) { const float r = jlimit (0.0f, 1.0f, proc.compRed.load() / 6); face.eyes = { r, r, r }; face.flare = 0; }
    if (proc.page == MasterPageId) { face.flare = 0; for (int i = 0; i < 3; ++i) face.eyes[(size_t) i] = proc.sectionOn (i) ? 0.35f + 0.65f * f.eyes[(size_t) i] : 0.0f; }
    ++count; const int c = count % 170; face.blink = c < 4 || (count % 510 > 176 && count % 510 < 180);
    repaint();
}
void BotView::paint (Graphics& g) { use (*this); drawBot (g, getLocalBounds().toFloat().reduced (8), face, theme (current), 1.6f); }

void Switcher::paint (Graphics& g)
{
    use (*this); const int now = current; const float w = (float) getWidth() / 4;
    for (int i = 0; i < 4; ++i)
    {
        const auto& t = theme (i); auto r = Rect ((float) i * w, 0, w, (float) getHeight()).reduced (2); const auto box = poly ({ { r.getX() + 8, r.getY() }, { r.getRight() - 8, r.getY() }, { r.getRight(), r.getY() + 8 }, { r.getRight(), r.getBottom() }, { r.getX(), r.getBottom() }, { r.getX(), r.getY() + 8 } });
        const bool on = i < 3 ? proc.sectionOn (i) : proc.sectionOn (3), here = i == now;
        g.setColour (t.line.withAlpha (here ? 0.24f : i == hover ? 0.14f : 0.05f)); g.fillPath (box); g.setColour (t.line.withAlpha (here ? 1.0f : 0.4f)); g.strokePath (box, PathStrokeType (here ? 1.8f : 1.0f));
        Face f; const float p = on ? 0.8f : 0.0f; f.eyes = { p, p, p };
        if (i == 3) for (int k = 0; k < 3; ++k) f.eyes[(size_t) k] = proc.sectionOn (k) ? 0.8f : 0.0f;
        const auto name = r.removeFromBottom (18); Graphics::ScopedSaveState s (g); if (! on && ! here) g.setOpacity (0.6f);
        drawBot (g, r.reduced (4, 4), f, t, 0.9f);
        g.setColour (here ? Colours::white : t.text.withAlpha (0.8f)); g.setFont (font (13.5f, here)); g.drawText (t.name, name, Justification::centred);
    }
    use (now);
}

// ------------------------------------------------------------------ presets
PresetPanel::PresetPanel (Processor& p) : proc (p), list (*this)
{
    addAndMakeVisible (view); view.setViewedComponent (&list, false); view.setScrollBarsShown (true, false); view.setScrollBarThickness (9);
    for (auto* b : { &sound, &master }) { addAndMakeVisible (b); b->setClickingTogglesState (false); }
    sound.onClick = [this] { bank = EqSounds; refresh(); }; master.onClick = [this] { bank = EqMastering; refresh(); };
    addAndMakeVisible (stack); stack.setClickingTogglesState (true); stack.setTooltip ("On: a preset joins the bands you already have. Off: it replaces them.");
    addAndMakeVisible (search); search.setFont (font (14.5f)); search.setJustification (Justification::centredLeft); search.setIndents (8, 0); search.setTextToShowWhenEmpty ("Search presets", theme (0).dim); search.onTextChange = [this] { build(); }; search.setTitle ("Search presets");
    search.onEscapeKey = [this] { search.clear(); build(); };
    if (const int c = proc.currentPreset[0]; c >= 0) bank = presets()[(size_t) c].bank;
}

void PresetPanel::refresh()
{
    const bool eq = proc.page == EqPageId; sound.setVisible (eq); master.setVisible (eq); stack.setVisible (eq);
    sound.setToggleState (bank == EqSounds, dontSendNotification); master.setToggleState (bank == EqMastering, dontSendNotification);
    use (proc.page); search.setTextToShowWhenEmpty ("Search presets", dim); search.applyColourToAllText (look::text); resized(); build(); view.setViewPosition (0, 0);
}

void PresetPanel::build()
{
    rows.clear(); const int want = proc.page == EqPageId ? bank : proc.page == CompPageId ? CompBank : proc.page == GluePageId ? GlueBank : MasterBank; const auto q = search.getText().trim();
    int y = 0; String group; const float width = (float) jmax (100, view.getWidth() - 12);
    for (int i = 0; i < (int) presets().size(); ++i)
    {
        const auto& p = presets()[(size_t) i]; const bool eqSearch = q.isNotEmpty() && proc.page == EqPageId && (p.bank == EqSounds || p.bank == EqMastering);
        if (p.bank != want && ! eqSearch) continue;
        if (q.isNotEmpty() && ! (String (p.name) + " " + p.note + " " + p.group).containsIgnoreCase (q)) continue;
        if (group != p.group) { group = p.group; rows.push_back ({ y, 30, -1, group }); y += 30; }
        const int h = jmax (46, 27 + (int) std::ceil (paragraphHeight (p.note, width - 76, 13.0f)) + 6); rows.push_back ({ y, h, i, {} }); y += h;
    }
    list.setSize ((int) width, jmax (y, 60)); list.repaint();
}

void PresetPanel::reveal() { const int c = proc.currentPreset[(size_t) proc.page]; if (c < 0) return; if (proc.page == EqPageId && presets()[(size_t) c].bank != bank) { bank = presets()[(size_t) c].bank; refresh(); } for (auto& r : rows) if (r.preset == c && (r.y < view.getViewPositionY() || r.y + r.h > view.getViewPositionY() + view.getHeight())) view.setViewPosition (0, r.y - view.getHeight() / 3); list.repaint(); }
void PresetPanel::paint (Graphics&) {}
void PresetPanel::resized()
{
    auto r = getLocalBounds();
    if (proc.page == EqPageId) { auto t = r.removeFromTop (34); sound.setBounds (t.removeFromLeft (t.getWidth() * 44 / 100)); master.setBounds (t); r.removeFromTop (4); auto b = r.removeFromBottom (34); r.removeFromBottom (4); stack.setBounds (b); }
    search.setBounds (r.removeFromTop (30).reduced (2, 0)); r.removeFromTop (6); view.setBounds (r); build();
}

void PresetPanel::List::mouseMove (const MouseEvent& e) { int h = -1; for (auto& r : owner.rows) if (r.preset >= 0 && e.y >= r.y && e.y < r.y + r.h) h = r.preset; if (h != hover) { hover = h; repaint(); } setMouseCursor (h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); }
void PresetPanel::List::mouseUp (const MouseEvent& e) { if (e.getDistanceFromDragStart() > 6) return; for (auto& r : owner.rows) if (r.preset >= 0 && e.y >= r.y && e.y < r.y + r.h && owner.onLoad) owner.onLoad (r.preset); repaint(); }
void PresetPanel::List::paint (Graphics& g)
{
    use (*this); const auto clip = g.getClipBounds();
    if (owner.rows.empty()) { g.setColour (dim); g.setFont (font (14)); g.drawText ("Nothing matches that", getLocalBounds(), Justification::centred); return; }
    for (auto& r : owner.rows)
    {
        if (r.y + r.h < clip.getY() || r.y > clip.getBottom()) continue; auto b = Rect (0, (float) r.y, (float) getWidth(), (float) r.h);
        if (r.preset < 0) { g.setColour (line); g.setFont (font (15, true)); g.drawText (r.title, b.withTrimmedLeft (4).withTrimmedBottom (3), Justification::bottomLeft); continue; }
        const auto& p = presets()[(size_t) r.preset]; const bool on = owner.proc.currentPreset[(size_t) owner.proc.page] == r.preset;
        if (on || hover == r.preset) { g.setColour (line.withAlpha (on ? 0.26f : 0.12f)); g.fillRect (b.reduced (0, 1)); }
        thumb (g, Rect (4, b.getY() + 7, 58, 28), p);
        g.setColour (on ? Colours::white : look::text); g.setFont (font (14.5f, on)); g.drawFittedText (p.name, Rectangle<int> (70, r.y + 5, getWidth() - 74, 18), Justification::left, 1, 0.8f);
        paragraph (g, p.note, Rect (70, b.getY() + 25, b.getWidth() - 76, b.getHeight() - 26), 13, dim);
    }
}

// ------------------------------------------------------------------ lesson
#if JUCE_MAC
 #define QBOT_ALT "Option"
#else
 #define QBOT_ALT "Alt"
#endif

const std::vector<Lesson::Step>& Lesson::steps() const
{
    using L = Lesson&; auto now = [] (Processor& p, int i) { return p.band (i); };
    static const std::vector<Step> eq {
        { "Meet the screen", "An EQ turns parts of a sound up or down. Low notes sit on the left of my face, high ones on the right. The dim line is your sound going in. The bright shape is what comes out. My mouth shows the same thing as a wave.\n\nNo music playing? Use my practice sound.", 1, nullptr },
        { "Make a band", "A band is one spot you want to change. Double-click anywhere on the screen to make one.\n\nEach band gets its own colour.", 1, [now] (L l) { for (int i = 0; i < numBands; ++i) if (now (l.proc, i).used) return true; return false; } },
        { "Frequency: where", "Drag the dot left and right. This picks which part of the sound you are touching. Listen to how the character moves.", 1, [now] (L l) { for (int i = 0; i < numBands; ++i) if (now (l.proc, i).used && std::abs (std::log2 (now (l.proc, i).freq / l.base[(size_t) i].freq)) > 1) return true; return false; } },
        { "Gain: how much", "Drag the dot up to boost and down to cut. Zero is the middle line.\n\nTry at least 6 dB so you hear it. In real life 2 or 3 is often plenty.", 1, [now] (L l) { for (int i = 0; i < numBands; ++i) if (now (l.proc, i).used && std::abs (now (l.proc, i).gain) >= 6) return true; return false; } },
        { "Q: how wide", "Hold Shift and drag the dot. Up makes it narrow, for one bad note. Down makes it wide, for a gentle change in tone.\n\nThe scroll wheel does it too.", 1, [now] (L l) { for (int i = 0; i < numBands; ++i) if (now (l.proc, i).used && std::abs (std::log2 (now (l.proc, i).q / l.base[(size_t) i].q)) > 1) return true; return false; } },
        { "Cuts and shelves", "A low cut removes everything below a point. That is how you zap rumble. A shelf raises or lowers everything past a point.\n\nDrag the Low cut shape from the row at the top onto the screen.", 2, [now] (L l) { for (int i = 0; i < numBands; ++i) if (now (l.proc, i).used && now (l.proc, i).type == LowCut) return true; return false; } },
        { "Grab a range", "Hold Shift and drag across an empty stretch of the screen. You now hold everything between two points. Drag up or down to move it all together, or pull the edges.", 1, [now] (L l) { for (int i = 0; i < numBands; ++i) if (now (l.proc, i).used && now (l.proc, i).type == Range) return true; return false; } },
        { "Hunt the whistle", "My practice sound hides a whistle in the Harsh area. Make a band there and boost it. Narrow it with Shift. Hold " QBOT_ALT " while you drag to hear only that spot.\n\nWhen the whistle is loudest, pull the dot down 6 dB or more.", 1, [now] (L l) { for (int i = 0; i < numBands; ++i) { auto b = now (l.proc, i); if (b.used && b.type == Bell && b.freq > 2350 && b.freq < 3100 && b.gain <= -6) return true; } return false; } },
        { "Only when needed", "Some problems come and go, like sharp esses. Turn on \"Only when needed\" under the screen and the band rests until its area sticks out. The ring around the dot fills as it wakes up.", 3, [now] (L l) { for (int i = 0; i < numBands; ++i) if (now (l.proc, i).used && now (l.proc, i).dynamic) return true; return false; } },
        { "Check yourself", "Press \"Hear original\". I match the volume first, because louder always seems better.\n\nIf you prefer the original, undo and use less.", 4, [] (L l) { return l.proc.compare.load() != l.baseCompare; } },
        { "You are ready", "Start with a preset that names your problem, then drag its dots to fit your sound. Or press Ask Qbot and I will listen for you.\n\nCutting usually beats boosting. Your own settings come back when you finish.", 0, nullptr } };
    static const std::vector<Step> cp {
        { "What I do", "A compressor turns loud moments down so everything sits closer together. The bright shape is your level. The blue drips from the top show how far I am pulling it down.", 1, nullptr },
        { "Threshold", "Drag the line on the screen. Anything above it gets turned down. For mastering, aim for 1 to 2 dB of blue on the loud parts.", 1, nullptr },
        { "Ratio", "Hold Shift and drag. 2:1 means 2 dB over the line comes out as 1. Mastering lives between 1.5 and 3.", 1, nullptr },
        { "Attack and release", "Attack is how fast I grab. Slower lets drum hits through. Release is how fast I let go. Auto adjusts itself to the music and is a safe start.", 3, nullptr },
        { "Match it", "Compression lowers the level. Press Match volume to bring it back, then use Hear original to judge fairly.", 3, nullptr } };
    static const std::vector<Step> gl {
        { "Warmth", "Drive adds soft saturation, the kind tape and tubes add. Colour leans it from hard and edgy to round and full. Drag in the first picture.", 1, nullptr },
        { "Stereo", "The middle picture shows your sound as a cloud. Tall means centred, wide means spread out. Mono below keeps the bass in the middle. If the meter goes left of zero, parts will vanish in mono.", 1, nullptr },
        { "Room", "A very short reverb that puts separate tracks in one place. Bring it up until you notice it, then back off by half. The lows stay out of it.", 1, nullptr } };
    static const std::vector<Step> ms {
        { "The whole chain", "EQ, then compressor, then glue, then the limiter. My three eyes show which robots are working. Click a head in the chain to switch it on or off.", 1, nullptr },
        { "Pick a chain", "The presets here set all the robots at once. Choose one near your style, then visit each robot to adjust it.", 0, nullptr },
        { "Loudness", "LUFS is how loud people feel a track is. Streaming services play most music near -14. Louder masters get turned down, so do not chase numbers.", 1, nullptr },
        { "Push and ceiling", "Push raises the level into the limiter, which stops anything passing the ceiling. Play the loudest part and press Hit target. If the red drips stay past 3 dB or so, back off.", 3, nullptr } };
    return page == EqPageId ? eq : page == CompPageId ? cp : page == GluePageId ? gl : ms;
}

Lesson::Lesson (Processor& p, Display& d) : proc (p), display (d)
{
    for (auto* b : { &back, &next, &sound }) addAndMakeVisible (b);
    back.onClick = [this] { go (at - 1); }; next.onClick = [this] { if (at + 1 >= (int) steps().size()) { stop(); if (onEnd) onEnd(); } else go (at + 1); };
    sound.setClickingTogglesState (true); sound.onClick = [this] { proc.demo = sound.getToggleState(); };
    sound.setTooltip ("Replaces your track with a short built-in loop until the lesson ends.");
}
void Lesson::start() { if (running) return; page = proc.page; saved = proc.snapshot(); running = true; if (page == EqPageId) { proc.setValue ("eq_on", 1); for (int i = 0; i < numBands; ++i) proc.setField (i, Processor::Used, 0); proc.setValue ("amount", 100); display.select (-1); } go (0); }
void Lesson::stop()
{
    if (! running) return; running = false; proc.demo = false; proc.compare = false; sound.setToggleState (false, dontSendNotification);
    if (page == EqPageId) proc.restore (saved);         // the exercise bands go, the user's settings return
    display.select (-1);
}
void Lesson::go (int i) { at = jlimit (0, (int) steps().size() - 1, i); passed = false; for (int k = 0; k < numBands; ++k) base[(size_t) k] = proc.band (k); baseCompare = proc.compare; back.setEnabled (at > 0); next.setButtonText (at + 1 == (int) steps().size() ? "Finish" : "Next"); repaint(); }
void Lesson::tick()
{
    if (! running) return; const auto& s = steps()[(size_t) at];
    for (int k = 0; k < numBands; ++k) if (auto b = proc.band (k); b.used && ! base[(size_t) k].used) base[(size_t) k] = b;       // measure a new band from where it began
    if (s.done && ! passed && s.done (*this)) { passed = true; repaint(); }
    if (next.strong != (passed || ! s.done)) { next.strong = passed || ! s.done; next.repaint(); }
}
void Lesson::resized() { auto r = getLocalBounds().reduced (4); auto b = r.removeFromBottom (36); back.setBounds (b.removeFromLeft (b.getWidth() / 2)); next.setBounds (b); r.removeFromBottom (4); sound.setBounds (r.removeFromBottom (36)); }
void Lesson::paint (Graphics& g)
{
    use (*this); if (! running) return; const auto& s = steps()[(size_t) at]; auto r = getLocalBounds().toFloat().reduced (8, 6);
    auto dots = r.removeFromTop (14); for (size_t i = 0; i < steps().size(); ++i) { g.setColour ((int) i <= at ? line : wire); g.fillPath (ngon ({ dots.getX() + 5 + (float) i * 16, dots.getCentreY() }, (int) i == at ? 5.5f : 3.5f, 8)); }
    r.removeFromTop (8); g.setColour (Colours::white); g.setFont (font (18, true)); g.drawText (s.title, r.removeFromTop (24), Justification::left); r.removeFromTop (4);
    const float h = paragraphHeight (s.body, r.getWidth(), 15); paragraph (g, s.body, r.withHeight (h + 4), 15, text);
    if (passed) { auto b = r.withTrimmedTop (h + 14).withHeight (26); g.setColour (line.withAlpha (0.3f)); g.fillPath (hex (b.withWidth (150), 9)); g.setColour (Colours::white); g.setFont (font (15, true)); g.drawText ("You got it", b.withWidth (150), Justification::centred); }
}

// ------------------------------------------------------------------ ask
AskPanel::AskPanel (Processor& p, Display& d) : proc (p), display (d)
{
    addAndMakeVisible (again); addAndMakeVisible (all); again.onClick = [this] { start(); };
    all.onClick = [this] { proc.mark(); for (size_t i = 0; i < found.size(); ++i) if (! fixed[i]) apply (i); };
    for (size_t i = 0; i < 4; ++i) { addAndMakeVisible (fix[i]); fix[i].onClick = [this, i] { proc.mark(); apply (i); }; }
}
void AskPanel::apply (size_t i)
{
    if (i >= found.size() || fixed[i]) return; proc.setValue ("eq_on", 1);
    const int b = proc.addBand (found[i].fix); if (b < 0) return; fixed[i] = true; display.select (b); if (onFix) onFix(); resized(); repaint();
}
void AskPanel::start() { ask.start (proc.rate()); found.clear(); fixed = {}; heard = 0; mode = Listening; began = Time::getMillisecondCounter(); lastPos = proc.before.position(); resized(); repaint(); }
void AskPanel::tick()
{
    if (mode != Listening) return; const auto pos = proc.before.position();
    // It listens to the sound after the bands you already have, so it never suggests the same fix twice.
    if (pos - lastPos >= (juce::uint32) Spectrum::n / 2) { lastPos = pos; if (ask.addFrame (spec.analyse (proc.after, pos).data())) heard = ask.numFrames() * Spectrum::n * 0.5 / proc.rate(); }
    if (heard >= 6) { found = ask.finish(); mode = Done; resized(); }
    else if (heard < 0.1 && Time::getMillisecondCounter() - began > 6000) { mode = Silent; resized(); }
    repaint();
}
void AskPanel::resized()
{
    auto r = getLocalBounds().reduced (4); auto b = r.removeFromBottom (36); again.setButtonText (mode == Idle ? "Listen" : "Listen again"); again.setVisible (mode != Listening); const bool many = mode == Done && found.size() > 1; all.setVisible (many);
    bool left = false; for (size_t i = 0; i < found.size(); ++i) left |= ! fixed[i]; all.setEnabled (left);
    if (many) { all.setBounds (b.removeFromRight (b.getWidth() / 2)); } again.setBounds (b);
    float y = 40; for (size_t i = 0; i < 4; ++i)
    {
        const bool on = mode == Done && i < found.size(); fix[i].setVisible (on); if (! on) continue;
        fix[i].setBounds (getWidth() - 74, (int) y - 4, 68, 30); fix[i].setButtonText (fixed[i] ? "Done" : "Fix"); fix[i].setEnabled (! fixed[i]); y += 26 + paragraphHeight (found[i].why, (float) getWidth() - 20, 13.5f) + 14;
    }
}
void AskPanel::paint (Graphics& g)
{
    use (*this); auto r = getLocalBounds().toFloat().reduced (8, 6); g.setColour (Colours::white); g.setFont (font (18, true)); auto head = r.removeFromTop (28);
    if (mode == Listening)
    {
        g.drawText ("Listening", head, Justification::left); const float p = (float) jlimit (0.0, 1.0, heard / 6); auto b = r.removeFromTop (22); g.setColour (wire); g.strokePath (hex (b, 8), PathStrokeType (1.2f));
        { Graphics::ScopedSaveState s (g); g.reduceClipRegion (hex (b, 8)); g.setColour (line.withAlpha (0.6f)); g.fillRect (b.withWidth (b.getWidth() * p)); }
        paragraph (g, "Play the busiest part of your track. I need about six seconds.", r.withTrimmedTop (12), 15, text); return;
    }
    if (mode == Idle) { g.drawText ("Ask Qbot", head, Justification::left); paragraph (g, "I listen to your track for six seconds, then point out trouble like mud, rumble or harsh mids, with a fix for each one.\n\nThese are suggestions. Your ears decide.", r, 15, text); return; }
    if (mode == Silent) { g.drawText ("I hear nothing", head, Justification::left); paragraph (g, "Press play in Cubase, then ask me again.", r, 15, text); return; }
    if (found.empty()) { g.drawText ("Sounds balanced", head, Justification::left); paragraph (g, "Nothing sticks out to me. If something still bothers you, make a band, boost it and sweep until you find it.", r, 15, text); return; }
    g.drawText ("Here is what I hear", head, Justification::left); float y = 40;
    for (auto& f : found)
    {
        g.setColour (line); g.setFont (font (15.5f, true)); g.drawText (f.name, Rect (8, y, 130, 20), Justification::left); g.setColour (text); g.setFont (font (14)); g.drawText (hz (f.fix.freq), Rect ((float) getWidth() - 172, y, 92, 20), Justification::right);
        const float h = paragraphHeight (f.why, (float) getWidth() - 20, 13.5f); paragraph (g, f.why, Rect (8, y + 26, (float) getWidth() - 20, h + 2), 13.5f, dim); y += 26 + h + 14;
    }
}
}
