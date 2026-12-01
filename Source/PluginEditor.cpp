#include "PluginEditor.h"
#include "BinaryData.h"

// L'interface est dessinée dans un repère fixe de 1300 × 955, puis mise à l'échelle.
namespace {
constexpr float designW = 1300.f, designH = 955.f;
// Charte Swell Lead
const juce::Colour window{0xff1b1c20}, line{0xff2b2c30}, track{0xff34353a}, faceEdge{0xff3b3c42};
const juce::Colour button{0xff27262b}, buttonEdge{0xff3d3e44}, bar{0xff2a2b30};
const juce::Colour text{0xfff1f1f3}, soft{0xffc9cad0}, muted{0xffa3a4ab}, dim{0xff7d7e86};
const juce::Colour ok{0xff57d79e}, caution{0xfff4b765}, danger{0xffff6b6b};
// Couleur d'accent : un choix de l'utilisateur, parmi les teintes de la gamme Swell.
struct Theme { const char* name; juce::uint32 accent, soft; };
const Theme themes[]{
    {"Rose", 0xfffe4e8e, 0xfff4b3cb},
    {"Lavande", 0xffa9b4ff, 0xffd9deff},
    {"Ambre", 0xfff4b765, 0xfff9dcb0},
    {"Menthe", 0xff4fd6a5, 0xffb5efd8},
    {"Bleu", 0xff6ec1ea, 0xffbfe4f6},
};
constexpr int themeCount = (int)std::size(themes);
juce::Colour accent{themes[0].accent}, accentSoft{themes[0].soft};
// Tailles proposées dans les réglages (largeur en pixels ; la hauteur suit).
const int windowWidths[]{650, 845, 1040, 1300};
const char* const windowNames[]{"Petite", "Moyenne", "Grande", "Maxi"};
// Le champ stéréo : l'auditeur est en (originX, originY), le centre pointe vers le haut.
constexpr float originX = 650.f, originY = 679.f, ringRadius = 356.f, fieldRadius = 342.f;
constexpr float pi = juce::MathConstants<float>::pi;

juce::String utf8(const char* s) { return juce::String::fromUTF8(s); }
juce::Font font(float size, bool bold = false, float kerning = 0)
{
    juce::Font f(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
    f.setExtraKerningFactor(kerning);
    return f;
}
void label(juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, juce::Font f, juce::Colour colour, juce::Justification align = juce::Justification::centred)
{
    g.setColour(colour); g.setFont(f); g.drawText(s, r, align, false);
}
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
const juce::PathStrokeType rounded(float thickness) { return {thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded}; }
// Distance entre l'auditeur et le bord proche / lointain du son, selon la profondeur.
float nearEdge(float level, float depthAmount) { return depthAmount * .46f * fieldRadius * std::min(1.f, level * 5.f); }
float farEdge(float level, float depthAmount) { return nearEdge(level, depthAmount) + level * fieldRadius * (.95f - .36f * depthAmount); }
float meterPosition(float peak) { return juce::jlimit(0.f, 1.f, (juce::Decibels::gainToDecibels(peak, -60.f) + 48.f) / 48.f); }
}

// ───── Look ─────
SpatialLook::SpatialLook()
{
    setColour(juce::ComboBox::textColourId, text);
    setColour(juce::PopupMenu::backgroundColourId, window);
    setColour(juce::PopupMenu::textColourId, text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colour(0xff17080e));
}
void SpatialLook::drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    const auto r = juce::Rectangle<float>((float)w, (float)h).reduced(1);
    g.setColour(button); g.fillRoundedRectangle(r, 9);
    g.setColour(buttonEdge); g.drawRoundedRectangle(r, 9, 2);
    juce::Path arrow;
    const float x = (float)w - 30, y = (float)h * .5f;
    arrow.startNewSubPath(x - 8, y - 4); arrow.lineTo(x, y + 4); arrow.lineTo(x + 8, y - 4);
    g.setColour(soft); g.strokePath(arrow, rounded(2.5f));
}
juce::Font SpatialLook::getComboBoxFont(juce::ComboBox&) { return font(21, true); }
void SpatialLook::positionComboBoxText(juce::ComboBox& box, juce::Label& l)
{
    l.setBounds(18, 0, box.getWidth() - 62, box.getHeight());
    l.setFont(getComboBoxFont(box));
}
namespace {
juce::AttributedString tipText(const juce::String& s)
{
    juce::AttributedString a; a.append(s, font(15), text); a.setWordWrap(juce::AttributedString::byWord); return a;
}
}
juce::Rectangle<int> SpatialLook::getTooltipBounds(const juce::String& s, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    juce::TextLayout l; l.createLayout(tipText(s), 280.f);
    const int w = (int)std::ceil(l.getWidth()) + 24, h = (int)std::ceil(l.getHeight()) + 16;
    return juce::Rectangle<int>(pos.x - w / 2, pos.y + 20, w, h).constrainedWithin(parent);
}
void SpatialLook::drawTooltip(juce::Graphics& g, const juce::String& s, int w, int h)
{
    g.fillAll(window);
    g.setColour(buttonEdge); g.drawRect(0, 0, w, h);
    juce::TextLayout l; l.createLayout(tipText(s), (float)w - 24);
    l.draw(g, {12.f, 8.f, (float)w - 24, (float)h - 16});
}
void SpatialLook::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& slider)
{
    const auto centre = juce::Rectangle<float>((float)x, (float)y, (float)w, (float)h).getCentre();
    const float ringR = 101.f, faceR = 79.f, angle = start + pos * (end - start);
    juce::Path full, value;
    full.addCentredArc(centre.x, centre.y, ringR, ringR, 0, start, end, true);
    g.setColour(track); g.strokePath(full, rounded(10));
    if (pos > .004f)
    {
        value.addCentredArc(centre.x, centre.y, ringR, ringR, 0, start, angle, true);
        g.setColour(accent); g.strokePath(value, rounded(10));
    }
    const auto face = juce::Rectangle<float>(faceR * 2, faceR * 2).withCentre(centre);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2d2e33), centre.x, face.getY(), juce::Colour(0xff212227), centre.x, face.getBottom(), false));
    g.fillEllipse(face);
    g.setColour(faceEdge); g.drawEllipse(face, 2);
    g.setColour(accent);
    g.drawLine({centre.getPointOnCircumference(faceR - 24, angle), centre.getPointOnCircumference(faceR - 7, angle)}, 7);
    label(g, juce::String((int)std::round(slider.getValue())) + " %", face, font(27, true), text);
}
void SpatialLook::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool)
{
    const bool main = b.getName() == "Bypass", primary = b.getName() == "Primary", on = b.getToggleState();
    const auto r = b.getLocalBounds().toFloat().reduced(1);
    const float corner = main ? 11.f : 7.f;
    g.setColour(primary ? (over ? accent.brighter(.12f) : accent) : main && on ? accent : over ? button.brighter(.06f) : button);
    g.fillRoundedRectangle(r, corner);
    g.setColour(on || primary ? accent : buttonEdge);
    g.drawRoundedRectangle(r, corner, 2);
}
void SpatialLook::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool main = b.getName() == "Bypass", primary = b.getName() == "Primary", on = b.getToggleState();
    if (primary) { label(g, b.getButtonText(), b.getLocalBounds().toFloat(), font(19, true), juce::Colour(0xff17080e)); return; }
    if (b.getName() == "Settings")
    {
        // trois curseurs : l'icône des réglages
        const auto c = b.getLocalBounds().toFloat().getCentre();
        const float knobs[]{5.f, -6.f, 2.f};
        for (int i = 0; i < 3; ++i)
        {
            const float y = c.y + (float)(i - 1) * 9.f;
            g.setColour(soft); g.fillRoundedRectangle(c.x - 12, y - 1, 24, 2, 1);
            g.setColour(accent); g.fillEllipse(c.x + knobs[i] - 3.5f, y - 3.5f, 7, 7);
        }
        return;
    }
    label(g, b.getButtonText(), b.getLocalBounds().toFloat(), main ? font(25, true) : font(18, false, .02f),
          main ? (on ? juce::Colour(0xff17080e) : text) : (on ? accent : soft));
}

