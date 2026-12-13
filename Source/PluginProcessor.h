#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "SpatialDSP.h"
#include "Licence/SwellLicence.h"
#include "SwellLang.h"

/** Nom affiché d'un preset, dans la langue choisie (le preset est enregistré par son numéro). */
inline juce::String spatialPresetName(int index)
{
    static constexpr std::array<std::array<const char*, 3>, 11> names{{
        {"Neutral", "Neutre", "Neutro"},
        {"Lead vocal", "Voix lead", "Voz principal"},
        {"Harmonies", "Harmonies", "Armonías"},
        {"Ad-libs", "Ad-libs", "Ad-libs"},
        {"Guitar", "Guitare", "Guitarra"},
        {"Piano", "Piano", "Piano"},
        {"Pad", "Pad", "Pad"},
        {"Melody bus", "Bus mélodies", "Bus de melodías"},
        {"Drum bus", "Bus batterie", "Bus de batería"},
        {"Bass / 808", "Basse / 808", "Bajo / 808"},
        {"Master", "Master", "Master"},
    }};
    static_assert(names.size() == spatialPresets.size());
    const auto& n = names[(size_t)juce::jlimit(0, (int)names.size() - 1, index)];
    return swell::tr(n[0], n[1], n[2]);
}

/** Un point du champ stéréo : la même paire d'échantillons avant et après traitement. */
struct ScopeFrame { float inL = 0, inR = 0, outL = 0, outR = 0; };

class SpatialProcessor : public juce::AudioProcessor
{
public:
    SpatialProcessor();
    juce::AudioProcessorValueTreeState state;
    std::atomic<float> inputPeak{0}, outputPeak{0}, correlation{1};
    std::atomic<bool> scopeActive{false};
    std::atomic<int> currentPreset{0};

    const juce::String getName() const override { return "Swell Spatial"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return SpatialDSP::tailSeconds(); }
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return state.getParameter("bypass"); }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    int getNumPrograms() override { return (int)spatialPresets.size(); }
    int getCurrentProgram() override { return currentPreset.load(); }
    void setCurrentProgram(int index) override { loadPreset(index); }
    const juce::String getProgramName(int index) override { return spatialPresetName(index); }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    bool readScope(ScopeFrame&);
    /** Charge un preset : règle Largeur et Profondeur, sans toucher à Mono ni Bypass. */
    void loadPreset(int);
    /** Vrai tant que les potards sont encore sur les valeurs du preset chargé. */
    bool presetUntouched() const;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void render(juce::AudioBuffer<float>&, bool forceBypass);
    static void publishPeak(std::atomic<float>&, float);
    SpatialDSP dsp;
    juce::SharedResourcePointer<swell::Licence> licence;
    int scopeStride = 8, scopeCount = 0;
    juce::AbstractFifo scopeFifo{4096};
    std::array<ScopeFrame, 4096> scopeData{};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpatialProcessor)
};
