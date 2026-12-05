#include "PluginEditor.h"
#include "BinaryData.h"

// L'interface « navy » de la gamme Swell : repère fixe de 1040 × 585, mis à l'échelle (zoom 75 / 100 / 125 %).
namespace {
using namespace swellui;
// Couleur d'accent : cyan par défaut (toute la gamme), ou une autre teinte Swell au choix.
struct Theme { const char* name; juce::uint32 accent, soft; };
const Theme themes[]{
    {"Rose", 0xfffe4e8e, 0xfff4b3cb},
    {"Lavande", 0xffa9b4ff, 0xffd9deff},
    {"Ambre", 0xfff4b765, 0xfff9dcb0},
    {"Menthe", 0xff4fd6a5, 0xffb5efd8},
    {"Bleu", 0xff6ec1ea, 0xffbfe4f6},
    {"Cyan", 0xff2ad4c8, 0xffa8efe9},
};
constexpr int themeCount = (int)std::size(themes), defaultTheme = 5;
juce::Colour accent{themes[defaultTheme].accent}, accentSoft{themes[defaultTheme].soft};
// La zone principale ; le champ stéréo vu de dessus : l'auditeur en (originX, originY), le centre vers le haut.
const juce::Rectangle<float> frame{30, 73, 979, 280};
constexpr float originX = 519.5f, originY = 353.f, ringRadius = 250.f, fieldRadius = 238.f;
constexpr float pi = juce::MathConstants<float>::pi;
// barre du bas
const juce::Rectangle<int> widthBounds{175, 397, 144, 144}, depthBounds{405, 427, 84, 84}, monoBounds{557, 446, 46, 46};

juce::Point<float> polar(float degrees, float radius)
{
    const float a = degrees * pi / 180.f;
    return {originX + radius * std::sin(a), originY - radius * std::cos(a)};
}
juce::Path ring(float fromDegrees, float toDegrees, float radius)
{
    juce::Path p;
    p.addCentredArc(originX, originY, radius, radius, 0, fromDegrees * pi / 180.f, toDegrees * pi / 180.f, true);
    return p;
}
// Distance entre l'auditeur et le bord proche / lointain du son, selon la profondeur.
float nearEdge(float level, float depthAmount) { return depthAmount * .46f * fieldRadius * std::min(1.f, level * 5.f); }
float farEdge(float level, float depthAmount) { return nearEdge(level, depthAmount) + level * fieldRadius * (.95f - .36f * depthAmount); }
float meterPosition(float peak) { return juce::jlimit(0.f, 1.f, (juce::Decibels::gainToDecibels(peak, -60.f) + 48.f) / 48.f); }

// Réglages propres à la machine (pas à la session) : couleur, taille, visite déjà vue.
juce::PropertiesFile::Options settingsLocation()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Swell Spatial"; o.folderName = "Swell-audio"; o.filenameSuffix = ".settings";
    o.osxLibrarySubFolder = "Application Support";
    return o;
}
}

// ───── Visite guidée ─────
namespace {
struct TutorialStep { const char* title; const char* body; juce::Rectangle<float> focus, card; };
const TutorialStep tutorialSteps[]{
    {"L'\xc3\xa9""cran",
     "Ton son vu de dessus : toi en bas, la gauche et la droite de chaque c\xc3\xb4t\xc3\xa9. "
     "La forme color\xc3\xa9""e, c'est ce qui sort. Le pointill\xc3\xa9 gris, c'est ce qui entre.",
     {30, 66, 979, 320}, {320, 396, 400, 172}},
    {"Largeur",
     "Tourne pour ouvrir ou resserrer l'image. 100 % ne change rien, 0 % donne du mono. "
     "Le grave reste toujours au centre. Double-clic pour revenir \xc3\xa0 100 %.",
     {167, 392, 160, 172}, {360, 196, 400, 172}},
    {"Profondeur",
     "Recule le son derri\xc3\xa8re le mix, comme s'il s'\xc3\xa9loignait dans la pi\xc3\xa8""ce. "
     "Ce n'est pas une reverb : rien ne tra\xc3\xaene.",
     {397, 420, 100, 114}, {520, 196, 400, 172}},
    {"Presets",
     "Pas envie de chercher ? Choisis ta source (voix, guitare, pad...) et pars de l\xc3\xa0. "
     "Une \xc3\xa9toile appara\xc3\xaet d\xc3\xa8s que tu retouches un potard.",
     {370, 4, 300, 40}, {320, 64, 400, 172}},
    {"Le garde-fou mono",
     "Tant que c'est \xc3\xa9""crit \xc2\xab Compatible mono \xc2\xbb et que le point reste \xc3\xa0 droite, ton son tient "
     "sur un t\xc3\xa9l\xc3\xa9phone ou en club. Le bouton Mono te le fait entendre.",
     {545, 430, 250, 106}, {320, 200, 400, 172}},
};
constexpr int tutorialCount = (int)std::size(tutorialSteps);
}