// ───── Visite guidée ─────
namespace {
struct TutorialStep { const char* title; const char* body; juce::Rectangle<float> focus, card; };
const TutorialStep tutorialSteps[]{
    {"L'\xc3\xa9""cran",
     "Ton son vu de dessus : toi en bas, la gauche et la droite de chaque c\xc3\xb4t\xc3\xa9. "
     "La forme color\xc3\xa9""e, c'est ce qui sort. Le pointill\xc3\xa9 gris, c'est ce qui entre.",
     {270, 268, 760, 440}, {390, 722, 520, 232}},
    {"Largeur",
     "Tourne pour ouvrir ou resserrer l'image. 100 % ne change rien, 0 % donne du mono. "
     "Le grave reste toujours au centre. Double-clic pour revenir \xc3\xa0 100 %.",
     {5, 326, 240, 340}, {268, 396, 520, 232}},
    {"Profondeur",
     "Recule le son derri\xc3\xa8re le mix, comme s'il s'\xc3\xa9loignait dans la pi\xc3\xa8""ce. "
     "Ce n'est pas une reverb : rien ne tra\xc3\xaene.",
     {1055, 326, 240, 340}, {512, 396, 520, 232}},
    {"Presets",
     "Pas envie de chercher ? Choisis ta source (voix, guitare, pad...) et pars de l\xc3\xa0. "
     "Une \xc3\xa9toile appara\xc3\xaet d\xc3\xa8s que tu retouches un potard.",
     {704, 58, 368, 76}, {628, 156, 520, 232}},
    {"Le garde-fou mono",
     "Tant que c'est \xc3\xa9""crit \xc2\xab Compatible mono \xc2\xbb et que le point reste \xc3\xa0 droite, ton son tient "
     "sur un t\xc3\xa9l\xc3\xa9phone ou en club. Le bouton Mono te le fait entendre.",
     {56, 730, 1188, 172}, {390, 510, 520, 232}},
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
    skip.setBounds(card.getX() + 24, card.getBottom() - 58, 120, 38);
    next.setBounds(card.getRight() - 24 - 170, card.getBottom() - 58, 170, 38);
}
void TutorialOverlay::paint(juce::Graphics& g)
{
    const auto& current = tutorialSteps[step];
    // voile sombre, percé autour de la zone expliquée
    juce::Path veil;
    veil.addRectangle(getLocalBounds().toFloat());
    veil.addRoundedRectangle(current.focus, 16);
    veil.setUsingNonZeroWinding(false);
    g.setColour(juce::Colour(0xff0a0a0c).withAlpha(.78f)); g.fillPath(veil);
    g.setColour(accent); g.drawRoundedRectangle(current.focus, 16, 3);

    g.setColour(window); g.fillRoundedRectangle(current.card, 14);
    g.setColour(buttonEdge); g.drawRoundedRectangle(current.card, 14, 2);
    const auto inner = current.card.reduced(24, 18);
    label(g, juce::String(step + 1) + " / " + juce::String(tutorialCount), inner.withHeight(22), font(16, false, .04f), accent, juce::Justification::centredLeft);
    label(g, utf8(current.title), inner.withTrimmedTop(24).withHeight(32), font(25, true), text, juce::Justification::centredLeft);
    juce::AttributedString body;
    body.append(utf8(current.body), font(18.5f), soft);
    body.setLineSpacing(4);
    body.draw(g, inner.withTrimmedTop(64).withTrimmedBottom(56));
}

// ───── Éditeur ─────
namespace {
// Réglage propre à la machine (pas à la session) : la visite ne s'ouvre seule qu'une fois.
juce::PropertiesFile::Options settingsLocation()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Swell Spatial"; o.folderName = "Swell-audio"; o.filenameSuffix = ".settings";
    o.osxLibrarySubFolder = "Application Support";
    return o;
}
}
// ───── Réglages ─────
SettingsOverlay::SettingsOverlay()
{
    for (size_t i = 0; i < sizes.size(); ++i)
    {
        sizes[i].setButtonText(windowNames[i]);
        sizes[i].setTooltip(utf8("Taille de la fen\xc3\xaatre : ") + juce::String(windowWidths[i]) + " pixels de large.");
        sizes[i].onClick = [this, i] { if (onSize) onSize(windowWidths[i]); };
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
namespace {
const juce::Rectangle<float> settingsCard{340, 180, 620, 595};
juce::Rectangle<float> swatch(int index) { return {settingsCard.getX() + 30 + (float)index * 62, settingsCard.getY() + 108, 44, 44}; }
}
void SettingsOverlay::update(int themeIndex, int windowWidth, const juce::String& versionLine)
{
    theme = themeIndex; version = versionLine;
    for (size_t i = 0; i < sizes.size(); ++i) sizes[i].setToggleState(std::abs(windowWidth - windowWidths[i]) <= 2, juce::dontSendNotification);
    repaint();
}
void SettingsOverlay::resized()
{
    const auto card = settingsCard.toNearestInt();
    for (int i = 0; i < (int)sizes.size(); ++i) sizes[(size_t)i].setBounds(card.getX() + 30 + i * 143, card.getY() + 216, 131, 40);
    tour.setBounds(card.getX() + 30, card.getBottom() - 64, 200, 40);
    close.setBounds(card.getRight() - 30 - 150, card.getBottom() - 64, 150, 40);
}
void SettingsOverlay::mouseDown(const juce::MouseEvent& e)
{
    for (int i = 0; i < themeCount; ++i)
        if (swatch(i).expanded(6).contains(e.position)) { if (onTheme) onTheme(i); return; }
    if (!settingsCard.contains(e.position) && onClose) onClose(); // clic à côté : on ferme
}
void SettingsOverlay::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff0a0a0c).withAlpha(.78f));
    g.setColour(window); g.fillRoundedRectangle(settingsCard, 16);
    g.setColour(buttonEdge); g.drawRoundedRectangle(settingsCard, 16, 2);
    const float x = settingsCard.getX() + 30, w = settingsCard.getWidth() - 60, top = settingsCard.getY();
    const auto left = juce::Justification::centredLeft;
    auto heading = [&](const juce::String& s, float y) { label(g, s, {x, top + y, w, 22}, font(17, true), muted, left); };
    auto line = [&](const juce::String& s, float y, juce::Colour c = soft) { label(g, s, {x, top + y, w, 26}, font(18.5f), c, left); };

    label(g, utf8("R\xc3\xa9glages"), {x, top + 22, w, 36}, font(27, true), text, left);

    heading("Couleur", 76);
    for (int i = 0; i < themeCount; ++i)
    {
        const auto r = swatch(i);
        g.setColour(juce::Colour(themes[i].accent)); g.fillEllipse(r.reduced(5));
        if (i == theme) { g.setColour(text); g.drawEllipse(r, 2.5f); }
    }
    label(g, themes[theme].name, {swatch(themeCount).getX() + 6, swatch(0).getY(), 200, 44}, font(18.5f), soft, left);

    heading(utf8("Taille de la fen\xc3\xaatre"), 184);
    line(utf8("Tu peux aussi tirer le coin de la fen\xc3\xaatre : la taille est m\xc3\xa9moris\xc3\xa9""e."), 266, muted);

    heading("Version", 318);
    line(version, 342);

    heading("Licence", 394);
    line(utf8("Activ\xc3\xa9""e par cl\xc3\xa9 de licence Swell (achat ou pass)."), 418);
    line(utf8("Ta cl\xc3\xa9 et tes ordinateurs : ton espace sur swell-audio.fr"), 444, muted);
}

