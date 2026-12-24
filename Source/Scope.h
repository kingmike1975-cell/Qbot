#pragma once
#include "Display.h"

namespace qbot
{
// The oscilloscope: the robot's mouth. Dim line = sound going in, bright = coming out.
class Scope : public juce::Component
{
public:
    Scope (Processor& p, Display& d) : proc (p), display (d) { setTitle ("Oscilloscope"); }
    void tick();
    void paint (juce::Graphics&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseUp (const juce::MouseEvent&) override;
    float ms = 25;
private:
    Processor& proc; Display& display;
    std::vector<float> in, out; int length = 0; float zoom = 1;
};
}
