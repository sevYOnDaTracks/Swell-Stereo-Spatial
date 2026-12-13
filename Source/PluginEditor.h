#pragma once
#include "PluginProcessor.h"
#include "SwellNavyUi.h"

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
    juce::TextButton skip{swell::tr("Skip", "Passer", "Omitir")}, next{swell::tr("Next", "Suivant", "Siguiente")};
    void showStep(int);
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TutorialOverlay)
};

/** Panneau Réglages : couleur, taille de l'interface, version, licence. */
class SettingsOverlay : public juce::Component
{
public:
    SettingsOverlay();
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void update(int themeIndex, int zoomPercent, const juce::String& versionLine);
    std::function<void(int)> onTheme, onSize;
    std::function<void()> onTutorial, onClose;
private:
    int theme = 0;
    juce::String version;
    std::array<juce::TextButton, 3> sizes; // 75, 100, 125 %
    juce::TextButton tour{swell::tr("Replay the tour", "Revoir la visite", "Repetir la visita")}, close{swell::tr("Close", "Fermer", "Cerrar")};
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
    /** Change la couleur d'accent (cyan par défaut, comme toute la gamme) et la mémorise pour cette machine. */
    void applyTheme(int index, bool remember = true);
    /** Taille de l'interface : 75, 100 ou 125 % du repère 1040 × 585, mémorisée pour cette machine. */
    void applyZoom(int percent, bool remember = true);

private:
    static constexpr int bins = 73;
    struct Dot { float angle, level, spread; };

    SpatialProcessor& proc;
    swellui::NavyLook look;
    juce::Image logo;
    juce::Slider width, depth;
    juce::TextButton bypass{"Bypass"}, mono{"MONO"}, previous{"<"}, next{">"}, gear, zoom;
    TutorialOverlay tutorial;
    SettingsOverlay settingsPanel;
    juce::TooltipWindow tips{this, 600}; // une phrase sous chaque réglage, au survol
    int themeIndex = 0;
    juce::ComboBox presets;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> widthLink, depthLink;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassLink, monoLink;

    std::array<float, bins> levelIn{}, levelOut{};
    std::vector<Dot> dots;
    juce::Random random;
    float scale = 1, shownWidth = 1, shownDepth = 0, shownCorrelation = 1, inLevel = 0, outLevel = 0;

    void timerCallback() override { refresh(); }
    void drawField(juce::Graphics&, bool active);
    void drawBottom(juce::Graphics&, bool active);
    void showZoomMenu();
    juce::String monoVerdict() const;
    juce::Colour monoColour() const;
    juce::Path silhouette(const std::array<float, bins>&, float depthAmount, float push) const;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpatialEditor)
};
