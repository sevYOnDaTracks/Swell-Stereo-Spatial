#include "../Source/PluginEditor.h"
#include <iostream>
#include <stdexcept>

// Vérifie le plugin complet tel qu'un DAW l'utilise. Avec un chemin en argument,
// enregistre aussi une capture de l'interface alimentée par un vrai signal.
namespace {
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
void set(SpatialProcessor& p, const char* id, float v)
{
    auto* parameter = p.state.getParameter(id);
    parameter->setValueNotifyingHost(parameter->convertTo0to1(v));
}
float get(SpatialProcessor& p, const char* id) { return p.state.getRawParameterValue(id)->load(); }

// Centre commun + côtés indépendants, comme un mix.
void fill(juce::AudioBuffer<float>& b, juce::Random& random, int inputs)
{
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float centre = .3f * (random.nextFloat() * 2 - 1);
        for (int c = 0; c < inputs; ++c) b.setSample(c, i, centre + .2f * (random.nextFloat() * 2 - 1));
    }
}

void audioCheck(double rate, int inputs, float width, float depth, bool forcedBypass, bool parameterBypass)
{
    SpatialProcessor p;
    p.setPlayConfigDetails(inputs, 2, rate, 64);
    set(p, "width", width); set(p, "depth", depth); set(p, "bypass", parameterBypass ? 1.f : 0.f);
    p.prepareToPlay(rate, 64);
    require(p.getLatencySamples() == 0, "Le plugin annonce de la latence");
    p.scopeActive = true;
    juce::MidiBuffer midi;
    juce::Random random(7);
    const bool dry = forcedBypass || parameterBypass || (width == 100.f && depth == 0.f);
    const int sizes[]{1, 7, 64, 257, 1024, 4096}; // dont des blocs plus grands qu'annoncé
    double changed = 0;
    int done = 0, iteration = 0;
    // Le bypass demandé par le DAW arrive en fondu : on laisse passer un quart de seconde avant de comparer.
    { juce::AudioBuffer<float> warm(2, (int)(rate * .25)); warm.clear(); fill(warm, random, inputs); if (forcedBypass) p.processBlockBypassed(warm, midi); else p.processBlock(warm, midi); }
    while (done < (int)rate)
    {
        const int n = sizes[iteration++ % 6];
        juce::AudioBuffer<float> block(2, n), reference(2, n);
        block.clear(); fill(block, random, inputs);
        reference.makeCopyOf(block);
        if (inputs == 1) reference.copyFrom(1, 0, reference, 0, 0, n);
        if (forcedBypass) p.processBlockBypassed(block, midi); else p.processBlock(block, midi);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                const float value = block.getSample(c, i), source = reference.getSample(c, i);
                require(std::isfinite(value), "Audio non fini");
                if (dry) require(std::abs(value - source) < 1e-5f, "Le chemin neutre ou bypass modifie le signal");
                changed += std::abs(value - source);
            }
        done += n;
    }
    if (!dry) require(changed > 1, "Aucun traitement");
    require(p.inputPeak.load() > .2f && p.outputPeak.load() > .05f, "Niveaux absents");
    if (inputs == 1 && dry) require(p.correlation.load() > .99f, "Une entree mono neutre doit rester mono");
    if (!dry && width > 100.f) require(p.correlation.load() < .9f, "L'image ne s'ouvre pas");
    ScopeFrame frame;
    bool seen = false;
    while (p.readScope(frame)) seen = seen || std::abs(frame.inL) > .01f;
    require(seen, "L'ecran ne recoit pas le signal");
    p.releaseResources();
}

