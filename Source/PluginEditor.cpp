#include "PluginEditor.h"
#include "BinaryData.h"

// L'interface « navy » de la gamme Swell : repère fixe de 1040 × 585, mis à l'échelle (zoom 75 / 100 / 125 %).
namespace {
using namespace swellui;
// Couleur d'accent : cyan par défaut (toute la gamme), ou une autre teinte Swell au choix.
struct Theme { const char* name; juce::uint32 accent, soft; }; // name : clé interne, voir themeName()
const Theme themes[]{
    {"Rose", 0xfffe4e8e, 0xfff4b3cb},
    {"Lavande", 0xffa9b4ff, 0xffd9deff},
    {"Ambre", 0xfff4b765, 0xfff9dcb0},
    {"Menthe", 0xff4fd6a5, 0xffb5efd8},
    {"Bleu", 0xff6ec1ea, 0xffbfe4f6},
    {"Cyan", 0xff2ad4c8, 0xffa8efe9},
};
constexpr int themeCount = (int)std::size(themes), defaultTheme = 5;
juce::String themeName(int i)
{
    static const std::array<const char*, 3> names[]{
        {"Pink", "Rose", "Rosa"}, {"Lavender", "Lavande", "Lavanda"}, {"Amber", "Ambre", "Ámbar"},
        {"Mint", "Menthe", "Menta"}, {"Blue", "Bleu", "Azul"}, {"Cyan", "Cyan", "Cian"},
    };
    static_assert(std::size(names) == std::size(themes));
    const auto& n = names[juce::jlimit(0, themeCount - 1, i)];
    return swell::tr(n[0], n[1], n[2]);
}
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
using Words = std::array<const char*, 3>; // anglais, français, espagnol
juce::String say(const Words& w) { return swell::tr(w[0], w[1], w[2]); }
struct TutorialStep { Words title, body; juce::Rectangle<float> focus, card; };
const TutorialStep tutorialSteps[]{
    {{"The display", "L'écran", "La pantalla"},
     {"Your sound seen from above: you at the bottom, left and right on each side. "
      "The coloured shape is what comes out. The grey dotted line is what goes in.",
      "Ton son vu de dessus : toi en bas, la gauche et la droite de chaque côté. "
      "La forme colorée, c'est ce qui sort. Le pointillé gris, c'est ce qui entre.",
      "Tu sonido visto desde arriba: tú abajo, izquierda y derecha a cada lado. "
      "La forma de color es lo que sale. La línea gris punteada, lo que entra."},
     {30, 66, 979, 320}, {320, 396, 400, 172}},
    {{"Width", "Largeur", "Anchura"},
     {"Turn to widen or narrow the image. 100 % changes nothing, 0 % is mono. "
      "The low end always stays centred. Double-click to return to 100 %.",
      "Tourne pour ouvrir ou resserrer l'image. 100 % ne change rien, 0 % donne du mono. "
      "Le grave reste toujours au centre. Double-clic pour revenir à 100 %.",
      "Gira para abrir o cerrar la imagen. 100 % no cambia nada, 0 % da mono. "
      "Los graves siempre quedan en el centro. Doble clic para volver al 100 %."},
     {167, 392, 160, 172}, {360, 196, 400, 172}},
    {{"Depth", "Profondeur", "Profundidad"},
     {"Pushes the sound behind the mix, as if it moved away across the room. "
      "It's not a reverb: nothing lingers.",
      "Recule le son derrière le mix, comme s'il s'éloignait dans la pièce. "
      "Ce n'est pas une reverb : rien ne traîne.",
      "Aleja el sonido detrás de la mezcla, como si se alejara en la sala. "
      "No es una reverb: nada se arrastra."},
     {397, 420, 100, 114}, {520, 196, 400, 172}},
    {{"Presets", "Presets", "Presets"},
     {"Don't feel like searching? Pick your source (vocal, guitar, pad...) and start from there. "
      "A star appears as soon as you touch a knob.",
      "Pas envie de chercher ? Choisis ta source (voix, guitare, pad...) et pars de là. "
      "Une étoile apparaît dès que tu retouches un potard.",
      "¿Sin ganas de buscar? Elige tu fuente (voz, guitarra, pad...) y parte de ahí. "
      "Aparece una estrella en cuanto tocas un control."},
     {370, 4, 300, 40}, {320, 64, 400, 172}},
    {{"The mono safety net", "Le garde-fou mono", "La red de seguridad mono"},
     {"As long as it reads “Mono compatible” and the dot stays on the right, your sound holds up "
      "on a phone or in a club. The Mono button lets you hear it.",
      "Tant que c'est écrit « Compatible mono » et que le point reste à droite, ton son tient "
      "sur un téléphone ou en club. Le bouton Mono te le fait entendre.",
      "Mientras ponga «Compatible mono» y el punto quede a la derecha, tu sonido aguanta "
      "en un móvil o en un club. El botón Mono te lo deja oír."},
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
    setTitle(swell::tr("Guided tour", "Visite guidée", "Visita guiada"));
}
void TutorialOverlay::start() { showStep(0); }
void TutorialOverlay::showStep(int index)
{
    step = juce::jlimit(0, tutorialCount - 1, index);
    const bool last = step == tutorialCount - 1;
    next.setButtonText(last ? swell::tr("Let's go", "C'est parti", "¡Vamos!") : swell::tr("Next", "Suivant", "Siguiente"));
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
    text1(g, say(current.title), inner.withTrimmedTop(18).withHeight(24), font(17, true), text, juce::Justification::centredLeft);
    juce::AttributedString body;
    body.append(say(current.body), font(13.5f), text.withAlpha(.85f));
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
        sizes[i].setTooltip(swell::tr("Interface size: ", "Taille de l'interface : ", "Tamaño de la interfaz: ") + juce::String(sizeLevels[i]) + " %.");
        sizes[i].onClick = [this, i] { if (onSize) onSize(sizeLevels[i]); };
        addAndMakeVisible(sizes[i]);
    }
    close.setName("Primary");
    tour.setTooltip(swell::tr("Replays the five intro steps.", "Relance les cinq étapes de présentation.", "Repite los cinco pasos de presentación."));
    close.setTooltip(swell::tr("Back to the plugin.", "Revenir au plugin.", "Volver al plugin."));
    tour.onClick = [this] { if (onTutorial) onTutorial(); };
    close.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible(tour); addAndMakeVisible(close);
    setTitle(swell::tr("Settings", "Réglages", "Ajustes"));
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

    text1(g, swell::tr("Settings", "Réglages", "Ajustes"), {x, top + 18, w, 26}, font(20), text, left);

    heading(swell::tr("COLOUR", "COULEUR", "COLOR"), 62);
    for (int i = 0; i < themeCount; ++i)
    {
        const auto r = swatch(i);
        g.setColour(juce::Colour(themes[i].accent)); g.fillEllipse(r.reduced(5));
        if (i == theme) { g.setColour(text); g.drawEllipse(r, 1.8f); }
    }
    text1(g, themeName(theme), {swatch(themeCount).getX() + 4, swatch(0).getY(), 140, 32}, font(13.5f), textDim, left);

    heading(swell::tr("INTERFACE SIZE", "TAILLE DE L’INTERFACE", "TAMAÑO DE LA INTERFAZ"), 144);

    heading(swell::tr("VERSION", "VERSION", "VERSIÓN"), 222);
    line(version, 242);

    heading(swell::tr("LICENCE", "LICENCE", "LICENCIA"), 282);
    line(swell::tr("Activated with a Swell licence key (purchase or pass).", "Activée par clé de licence Swell (achat ou pass).", "Activada con una clave de licencia Swell (compra o pass)."), 302);
    line(swell::tr("Your key and computers: your account on swell-audio.fr", "Ta clé et tes ordinateurs : ton espace sur swell-audio.fr", "Tu clave y tus ordenadores: tu cuenta en swell-audio.fr"), 324, textDim);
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
    width.setTitle(swell::tr("Width", "Largeur", "Anchura")); depth.setTitle(swell::tr("Depth", "Profondeur", "Profundidad"));
    widthLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.state, "width", width);
    depthLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.state, "depth", depth);
    width.setDoubleClickReturnValue(true, 100); depth.setDoubleClickReturnValue(true, 0);
    width.setTooltip(swell::tr("Widens or narrows the stereo image. 100 % changes nothing, 0 % is mono. The bass stays centred. Double-click: 100 %.", "Ouvre ou resserre l'image stéréo. 100 % ne change rien, 0 % donne du mono. Les basses restent au centre. Double-clic : 100 %.", "Abre o cierra la imagen estéreo. 100 % no cambia nada, 0 % da mono. Los graves quedan en el centro. Doble clic: 100 %."));
    depth.setTooltip(swell::tr("Pushes the sound back in the mix, as if it moved away. It's not a reverb: nothing lingers. Double-click: 0 %.", "Recule le son dans le mix, comme s'il s'éloignait. Ce n'est pas une reverb : rien ne traîne. Double-clic : 0 %.", "Aleja el sonido en la mezcla, como si se alejara. No es una reverb: nada se arrastra. Doble clic: 0 %."));
    bypass.setName("Power"); bypass.setTitle("Bypass");
    mono.setName("Round"); mono.setTitle("Mono");
    for (auto* b : {&bypass, &mono}) { b->setClickingTogglesState(true); addAndMakeVisible(*b); }
    bypassLink = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.state, "bypass", bypass);
    mono.setTooltip(swell::tr("Listen to your output in mono, like on a phone. For checking only: remember to turn it off.", "Écoute ta sortie en mono, comme sur un téléphone. Ne sert qu'à vérifier : pense à l'éteindre.", "Escucha tu salida en mono, como en un móvil. Solo sirve para comprobar: acuérdate de apagarlo."));
    bypass.setTooltip(swell::tr("On: the effect is working. Off: the original sound, at the same level, to compare.", "Allumé : l'effet travaille. Éteint : le son d'origine, au même volume, pour comparer.", "Encendido: el efecto trabaja. Apagado: el sonido original, al mismo volumen, para comparar."));
    monoLink = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.state, "mono", mono);
    for (size_t i = 0; i < spatialPresets.size(); ++i) presets.addItem(spatialPresetName((int)i), (int)i + 1);
    presets.setTooltip(swell::tr("A starting point for your source (vocal, guitar, pad...). A star appears if you touch a knob.", "Un point de départ selon ta source (voix, guitare, pad...). Une étoile apparaît si tu retouches un potard.", "Un punto de partida según tu fuente (voz, guitarra, pad...). Aparece una estrella si tocas un control."));
    previous.setName("Prev"); next.setName("Next");
    previous.setTooltip(swell::tr("Previous preset", "Preset précédent", "Preset anterior")); next.setTooltip(swell::tr("Next preset", "Preset suivant", "Preset siguiente"));
    presets.setTitle("Preset");
    presets.onChange = [this] { if (presets.getSelectedId() > 0) proc.loadPreset(presets.getSelectedId() - 1); };
    const int count = (int)spatialPresets.size();
    previous.onClick = [this, count] { proc.loadPreset((proc.currentPreset.load() + count - 1) % count); };
    next.onClick = [this, count] { proc.loadPreset((proc.currentPreset.load() + 1) % count); };
    previous.setTitle(previous.getTooltip()); next.setTitle(next.getTooltip());
    for (auto* c : std::initializer_list<juce::Component*>{&presets, &previous, &next}) addAndMakeVisible(*c);
    gear.setName("Gear"); gear.setTitle(swell::tr("Settings", "Réglages", "Ajustes"));
    gear.setTooltip(swell::tr("Settings: colour, interface size, licence, guided tour.", "Réglages : couleur, taille de l'interface, licence, visite guidée.", "Ajustes: color, tamaño de la interfaz, licencia, visita guiada."));
    gear.onClick = [this] { showSettings(true); };
    zoom.setName("Zoom"); zoom.setTitle(swell::tr("Size", "Taille", "Tamaño")); zoom.setTooltip(swell::tr("Interface size", "Taille de l’interface", "Tamaño de la interfaz"));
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
    const juce::String name = spatialPresetName(proc.currentPreset.load()) + (proc.presetUntouched() ? "" : " *");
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
    mark(swell::tr("Centre", "Centre", "Centro"), polar(0, ringRadius + 16), font(13), textDim);
    mark(swell::tr("Left", "Gauche", "Izquierda"), polar(-45, ringRadius + 26), font(13), textDim);
    mark(swell::tr("Right", "Droite", "Derecha"), polar(45, ringRadius + 26), font(13), textDim);
    const auto tooWide = swell::tr("too wide", "trop large", "demasiado ancho");
    mark(tooWide, {originX - ringRadius * .72f, originY - 12}, font(12), textFaint);
    mark(tooWide, {originX + ringRadius * .72f, originY - 12}, font(12), textFaint);
    text1(g, swell::tr("far", "loin", "lejos"), {originX + 8, originY - fieldRadius + 2, 60, 16}, font(12), textFaint, juce::Justification::centredLeft);
    text1(g, swell::tr("near", "proche", "cerca"), {originX + 16, originY - 20, 60, 16}, font(12), textFaint, juce::Justification::centredLeft);
}

