#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Ask.h"
#include "Presets.h"

namespace qbot
{
// Recent samples shared with the display. One writer (audio), one reader (screen).
class Tap
{
public:
    static constexpr int size = 1 << 16;
    void push (float v)
    {
        const auto i = pos.load (std::memory_order_relaxed);
        data[(size_t) (i & (size - 1))].store (v, std::memory_order_relaxed);
        pos.store (i + 1, std::memory_order_release);
    }
    juce::uint32 position() const { return pos.load (std::memory_order_acquire); }
    void read (juce::uint32 end, float* out, int n) const
    {
        for (int i = 0; i < n; ++i)
            out[i] = data[(size_t) ((end - (juce::uint32) n + (juce::uint32) i) & (size - 1))].load (std::memory_order_relaxed);
    }
private:
    std::array<std::atomic<float>, size> data {};
    std::atomic<juce::uint32> pos { 0 };
};

// Slow readings for the scrolling pictures: a few numbers per step.
template <int Fields, int Size>
class History
{
public:
    static constexpr int size = Size;
    void push (const std::array<float, Fields>& v)
    {
        const auto i = pos.load (std::memory_order_relaxed);
        for (size_t f = 0; f < Fields; ++f) data[(size_t) (i % Size)][f].store (v[f], std::memory_order_relaxed);
        pos.store (i + 1, std::memory_order_release);
    }
    juce::uint32 position() const { return pos.load (std::memory_order_acquire); }
    float get (juce::uint32 end, int back, int field) const
    {
        if (back < 0 || (juce::uint32) back >= end || back >= Size - 4) return -120.0f;
        return data[(size_t) ((end - 1 - (juce::uint32) back) % Size)][(size_t) field].load (std::memory_order_relaxed);
    }
private:
    std::array<std::array<std::atomic<float>, Fields>, Size> data {};
    std::atomic<juce::uint32> pos { 0 };
};

enum Page { EqPageId, CompPageId, GluePageId, MasterPageId, numPages };

class Processor : public juce::AudioProcessor, private juce::Timer
{
public:
    using Snapshot = std::vector<float>;
    enum Field { Used, On, TypeF, Freq, Gain, Q, Width, Slope, Chan, Dyn, Trig, numFields };

    Processor();

    // The project of bands, as the screen sees it
    Band band (int i) const;
    void setBand (int i, const Band& b);
    void setField (int i, Field f, float value);
    juce::RangedAudioParameter* param (int i, Field f) const { return fields[(size_t) i][(size_t) f]; }
    int addBand (const Band& b);                      // returns the slot, or -1 when all 16 are taken
    double amount() const { return amountP->load() * 0.01; }

    void beginDrag (int i, Field f) { param (i, f)->beginChangeGesture(); }
    void endDrag (int i, Field f) { param (i, f)->endChangeGesture(); }

    // Undo works on whole snapshots. Call mark() just before a change.
    void mark();
    bool undo();
    bool redo();
    bool canUndo() const { return ! undos.empty(); }
    bool canRedo() const { return ! redos.empty(); }
    Snapshot snapshot() const;
    void restore (const Snapshot&);
    void switchAB();
    bool isB() const { return slotB; }

    void loadPreset (int index, bool addToCurrent);
    std::array<int, numPages> currentPreset { -1, -1, -1, -1 };
    int page = EqPageId;
    float value (const char* id) const { return state.getRawParameterValue (id)->load(); }
    void setValue (const char* id, float v);
    bool sectionOn (int section) const { return onP[(size_t) section]->load() > 0.5f; }     // 0 EQ, 1 comp, 2 glue, 3 limiter
    static const char* sectionId (int section) { static const char* n[] { "eq_on", "comp_on", "glue_on", "lim_on" }; return n[section]; }
    CompSettings compSettings() const;
    GlueSettings glueSettings() const;

    // Shared with the audio thread
    std::atomic<int> soloBand { -1 };
    std::atomic<bool> compare { false };              // hear the original at matched loudness
    std::atomic<bool> demo { false };
    std::atomic<float> loudIn { -100.0f }, loudOut { -100.0f }, rawIn { -100.0f }, peakIn { 0.0f }, peakOut { 0.0f };
    std::array<std::atomic<float>, numBands> dynNow {}, relNow {};
    Tap before, after;                                // around the EQ
    Tap left, right;                                  // what leaves the plugin
    History<3, 4096> compHistory;                     // level in, level out, reduction (dB), every 256 samples
    History<3, 3000> loudHistory;                     // short-term, momentary, limiter reduction, every 0.1 s
    std::atomic<float> compRed { 0.0f }, limRed { 0.0f }, momentary { -120.0f }, shortTerm { -120.0f }, integrated { -120.0f }, truePeak { -120.0f };
    std::atomic<bool> resetLoudness { false }, monoCheck { false };
    double rate() const { return fs.load(); }

    juce::AudioProcessorValueTreeState state;

    // AudioProcessor
    const juce::String getName() const override { return "Qbot"; }
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { run (b); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) override { run (b); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    template <typename T> void run (juce::AudioBuffer<T>&);
    void timerCallback() override;                    // tells the host when the delay changes
    int wantedLatency() const;
    double demoSample();

    std::array<std::array<juce::RangedAudioParameter*, numFields>, numBands> fields {};
    std::array<std::array<std::atomic<float>*, numFields>, numBands> raw {};
    std::atomic<float>* amountP = nullptr; std::atomic<float>* outputP = nullptr; std::atomic<float>* bypassP = nullptr;
    juce::AudioParameterBool* bypassParam = nullptr;

    std::array<std::atomic<float>*, 4> onP {};
    std::array<std::atomic<float>*, 9> compP {}, glueP {}; std::atomic<float>* autoP = nullptr;
    std::array<std::atomic<float>*, 3> limP {};
    std::array<BandRunner, numBands> runners;
    Compressor comp; Glue glue; Limiter limiter; Loudness loud;
    std::array<double, 4> sectionMix {}; double push = 1, monoMix = 0, histIn = 0, histOut = 0, limMax = 0; int histCount = 0;
    std::array<std::array<double, 8192>, 2> dryLine {}; size_t dryAt = 0;
    std::array<Filter1, 2> solo;
    std::array<Filter1, 2> weight;                    // loudness weighting, before and after
    Band soloShape; int soloNow = -1;
    double soloMix = 0, compareMix = 0, bypassMix = 0, outGain = 1, dryGain = 1, energyIn = 0, energyOut = 0, energyRaw = 0;
    std::atomic<double> fs { 48000.0 };
    std::vector<Snapshot> undos, redos;
    Snapshot other; bool slotB = false;

    juce::Random rng; std::array<double, 7> pink {}; juce::int64 demoPos = 0; std::array<double, 4> phase {}; double demoLp = 0;
};
}