TutorialOverlay::TutorialOverlay()
{
    next.setName("Primary");
    skip.onClick = [this] { if (onFinished) onFinished(); };
    next.onClick = [this] { if (step + 1 < tutorialCount) showStep(step + 1); else if (onFinished) onFinished(); };
    addAndMakeVisible(skip); addAndMakeVisible(next);
    setInterceptsMouseClicks(true, true); // la visite bloque les réglages derrière elle
    setTitle("Visite guidee");
}
void TutorialOverlay::start() { showStep(0); }
void TutorialOverlay::showStep(int index)
{
    step = juce::jlimit(0, tutorialCount - 1, index);
    const bool last = step == tutorialCount - 1;
    next.setButtonText(last ? "C'est parti" : "Suivant");
    skip.setVisible(!last);
    resized();
    repaint();
}
void TutorialOverlay::resized()
{
    const auto card = tutorialSteps[step].card.toNearestInt();
    skip.setBounds(card.getX() + 18, card.getBottom() - 44, 96, 30);
    next.setBounds(card.getRight() - 18 - 130, card.getBottom() - 44, 130, 30);
}
void TutorialOverlay::paint(juce::Graphics& g)
{
    const auto& current = tutorialSteps[step];
    // voile sombre, percé autour de la zone expliquée
    juce::Path veil;
    veil.addRectangle(getLocalBounds().toFloat());
    veil.addRoundedRectangle(current.focus, 10);
    veil.setUsingNonZeroWinding(false);
    g.setColour(juce::Colour(0xff04080d).withAlpha(.72f)); g.fillPath(veil);
    g.setColour(accent); g.drawRoundedRectangle(current.focus, 10, 1.5f);

    g.setColour(panelHi); g.fillRoundedRectangle(current.card, 10);
    g.setColour(accent.withAlpha(.55f)); g.drawRoundedRectangle(current.card, 10, 1);
    const auto inner = current.card.reduced(18, 14);
    text1(g, juce::String(step + 1) + " / " + juce::String(tutorialCount), inner.withHeight(16), labelFont(11.5f), accent, juce::Justification::centredLeft);
    text1(g, utf8(current.title), inner.withTrimmedTop(18).withHeight(24), font(17, true), text, juce::Justification::centredLeft);
    juce::AttributedString body;
    body.append(utf8(current.body), font(13.5f), text.withAlpha(.85f));
    body.setLineSpacing(2.5f);
    body.draw(g, inner.withTrimmedTop(48).withTrimmedBottom(40));
}