// Ce que la corrélation de sortie veut dire pour l'oreille, en mots simples.
juce::String SpatialEditor::monoVerdict() const
{
    if (outLevel <= .003f) return swell::tr("Waiting for sound", "En attente de son", "Esperando sonido");
    if (shownCorrelation < 0) return swell::tr("Warning: mono loss", "Attention : perte en mono", "Atención: pérdida en mono");
    if (shownCorrelation < .25f) return swell::tr("Very wide: check in mono", "Très large : vérifie en mono", "Muy ancho: revisa en mono");
    return swell::tr("Mono compatible", "Compatible mono", "Compatible mono");
}
juce::Colour SpatialEditor::monoColour() const
{
    if (outLevel <= .003f) return textFaint;
    return shownCorrelation < 0 ? danger : shownCorrelation < .25f ? caution : ok;
}

void SpatialEditor::drawBottom(juce::Graphics& g, bool)
{
    drawControlLabel(g, swell::tr("WIDTH", "LARGEUR", "ANCHURA"), 247, 547, width.isMouseOverOrDragging(), 13);
    drawControlLabel(g, swell::tr("DEPTH", "PROFONDEUR", "PROFUNDIDAD"), 447, 517, depth.isMouseOverOrDragging());
    drawControlLabel(g, swell::tr("LISTEN", "ÉCOUTE", "ESCUCHA"), 580, 517, mono.isMouseOver());

    // garde-fou mono : à droite le son tient en mono, à gauche il s'y perd
    const float x0 = 650, w = 126, y = 458;
    g.setColour(juce::Colour(0xff1a2636)); g.fillRoundedRectangle(x0, y - 2, w, 4, 2);
    g.setColour(juce::Colours::white.withAlpha(.25f)); g.fillRect(x0 + w * .5f - .5f, y - 6, 1.f, 12.f);
    g.setColour(monoColour()); g.fillEllipse(x0 + w * (shownCorrelation + 1) * .5f - 5, y - 5, 10, 10);
    text1(g, swell::tr("loss", "perte", "pérdida"), {x0, y + 7, 60, 14}, font(11.5f), textFaint, juce::Justification::centredLeft);
    text1(g, swell::tr("holds", "tient", "aguanta"), {x0 + w - 60, y + 7, 60, 14}, font(11.5f), textFaint, juce::Justification::centredRight);
    text1(g, monoVerdict(), {x0 - 30, y + 24, w + 60, 18}, font(12.5f, true), monoColour());
    drawControlLabel(g, "MONO", x0 + w * .5f, 517);

    drawLevelRow(g, swell::tr("Input", "Entrée", "Entrada"), 814, 459, 44, meterPosition(inLevel), juce::Colour(0xffb7c0cc));
    drawLevelRow(g, swell::tr("Output", "Sortie", "Salida"), 814, 478, 44, meterPosition(outLevel), text);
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
    text1(g, swell::tr("Bass kept in the centre", "Basses gardées au centre", "Graves en el centro"), {46, 361, 300, 18}, font(12.5f), textDim, juce::Justification::centredLeft);
    drawBottom(g, active);
}
