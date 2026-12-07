#include "PluginEditor.h"

using namespace BackVerbUI;

//==============================================================================
// ReverseEnvelopeDisplay
//==============================================================================
void ReverseEnvelopeDisplay::setSyncIndex (int newIndex)
{
    newIndex = juce::jlimit (0, 3, newIndex);
    if (syncIndex != newIndex)
    {
        syncIndex = newIndex;
        repaint();
    }
}

void ReverseEnvelopeDisplay::setSwell (float newSwellPercent)
{
    newSwellPercent = juce::jlimit (0.0f, 100.0f, newSwellPercent);
    if (! juce::approximatelyEqual (swell, newSwellPercent))
    {
        swell = newSwellPercent;
        repaint();
    }
}

void ReverseEnvelopeDisplay::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    if (b.getWidth() < 8.0f || b.getHeight() < 8.0f)
        return;

    const float sc = b.getHeight() / 125.0f;
    const float corner = 8.0f * sc;
    const auto& th = themeOf (*this);

    juce::Path clip;
    clip.addRoundedRectangle (b, corner);

    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (clip, juce::AffineTransform());

    // fondo
    g.fillAll (th.displayBg);

    // ---- rejilla vertical sincronizada al compás (1 línea por pulso, 4 pulsos = 1 compás)
    static constexpr int beatsPerView[4] = { 2, 4, 8, 16 };
    const int numBeats = beatsPerView[syncIndex];

    // líneas horizontales de referencia
    g.setColour (th.accent.withAlpha (0.05f));
    for (int i = 1; i < 4; ++i)
        g.drawHorizontalLine (juce::roundToInt (b.getY() + b.getHeight() * (float) i * 0.25f), b.getX(), b.getRight());

    for (int i = 0; i <= numBeats; ++i)
    {
        const float x = b.getX() + b.getWidth() * (float) i / (float) numBeats;
        const bool barLine = (i % 4) == 0;

        g.setColour (th.accent.withAlpha (barLine ? 0.26f : 0.08f));
        g.drawLine (x, b.getY(), x, b.getBottom(), barLine ? 1.2f : 1.0f);

        // subdivisiones de medio pulso solo en vistas cortas
        if (numBeats <= 4 && i < numBeats)
        {
            const float xs = x + b.getWidth() / (float) numBeats * 0.5f;
            g.setColour (th.accent.withAlpha (0.04f));
            g.drawLine (xs, b.getY(), xs, b.getBottom(), 1.0f);
        }
    }

    // ---- envolvente exponencial creciente (simétrica respecto al eje central)
    const float midY = b.getCentreY();
    const float halfH = b.getHeight() * 0.42f;
    const float k = 1.0f + swell * 0.06f;              // SWELL: más alto = subida más tardía y brusca
    const float denom = std::exp (k) - 1.0f;
    auto env = [k, denom] (float t) { return (std::exp (k * t) - 1.0f) / denom; };

    const int steps = juce::jmax (2, juce::roundToInt (b.getWidth() / 2.0f));

    juce::Path upper, lower, shape;
    for (int i = 0; i <= steps; ++i)
    {
        const float t = (float) i / (float) steps;
        const float x = b.getX() + t * b.getWidth();
        const float y = midY - env (t) * halfH;
        if (i == 0) upper.startNewSubPath (x, y); else upper.lineTo (x, y);
    }
    for (int i = 0; i <= steps; ++i)
    {
        const float t = (float) i / (float) steps;
        const float x = b.getX() + t * b.getWidth();
        const float y = midY + env (t) * halfH;
        if (i == 0) lower.startNewSubPath (x, y); else lower.lineTo (x, y);
    }

    shape = upper;
    for (int i = steps; i >= 0; --i)
    {
        const float t = (float) i / (float) steps;
        shape.lineTo (b.getX() + t * b.getWidth(), midY + env (t) * halfH);
    }
    shape.closeSubPath();

    // relleno degradado translúcido
    juce::ColourGradient fill (th.accent.withAlpha (0.42f), 0.0f, midY - halfH,
                               th.accent.withAlpha (0.42f), 0.0f, midY + halfH, false);
    fill.addColour (0.5, th.accent.withAlpha (0.06f));
    g.setGradientFill (fill);
    g.fillPath (shape);

    // eje central
    g.setColour (th.accent.withAlpha (0.12f));
    g.drawHorizontalLine (juce::roundToInt (midY), b.getX(), b.getRight());

    // textura de onda de audio (barras modeladas por la envolvente)
    const float barStep = juce::jmax (2.0f, 3.0f * sc);
    g.setColour (th.accent.withAlpha (0.40f));
    int idx = 0;
    for (float x = b.getX() + barStep * 0.5f; x < b.getRight(); x += barStep, ++idx)
    {
        const float t = (x - b.getX()) / b.getWidth();
        float rnd = std::sin ((float) idx * 12.9898f) * 43758.5453f;
        rnd -= std::floor (rnd);

        const float bh = env (t) * halfH * (0.35f + 0.65f * rnd);
        g.drawLine (x, midY - bh, x, midY + bh, juce::jmax (1.0f, 1.5f * sc));
    }

    // contorno
    g.setColour (th.accent);
    g.strokePath (upper, juce::PathStrokeType (2.0f * sc, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (th.accent.withAlpha (0.50f));
    g.strokePath (lower, juce::PathStrokeType (1.5f * sc, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // marcador del punto de impacto (final de la transición)
    g.setColour (th.accent.withAlpha (0.65f));
    g.drawLine (b.getRight() - 1.0f, b.getY(), b.getRight() - 1.0f, b.getBottom(), 2.0f);

    // etiqueta de duración
    static const char* names[4] = { "REVERSE  |  1/2", "REVERSE  |  1 BAR", "REVERSE  |  2 BARS", "REVERSE  |  4 BARS" };
    g.setColour (th.textDim);
    g.setFont (Fonts::mono (10.5f * sc, true));
    g.drawText (names[syncIndex], juce::Rectangle<float> (b.getX() + 10.0f * sc, b.getY() + 6.0f * sc, 200.0f * sc, 14.0f * sc),
                juce::Justification::centredLeft, false);

    // borde
    g.setColour (th.track);
    g.drawRoundedRectangle (b.reduced (0.5f), corner, 1.0f);
}

//==============================================================================
// KnobComponent
//==============================================================================
namespace
{
    juce::String formatValue (KnobComponent::Format f, double v)
    {
        switch (f)
        {
            case KnobComponent::Format::Seconds:
                return v < 1.0 ? juce::String (juce::roundToInt (v * 1000.0)) + " ms"
                               : juce::String (v, 2) + " s";
            case KnobComponent::Format::Percent:
                return juce::String (v, 1) + " %";
            case KnobComponent::Format::Hertz:
                return v >= 1000.0 ? juce::String (v / 1000.0, 2) + " kHz"
                                   : juce::String (juce::roundToInt (v)) + " Hz";
        }
        return {};
    }

    double parseValue (KnobComponent::Format f, const juce::String& text)
    {
        const auto t = text.trim().toLowerCase();
        double n = t.getDoubleValue();

        if (f == KnobComponent::Format::Seconds && t.endsWith ("ms"))
            n /= 1000.0;
        else if (f == KnobComponent::Format::Hertz && t.contains ("k"))
            n *= 1000.0;

        return n;
    }
}

KnobComponent::KnobComponent (juce::AudioProcessorValueTreeState& apvts,
                              const juce::String& paramID,
                              const juce::String& titleText,
                              Format format)
    : title (titleText)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setRotaryParameters ({ juce::MathConstants<float>::pi * 1.25f,
                                  juce::MathConstants<float>::pi * 2.75f,
                                  true });
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);

    // Shift = ajuste fino (modo velocidad); doble clic = valor por defecto
    slider.setVelocityBasedMode (false);
    slider.setVelocityModeParameters (1.0, 1, 0.0, true, juce::ModifierKeys::shiftKeyModifier);

    addAndMakeVisible (slider);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramID, slider);

    // Después del attachment: éste reescribe las funciones de texto del slider
    slider.textFromValueFunction = [format] (double v) { return formatValue (format, v); };
    slider.valueFromTextFunction = [format] (const juce::String& s) { return parseValue (format, s); };

    if (auto* p = apvts.getParameter (paramID))
        slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));

    slider.updateText();
}