// ───── Réglages ─────
namespace {
const int sizeLevels[]{75, 100, 125};
const juce::Rectangle<float> settingsCard{290, 64, 460, 452};
juce::Rectangle<float> swatch(int index) { return {settingsCard.getX() + 26 + (float)index * 44, settingsCard.getY() + 84, 32, 32}; }
}
SettingsOverlay::SettingsOverlay()
{
    for (size_t i = 0; i < sizes.size(); ++i)
    {
        sizes[i].setButtonText(juce::String(sizeLevels[i]) + " %");
        sizes[i].setTooltip(utf8("Taille de l'interface : ") + juce::String(sizeLevels[i]) + " %.");
        sizes[i].onClick = [this, i] { if (onSize) onSize(sizeLevels[i]); };
        addAndMakeVisible(sizes[i]);
    }
    close.setName("Primary");
    tour.setTooltip(utf8("Relance les cinq \xc3\xa9tapes de pr\xc3\xa9sentation."));
    close.setTooltip(utf8("Revenir au plugin."));
    tour.onClick = [this] { if (onTutorial) onTutorial(); };
    close.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible(tour); addAndMakeVisible(close);
    setTitle("Reglages");
}
void SettingsOverlay::update(int themeIndex, int zoomPercent, const juce::String& versionLine)
{
    theme = themeIndex; version = versionLine;
    for (size_t i = 0; i < sizes.size(); ++i) sizes[i].setToggleState(zoomPercent == sizeLevels[i], juce::dontSendNotification);
    repaint();
}
void SettingsOverlay::resized()
{
    const auto card = settingsCard.toNearestInt();
    for (int i = 0; i < (int)sizes.size(); ++i) sizes[(size_t)i].setBounds(card.getX() + 26 + i * 100, card.getY() + 166, 90, 30);
    tour.setBounds(card.getX() + 26, card.getBottom() - 50, 170, 32);
    close.setBounds(card.getRight() - 26 - 120, card.getBottom() - 50, 120, 32);
}
void SettingsOverlay::mouseDown(const juce::MouseEvent& e)
{
    for (int i = 0; i < themeCount; ++i)
        if (swatch(i).expanded(5).contains(e.position)) { if (onTheme) onTheme(i); return; }
    if (!settingsCard.contains(e.position) && onClose) onClose(); // clic à côté : on ferme
}
void SettingsOverlay::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff04080d).withAlpha(.72f));
    g.setColour(panel); g.fillRoundedRectangle(settingsCard, 10);
    g.setColour(juce::Colours::white.withAlpha(.12f)); g.drawRoundedRectangle(settingsCard.reduced(.5f), 10, 1);
    const float x = settingsCard.getX() + 26, w = settingsCard.getWidth() - 52, top = settingsCard.getY();
    const auto left = juce::Justification::centredLeft;
    auto heading = [&](const juce::String& s, float y) { text1(g, s, {x, top + y, w, 16}, labelFont(11.5f), textDim, left); };
    auto line = [&](const juce::String& s, float y, juce::Colour c = text) { text1(g, s, {x, top + y, w, 20}, font(13.5f), c, left); };

    text1(g, utf8("R\xc3\xa9glages"), {x, top + 18, w, 26}, font(20), text, left);

    heading("COULEUR", 62);
    for (int i = 0; i < themeCount; ++i)
    {
        const auto r = swatch(i);
        g.setColour(juce::Colour(themes[i].accent)); g.fillEllipse(r.reduced(5));
        if (i == theme) { g.setColour(text); g.drawEllipse(r, 1.8f); }
    }
    text1(g, themes[theme].name, {swatch(themeCount).getX() + 4, swatch(0).getY(), 140, 32}, font(13.5f), textDim, left);

    heading(utf8("TAILLE DE L\xe2\x80\x99INTERFACE"), 144);

    heading("VERSION", 222);
    line(version, 242);

    heading("LICENCE", 282);
    line(utf8("Activ\xc3\xa9""e par cl\xc3\xa9 de licence Swell (achat ou pass)."), 302);
    line(utf8("Ta cl\xc3\xa9 et tes ordinateurs : ton espace sur swell-audio.fr"), 324, textDim);
}

