#pragma once
#include "Panels.h"

namespace qbot
{
class PageView : public juce::Component
{
public:
    explicit PageView (Processor& p) : proc (p) {}
    virtual void tick() { for (auto& k : knobs) k->tick(); }
    virtual look::Rect spot (int) const { return {}; }       // where the lesson points
protected:
    Knob& knob (const char* label, const char* id, Knob::Format f, const char* tip, int section = -1);
    Processor& proc; std::vector<std::unique_ptr<Knob>> knobs;
};

// ---------------------------------------------------------------- EQ
class EqPage : public PageView
{
public:
    explicit EqPage (Processor&);
    void tick() override; void resized() override; void paint (juce::Graphics&) override; look::Rect spot (int) const override;
    void setView (int v) { view = v; resized(); } int view = 1;             // 0 spectrum, 1 both, 2 scope
    Display display; Scope scope;
private:
    struct Shape : HexButton
    {
        Shape (EqPage& p, int t); void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; EqPage& page; int type; bool pulling = false;
    };
    void showBand();
    std::vector<std::unique_ptr<Shape>> shapes; juce::Rectangle<int> row, chin;
    std::unique_ptr<Knob> freq, gain, q, amount, output, trigger;
    HexButton shape { "Bell" }, channel { "Stereo" }, slope { "24 dB/oct" }, power { "On" }, listen { "Listen" }, dynamic { "Only when needed" }, remove { "Remove" }, match { "Match" };
    int shownFor = -2; Band shownBand;
};

// ---------------------------------------------------------------- compressor
class CompPage : public PageView
{
public:
    explicit CompPage (Processor&);
    void tick() override; void resized() override; void paint (juce::Graphics&) override; look::Rect spot (int) const override;
    void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override;
private:
    float yOf (float db) const { return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, screen.getBottom() - 2, screen.getY() + 6); }
    look::Rect screen, curve; juce::Point<float> last; double thr = 0, ratio = 0; bool dragging = false; float slowRed = 0;
    HexButton autoRel { "Auto release" }, match { "Match volume" };
};

// ---------------------------------------------------------------- glue
class GluePage : public PageView
{
public:
    explicit GluePage (Processor&);
    void tick() override; void resized() override; void paint (juce::Graphics&) override; look::Rect spot (int) const override;
    void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override;
private:
    std::array<look::Rect, 3> box; int drag = -1; juce::Point<float> last; double a = 0, b = 0; std::vector<float> l, r; float corr = 1; juce::Image cloud;
    HexButton mono { "Mono check" };
};

// ---------------------------------------------------------------- master
class MasterPage : public PageView
{
public:
    explicit MasterPage (Processor&);
    void tick() override; void resized() override; void paint (juce::Graphics&) override; look::Rect spot (int) const override;
    void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override;
    std::function<void (int)> onVisit;
private:
    float yOf (float lufs) const { return juce::jmap (juce::jlimit (-36.0f, 0.0f, lufs), -36.0f, 0.0f, graph.getBottom() - 4, graph.getY() + 6); }
    std::array<look::Rect, 4> stage; look::Rect graph, figures; bool dragging = false; int hover = -1;
    HexButton hit { "Hit target" }, reset { "Reset meter" }, mono { "Mono check" };
};
}
