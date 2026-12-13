#include "PluginProcessor.h"
#include "PluginEditor.h"

SpatialProcessor::SpatialProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "SwellSpatial", layout()) {}

juce::AudioProcessorValueTreeState::ParameterLayout SpatialProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout result;
    const auto percent = juce::AudioParameterFloatAttributes().withLabel("%");
    result.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"width", 1}, swell::tr("Width", "Largeur", "Anchura"), juce::NormalisableRange<float>(0, 200, .1f), 100.f, percent));
    result.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"depth", 1}, swell::tr("Depth", "Profondeur", "Profundidad"), juce::NormalisableRange<float>(0, 100, .1f), 0.f, percent));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"mono", 1}, "Mono", false));
    result.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bypass", 1}, "Bypass", false));
    return result;
}

// Sortie toujours stéréo ; l'entrée peut être mono (une voix qu'on veut ouvrir).
bool SpatialProcessor::isBusesLayoutSupported(const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet();
    return b.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void SpatialProcessor::prepareToPlay(double sampleRate, int)
{
    dsp.setWidth(state.getRawParameterValue("width")->load());
    dsp.setDepth(state.getRawParameterValue("depth")->load());
    dsp.setMono(state.getRawParameterValue("mono")->load() > .5f);
    dsp.setBypass(state.getRawParameterValue("bypass")->load() > .5f);
    dsp.prepare(sampleRate);
    setLatencySamples(0);
    scopeStride = std::max(1, (int)(sampleRate / 6000.)); // ~200 points par image à 30 i/s
    scopeCount = 0;
    inputPeak = 0; outputPeak = 0; correlation = 1;
}

void SpatialProcessor::publishPeak(std::atomic<float>& target, float value)
{
    auto previous = target.load(std::memory_order_relaxed);
    while (previous < value && !target.compare_exchange_weak(previous, value, std::memory_order_relaxed)) {}
}

void SpatialProcessor::render(juce::AudioBuffer<float>& b, bool forceBypass)
{
    juce::ScopedNoDenormals noDenormals;
    const int count = b.getNumSamples();
    // Sans licence valide (clé, essai en cours ou pass actif), le plugin ne sort que du silence.
    if (!licence->isUnlocked()) { b.clear(); return; }
    if (count == 0 || b.getNumChannels() < 2) return;
    if (getTotalNumInputChannels() == 1) b.copyFrom(1, 0, b, 0, 0, count);

    dsp.setWidth(state.getRawParameterValue("width")->load());
    dsp.setDepth(state.getRawParameterValue("depth")->load());
    dsp.setMono(state.getRawParameterValue("mono")->load() > .5f);
    dsp.setBypass(forceBypass || state.getRawParameterValue("bypass")->load() > .5f);

    auto* left = b.getWritePointer(0);
    auto* right = b.getWritePointer(1);
    const bool scope = scopeActive.load(std::memory_order_relaxed);
    float in = 0, out = 0;
    for (int i = 0; i < count; ++i)
    {
        ScopeFrame frame{left[i], right[i], 0, 0};
        in = std::max(in, std::max(std::abs(left[i]), std::abs(right[i])));
        dsp.tick(left[i], right[i]);
        out = std::max(out, std::max(std::abs(left[i]), std::abs(right[i])));
        if (++scopeCount >= scopeStride)
        {
            scopeCount = 0;
            if (scope)
            {
                frame.outL = left[i]; frame.outR = right[i];
                int s1, n1, s2, n2;
                scopeFifo.prepareToWrite(1, s1, n1, s2, n2);
                if (n1) scopeData[(size_t)s1] = frame;
                scopeFifo.finishedWrite(n1);
            }
        }
    }
    publishPeak(inputPeak, in);
    publishPeak(outputPeak, out);
    correlation.store(dsp.correlation(), std::memory_order_relaxed);
}

void SpatialProcessor::processBlock(juce::AudioBuffer<float>& b, juce::MidiBuffer&) { render(b, false); }
void SpatialProcessor::processBlockBypassed(juce::AudioBuffer<float>& b, juce::MidiBuffer&) { render(b, true); }

bool SpatialProcessor::readScope(ScopeFrame& frame)
{
    int s1, n1, s2, n2;
    scopeFifo.prepareToRead(1, s1, n1, s2, n2);
    if (n1) frame = scopeData[(size_t)s1];
    scopeFifo.finishedRead(n1);
    return n1 != 0;
}

void SpatialProcessor::getStateInformation(juce::MemoryBlock& out)
{
    auto tree = state.copyState();
    tree.setProperty("preset", currentPreset.load(), nullptr);
    if (auto xml = tree.createXml()) copyXmlToBinary(*xml, out);
}

void SpatialProcessor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size); xml && xml->hasTagName("SwellSpatial"))
    {
        const auto tree = juce::ValueTree::fromXml(*xml);
        state.replaceState(tree);
        currentPreset = juce::jlimit(0, (int)spatialPresets.size() - 1, (int)tree.getProperty("preset", 0));
    }
}

void SpatialProcessor::loadPreset(int index)
{
    index = juce::jlimit(0, (int)spatialPresets.size() - 1, index);
    const auto& preset = spatialPresets[(size_t)index];
    const char* ids[]{"width", "depth"};
    const float values[]{preset.width, preset.depth};
    for (int i = 0; i < 2; ++i)
    {
        auto* p = state.getParameter(ids[i]);
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(values[i]));
        p->endChangeGesture();
    }
    currentPreset = index;
}

bool SpatialProcessor::presetUntouched() const
{
    const auto& preset = spatialPresets[(size_t)currentPreset.load()];
    return std::abs(state.getRawParameterValue("width")->load() - preset.width) < .05f
        && std::abs(state.getRawParameterValue("depth")->load() - preset.depth) < .05f;
}

juce::AudioProcessorEditor* SpatialProcessor::createEditor() { return swell::LicenceGuard::attach(new SpatialEditor(*this)); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SpatialProcessor(); }