// ───── Éditeur ─────
void SpatialEditor::showSettings(bool show)
{
    if (show)
    {
        juce::String line = "Swell Spatial " JucePlugin_VersionString;
        if (proc.wrapperType != juce::AudioProcessor::wrapperType_Undefined)
            line << utf8("  \xc2\xb7  ") << juce::AudioProcessor::getWrapperTypeDescription(proc.wrapperType);
        line << utf8("  \xc2\xb7  ") << juce::SystemStats::getJUCEVersion();
        settingsPanel.update(themeIndex, zoomForWidth(getWidth()), line);
        settingsPanel.toFront(false);
    }
    settingsPanel.setVisible(show);
}
void SpatialEditor::applyTheme(int index, bool remember)
{
    themeIndex = juce::jlimit(0, themeCount - 1, index);
    accent = juce::Colour(themes[themeIndex].accent);
    accentSoft = juce::Colour(themes[themeIndex].soft);
    look.setAccent(accent);
    if (remember)
    {
        juce::PropertiesFile settings(settingsLocation());
        settings.setValue("theme", themeIndex);
        settings.saveIfNeeded();
    }
    if (settingsPanel.isVisible()) showSettings(true);
    repaint();
}
void SpatialEditor::applyZoom(int percent, bool remember)
{
    const auto r = sizeForZoom(percent);
    setSize(r.getWidth(), r.getHeight());
    if (remember && getWidth() == r.getWidth())
    {
        juce::PropertiesFile settings(settingsLocation());
        settings.setValue("zoom", percent);
        settings.saveIfNeeded();
    }
    if (settingsPanel.isVisible()) showSettings(true);
}
void SpatialEditor::showZoomMenu()
{
    showHeaderMenu(zoom, zoomMenu(*this, look), 108, [safe = juce::Component::SafePointer<SpatialEditor>(this)](int r)
    {
        if (safe != nullptr && r >= 1 && r <= 3) safe->applyZoom(zoomLevels[r - 1]);
    });
}
void SpatialEditor::showTutorial(bool show)
{
    if (show) { tutorial.start(); tutorial.toFront(false); }
    tutorial.setVisible(show);
}
SpatialEditor::SpatialEditor(SpatialProcessor& p) : AudioProcessorEditor(p), proc(p)
{
    setLookAndFeel(&look);
    logo = juce::ImageCache::getFromMemory(BinaryData::swellmark_png, BinaryData::swellmark_pngSize);
    for (auto* slider : {&width, &depth})
    {
        slider->setSliderStyle(juce::Slider::RotaryVerticalDrag);
        slider->setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider->setRotaryParameters(arcStart, arcEnd, true);
        slider->getProperties().set("suffix", " %");
        addAndMakeVisible(*slider);
    }
    width.setName("big"); depth.setName("small");
    width.setTitle("Largeur"); depth.setTitle("Profondeur");
    widthLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.state, "width", width);
    depthLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.state, "depth", depth);
    width.setDoubleClickReturnValue(true, 100); depth.setDoubleClickReturnValue(true, 0);
    width.setTooltip(utf8("Ouvre ou resserre l'image st\xc3\xa9r\xc3\xa9o. 100 % ne change rien, 0 % donne du mono. Les basses restent au centre. Double-clic : 100 %."));
    depth.setTooltip(utf8("Recule le son dans le mix, comme s'il s'\xc3\xa9loignait. Ce n'est pas une reverb : rien ne tra\xc3\xaene. Double-clic : 0 %."));
    bypass.setName("Power"); bypass.setTitle("Bypass");
    mono.setName("Round"); mono.setTitle("Mono");
    for (auto* b : {&bypass, &mono}) { b->setClickingTogglesState(true); addAndMakeVisible(*b); }
    bypassLink = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.state, "bypass", bypass);
    mono.setTooltip(utf8("\xc3\x89""coute ta sortie en mono, comme sur un t\xc3\xa9l\xc3\xa9phone. Ne sert qu'\xc3\xa0 v\xc3\xa9rifier : pense \xc3\xa0 l'\xc3\xa9teindre."));
    bypass.setTooltip(utf8("Allum\xc3\xa9 : l'effet travaille. \xc3\x89teint : le son d'origine, au m\xc3\xaame volume, pour comparer."));
    monoLink = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.state, "mono", mono);
    for (size_t i = 0; i < spatialPresets.size(); ++i) presets.addItem(utf8(spatialPresets[i].name), (int)i + 1);
    presets.setTooltip(utf8("Un point de d\xc3\xa9part selon ta source (voix, guitare, pad...). Une \xc3\xa9toile appara\xc3\xaet si tu retouches un potard."));
    previous.setName("Prev"); next.setName("Next");
    previous.setTooltip(utf8("Preset pr\xc3\xa9""c\xc3\xa9""dent")); next.setTooltip("Preset suivant");
    presets.setTitle("Preset");
    presets.onChange = [this] { if (presets.getSelectedId() > 0) proc.loadPreset(presets.getSelectedId() - 1); };
    const int count = (int)spatialPresets.size();
    previous.onClick = [this, count] { proc.loadPreset((proc.currentPreset.load() + count - 1) % count); };
    next.onClick = [this, count] { proc.loadPreset((proc.currentPreset.load() + 1) % count); };
    previous.setTitle("Preset precedent"); next.setTitle("Preset suivant");
    for (auto* c : std::initializer_list<juce::Component*>{&presets, &previous, &next}) addAndMakeVisible(*c);
    gear.setName("Gear"); gear.setTitle("Reglages");
    gear.setTooltip(utf8("R\xc3\xa9glages : couleur, taille de l'interface, licence, visite guid\xc3\xa9""e."));
    gear.onClick = [this] { showSettings(true); };
    zoom.setName("Zoom"); zoom.setTitle("Taille"); zoom.setTooltip(utf8("Taille de l\xe2\x80\x99interface"));
    zoom.onClick = [this] { showZoomMenu(); };
    addAndMakeVisible(gear); addAndMakeVisible(zoom);
    addChildComponent(settingsPanel);
    settingsPanel.onTheme = [this](int index) { applyTheme(index); };
    settingsPanel.onSize = [this](int percent) { if (zoomFits(*this, percent)) applyZoom(percent); };
    settingsPanel.onClose = [this] { showSettings(false); };
    settingsPanel.onTutorial = [this] { showSettings(false); showTutorial(true); };
    addChildComponent(tutorial);
    tutorial.onFinished = [this]
    {
        showTutorial(false);
        juce::PropertiesFile settings(settingsLocation());
        settings.setValue("tutorialSeen", true);
        settings.saveIfNeeded();
    };
    dots.reserve(256);
    shownWidth = proc.state.getRawParameterValue("width")->load() / 100.f;
    shownDepth = proc.state.getRawParameterValue("depth")->load() / 100.f;

    setResizable(false, false); // la taille vient du zoom
    // Couleur et taille sont retrouvées telles que l'utilisateur les a laissées.
    {
        juce::PropertiesFile settings(settingsLocation());
        applyTheme(settings.getIntValue("theme", defaultTheme), false);
        const int saved = settings.getIntValue("zoom", 100);
        applyZoom(fittingZoom(*this, std::find(std::begin(zoomLevels), std::end(zoomLevels), saved) != std::end(zoomLevels) ? saved : 100), false);
    }
    ScopeFrame discard; while (proc.readScope(discard)) {}
    proc.scopeActive = true;
    refresh(); // le menu de presets et l'écran sont justes dès la première image
    startTimerHz(30);
    if (!juce::PropertiesFile(settingsLocation()).getBoolValue("tutorialSeen", false)) showTutorial(true);
}
SpatialEditor::~SpatialEditor()
{
    proc.scopeActive = false; stopTimer();
    juce::PopupMenu::dismissAllActiveMenus();
    setLookAndFeel(nullptr);
}

