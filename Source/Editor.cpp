#include "Editor.h"

namespace qbot
{
using namespace juce;
using namespace look;

Editor::Editor (Processor& p) : AudioProcessorEditor (p), proc (p), bot (p), switcher (p), presetPanel (p), eq (p), comp (p), glue (p), master (p), lesson (p, eq.display), ask (p, eq.display)
{
    page = proc.page; use (page); setLookAndFeel (&style); setOpaque (true); setWantsKeyboardFocus (true);
    for (auto* c : std::initializer_list<Component*> { &bot, &switcher, &presetPanel, &lesson, &ask, &eq, &comp, &glue, &master, &tabPresets, &tabLesson, &tabAsk, &power, &prev, &name, &next, &undo, &redo, &ab, &compare, &freeze, &viewMode }) addChildComponent (c);
    for (auto* c : std::initializer_list<Component*> { &bot, &switcher, &tabPresets, &tabLesson, &tabAsk, &power, &prev, &name, &next, &undo, &redo, &ab, &compare }) c->setVisible (true);
    switcher.onPick = [this] (int i) { show (i); }; master.onVisit = [this] (int i) { show (i); };
    presetPanel.onLoad = [this] (int i) { proc.loadPreset (i, page == EqPageId && presetPanel.stacking()); eq.display.select (-1); eq.display.fitScale(); };
    lesson.onEnd = [this] { showSide (0); }; ask.onFix = [this] { if (page != EqPageId) { page = EqPageId; show (0); showSide (2); } };
    tabPresets.onClick = [this] { showSide (0); }; tabLesson.onClick = [this] { showSide (1); }; tabAsk.onClick = [this] { showSide (2); ask.start(); };
    tabAsk.setTooltip ("Qbot listens for six seconds and points out problems."); compare.setTooltip ("The untouched sound at the same loudness, so the comparison is fair.");
    power.onClick = [this] { proc.mark(); const int s = page == MasterPageId ? 3 : page; proc.setValue (Processor::sectionId (s), proc.sectionOn (s) ? 0.0f : 1.0f); };
    name.onClick = [this] { showSide (0); presetPanel.reveal(); }; prev.onClick = [this] { nextPreset (-1); }; next.onClick = [this] { nextPreset (1); }; prev.setTitle ("Previous preset"); next.setTitle ("Next preset");
    undo.onClick = [this] { proc.undo(); }; redo.onClick = [this] { proc.redo(); }; ab.setTooltip ("Two complete settings to flip between."); ab.onClick = [this] { proc.switchAB(); };
    compare.onClick = [this] { proc.compare = ! proc.compare; }; freeze.onClick = [this] { eq.display.frozen = ! eq.display.frozen; }; freeze.setTooltip ("Holds the picture still.");
    viewMode.setTooltip ("Spectrum, spectrum with oscilloscope, or oscilloscope only."); viewMode.onClick = [this] { eq.setView ((eq.view + 1) % 3); proc.state.state.setProperty ("view", eq.view, nullptr); };
    auto& st = proc.state.state; eq.setView (jlimit (0, 2, (int) st.getProperty ("view", 1)));
    setResizable (true, true); setResizeLimits (1180, 700, 2600, 1700); show (page); showSide (0);
    setSize (jlimit (1180, 2600, (int) st.getProperty ("w", 1280)), jlimit (700, 1700, (int) st.getProperty ("h", 820)));
    startTimerHz (40);
}
Editor::~Editor() { stopTimer(); lesson.stop(); proc.soloBand = -1; proc.compare = false; proc.monoCheck = false; setLookAndFeel (nullptr); }

void Editor::show (int i)
{
    if (lesson.running && i != page) { lesson.stop(); showSide (0); }
    page = proc.page = i; use (i); style.apply (i); for (int k = 0; k < numPages; ++k) view (k).setVisible (k == i); freeze.setVisible (i == EqPageId); viewMode.setVisible (i == EqPageId); presetPanel.refresh(); sendLookAndFeelChange(); resized(); repaint();
}
void Editor::showSide (int w)
{
    if (which == 1 && w != 1) lesson.stop(); which = w; presetPanel.setVisible (w == 0); lesson.setVisible (w == 1); ask.setVisible (w == 2); if (w == 1) lesson.start(); if (w != 0) eq.display.fitScale();
    tabPresets.setToggleState (w == 0, dontSendNotification); tabLesson.setToggleState (w == 1, dontSendNotification); tabAsk.setToggleState (w == 2, dontSendNotification); repaint();
}
void Editor::nextPreset (int dir)
{
    const int c = proc.currentPreset[(size_t) page], n = (int) presets().size(); auto fits = [this, c] (int i) { const int b = presets()[(size_t) i].bank; return page == EqPageId ? (c >= 0 ? b == presets()[(size_t) c].bank : b == EqSounds) : b == (page == CompPageId ? CompBank : page == GluePageId ? GlueBank : MasterBank); };
    int i = c < 0 ? (dir > 0 ? -1 : n) : c; for (int k = 0; k < n; ++k) { i = (i + dir + n + (i + dir < 0 ? n : 0)) % n; if (fits (i)) break; } presetPanel.onLoad (i); presetPanel.reveal();
}
bool Editor::keyPressed (const KeyPress& k)
{
    if (k == KeyPress ('z', ModifierKeys::commandModifier, 0)) return proc.undo(); if (k == KeyPress ('z', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0)) return proc.redo();
    if (page == EqPageId && eq.display.selected >= 0 && (k == KeyPress::deleteKey || k == KeyPress::backspaceKey)) { eq.display.removeBand (eq.display.selected); return true; }
    return false;
}

void Editor::step()
{
    ++frame; if (page != proc.page) show (proc.page);
    const float now[] { proc.peakIn.exchange (0), proc.peakOut.exchange (0) }; for (size_t i = 0; i < 2; ++i) { const float d = jlimit (0.0f, 1.0f, jmap (Decibels::gainToDecibels (now[i]), -60.0f, 3.0f, 0.0f, 1.0f)); meter[i] = jmax (d, meter[i] - 0.02f); meter[i + 2] = jmax (d, meter[i + 2] - 0.004f); }
    level += (jlimit (0.0f, 1.0f, jmap (Decibels::gainToDecibels (now[1]), -42.0f, 0.0f, 0.0f, 1.0f)) - level) * 0.4f; eq.display.face.mouth = level;
    if (page != EqPageId) eq.display.tick();            // the robot keeps reacting on every page
    view (page).tick(); lesson.tick(); ask.tick(); if (frame % 2 == 0) bot.tick (eq.display.face); if (frame % 8 == 0) switcher.repaint();
    const int s = page == MasterPageId ? 3 : page; const char* names[] { "EQ", "Comp", "Glue", "Limiter" }; const bool on = proc.sectionOn (s); power.setButtonText (String (names[s]) + (on ? " on" : " off")); power.setToggleState (on, dontSendNotification);
    const int c = proc.currentPreset[(size_t) page]; name.setButtonText (c >= 0 ? presets()[(size_t) c].name : "Choose a preset"); undo.setEnabled (proc.canUndo()); redo.setEnabled (proc.canRedo()); ab.setButtonText (proc.isB() ? "B" : "A"); compare.setToggleState (proc.compare, dontSendNotification); freeze.setToggleState (eq.display.frozen, dontSendNotification); viewMode.setButtonText (eq.view == 0 ? "Spectrum" : eq.view == 1 ? "Both" : "Scope");
    repaint (main.getX() - 34, main.getY(), 30, main.getHeight()); repaint (main.getRight() + 4, main.getY(), 30, main.getHeight()); if (lesson.running) repaint (main.expanded (4));
}

void Editor::resized()
{
    auto r = getLocalBounds(); side = r.removeFromLeft (296).reduced (10, 8); auto s = side; bot.setBounds (s.removeFromTop (jlimit (150, 230, getHeight() * 27 / 100))); s.removeFromTop (4); switcher.setBounds (s.removeFromTop (82)); s.removeFromTop (8);
    auto t = s.removeFromTop (34); tabPresets.setBounds (t.removeFromLeft (t.getWidth() * 34 / 100)); tabLesson.setBounds (t.removeFromLeft (t.getWidth() * 47 / 100)); tabAsk.setBounds (t); s.removeFromTop (6); for (Component* c : { (Component*) &presetPanel, (Component*) &lesson, (Component*) &ask }) c->setBounds (s);
    auto h = r.removeFromTop (52).reduced (46, 0).withTrimmedTop (10).withTrimmedBottom (6); auto put = [&] (HexButton& b, int w) { b.setBounds (h.removeFromLeft (w).reduced (1, 0)); }; auto putR = [&] (HexButton& b, int w) { b.setBounds (h.removeFromRight (w).reduced (1, 0)); };
    const bool wide = h.getWidth() > 860; put (power, wide ? 100 : 88); h.removeFromLeft (6); putR (compare, 122); putR (ab, 40); putR (redo, 62); putR (undo, 62); if (page == EqPageId) { putR (freeze, wide ? 80 : 72); putR (viewMode, wide ? 96 : 88); } h.removeFromRight (6); put (prev, 36); auto n = h.removeFromLeft (jmax (60, h.getWidth() - 36)); name.setBounds (n.reduced (1, 0)); put (next, 36);
    r.removeFromTop (8); r.removeFromBottom (10); main = r.reduced (46, 0); for (int i = 0; i < numPages; ++i) view (i).setBounds (main);
    if (getWidth() > 100) { proc.state.state.setProperty ("w", getWidth(), nullptr); proc.state.state.setProperty ("h", getHeight(), nullptr); }
}

void Editor::paint (Graphics& g)
{
    use (page); g.fillAll (ground);
    // The window is the robot's head: brow above, ears with level meters, jaw below.
    const auto m = main.toFloat(); const float L = m.getX() - 6, R = m.getRight() + 6, l = L - 34, r = R + 34, T = m.getY() - 4, B = m.getBottom() - 108; auto ln = [&] (std::initializer_list<Point<float>> p) { glow (g, poly (p, false), line, 1.4f, 0.7f); };
    ln ({ { L, T }, { l, T - 26 }, { l + 36, 5 }, { r - 36, 5 }, { r, T - 26 }, { R, T } }); ln ({ { l, T - 26 }, { l + 3, B - 60 }, { l - 2, B + 34 }, { l + 26, B + 52 }, { l + 18, m.getBottom() } }); ln ({ { r, T - 26 }, { r - 3, B - 60 }, { r + 2, B + 34 }, { r - 26, B + 52 }, { r - 18, m.getBottom() } });
    for (int i = 0; i < 2; ++i)
    {
        const auto b = Rect (i == 0 ? l + 10 : r - 22, T + 22, 12, B - T - 92); const int n = (int) (b.getHeight() / 7);
        for (int k = 0; k < n; ++k) { const float v = (float) k / (float) n; const auto c = v > 0.952f ? Colour (0xffff4a3a) : v > 0.8f ? eye : line; g.setColour (c.withAlpha (v < meter[(size_t) i] ? 0.95f : 0.13f)); g.fillRect (b.getX(), b.getBottom() - (float) (k + 1) * 7 + 2, b.getWidth(), 5.0f); } const int pk = (int) (meter[(size_t) i + 2] * (float) n); if (pk > 0) { g.setColour (Colours::white.withAlpha (0.8f)); g.fillRect (b.getX(), b.getBottom() - (float) pk * 7, b.getWidth(), 1.6f); }
        g.setColour (dim); g.setFont (font (13)); g.drawText (i == 0 ? "In" : "Out", Rect (b.getCentreX() - 18, T + 4, 36, 15), Justification::centred);
    }
    g.setColour (wire.withAlpha (0.6f)); g.fillRect ((float) side.getRight() + 5, 12.0f, 1.0f, (float) getHeight() - 24);
}

void Editor::paintOverChildren (Graphics& g)
{
    if (! lesson.running) return; const int s = lesson.spotlight(); if (s == 0) return; use (page); auto r = s == 4 ? compare.getBounds().toFloat() : view (page).spot (s).translated ((float) main.getX(), (float) main.getY()); if (r.isEmpty()) return;
    const float pulse = 0.5f + 0.5f * std::sin ((float) frame * 0.12f); Path p; p.addRectangle (r.expanded (2)); glow (g, p, eye.withAlpha (0.45f + 0.55f * pulse), 2, pulse);
}
}