void KnobComponent::paint (juce::Graphics& g)
{
    const auto& th = themeOf (*this);
    const float h = (float) getHeight();

    g.setColour (th.textDim);
    g.setFont (Fonts::ui (juce::jmax (10.0f, h * 0.095f), true).withExtraKerningFactor (0.14f));
    g.drawText (title, 0, 0, getWidth(), juce::roundToInt (h * 0.14f), juce::Justification::centred, false);
}

void KnobComponent::resized()
{
    const int titleH = juce::roundToInt ((float) getHeight() * 0.14f);
    const int textH  = juce::jmax (16, juce::roundToInt ((float) getHeight() * 0.17f));

    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, juce::roundToInt ((float) getWidth() * 0.8f), textH);
    slider.setBounds (0, titleH, getWidth(), getHeight() - titleH);
}

//==============================================================================
// Presets de interfaz (solo escriben parámetros del APVTS)
//==============================================================================
namespace
{
    struct Preset { const char* name; float decay, swell, filter, mix; int sync; };

    constexpr Preset presets[] =
    {
        { "Init",         2.0f, 60.0f,  8000.0f, 35.0f, 1 },
        { "Vocal Swell",  3.0f, 70.0f,  6000.0f, 40.0f, 2 },
        { "Short Riser",  1.2f, 45.0f, 12000.0f, 30.0f, 0 },
        { "Dreamy Wash",  5.5f, 80.0f,  4500.0f, 55.0f, 3 },
        { "Hard Pull",    1.8f, 90.0f, 10000.0f, 45.0f, 1 }
    };
}