void capture(const juce::String& path)
{
    SpatialProcessor p;
    p.setPlayConfigDetails(2, 2, 48000, 512);
    set(p, "width", 150); set(p, "depth", 45);
    p.prepareToPlay(48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    auto* view = dynamic_cast<SpatialEditor*>(editor.get());
    require(view != nullptr, "Editeur introuvable");
    view->showTutorial(false); // la capture ne dépend pas de ce que la machine a déjà vu
    juce::MidiBuffer midi;
    juce::Random random(3);
    for (int i = 0; i < 40; ++i)
    {
        juce::AudioBuffer<float> block(2, 1600);
        fill(block, random, 2);
        block.applyGain(1.2f);
        p.processBlock(block, midi);
        view->refresh();
    }
    const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.5f);
    juce::File file(juce::File::getCurrentWorkingDirectory().getChildFile(path));
    file.deleteFile();
    juce::FileOutputStream stream(file);
    require(stream.openedOk() && juce::PNGImageFormat().writeImageToStream(image, stream), "Capture impossible");
}

// La visite guidée s'ouvre, bloque l'interface, et se ferme.
void tutorialCheck(const juce::String& path)
{
    SpatialProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    auto* view = dynamic_cast<SpatialEditor*>(editor.get());
    require(view != nullptr, "Editeur introuvable");
    auto overlay = [&]() -> juce::Component*
    {
        for (auto* child : editor->getChildren()) if (dynamic_cast<TutorialOverlay*>(child) != nullptr) return child;
        return nullptr;
    };
    require(overlay() != nullptr, "Visite guidee absente");
    view->showTutorial(true);
    require(overlay()->isVisible() && editor->getComponentAt(editor->getWidth() / 2, editor->getHeight() / 2) != editor.get(), "La visite ne couvre pas l'interface");
    if (path.isNotEmpty())
    {
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.5f);
        juce::File file(juce::File::getCurrentWorkingDirectory().getChildFile(path));
        file.deleteFile();
        juce::FileOutputStream stream(file);
        require(stream.openedOk() && juce::PNGImageFormat().writeImageToStream(image, stream), "Capture impossible");
    }
    view->showTutorial(false);
    require(!overlay()->isVisible(), "La visite ne se ferme pas");
}

// Réglages : le panneau s'ouvre, les couleurs s'appliquent, la fenêtre garde ses proportions.
void settingsCheck(const juce::String& path)
{
    SpatialProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    auto* view = dynamic_cast<SpatialEditor*>(editor.get());
    require(view != nullptr, "Editeur introuvable");
    view->showTutorial(false);
    // zoom 75 / 100 / 125 % : toujours 16:9, sans mémoriser (le test ne touche pas aux réglages de la machine)
    for (int z : {75, 100, 125})
    {
        view->applyZoom(z, false);
        const int w = swellui::sizeForZoom(z).getWidth();
        require(editor->getWidth() == w && std::abs(editor->getHeight() * 1040.f / 585.f - (float)w) < 2.f, "La fenetre perd ses proportions");
    }
    view->applyZoom(100, false);
    view->applyTheme(1, false);
    view->showSettings(true);
    if (path.isNotEmpty())
    {
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.5f);
        juce::File file(juce::File::getCurrentWorkingDirectory().getChildFile(path));
        file.deleteFile();
        juce::FileOutputStream stream(file);
        require(stream.openedOk() && juce::PNGImageFormat().writeImageToStream(image, stream), "Capture impossible");
    }
    view->showSettings(false);
    view->applyTheme(5, false); // cyan, la couleur par défaut
}

