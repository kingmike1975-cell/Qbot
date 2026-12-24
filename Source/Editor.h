#pragma once
#include "Pages.h"

namespace qbot
{
class Editor : public juce::AudioProcessorEditor, public look::PageHolder, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void show (int page);
    void showSide (int which);                         // 0 presets, 1 lesson, 2 ask
    void step();                                       // one screen frame

    Style style; Processor& proc;
    BotView bot; Switcher switcher; PresetPanel presetPanel; EqPage eq; CompPage comp; GluePage glue; MasterPage master; Lesson lesson; AskPanel ask;
private:
    void timerCallback() override { step(); }
    PageView& view (int i) { return i == 0 ? (PageView&) eq : i == 1 ? (PageView&) comp : i == 2 ? (PageView&) glue : (PageView&) master; }
    void nextPreset (int dir);
    HexButton tabPresets { "Presets" }, tabLesson { "Lesson" }, tabAsk { "Ask Qbot" }, power { "EQ on" }, prev { "<" }, name { "Presets" }, next { ">" }, undo { "Undo" }, redo { "Redo" }, ab { "A" }, compare { "Hear original" }, freeze { "Freeze" }, viewMode { "View" };
    juce::TooltipWindow tips { this, 700 };
    juce::Rectangle<int> side, main; int which = 0, frame = 0; std::array<float, 4> meter {}; float level = 0;
};
}