void SpatialEditor::showSettings(bool show)
{
    if (show)
    {
        juce::String line = "Swell Spatial " JucePlugin_VersionString;
        if (proc.wrapperType != juce::AudioProcessor::wrapperType_Undefined)
            line << utf8("  \xc2\xb7  ") << juce::AudioProcessor::getWrapperTypeDescription(proc.wrapperType);
        line << utf8("  \xc2\xb7  ") << juce::SystemStats::getJUCEVersion();
        settingsPanel.update(themeIndex, getWidth(), line);
        settingsPanel.toFront(false);
    }
    settingsPanel.setVisible(show);
}
void SpatialEditor::applyTheme(int index, bool remember)
{
    themeIndex = juce::jlimit(0, themeCount - 1, index);
    accent = juce::Colour(themes[themeIndex].accent);
    accentSoft = juce::Colour(themes[themeIndex].soft);
    look.setColour(juce::PopupMenu::highlightedBackgroundColourId, accent);
    if (remember)
    {
        juce::PropertiesFile settings(settingsLocation());
        settings.setValue("theme", themeIndex);
        settings.saveIfNeeded();
    }
    if (settingsPanel.isVisible()) showSettings(true);
    repaint();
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
        slider->setRotaryParameters(pi * 1.25f, pi * 2.75f, true);
        addAndMakeVisible(*slider);
    }
    width.setTitle("Largeur"); depth.setTitle("Profondeur");
    widthLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.state, "width", width);
    depthLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.state, "depth", depth);
    width.setDoubleClickReturnValue(true, 100); depth.setDoubleClickReturnValue(true, 0);
    width.setTooltip(utf8("Ouvre ou resserre l'image st\xc3\xa9r\xc3\xa9o. 100 % ne change rien, 0 % donne du mono. Les basses restent au centre. Double-clic : 100 %."));
    depth.setTooltip(utf8("Recule le son dans le mix, comme s'il s'\xc3\xa9loignait. Ce n'est pas une reverb : rien ne tra\xc3\xaene. Double-clic : 0 %."));
    bypass.setName("Bypass"); mono.setName("Mono");
    for (auto* b : {&bypass, &mono}) { b->setClickingTogglesState(true); addAndMakeVisible(*b); }
    bypassLink = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.state, "bypass", bypass);
    mono.setTooltip(utf8("\xc3\x89""coute ta sortie en mono, comme sur un t\xc3\xa9l\xc3\xa9phone. Ne sert qu'\xc3\xa0 v\xc3\xa9rifier : pense \xc3\xa0 l'\xc3\xa9teindre."));
    bypass.setTooltip(utf8("Coupe l'effet pour comparer avec le son d'origine, au m\xc3\xaame volume."));
    monoLink = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.state, "mono", mono);
    for (size_t i = 0; i < spatialPresets.size(); ++i) presets.addItem(utf8(spatialPresets[i].name), (int)i + 1);
    presets.setTooltip(utf8("Un point de d\xc3\xa9part selon ta source (voix, guitare, pad...). Une \xc3\xa9toile appara\xc3\xaet si tu retouches un potard."));
    previous.setTooltip(utf8("Preset pr\xc3\xa9""c\xc3\xa9""dent")); next.setTooltip("Preset suivant");
    presets.setTitle("Preset");
    presets.onChange = [this] { if (presets.getSelectedId() > 0) proc.loadPreset(presets.getSelectedId() - 1); };
    const int count = (int)spatialPresets.size();
    previous.onClick = [this, count] { proc.loadPreset((proc.currentPreset.load() + count - 1) % count); };
    next.onClick = [this, count] { proc.loadPreset((proc.currentPreset.load() + 1) % count); };
    previous.setTitle("Preset precedent"); next.setTitle("Preset suivant");
    for (auto* c : std::initializer_list<juce::Component*>{&presets, &previous, &next}) addAndMakeVisible(*c);
    gear.setName("Settings"); gear.setTitle("Reglages");
    gear.setTooltip(utf8("R\xc3\xa9glages : couleur, taille de la fen\xc3\xaatre, licence, visite guid\xc3\xa9""e."));
    gear.onClick = [this] { showSettings(true); };
    addAndMakeVisible(gear);
    addChildComponent(settingsPanel);
    settingsPanel.onTheme = [this](int index) { applyTheme(index); };
    settingsPanel.onSize = [this](int w) { setSize(w, juce::roundToInt((float)w * designH / designW)); showSettings(true); };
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

    setResizable(true, true);
    setResizeLimits(650, 478, 1560, 1146);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio(designW / designH);
    // Couleur et taille de fenêtre sont retrouvées telles que l'utilisateur les a laissées.
    {
        juce::PropertiesFile settings(settingsLocation());
        applyTheme(settings.getIntValue("theme", 0), false);
        savedWidth = juce::jlimit(650, 1560, settings.getIntValue("width", 845));
    }
    setSize(savedWidth, juce::roundToInt((float)savedWidth * designH / designW));
    ScopeFrame discard; while (proc.readScope(discard)) {}
    proc.scopeActive = true;
    refresh(); // le menu de presets et l'écran sont justes dès la première image
    startTimerHz(30);
    if (!juce::PropertiesFile(settingsLocation()).getBoolValue("tutorialSeen", false)) showTutorial(true);
}
SpatialEditor::~SpatialEditor()
{
    proc.scopeActive = false; stopTimer();
    if (getWidth() != savedWidth)
    {
        juce::PropertiesFile settings(settingsLocation());
        settings.setValue("width", getWidth());
        settings.saveIfNeeded();
    }
    setLookAndFeel(nullptr);
}

