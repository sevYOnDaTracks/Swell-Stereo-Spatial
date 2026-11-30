#pragma once
#include "PluginProcessor.h"

class SpatialLook : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawComboBox(juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    SpatialLook();
};

class SpatialEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SpatialEditor(SpatialProcessor&);
    ~SpatialEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    /** Lit le signal reçu depuis la dernière image et met l'écran à jour. */
    void refresh();

private:
    static constexpr int bins = 73;
    struct Dot { float angle, level, spread; };

    SpatialProcessor& proc;
    SpatialLook look;
    juce::Image logo;
    juce::Slider width, depth;
    juce::TextButton bypass{"Bypass"}, mono{"MONO"}, previous{"<"}, next{">"};
    juce::ComboBox presets;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> widthLink, depthLink;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassLink, monoLink;

    std::array<float, bins> levelIn{}, levelOut{};
    std::vector<Dot> dots;
    juce::Random random;
    float scale = 1, shownWidth = 1, shownDepth = 0, shownCorrelation = 1, inLevel = 0, outLevel = 0;

    void timerCallback() override { refresh(); }
    void drawField(juce::Graphics&, bool active);
    void drawMeters(juce::Graphics&);
    juce::Path silhouette(const std::array<float, bins>&, float depthAmount, float push) const;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpatialEditor)
};
