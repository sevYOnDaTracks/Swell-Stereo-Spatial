#include "../Source/PluginProcessor.h"
#include <iostream>

// Passe un fichier audio dans le plugin, hors DAW, et mesure ce qui change.
//   SpatialRender entree.wav sortie.wav "Pad"        (un preset)
//   SpatialRender entree.wav sortie.wav 180 40       (largeur %, profondeur %)
namespace {
struct Stats
{
    double lr = 0, ll = 0, rr = 0, mono = 0; float peak = 0;
    void add(const juce::AudioBuffer<float>& b)
    {
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double l = b.getSample(0, i), r = b.getSample(1, i);
            lr += l * r; ll += l * l; rr += r * r; mono += (l + r) * (l + r) * .25;
            peak = std::max(peak, (float)std::max(std::abs(l), std::abs(r)));
        }
    }
    double correlation() const { return lr / std::sqrt(ll * rr + 1e-18); }
    static double db(double power) { return 10. * std::log10(std::max(power, 1e-18)); }
    void print(const char* name, double samples) const
    {
        std::cout << name << " : niveau " << juce::String(db((ll + rr) / (2. * samples)), 1) << " dB"
                  << ", somme mono " << juce::String(db(mono / samples), 1) << " dB"
                  << ", correlation " << juce::String(correlation(), 2)
                  << ", crete " << juce::String(juce::Decibels::gainToDecibels(peak), 1) << " dB\n";
    }
};
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    swell::Licence::unlockForTesting(); // outil hors ligne : pas d'activation
    if (argc < 4) { std::cerr << "Usage : SpatialRender entree sortie.wav <preset | largeur profondeur>\n"; return 2; }
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(cwd.getChildFile(juce::String::fromUTF8(argv[1]))));
    if (reader == nullptr) { std::cerr << "Fichier illisible : " << argv[1] << '\n'; return 1; }

    SpatialProcessor p;
    auto set = [&p](const char* id, float v) { auto* q = p.state.getParameter(id); q->setValueNotifyingHost(q->convertTo0to1(v)); };
    juce::String setting;
    if (argc >= 5) { set("width", juce::String(argv[3]).getFloatValue()); set("depth", juce::String(argv[4]).getFloatValue()); }
    else
    {
        int found = -1;
        for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName(i).equalsIgnoreCase(juce::String::fromUTF8(argv[3]))) found = i;
        if (found < 0) { std::cerr << "Preset inconnu : " << argv[3] << '\n'; return 1; }
        p.loadPreset(found); setting = p.getProgramName(found) + " : ";
    }
    setting << "largeur " << (int)p.state.getRawParameterValue("width")->load() << " %, profondeur " << (int)p.state.getRawParameterValue("depth")->load() << " %";

    const int inputs = (int)std::min<unsigned>(2u, reader->numChannels), block = 512;
    p.setPlayConfigDetails(inputs, 2, reader->sampleRate, block);
    p.prepareToPlay(reader->sampleRate, block);

    auto outFile = cwd.getChildFile(juce::String::fromUTF8(argv[2]));
    outFile.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream(outFile.createOutputStream());
    if (stream == nullptr) { std::cerr << "Ecriture impossible : " << argv[2] << '\n'; return 1; }
    std::unique_ptr<juce::AudioFormatWriter> writer(juce::WavAudioFormat().createWriterFor(stream.get(), reader->sampleRate, 2, 24, {}, 0));
    if (writer == nullptr) { std::cerr << "Format de sortie refuse\n"; return 1; }
    stream.release();

    Stats before, after;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(2, block);
    for (juce::int64 pos = 0; pos < reader->lengthInSamples; pos += block)
    {
        const int n = (int)std::min<juce::int64>(block, reader->lengthInSamples - pos);
        buffer.setSize(2, n, false, false, true);
        buffer.clear();
        reader->read(&buffer, 0, n, pos, true, true);
        if (inputs == 1) { juce::AudioBuffer<float> stereo(2, n); stereo.copyFrom(0, 0, buffer, 0, 0, n); stereo.copyFrom(1, 0, buffer, 0, 0, n); before.add(stereo); }
        else before.add(buffer);
        p.processBlock(buffer, midi);
        after.add(buffer);
        writer->writeFromAudioSampleBuffer(buffer, 0, n);
    }
    const double samples = (double)reader->lengthInSamples;
    std::cout << setting << "  (" << juce::String(samples / reader->sampleRate, 1) << " s, " << (int)reader->sampleRate << " Hz, " << (inputs == 1 ? "mono" : "stereo") << ")\n";
    before.print("  avant", samples);
    after.print("  apres", samples);
    return 0;
}