void SpatialEditor::resized()
{
    scale = (float)getWidth() / designW;
    auto place = [this](juce::Component& c, juce::Rectangle<int> r)
    {
        c.setTransform(juce::AffineTransform());
        c.setBounds(r);
        c.setTransform(juce::AffineTransform::scale(scale));
    };
    place(tutorial, {0, 0, (int)designW, (int)designH});
    place(settingsPanel, {0, 0, (int)designW, (int)designH});
    // en-tête : presets au centre, réglages et taille à droite
    place(previous, {376, 9, 28, 28});
    place(presets, {410, 11, 220, 25});
    place(next, {636, 9, 28, 28});
    place(gear, {938, 9, 30, 30});
    place(zoom, {993, 9, 30, 30});
    // barre du bas
    place(width, widthBounds);
    place(depth, depthBounds);
    place(mono, monoBounds);
    place(bypass, {925, 448, 46, 46});
}

void SpatialEditor::refresh()
{
    // Chaque paire d'échantillons devient un point : l'angle dit où il se place entre
    // gauche et droite, la longueur dit son niveau. On garde la crête par secteur.
    std::array<float, bins> peakIn{}, peakOut{};
    auto sector = [](std::array<float, bins>& peaks, float l, float r, Dot* dot)
    {
        float mid = .5f * (l + r), side = .5f * (l - r);
        if (mid < 0) { mid = -mid; side = -side; }
        const float level = std::pow(std::min(1.f, std::hypot(side, mid) * 1.25f), .75f);
        const float angle = std::atan2(side, mid);
        auto& peak = peaks[(size_t)juce::roundToInt((angle + pi * .5f) / pi * (float)(bins - 1))];
        peak = std::max(peak, level);
        if (dot != nullptr) { dot->angle = angle; dot->level = level; }
    };
    bool received = false;
    ScopeFrame frameIn;
    while (proc.readScope(frameIn))
    {
        if (!received) { dots.clear(); received = true; }
        Dot dot{0, 0, random.nextFloat()};
        sector(peakIn, frameIn.inL, frameIn.inR, nullptr);
        sector(peakOut, frameIn.outL, frameIn.outR, &dot);
        if (dots.size() < 240 && dot.level > .02f) dots.push_back(dot);
    }
    if (!received) dots.clear();
    for (size_t i = 0; i < (size_t)bins; ++i)
    {
        levelIn[i] += (peakIn[i] - levelIn[i]) * (peakIn[i] > levelIn[i] ? .5f : .12f);
        levelOut[i] += (peakOut[i] - levelOut[i]) * (peakOut[i] > levelOut[i] ? .5f : .12f);
    }
    const bool active = proc.state.getRawParameterValue("bypass")->load() < .5f;
    const bool folded = proc.state.getRawParameterValue("mono")->load() > .5f;
    const float targetWidth = !active ? 1.f : folded ? 0.f : proc.state.getRawParameterValue("width")->load() / 100.f;
    const float targetDepth = active ? proc.state.getRawParameterValue("depth")->load() / 100.f : 0.f;
    shownWidth += (targetWidth - shownWidth) * .3f;
    shownDepth += (targetDepth - shownDepth) * .3f;
    inLevel = std::max(proc.inputPeak.exchange(0), inLevel * .88f);
    outLevel = std::max(proc.outputPeak.exchange(0), outLevel * .88f);
    shownCorrelation += (proc.correlation.load() - shownCorrelation) * .3f;
    // Le menu affiche le preset chargé ; une étoile dès qu'un potard a bougé depuis.
    const juce::String name = utf8(spatialPresets[(size_t)proc.currentPreset.load()].name) + (proc.presetUntouched() ? "" : " *");
    if (presets.getText() != name) presets.setText(name, juce::dontSendNotification);
    repaint();
}