//==============================================================================
// BackVerbAudioProcessorEditor
//==============================================================================
BackVerbAudioProcessorEditor::BackVerbAudioProcessorEditor (BackVerbAudioProcessor& p)
    : AudioProcessorEditor (&p),
      processorRef (p),
      apvts (p.apvts),
      decayKnob  (p.apvts, BackVerb::ParamID::decay,  "DECAY",  KnobComponent::Format::Seconds),
      swellKnob  (p.apvts, BackVerb::ParamID::swell,  "SWELL",  KnobComponent::Format::Percent),
      filterKnob (p.apvts, BackVerb::ParamID::filter, "FILTER", KnobComponent::Format::Hertz),
      mixKnob    (p.apvts, BackVerb::ParamID::mix,    "MIX",    KnobComponent::Format::Percent)
{
    setLookAndFeel (&laf);
    laf.setTheme (computeTheme());   // tema guardado en el estado (por defecto: Street Lime)

    // ---- cabecera
    for (int i = 0; i < (int) std::size (presets); ++i)
        presetBox.addItem (presets[(size_t) i].name, i + 1);
    presetBox.setSelectedId (1, juce::dontSendNotification);
    presetBox.onChange = [this] { applyPreset (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    addAndMakeVisible (bypassButton);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, BackVerb::ParamID::bypass, bypassButton);

    addAndMakeVisible (paletteButton);
    paletteButton.onClick = [this] { showThemeMenu(); };

    // ---- visualizador
    addAndMakeVisible (display);

    // ---- pastillas de duración (mutuamente excluyentes)
    static const char* syncNames[4] = { "1/2", "1 BAR", "2 BARS", "4 BARS" };
    for (size_t i = 0; i < syncButtons.size(); ++i)
    {
        auto& btn = syncButtons[i];
        btn.setButtonText (syncNames[i]);
        btn.setClickingTogglesState (true);
        btn.setRadioGroupId (1001);
        btn.onClick = [this, i]
        {
            if (syncButtons[i].getToggleState() && syncAttachment != nullptr)
                syncAttachment->setValueAsCompleteGesture ((float) i);
        };
        addAndMakeVisible (btn);
    }

    syncAttachment = std::make_unique<juce::ParameterAttachment> (
        *apvts.getParameter (BackVerb::ParamID::sync),
        [this] (float v)
        {
            const int idx = juce::jlimit (0, 3, juce::roundToInt (v));
            syncButtons[(size_t) idx].setToggleState (true, juce::dontSendNotification);
            display.setSyncIndex (idx);
        });
    syncAttachment->sendInitialUpdate();

    swellAttachment = std::make_unique<juce::ParameterAttachment> (
        *apvts.getParameter (BackVerb::ParamID::swell),
        [this] (float v) { display.setSwell (v); });
    swellAttachment->sendInitialUpdate();

    // ---- perillas
    addAndMakeVisible (decayKnob);
    addAndMakeVisible (swellKnob);
    addAndMakeVisible (filterKnob);
    addAndMakeVisible (mixKnob);

    apvts.state.addListener (this);   // restaura el tema si el host recarga el estado

    // ---- ventana redimensionable manteniendo 700x480
    setResizable (true, true);
    setResizeLimits (560, 384, 1400, 960);
    getConstrainer()->setFixedAspectRatio (700.0 / 480.0);
    setSize (700, 480);
}

BackVerbAudioProcessorEditor::~BackVerbAudioProcessorEditor()
{
    apvts.state.removeListener (this);
    cancelPendingUpdate();
    setLookAndFeel (nullptr);
}

void BackVerbAudioProcessorEditor::applyPreset (int index)
{
    if (index < 0 || index >= (int) std::size (presets))
        return;

    const auto& pr = presets[(size_t) index];

    auto setParam = [this] (const char* id, float value)
    {
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
    };

    setParam (BackVerb::ParamID::decay,  pr.decay);
    setParam (BackVerb::ParamID::swell,  pr.swell);
    setParam (BackVerb::ParamID::filter, pr.filter);
    setParam (BackVerb::ParamID::mix,    pr.mix);
    setParam (BackVerb::ParamID::sync,   (float) pr.sync);
}

//==============================================================================
void BackVerbAudioProcessorEditor::paint (juce::Graphics& g)
{
    const float s = uiScale;
    const auto& th = laf.getTheme();

    g.fillAll (th.background);

    for (auto* r : { &headerPanel, &displayPanel, &syncPanel, &knobPanel })
        laf.drawPanel (g, *r, s);

    // ---- logo (barras de amplitud creciente) + título
    {
        const float bw = 3.4f * s, gap = 1.6f * s;
        const float logoH = 24.0f * s;
        const float x0 = 30.0f * s;
        const float yBottom = headerPanel.getCentreY() + logoH * 0.5f;
        static constexpr float fr[5] = { 0.22f, 0.38f, 0.58f, 0.80f, 1.00f };

        for (int i = 0; i < 5; ++i)
        {
            g.setColour (th.accent.withAlpha (0.45f + 0.55f * (float) i / 4.0f));
            const float bh = logoH * fr[i];
            g.fillRoundedRectangle (x0 + (float) i * (bw + gap), yBottom - bh, bw, bh, bw * 0.5f);
        }

        g.setColour (th.text);
        g.setFont (juce::Font (juce::FontOptions (21.0f * s, juce::Font::bold).withKerningFactor (0.14f)));
        g.drawText ("BACKVERB",
                    juce::Rectangle<float> (64.0f * s, headerPanel.getY(), 160.0f * s, headerPanel.getHeight()).toNearestInt(),
                    juce::Justification::centredLeft, false);
    }

    // ---- etiqueta de la barra de duración
    g.setColour (th.textDim);
    g.setFont (juce::Font (juce::FontOptions (11.5f * s, juce::Font::bold).withKerningFactor (0.14f)));
    g.drawText ("TRANSITION",
                juce::Rectangle<float> (32.0f * s, syncPanel.getY(), 110.0f * s, syncPanel.getHeight()).toNearestInt(),
                juce::Justification::centredLeft, false);
}

void BackVerbAudioProcessorEditor::resized()
{
    uiScale = (float) getWidth() / 700.0f;
    const float s = uiScale;

    auto R = [s] (float x, float y, float w, float h)
    {
        return juce::Rectangle<float> (x * s, y * s, w * s, h * s);
    };

    headerPanel  = R (16.0f,  16.0f, 668.0f,  52.0f);
    displayPanel = R (16.0f,  80.0f, 668.0f, 141.0f);
    syncPanel    = R (16.0f, 233.0f, 668.0f,  56.0f);
    knobPanel    = R (16.0f, 301.0f, 668.0f, 163.0f);

    // cabecera: logo/título (paint) | presets centrados | bypass a la derecha
    presetBox.setBounds    (R (240.0f, 27.0f, 220.0f, 30.0f).toNearestInt());
    bypassButton.setBounds (R (578.0f, 27.0f,  92.0f, 30.0f).toNearestInt());
    paletteButton.setBounds (R (542.0f, 28.0f, 28.0f, 28.0f).toNearestInt());

    // visualizador (125 px de alto en escala 1:1)
    display.setBounds (R (24.0f, 88.0f, 652.0f, 125.0f).toNearestInt());

    // pastillas de duración
    for (size_t i = 0; i < syncButtons.size(); ++i)
        syncButtons[i].setBounds (R (150.0f + (float) i * 130.0f, 245.0f, 122.0f, 32.0f).toNearestInt());

    // fila de perillas
    KnobComponent* knobs[4] = { &decayKnob, &swellKnob, &filterKnob, &mixKnob };
    for (int i = 0; i < 4; ++i)
        knobs[i]->setBounds (R (16.0f + (float) i * 167.0f + 10.0f, 311.0f, 147.0f, 143.0f).toNearestInt());
}

//==============================================================================
// PaletteButton: ícono de paleta de pintura dibujado en vectores
//==============================================================================
void PaletteButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto& th = themeOf (*this);

    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float corner = r.getHeight() * 0.30f;

    g.setColour (highlighted || down ? th.raised.brighter (0.12f) : th.raised);
    g.fillRoundedRectangle (r, corner);
    g.setColour (highlighted || down ? th.accent : th.border);
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);

    // cuerpo de la paleta + agujero del pulgar
    const auto icon = r.reduced (r.getHeight() * 0.22f);
    const auto c = icon.getCentre();
    const float rad = icon.getWidth() * 0.5f;

    g.setColour (th.text);
    g.drawEllipse (icon, 1.5f);
    g.drawEllipse (juce::Rectangle<float> (rad * 0.50f, rad * 0.50f)
                       .withCentre ({ c.x + rad * 0.45f, c.y + rad * 0.55f }), 1.3f);

    // gotas de color
    const juce::Colour dots[4] = { th.accent, th.text, th.bypassLed, th.textDim };
    const juce::Point<float> offs[4] = { { -0.52f, 0.10f }, { -0.30f, -0.44f }, { 0.15f, -0.54f }, { 0.54f, -0.14f } };
    const float pr = rad * 0.17f;

    for (int i = 0; i < 4; ++i)
    {
        g.setColour (dots[i]);
        g.fillEllipse (c.x + offs[i].x * rad - pr, c.y + offs[i].y * rad - pr, pr * 2.0f, pr * 2.0f);
    }
}

