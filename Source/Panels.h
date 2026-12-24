#pragma once
#include "Scope.h"

namespace qbot
{
// A knob is a robot eye in its socket. Drag up or down, double-click to type a value.
class Knob : public juce::Component, public juce::SettableTooltipClient
{
public:
    using Format = std::function<juce::String (float)>;
    Knob (Processor& p, juce::String label, juce::RangedAudioParameter* param, Format f, const juce::String& tip);
    void setParam (juce::RangedAudioParameter* p) { param = p; repaint(); }
    void setLabel (const juce::String& s) { label = s; setTitle (s); repaint(); }
    juce::Colour own; Format format;
    std::function<void()> onTouch;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void tick() { if (param != nullptr && param->getValue() != shown) { shown = param->getValue(); repaint(); } }
private:
    void typed (const juce::String&);
    Processor& proc; juce::String label; juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::TextEditor> entry; float at = 0, shown = -1; bool over = false, dragging = false; juce::uint32 lastWheel = 0; juce::Point<float> last;
};

// The big robot. It reacts to the sound and blinks.
class BotView : public juce::Component
{
public:
    explicit BotView (Processor& p) : proc (p) { setTitle ("Qbot"); setInterceptsMouseClicks (false, false); }
    void tick (const look::Face& fromSound);
    void paint (juce::Graphics&) override;
    look::Face face;
private:
    Processor& proc; int count = 0;
};

// Four small heads: the section switcher.
class Switcher : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Switcher (Processor& p) : proc (p) { setTitle ("Sections"); setTooltip ("Switch between the four robots. A lit robot is working on your sound."); }
    std::function<void (int)> onPick;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (onPick && contains (e.getPosition())) onPick (juce::jlimit (0, 3, e.x * 4 / getWidth())); }
    void mouseMove (const juce::MouseEvent& e) override { hover = e.x * 4 / getWidth(); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
private:
    Processor& proc; int hover = -1;
};

class PresetPanel : public juce::Component
{
public:
    explicit PresetPanel (Processor&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();                                    // after a page change
    void reveal();                                     // scroll to the loaded preset
    std::function<void (int)> onLoad;
    bool stacking() const { return stack.getToggleState(); }
private:
    struct List : juce::Component
    {
        explicit List (PresetPanel& o) : owner (o) {}
        void paint (juce::Graphics&) override; void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        void mouseUp (const juce::MouseEvent&) override;
        PresetPanel& owner; int hover = -1;
    };
    struct Row { int y, h, preset; juce::String title; };
    void build();
    Processor& proc; List list; juce::Viewport view; std::vector<Row> rows;
    HexButton sound { "Sounds 30" }, master { "Mastering 30" }, stack { "Add on top" }; juce::TextEditor search; int bank = EqSounds;
    friend struct List;
};

// The robot explains: one step at a time, most of them hands-on.
class Lesson : public juce::Component
{
public:
    Lesson (Processor&, Display&);
    ~Lesson() override { stop(); }
    void start(); void stop();
    void tick();
    void resized() override; void paint (juce::Graphics&) override;
    std::function<void()> onEnd; std::function<void (int)> onPage;
    int spotlight() const { return running ? steps()[(size_t) at].spot : 0; }
    bool running = false;
    struct Step { const char *title, *body; int spot; std::function<bool (Lesson&)> done; };
private:
    const std::vector<Step>& steps() const;
    void go (int);
    Processor& proc; Display& display; int at = 0, page = 0; bool passed = false; Processor::Snapshot saved; std::array<Band, numBands> base; bool baseCompare = false;
    HexButton back { "Back" }, next { "Next" }, sound { "Play practice sound" };
};

// Ask Qbot: listens, then lists what it heard with a fix for each.
class AskPanel : public juce::Component
{
public:
    AskPanel (Processor&, Display&);
    void start(); void tick();
    void resized() override; void paint (juce::Graphics&) override;
    std::function<void()> onFix;
    std::vector<Finding> found;
private:
    void apply (size_t);
    Processor& proc; Display& display; Ask ask; Spectrum spec; juce::uint32 lastPos = 0; double heard = 0; juce::uint32 began = 0; enum { Idle, Listening, Done, Silent } mode = Idle;
    HexButton again { "Listen" }, all { "Fix all" }; std::array<HexButton, 4> fix { HexButton { "Fix" }, HexButton { "Fix" }, HexButton { "Fix" }, HexButton { "Fix" } };
    std::array<bool, 4> fixed {};
};

namespace look { void thumb (Graphics&, Rect, const Preset&); void paragraph (Graphics&, const juce::String&, Rect, float size, Colour); float paragraphHeight (const juce::String&, float width, float size); }
}
