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
    juce::Rectangle<int> getTooltipBounds(const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip(juce::Graphics&, const juce::String&, int, int) override;
    SpatialLook();
};

/** Visite guidée : assombrit l'interface, éclaire une zone à la fois et l'explique. */
class TutorialOverlay : public juce::Component
{
public:
    TutorialOverlay();
    void paint(juce::Graphics&) override;
    void resized() override;
    void start();
    std::function<void()> onFinished;
private:
    int step = 0;
    juce::TextButton skip{"Passer"}, next{"Suivant"};
    void showStep(int);
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TutorialOverlay)
};

/** Panneau Réglages : couleur, taille de fenêtre, version, licence. */
class SettingsOverlay : public juce::Component
{
public:
    SettingsOverlay();
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void update(int themeIndex, int windowWidth, const juce::String& versionLine);
    std::function<void(int)> onTheme, onSize;
    std::function<void()> onTutorial, onClose;
private:
    int theme = 0;
    juce::String version;
    std::array<juce::TextButton, 4> sizes;
    juce::TextButton tour{"Revoir la visite"}, close{"Fermer"};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SettingsOverlay)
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
    /** Affiche ou ferme la visite guidée (elle s'ouvre seule la première fois). */
    void showTutorial(bool);
    void showSettings(bool);
    /** Change la couleur d'accent (0 = rose du Lead) et la mémorise pour cette machine. */
    void applyTheme(int index, bool remember = true);

private:
    static constexpr int bins = 73;
    struct Dot { float angle, level, spread; };

    SpatialProcessor& proc;
    SpatialLook look;
    juce::Image logo;
    juce::Slider width, depth;
    juce::TextButton bypass{"Bypass"}, mono{"Mono"}, previous{"<"}, next{">"}, gear;
    TutorialOverlay tutorial;
    SettingsOverlay settingsPanel;
    juce::TooltipWindow tips{this, 600}; // une phrase sous chaque réglage, au survol
    int themeIndex = 0, savedWidth = 0;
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
    juce::String monoVerdict() const;
    juce::Colour monoColour() const;
    juce::Path silhouette(const std::array<float, bins>&, float depthAmount, float push) const;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpatialEditor)
};