void SpatialEditor::resized()
{
    scale = (float)getWidth() / designW;
    auto place = [this](juce::Component& c, int x, int y, int w, int h)
    {
        c.setTransform(juce::AffineTransform());
        c.setBounds(x, y, w, h);
        c.setTransform(juce::AffineTransform::scale(scale));
    };
    place(gear, 652, 70, 44, 52);
    place(tutorial, 0, 0, (int)designW, (int)designH);
    place(settingsPanel, 0, 0, (int)designW, (int)designH);
    place(previous, 716, 70, 44, 52);
    place(presets, 768, 70, 240, 52);
    place(next, 1016, 70, 44, 52);
    place(bypass, 1083, 64, 163, 63);
    place(width, 15, 391, 220, 220);
    place(depth, 1065, 391, 220, 220);
    place(mono, 1108, 743, 116, 37);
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
    ScopeFrame frame;
    while (proc.readScope(frame))
    {
        if (!received) { dots.clear(); received = true; }
        Dot dot{0, 0, random.nextFloat()};
        sector(peakIn, frame.inL, frame.inR, nullptr);
        sector(peakOut, frame.outL, frame.outR, &dot);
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
    // zones hors phase, au-delà de L et de R
    for (float sign : {-1.f, 1.f})
    {
        juce::Path zone;
        zone.addPieSegment(originX - fieldRadius, originY - fieldRadius, fieldRadius * 2, fieldRadius * 2, sign * pi * .25f, sign * pi * .5f, 0);
        g.setColour(juce::Colours::black.withAlpha(.16f)); g.fillPath(zone);
    }
    // grille : arcs de distance, axes L / C / R
    g.setColour(line);
    for (float f : {1.f / 3.f, 2.f / 3.f}) g.strokePath(ring(-90, 90, fieldRadius * f), juce::PathStrokeType(1.5f));
    for (float d : {-45.f, 0.f, 45.f}) g.drawLine({{originX, originY}, polar(d, fieldRadius)}, 1.5f);
    g.drawLine(originX - ringRadius + 8, originY, originX + ringRadius - 8, originY, 1.5f);

    {
        juce::Graphics::ScopedSaveState clip(g);
        g.reduceClipRegion(juce::Rectangle<float>(originX - ringRadius, originY - ringRadius - 10, ringRadius * 2, ringRadius + 10).toNearestInt());

        // le signal d'entrée, en fantôme
        const float dashes[]{6.f, 7.f};
        juce::Path ghost;
        juce::PathStrokeType(2).createDashedStroke(ghost, silhouette(levelIn, 0, 0), dashes, 2);
        g.setColour(juce::Colour(0xff5c5d65)); g.fillPath(ghost);

        // les réflexions : des fronts qui s'éloignent derrière le son
        if (active)
            for (int k = 3; k >= 1; --k)
            {
                g.setColour(accent.withAlpha(.34f / (float)k * std::min(1.f, shownDepth * 2.2f)));
                g.strokePath(silhouette(levelOut, shownDepth, (float)k * 30.f * shownDepth), juce::PathStrokeType(2));
            }

        // le signal de sortie
        const auto shape = silhouette(levelOut, shownDepth, 0);
        const auto fill = active ? accent : juce::Colour(0xffa0a0aa);
        g.setGradientFill(juce::ColourGradient(fill.withAlpha(active ? .14f : .06f), originX, originY, fill.withAlpha(active ? .52f : .22f), originX, originY - ringRadius, true));
        g.fillPath(shape);
        if (active) { g.setColour(accent.withAlpha(.16f)); g.strokePath(shape, rounded(11)); }
        g.setColour(active ? accent : juce::Colour(0xff8a8b93)); g.strokePath(shape, rounded(3));
        g.setColour(active ? accentSoft.withAlpha(.6f) : juce::Colour(0xffc8c8d2).withAlpha(.35f));
        for (const auto& d : dots)
        {
            const float radius = nearEdge(d.level, shownDepth) + d.level * fieldRadius * (.95f - .36f * shownDepth) * (.55f + .45f * d.spread);
            g.fillRect(originX + std::sin(d.angle) * radius - 1.f, originY - std::cos(d.angle) * radius - 1.f, 2.2f, 2.2f);
        }
    }

    // anneau : la piste grise du Lead ; en couleur, l'ouverture donnée par Largeur
    const float open = shownWidth * 45.f; // 100 % = L et R, 200 % = hors phase
    g.setColour(track); g.strokePath(ring(-90, 90, ringRadius), rounded(12));
    if (open > .5f) { g.setColour(active ? accent : juce::Colour(0xff77787f)); g.strokePath(ring(-open, open, ringRadius), rounded(12)); }

    // l'auditeur
    g.setColour(text); g.fillEllipse(originX - 9, originY - 9, 18, 18);
    g.setColour(juce::Colour(0xff6a6b72)); g.strokePath(ring(-90, 90, 17), juce::PathStrokeType(2));

    // repères
    auto mark = [&g](const juce::String& s, juce::Point<float> at, juce::Font f, juce::Colour c) { label(g, s, juce::Rectangle<float>(120, 30).withCentre(at), f, c); };
    mark("Centre", polar(0, ringRadius + 32), font(19, true), soft);
    mark("Gauche", polar(-45, ringRadius + 40), font(19, true), soft);
    mark("Droite", polar(45, ringRadius + 40), font(19, true), soft);
    mark("trop large", {originX - ringRadius * .7f, originY - 18}, font(15), dim);
    mark("trop large", {originX + ringRadius * .7f, originY - 18}, font(15), dim);
    label(g, "loin", {originX + 10, originY - fieldRadius + 4, 80, 24}, font(15), dim, juce::Justification::centredLeft);
    label(g, "proche", {originX + 26, originY + 4, 80, 24}, font(15), dim, juce::Justification::centredLeft);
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
    if (outLevel <= .003f) return dim;
    return shownCorrelation < 0 ? danger : shownCorrelation < .25f ? caution : ok;
}

void SpatialEditor::drawMeters(juce::Graphics& g)
{
    const float y = 873;
    auto level = [&](float x, float w, float amount, juce::Colour colour)
    {
        g.setColour(bar); g.fillRoundedRectangle(x, y, w, 14, 7);
        if (amount > .01f) { g.setColour(colour); g.fillRoundedRectangle(x, y, std::max(14.f, w * amount), 14, 7); }
    };
    label(g, utf8("Entr\xc3\xa9""e"), {77, y - 6, 80, 26}, font(18), soft, juce::Justification::centredLeft);
    level(157, 267, meterPosition(inLevel), juce::Colour(0xffb7b7c1));
    // repère mono : à droite le son tient en mono, à gauche il s'y perd
    label(g, "Mono", {478, y - 6, 80, 26}, font(18), soft, juce::Justification::centredLeft);
    g.setColour(bar); g.fillRoundedRectangle(560, y, 265, 14, 7);
    g.setColour(juce::Colour(0xff45464c)); g.fillRect(692.f, y - 5, 2.f, 24.f);
    g.setColour(monoColour()); g.fillEllipse(560 + 265 * (shownCorrelation + 1) * .5f - 8, y - 1, 16, 16);
    label(g, "perte", {560, y + 18, 120, 20}, font(14), dim, juce::Justification::centredLeft);
    label(g, "tient", {705, y + 18, 120, 20}, font(14), dim, juce::Justification::centredRight);
    label(g, "Sortie", {880, y - 6, 80, 26}, font(18), soft, juce::Justification::centredLeft);
    level(960, 267, meterPosition(outLevel), juce::Colour(0xffeeeef0));
}

void SpatialEditor::paint(juce::Graphics& g)
{
    g.fillAll(window);
    g.addTransform(juce::AffineTransform::scale(scale));
    const bool active = proc.state.getRawParameterValue("bypass")->load() < .5f;
    const auto left = juce::Justification::centredLeft;

    // en-tête, commun à la gamme Swell
    g.setOpacity(1);
    g.drawImage(logo, {56, 56, 72, 65}, juce::RectanglePlacement::centred);
    label(g, "swell", {147, 42, 160, 56}, font(46, true), text, left);
    label(g, "AUDIO", {148, 101, 160, 24}, font(16, false, .32f), soft, left);
    g.setColour(line); g.fillRect(306.f, 57.f, 2.f, 74.f);
    label(g, "Spatial", {338, 58, 500, 64}, font(48, true), text, left);
    g.setColour(line); g.fillRect(0.f, 176.f, designW, 2.f);

    label(g, utf8("Ta st\xc3\xa9r\xc3\xa9o \xc3\xa0 la bonne taille. Le centre intact."), {0, 193, designW, 30}, font(21, false, .02f), muted);
    label(g, "Largeur", {0, 342, 250, 32}, font(24, true), text);
    label(g, "Ouvre l'image", {0, 626, 250, 30}, font(19, false, .02f), muted);
    label(g, "Profondeur", {1050, 342, 250, 32}, font(24, true), text);
    label(g, "Recule le son", {1050, 626, 250, 30}, font(19, false, .02f), muted);

    drawField(g, active);

    // sous l'écran : le bas protégé, et la phase mesurée sur la sortie
    g.setColour(ok); g.fillEllipse(77, 754, 15, 15);
    label(g, utf8("Basses gard\xc3\xa9""es au centre"), {103, 748, 300, 28}, font(18), soft, left);
    label(g, monoVerdict(), {300, 747, 700, 30}, font(21, true), monoColour());

    g.setColour(line); g.fillRect(0.f, 832.f, designW, 2.f);
    drawMeters(g);
    label(g, utf8("v" JucePlugin_VersionString " \xc2\xb7 par @sevyondatracks"), {868, 920, 400, 24}, font(17, false, .02f), dim, juce::Justification::centredRight);
}
