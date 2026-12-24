#pragma once
#include "Look.h"

namespace qbot
{
// Turns the sound into a picture. Runs on the screen thread.
class Spectrum
{
public:
    static constexpr int order = 13, n = 1 << order;
    Spectrum() : fft (order), window ((size_t) n, juce::dsp::WindowingFunction<float>::hann, false), work ((size_t) n * 2), power ((size_t) n / 2) {}

    const std::vector<float>& analyse (const Tap& t, juce::uint32 end)
    {
        t.read (end, work.data(), n);
        std::fill (work.begin() + n, work.end(), 0.0f);
        window.multiplyWithWindowingTable (work.data(), (size_t) n);
        fft.performRealOnlyForwardTransform (work.data(), true);
        const float k = 4.0f / (float) n;
        for (int i = 0; i < n / 2; ++i)
        {
            const float re = work[(size_t) i * 2] * k, im = work[(size_t) i * 2 + 1] * k;
            power[(size_t) i] = re * re + im * im;
        }
        return power;
    }
private:
    juce::dsp::FFT fft; juce::dsp::WindowingFunction<float> window; std::vector<float> work, power;
};

class Display : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Display (Processor&);

    void tick();                                       // called at screen rate by the editor
    void paint (juce::Graphics&) override;
    void resized() override { grid = {}; key = {}; }

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = {}; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    // Shapes dragged in from the row above
    void shapeOver (int type, juce::Point<float> p, bool inside);
    int shapeDropped (int type, juce::Point<float> p);

    void select (int i);
    int selected = -1;
    std::function<void()> onSelect;
    bool frozen = false; float scale = 12;
    void fitScale();
    int listenLatch = -1;                              // band kept in solo by the Listen button
    look::Face face;                                   // what the sound does to the robot
    juce::Colour colourAt (float x, float* strength = nullptr) const;
    juce::Colour mainColour() const { return dominant; }

    void bandMenu (int i, juce::Component* at);
    void removeBand (int i);

private:
    enum Part { None, Node, EdgeLo, EdgeHi, Curve };
    struct Hit { Part part = None; int band = -1; };
    Hit find (juce::Point<float>) const;

    float w() const { return (float) getWidth(); }
    float h() const { return (float) getHeight(); }
    float xOf (double f) const { return (float) (std::log (f / 20.0) / std::log (1000.0)) * w(); }
    float fOf (float x) const { return (float) (20.0 * std::pow (1000.0, x / w())); }
    float yOf (double d) const { return h() * 0.5f - (float) d / scale * (h() * 0.5f - 26); }
    float dbOf (float y) const { return (h() * 0.5f - y) / (h() * 0.5f - 26) * scale; }
    float yLevel (float d) const { return juce::jmap (juce::jlimit (-96.0f, 6.0f, d), -96.0f, 6.0f, h(), 0.0f); }
    juce::Point<float> nodeAt (const Band& b) const;
    void columns (const std::vector<float>& power, std::vector<float>& smooth, bool rising);
    void curves();
    void drawGrid();
    void drawLabels (juce::Graphics&);
    void updateFace();
    void begin (int band, Part);
    void finish();
    void readout (juce::Graphics&, int band);

    Processor& proc;
    Spectrum spec;
    juce::Image grid;
    std::vector<float> in, out;                        // smoothed level per column, dB
    std::array<std::vector<float>, numBands> each;     // each band's own curve
    std::vector<float> total; std::array<std::vector<float>, numChannels> split;
    std::array<bool, numChannels> usesChannel {};
    std::array<Band, numBands> now;
    std::vector<double> key;
    juce::Colour dominant { 0xffb44dff };

    Hit hover, drag; bool dragging = false, moved = false, rangePending = false;
    juce::Point<float> last, startPoint;
    double dLogF = 0, dGain = 0, dLogQ = 0, dLogW = 0, fixedEdge = 0;
    juce::uint32 lastWheel = 0;
    int ghostType = -1; juce::Point<float> ghost;
};
}