juce::Path SpatialEditor::silhouette(const std::array<float, bins>& levels, float depthAmount, float push) const
{
    // Lissage entre secteurs voisins, puis bord lointain et bord proche reliés en courbe.
    std::array<juce::Point<float>, bins> farPoints, nearPoints;
    for (int i = 0; i < bins; ++i)
    {
        float sum = 0, weight = 0;
        for (int k = -3; k <= 3; ++k)
        {
            const int j = i + k;
            if (j < 0 || j >= bins) continue;
            const float w = 4.f - (float)std::abs(k);
            sum += levels[(size_t)j] * w; weight += w;
        }
        const float level = sum / weight, degrees = -90.f + 180.f * (float)i / (float)(bins - 1);
        farPoints[(size_t)i] = polar(degrees, std::min(fieldRadius, farEdge(level, depthAmount) + push * std::min(1.f, level * 5.f)));
        nearPoints[(size_t)(bins - 1 - i)] = polar(degrees, nearEdge(level, depthAmount));
    }
    juce::Path p;
    auto curve = [&p](const std::array<juce::Point<float>, bins>& points, bool start)
    {
        if (start) p.startNewSubPath(points[0]); else p.lineTo(points[0]);
        for (size_t i = 1; i + 1 < points.size(); ++i) p.quadraticTo(points[i], (points[i] + points[i + 1]) * .5f);
        p.lineTo(points.back());
    };
    curve(farPoints, true);
    curve(nearPoints, false);
    p.closeSubPath();
    return p;
}