// Chaque potard, bouton et menu visible explique à quoi il sert, au survol.
void tooltipsCheck()
{
    SpatialProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    int controls = 0;
    for (auto* child : editor->getChildren())
    {
        if (!child->isVisible() || (dynamic_cast<juce::Slider*>(child) == nullptr && dynamic_cast<juce::Button*>(child) == nullptr && dynamic_cast<juce::ComboBox*>(child) == nullptr)) continue;
        auto* tip = dynamic_cast<juce::SettableTooltipClient*>(child);
        require(tip != nullptr && tip->getTooltip().trim().isNotEmpty(), ("Reglage sans info-bulle : " + child->getTitle()).toRawUTF8());
        ++controls;
    }
    require(controls >= 6, "Reglages introuvables");
}
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    try
    {
        // Sans licence : silence, quel que soit le réglage.
        {
            SpatialProcessor locked;
            locked.setPlayConfigDetails(2, 2, 48000, 512);
            locked.prepareToPlay(48000, 512);
            juce::AudioBuffer<float> block(2, 512);
            juce::Random r(1);
            fill(block, r, 2);
            juce::MidiBuffer midi;
            locked.processBlock(block, midi);
            if (!swell::Licence::licenceFile().existsAsFile())
                require(block.getMagnitude(0, 512) == 0.f, "Le plugin sort du son sans licence");
        }
        swell::Licence::unlockForTesting();
        // Session : les réglages se sauvegardent et se restaurent.
        SpatialProcessor p;
        require(get(p, "width") == 100.f && get(p, "depth") == 0.f, "Les reglages par defaut ne sont pas neutres");
        set(p, "width", 163.4f); set(p, "depth", 42.5f); set(p, "mono", 1);
        juce::MemoryBlock saved;
        p.getStateInformation(saved);
        SpatialProcessor restored;
        restored.setStateInformation(saved.getData(), (int)saved.getSize());
        require(std::abs(get(restored, "width") - 163.4f) < .01f && std::abs(get(restored, "depth") - 42.5f) < .01f && get(restored, "mono") > .5f, "Restauration de session echouee");

        // Presets : chaque preset règle les deux potards, et le choix survit à la session.
        for (int i = 0; i < p.getNumPrograms(); ++i)
        {
            p.setCurrentProgram(i);
            const auto& preset = spatialPresets[(size_t)i];
            require(p.getCurrentProgram() == i && std::abs(get(p, "width") - preset.width) < .01f && std::abs(get(p, "depth") - preset.depth) < .01f && p.presetUntouched(), "Rappel de preset echoue");
            require(p.getProgramName(i) == spatialPresetName(i) && p.getProgramName(i).isNotEmpty(), "Nom de preset incorrect");
        }
        require(get(p, "mono") > .5f, "Un preset ne doit pas toucher a Mono");
        p.loadPreset(6); set(p, "depth", 30);
        require(!p.presetUntouched(), "Un preset modifie doit etre signale");
        juce::MemoryBlock withPreset;
        p.getStateInformation(withPreset);
        SpatialProcessor recalled;
        recalled.setStateInformation(withPreset.getData(), (int)withPreset.getSize());
        require(recalled.getCurrentProgram() == 6 && std::abs(get(recalled, "depth") - 30.f) < .01f, "Le preset n'est pas restaure avec la session");
        require(spatialPresets[0].width == 100.f && spatialPresets[0].depth == 0.f, "Le premier preset doit etre neutre");

        // Formats de pistes : stéréo et mono → stéréo, rien d'autre.
        using Set = juce::AudioChannelSet;
        auto supports = [&p](Set in, Set out) { juce::AudioProcessor::BusesLayout l; l.inputBuses.add(in); l.outputBuses.add(out); return p.isBusesLayoutSupported(l); };
        require(supports(Set::stereo(), Set::stereo()) && supports(Set::mono(), Set::stereo()) && !supports(Set::mono(), Set::mono()), "Formats de pistes incorrects");

        for (double rate : {44100., 48000., 96000.})
            for (int inputs : {1, 2})
            {
                audioCheck(rate, inputs, 100, 0, false, false);
                audioCheck(rate, inputs, 200, 100, true, false);
                audioCheck(rate, inputs, 200, 100, false, true);
                audioCheck(rate, inputs, 180, 0, false, false);
                audioCheck(rate, inputs, 40, 60, false, false);
            }
        tutorialCheck(argc > 2 ? argv[2] : "");
        settingsCheck(argc > 3 ? argv[3] : "");
        tooltipsCheck();
        if (argc > 1) capture(argv[1]);
        std::cout << "PASS: info-bulles, verrou de licence, session, presets, visite guidee, reglages, formats de pistes, entree mono et stereo, blocs variables, neutre et bypass exacts, niveaux, correlation et ecran alimentes.\n";
    }
    catch (const std::exception& e) { std::cerr << "FAIL: " << e.what() << '\n'; return 1; }
    return 0;
}