//==============================================================================
// Temas de color: estado persistente en apvts.state (ValueTree), solo hilo de mensajes
//==============================================================================
namespace
{
    const juce::Identifier themeIndexId   ("themeIndex");
    const juce::Identifier customAccentId ("customAccent");

    // ColourSelector que notifica cada cambio de color en vivo
    class AccentPicker : public juce::ColourSelector,
                         private juce::ChangeListener
    {
    public:
        AccentPicker (juce::Colour initial, const Theme& theme, std::function<void (juce::Colour)> onColourChanged)
            : juce::ColourSelector (juce::ColourSelector::showColourAtTop
                                        | juce::ColourSelector::showSliders
                                        | juce::ColourSelector::showColourspace, 4, 7),
              callback (std::move (onColourChanged))
        {
            setColour (juce::ColourSelector::backgroundColourId, theme.panel);
            setColour (juce::ColourSelector::labelTextColourId,  theme.text);
            setCurrentColour (initial, juce::dontSendNotification);
            addChangeListener (this);
            setSize (250, 300);
        }

        ~AccentPicker() override { removeChangeListener (this); }

    private:
        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            if (callback)
                callback (getCurrentColour());
        }

        std::function<void (juce::Colour)> callback;
    };
}

Theme BackVerbAudioProcessorEditor::computeTheme() const
{
    const int index = juce::jlimit (0, Theme::numPresets - 1, (int) apvts.state.getProperty (themeIndexId, 0));
    auto theme = Theme::preset (index);

    const auto hex = apvts.state.getProperty (customAccentId, juce::String()).toString();
    if (hex.isNotEmpty())
        theme = theme.withAccent (juce::Colour::fromString (hex));

    return theme;
}