void SpatialEditor::drawField(juce::Graphics& g, bool active)
{
    drawPlotFrame(g, frame);
    // zones hors phase, au-delà de L et de R
    for (float sign : {-1.f, 1.f})
    {
        juce::Path zone;
        zone.addPieSegment(originX - fieldRadius, originY - fieldRadius, fieldRadius * 2, fieldRadius * 2, sign * pi * .25f, sign * pi * .5f, 0);
        g.setColour(juce::Colours::black.withAlpha(.22f)); g.fillPath(zone);
    }
    // grille : arcs de distance, axes L / C / R
    g.setColour(juce::Colours::white.withAlpha(.07f));
    for (float f : {1.f / 3.f, 2.f / 3.f}) g.strokePath(ring(-90, 90, fieldRadius * f), juce::PathStrokeType(1));
    for (float d : {-45.f, 45.f}) g.drawLine({{originX, originY}, polar(d, fieldRadius)}, 1);
    g.setColour(juce::Colours::white.withAlpha(.12f));
    g.drawLine({{originX, originY}, polar(0, fieldRadius)}, 1);

    {
        juce::Graphics::ScopedSaveState clip(g);
        g.reduceClipRegion(juce::Rectangle<float>(originX - ringRadius, originY - ringRadius - 10, ringRadius * 2, ringRadius + 10).toNearestInt());

        // le signal d'entrée, en fantôme
        const float dashes[]{4.f, 5.f};
        juce::Path ghost;
        juce::PathStrokeType(1.2f).createDashedStroke(ghost, silhouette(levelIn, 0, 0), dashes, 2);
        g.setColour(textDim.withAlpha(.6f)); g.fillPath(ghost);

        // les réflexions : des fronts qui s'éloignent derrière le son
        if (active)
            for (int k = 3; k >= 1; --k)
            {
                g.setColour(accent.withAlpha(.3f / (float)k * std::min(1.f, shownDepth * 2.2f)));
                g.strokePath(silhouette(levelOut, shownDepth, (float)k * 21.f * shownDepth), juce::PathStrokeType(1.2f));
            }

        // le signal de sortie : forme bleu ardoise, contour à l'accent
        const auto shape = silhouette(levelOut, shownDepth, 0);
        g.setGradientFill(juce::ColourGradient(slate.darker(.4f).withAlpha(.55f), originX, originY, slate.brighter(.25f).withAlpha(active ? .95f : .5f), originX, originY - ringRadius, true));
        g.fillPath(shape);
        if (active) { g.setColour(accent.withAlpha(.16f)); g.strokePath(shape, roundStroke(6)); }
        g.setColour(active ? accent : textDim); g.strokePath(shape, roundStroke(1.8f));
        g.setColour(active ? accentSoft.withAlpha(.5f) : text.withAlpha(.25f));
        for (const auto& d : dots)
        {
            const float radius = nearEdge(d.level, shownDepth) + d.level * fieldRadius * (.95f - .36f * shownDepth) * (.55f + .45f * d.spread);
            g.fillRect(originX + std::sin(d.angle) * radius - .8f, originY - std::cos(d.angle) * radius - .8f, 1.7f, 1.7f);
        }
    }

    // anneau fin : l'ouverture donnée par Largeur, à l'accent
    const float open = shownWidth * 45.f; // 100 % = L et R, 200 % = hors phase
    g.setColour(juce::Colour(0xff2e3a4a)); g.strokePath(ring(-90, 90, ringRadius), roundStroke(2.6f));
    if (open > .5f)
    {
        const auto c = active ? accent : textDim;
        g.setColour(c.withAlpha(.18f)); g.strokePath(ring(-open, open, ringRadius), roundStroke(8));
        g.setColour(c); g.strokePath(ring(-open, open, ringRadius), roundStroke(2.6f));
    }

    // l'auditeur
    g.setColour(juce::Colour(0xff0b1420)); g.fillEllipse(originX - 8, originY - 8, 16, 16);
    g.setColour(text); g.drawEllipse(originX - 8, originY - 8, 16, 16, 2);

    // repères
    auto mark = [&g](const juce::String& s, juce::Point<float> at, juce::Font f, juce::Colour c) { text1(g, s, juce::Rectangle<float>(120, 18).withCentre(at), f, c); };
    mark("Centre", polar(0, ringRadius + 16), font(13), textDim);
    mark("Gauche", polar(-45, ringRadius + 26), font(13), textDim);
    mark("Droite", polar(45, ringRadius + 26), font(13), textDim);
    mark("trop large", {originX - ringRadius * .72f, originY - 12}, font(12), textFaint);
    mark("trop large", {originX + ringRadius * .72f, originY - 12}, font(12), textFaint);
    text1(g, "loin", {originX + 8, originY - fieldRadius + 2, 60, 16}, font(12), textFaint, juce::Justification::centredLeft);
    text1(g, "proche", {originX + 16, originY - 20, 60, 16}, font(12), textFaint, juce::Justification::centredLeft);
}