void BackVerbAudioProcessorEditor::applyTheme (const Theme& newTheme)
{
    const auto& current = laf.getTheme();
    if (newTheme == current)
        return;

    const bool accentOnly = newTheme.sameSurfaces (current);
    laf.setTheme (newTheme);

    if (accentOnly)
        repaint();                  // cambio de acento en vivo (arrastre del selector)
    else
        sendLookAndFeelChange();    // cambio de tema: recrea textos de perillas/combos y repinta todo
}

void BackVerbAudioProcessorEditor::selectThemePreset (int index)
{
    apvts.state.setProperty (themeIndexId, juce::jlimit (0, Theme::numPresets - 1, index), nullptr);
    apvts.state.removeProperty (customAccentId, nullptr);
    applyTheme (computeTheme());
}

void BackVerbAudioProcessorEditor::setCustomAccent (juce::Colour newAccent)
{
    apvts.state.setProperty (customAccentId, newAccent.withAlpha (1.0f).toString(), nullptr);
    applyTheme (computeTheme());
}

void BackVerbAudioProcessorEditor::showThemeMenu()
{
    const bool hasCustom = apvts.state.getProperty (customAccentId, juce::String()).toString().isNotEmpty();
    const int current = juce::jlimit (0, Theme::numPresets - 1, (int) apvts.state.getProperty (themeIndexId, 0));

    juce::PopupMenu menu;
    for (int i = 0; i < Theme::numPresets; ++i)
        menu.addColouredItem (i + 1, Theme::presetName (i), Theme::preset (i).accent, true, ! hasCustom && i == current);

    menu.addSeparator();
    menu.addItem (100, "Color Personalizado...", true, hasCustom);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&paletteButton),
                        [safe = juce::Component::SafePointer<BackVerbAudioProcessorEditor> (this)] (int result)
                        {
                            if (safe == nullptr || result == 0)
                                return;

                            if (result == 100)
                                safe->showAccentPicker();
                            else
                                safe->selectThemePreset (result - 1);
                        });
}

void BackVerbAudioProcessorEditor::showAccentPicker()
{
    auto picker = std::make_unique<AccentPicker> (
        laf.getTheme().accent, laf.getTheme(),
        [safe = juce::Component::SafePointer<BackVerbAudioProcessorEditor> (this)] (juce::Colour c)
        {
            if (safe != nullptr)
                safe->setCustomAccent (c);
        });

    juce::CallOutBox::launchAsynchronously (std::move (picker), paletteButton.getBounds(), this);
}

// Cambios del estado (p. ej. el DAW recarga el proyecto): reaplicar el tema en el hilo de mensajes
void BackVerbAudioProcessorEditor::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (tree == apvts.state && (property == themeIndexId || property == customAccentId))
        triggerAsyncUpdate();
}

void BackVerbAudioProcessorEditor::valueTreeRedirected (juce::ValueTree&)
{
    triggerAsyncUpdate();
}

void BackVerbAudioProcessorEditor::handleAsyncUpdate()
{
    applyTheme (computeTheme());
}