// Ce que la corrélation de sortie veut dire pour l'oreille, en mots simples.
juce::String SpatialEditor::monoVerdict() const
{
    if (outLevel <= .003f) return utf8("En attente de son");
    if (shownCorrelation < 0) return utf8("Attention : perte en mono");
    if (shownCorrelation < .25f) return utf8("Tr\xc3\xa8s large : v\xc3\xa9rifie en mono");
    return utf8("Compatible mono");
}
juce::Colour SpatialEditor::monoColour() const
{
    if (outLevel <= .003f) return textFaint;
    return shownCorrelation < 0 ? danger : shownCorrelation < .25f ? caution : ok;
}

void SpatialEditor::drawBottom(juce::Graphics& g, bool)
{
    drawControlLabel(g, "LARGEUR", 247, 547, width.isMouseOverOrDragging(), 13);
    drawControlLabel(g, "PROFONDEUR", 447, 517, depth.isMouseOverOrDragging());
    drawControlLabel(g, utf8("\xc3\x89""COUTE"), 580, 517, mono.isMouseOver());

    // garde-fou mono : à droite le son tient en mono, à gauche il s'y perd
    const float x0 = 650, w = 126, y = 458;
    g.setColour(juce::Colour(0xff1a2636)); g.fillRoundedRectangle(x0, y - 2, w, 4, 2);
    g.setColour(juce::Colours::white.withAlpha(.25f)); g.fillRect(x0 + w * .5f - .5f, y - 6, 1.f, 12.f);
    g.setColour(monoColour()); g.fillEllipse(x0 + w * (shownCorrelation + 1) * .5f - 5, y - 5, 10, 10);
    text1(g, "perte", {x0, y + 7, 60, 14}, font(11.5f), textFaint, juce::Justification::centredLeft);
    text1(g, "tient", {x0 + w - 60, y + 7, 60, 14}, font(11.5f), textFaint, juce::Justification::centredRight);
    text1(g, monoVerdict(), {x0 - 30, y + 24, w + 60, 18}, font(12.5f, true), monoColour());
    drawControlLabel(g, "MONO", x0 + w * .5f, 517);

    drawLevelRow(g, utf8("Entr\xc3\xa9""e"), 814, 459, 44, meterPosition(inLevel), juce::Colour(0xffb7c0cc));
    drawLevelRow(g, "Sortie", 814, 478, 44, meterPosition(outLevel), text);
}

void SpatialEditor::paint(juce::Graphics& g)
{
    g.addTransform(juce::AffineTransform::scale(scale));
    const bool active = proc.state.getRawParameterValue("bypass")->load() < .5f;
    drawBackground(g);
    drawHeader(g, logo, "Spatial");
    drawField(g, active);
    // sous l'écran : le bas protégé
    g.setColour(ok); g.fillEllipse(32, 366, 8, 8);
    text1(g, utf8("Basses gard\xc3\xa9""es au centre"), {46, 361, 300, 18}, font(12.5f), textDim, juce::Justification::centredLeft);
    drawBottom(g, active);
}
